// CaptureSession: lifecycle, input state machine, text editor, output commands.
// Painting / toolbar / inspector live in shot_ui.cpp.
#include "shot_session.hpp"
#include "i18n.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <imm.h>
#include <richedit.h>

#include <algorithm>
#include <cmath>
#include <thread>

#include "shot_module.hpp"

namespace bgtv::shot {

namespace {
constexpr wchar_t kOverlayClass[] = L"BoGoTiengViet.Shot.Overlay.v1";
constexpr UINT_PTR kTimerToast = 1, kTimerTooltip = 2;
PointF pc(PointPx p) { return {p.x + 0.5, p.y + 0.5}; }
std::wstring normalize_newlines(std::wstring s) {
    std::wstring o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\r') {
            o += L'\n';
            if (i + 1 < s.size() && s[i + 1] == L'\n') ++i;
        } else {
            o += s[i];
        }
    }
    while (!o.empty() && (o.back() == L'\n' || o.back() == L' ')) o.pop_back();
    return o;
}
}  // namespace

CaptureSession::CaptureSession(SessionMode mode, std::uint64_t id) : mode_(mode), id_(id) {}

CaptureSession::~CaptureSession() {
    close_editor();
    discard_device();
    if (hwnd_) {
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        DestroyWindow(hwnd_);
    }
}

bool CaptureSession::start(HINSTANCE inst, const std::vector<HWND>& hide, std::wstring* error) {
    inst_ = inst;
    prev_fg_ = GetForegroundWindow();
    state_ = State::Acquiring;
    // Capture BEFORE any UI of this session exists. Only this tool's pins are hidden (configurable);
    // the IME's own windows are never hidden — they may be what the user wants to capture.
    std::vector<HWND> hidden;
    for (HWND h : hide)
        if (IsWindowVisible(h)) {
            ShowWindow(h, SW_HIDE);
            hidden.push_back(h);
        }
    if (!hidden.empty()) DwmFlush();
    GdiCaptureBackend backend;
    const CaptureResult cr = backend.capture(frame_, hide);
    for (HWND h : hidden) ShowWindow(h, SW_SHOWNOACTIVATE);  // restored on success and failure
    if (!cr.ok) {
        if (error) *error = cr.error;
        state_ = State::Idle;
        return false;
    }

    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{sizeof wc};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = wndproc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        wc.lpszClassName = kOverlayClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    const PointPx o = frame_.map.origin();
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kOverlayClass, TR(L"Chụp màn hình"), WS_POPUP, o.x, o.y, frame_.map.width(),
                            frame_.map.height(), nullptr, nullptr, inst, this);
    if (!hwnd_) {
        if (error) *error = TR(L"Không tạo được cửa sổ chụp.");
        state_ = State::Idle;
        return false;
    }
    // Supplementary only: the frame was already captured before this window existed.
    // BGTV_SHOT_ALLOW_CAPTURE=1 (test evidence only) leaves the overlay capturable for screenshots of the UI.
    if (!GetEnvironmentVariableW(L"BGTV_SHOT_ALLOW_CAPTURE", nullptr, 0)) SetWindowDisplayAffinity(hwnd_, 0x00000011 /*WDA_EXCLUDEFROMCAPTURE*/);
    // The canvas is not a text field: no IME context, so drawing keys never reach the composer.
    ImmAssociateContextEx(hwnd_, nullptr, 0);
    state_ = State::Selecting;
    POINT c;
    GetCursorPos(&c);
    cur_ = desktop_to_snapshot({c.x, c.y}, o);
    update_sample(cur_);
    hover_window_ = window_at(cur_);
    layout_ui();
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    return true;
}

void CaptureSession::bring_to_front() {
    if (!hwnd_) return;
    SetForegroundWindow(hwnd_);
    if (!edit_) SetFocus(hwnd_);
}

void CaptureSession::cancel() {
    token_->cancel();  // serialised with every output commit gate
    close_session();
}

void CaptureSession::close_session() {
    if (closed_) return;
    closed_ = true;
    close_editor();
    if (hwnd_ && GetCapture() == hwnd_) ReleaseCapture();
    const bool had_fg = hwnd_ && GetForegroundWindow() == hwnd_;
    if (hwnd_) {
        KillTimer(hwnd_, kTimerToast);
        KillTimer(hwnd_, kTimerTooltip);
    }
    discard_device();
    if (hwnd_) {
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    // Give focus back only if the user did not switch to another app in the meantime.
    if (had_fg && prev_fg_ && IsWindow(prev_fg_)) SetForegroundWindow(prev_fg_);
    state_ = State::Idle;
    ScreenshotModule::get().session_closed(this);
}

// =============================================================================================
LRESULT CALLBACK CaptureSession::wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* s = reinterpret_cast<CaptureSession*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (s && !s->closed_) {
        if (!s->hwnd_) s->hwnd_ = h;
        return s->handle(m, wp, lp);
    }
    return DefWindowProcW(h, m, wp, lp);
}

LRESULT CaptureSession::handle(UINT m, WPARAM wp, LPARAM lp) {
    // Signed client coordinates (never LOWORD/HIWORD): client px == SnapshotPx.
    auto P = [&] { return PointPx{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; };
    switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd_, &ps);
            paint();
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_SETCURSOR: {
            if (LOWORD(lp) != HTCLIENT) break;
            LPCWSTR cur = IDC_CROSS;
            const PointPx p = cur_;
            if (state_ == State::Editing && !mouse_down_) {
                if (edit_ && in_editor_box(p)) cur = IDC_IBEAM;
                else if (in_ui(p)) cur = IDC_ARROW;
                else if (int hdl = crop_handle_at(p); hdl >= 0) {
                    static const LPCWSTR k[] = {IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE, IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE};
                    cur = k[hdl];
                } else if (tool_ == Tool::None) {
                    if (annotation_handle_at(p) >= 0) cur = IDC_SIZENWSE;
                    else if (doc_.hit(pc(p), 4) >= 0 || doc_.crop().contains(p.x, p.y)) cur = IDC_SIZEALL;
                } else if (tool_ == Tool::Text) {
                    cur = IDC_IBEAM;
                }
            } else if (state_ != State::Selecting && state_ != State::Editing) {
                cur = IDC_APPSTARTING;
            }
            SetCursor(LoadCursorW(nullptr, cur));
            return TRUE;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            SetCapture(hwnd_);
            on_mouse_down(P(), (wp & MK_SHIFT) != 0, m == WM_LBUTTONDBLCLK);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_MOUSEMOVE: on_mouse_move(P(), (wp & MK_SHIFT) != 0); return 0;
        case WM_LBUTTONUP:
            on_mouse_up(P(), (wp & MK_SHIFT) != 0);  // finish the drag BEFORE releasing capture
            if (hwnd_ && GetCapture() == hwnd_) ReleaseCapture();
            if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_CAPTURECHANGED:
            // Another window took the mouse (lp = new owner) mid-drag: end the drag safely.
            // Our own ReleaseCapture (lp = NULL) after a normal button-up is not a loss.
            if (mouse_down_ && lp && reinterpret_cast<HWND>(lp) != hwnd_) cancel_drag();
            return 0;
        case WM_RBUTTONUP: on_right_click(P()); InvalidateRect(hwnd_, nullptr, FALSE); return 0;
        case WM_MOUSEWHEEL: {
            POINT sp{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd_, &sp);
            const PointPx p{sp.x, sp.y};
            const auto& r = mag_rect_;
            if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom) {
                ScreenshotSettings st = ScreenshotModule::get().settings();
                const int z = st.magnifier_zoom, d = GET_WHEEL_DELTA_WPARAM(wp);
                st.magnifier_zoom = d > 0 ? (z == 4 ? 8 : 16) : (z == 16 ? 8 : 4);
                ScreenshotModule::get().set_settings(st);
                layout_ui();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            const bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
            if (on_key(static_cast<UINT>(wp), ctrl, shift, alt)) {
                if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            break;
        }
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && mouse_down_) cancel_drag();  // Alt+Tab mid-drag
            return 0;
        case WM_TIMER:
            if (wp == kTimerToast) {
                KillTimer(hwnd_, kTimerToast);
                toast_.clear();
            } else if (wp == 3) {  // caret blink
                caret_on_ = !caret_on_;
            } else if (wp == kTimerTooltip) {
                KillTimer(hwnd_, kTimerTooltip);
                tooltip_on_ = hover_id_ != 0;
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_DISPLAYCHANGE:
            // Topology changed: keep the document, stop live coordinate/colour readout.
            topology_stale_ = true;
            sample_.valid = false;
            toast(TR(L"Bố cục màn hình vừa thay đổi: vẫn có thể xuất ảnh đã chụp, hoặc Esc để chụp lại."));
            return 0;
        case WM_DPICHANGED: return 0;  // the overlay keeps its physical geometry; UI scale is per monitor
        case WM_COMMAND:
            if (edit_ && reinterpret_cast<HWND>(lp) == edit_ && HIWORD(wp) == EN_CHANGE) resize_editor();
            return 0;
        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (edit_ && nm->hwndFrom == edit_ && nm->code == EN_REQUESTRESIZE) resize_editor();
            if (edit_ && nm->hwndFrom == edit_ && nm->code == EN_SELCHANGE) {
                caret_on_ = true;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_CLOSE: cancel(); return 0;
        default: break;
    }
    return DefWindowProcW(hwnd_, m, wp, lp);
}

// =============================================================================================
// input
// =============================================================================================
int CaptureSession::crop_handle_at(PointPx p) const {
    const RectPx c = doc_.crop();
    if (state_ != State::Editing || c.empty()) return -1;
    const float t = 6 * S();
    const float xs[3] = {static_cast<float>(c.left), (c.left + c.right) / 2.f, static_cast<float>(c.right)};
    const float ys[3] = {static_cast<float>(c.top), (c.top + c.bottom) / 2.f, static_cast<float>(c.bottom)};
    // 0 TL, 1 T, 2 TR, 3 R, 4 BR, 5 B, 6 BL, 7 L
    const int ix[8] = {0, 1, 2, 2, 2, 1, 0, 0}, iy[8] = {0, 0, 0, 1, 2, 2, 2, 1};
    for (int i = 0; i < 8; ++i)
        if (std::fabs(p.x - xs[ix[i]]) <= t && std::fabs(p.y - ys[iy[i]]) <= t) return i;
    return -1;
}

int CaptureSession::annotation_handle_at(PointPx p) const {
    if (!selected_) return -1;
    const Annotation* a = doc_.find(selected_);
    if (!a || a->type == Tool::Text) return -1;
    const BoundsF b = geometry_box(*a);
    const double t = 5 * S();
    const double xs[3] = {b.l, (b.l + b.r) / 2, b.r}, ys[3] = {b.t, (b.t + b.b) / 2, b.b};
    const int ix[8] = {0, 1, 2, 2, 2, 1, 0, 0}, iy[8] = {0, 0, 0, 1, 2, 2, 2, 1};
    for (int i = 0; i < 8; ++i)
        if (std::fabs(p.x + 0.5 - xs[ix[i]]) <= t && std::fabs(p.y + 0.5 - ys[iy[i]]) <= t) return i;
    return -1;
}

std::optional<RectPx> CaptureSession::window_at(PointPx p) const {
    for (const auto& w : frame_.windows)
        if (w.rect.contains(p.x, p.y)) {
            RectPx r = clamp_rect(w.rect, frame_.map.width(), frame_.map.height());
            if (!r.empty()) return r;
        }
    const int m = frame_.map.monitor_at(p);
    if (m >= 0) return frame_.map.monitors()[m].rect;
    return std::nullopt;
}

void CaptureSession::update_sample(PointPx p) {
    sample_.p = p;
    sample_.any = true;
    if (!topology_stale_ && frame_.map.is_pixel(p) && p.x < frame_.pixels.width && p.y < frame_.pixels.height) {
        sample_.valid = true;
        sample_.rgb = frame_.pixels.rgb_at(p.x, p.y);  // the frozen SOURCE, before dimming / annotations
    } else {
        sample_.valid = false;
    }
}

Annotation CaptureSession::new_annotation(Tool t, PointF at) {
    const auto& st = ScreenshotModule::get().settings();
    Annotation a;
    a.id = doc_.next_id();
    a.type = t;
    a.color = st.pen_color;
    a.width = st.pen_width_px;
    if (t == Tool::Highlighter) {
        a.width = std::max(12, st.pen_width_px * 6);
        a.opacity = st.highlighter_opacity;
    }
    a.block = st.mosaic_block_px;
    a.font_px = st.text_size_px;
    a.pts = {at};
    if (t != Tool::Pen && t != Tool::Highlighter && t != Tool::Text) a.pts.push_back(at);
    return a;
}

void CaptureSession::set_tool(Tool t) {
    if (edit_) commit_editor(false);
    tool_ = (tool_ == t) ? Tool::None : t;
    if (tool_ != Tool::Ruler) ruler_has_ = false;
    if (tool_ != Tool::None) selected_ = 0;
    layout_ui();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void CaptureSession::set_pen_color(std::uint32_t rgb, bool apply_sel) {
    auto st = ScreenshotModule::get().settings();
    st.pen_color = rgb & 0xFFFFFF;  // changing the pen never changes the sampled pixel
    ScreenshotModule::get().set_settings(st);
    if (apply_sel && selected_) {
        DocState s = doc_.state();
        const int i = doc_.index_of(selected_);
        if (i >= 0 && s.items[i].type != Tool::Mosaic) {
            s.items[i].color = st.pen_color;
            doc_.apply(s);
        }
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void CaptureSession::set_pen_width(int w) {
    auto st = ScreenshotModule::get().settings();
    st.pen_width_px = w;
    ScreenshotModule::get().set_settings(st);
    if (selected_) {
        DocState s = doc_.state();
        const int i = doc_.index_of(selected_);
        if (i >= 0 && s.items[i].type != Tool::Text && s.items[i].type != Tool::Mosaic) {
            s.items[i].width = s.items[i].type == Tool::Highlighter ? std::max(12, w * 6) : w;
            doc_.apply(s);
        }
    }
}

void CaptureSession::delete_selected() {
    if (!selected_) return;
    DocState s = doc_.state();
    const int i = doc_.index_of(selected_);
    if (i < 0) return;
    s.items.erase(s.items.begin() + i);
    selected_ = 0;
    doc_.apply(s);
}

void CaptureSession::on_mouse_down(PointPx p, bool shift, bool dbl) {
    cur_ = down_ = last_move_ = p;
    moved_ = false;
    mouse_down_ = true;
    tooltip_on_ = false;
    if (edit_) {
        if (in_editor_box(p)) {  // click / drag inside the live text: place the caret or select
            const UINT32 pos = text_position_at(editor_annotation(), pc(p));
            edit_anchor_ = pos;
            SendMessageW(edit_, EM_SETSEL, pos, pos);
            SetFocus(edit_);
            caret_on_ = true;
            return;  // mouse_down_ stays true: drag extends the selection
        }
        mouse_down_ = false;  // a click elsewhere ends text entry
        if (GetCapture() == hwnd_) ReleaseCapture();
        commit_editor(true);
        return;
    }
    if (state_ == State::Selecting) {
        sub_ = Sub::Selecting;
        return;
    }
    if (state_ != State::Editing) {
        mouse_down_ = false;
        return;
    }
    bool drop = false;
    if (const int id = toolbar_hit(p, &drop)) {
        mouse_down_ = false;
        if (GetCapture() == hwnd_) ReleaseCapture();
        click_toolbar(id, drop);
        return;
    }
    if (in_ui(p)) {
        mouse_down_ = false;
        if (GetCapture() == hwnd_) ReleaseCapture();
        click_inspector(p, false);
        return;
    }
    before_ = doc_.state();
    if (const int h = crop_handle_at(p); h >= 0 && tool_ != Tool::Ruler && tool_ != Tool::Eyedropper) {
        sub_ = Sub::ResizingCrop;
        handle_ = h;
        return;
    }
    switch (tool_) {
        case Tool::None: {
            if (const int ah = annotation_handle_at(p); ah >= 0) {
                sub_ = Sub::ResizingAnnotation;
                handle_ = ah;
                sel_orig_ = *doc_.find(selected_);
                sel_from_ = geometry_box(sel_orig_);
                return;
            }
            const int idx = doc_.hit(pc(p), 4);
            if (idx >= 0) {
                const Annotation& a = doc_.state().items[idx];
                selected_ = a.id;
                if (dbl && a.type == Tool::Text) {
                    mouse_down_ = false;
                    if (GetCapture() == hwnd_) ReleaseCapture();
                    open_editor(a.pts[0], &a);
                    return;
                }
                sel_orig_ = a;
                sub_ = Sub::MovingAnnotation;
                return;
            }
            selected_ = 0;
            if (doc_.crop().contains(p.x, p.y)) {
                sub_ = Sub::MovingCrop;
                crop_anchor_ = doc_.crop();
            } else {
                sub_ = Sub::ResizingCrop;  // drag outside the crop: draw a new crop (one undoable command)
                handle_ = 8;
            }
            return;
        }
        case Tool::Text:
            mouse_down_ = false;
            if (GetCapture() == hwnd_) ReleaseCapture();
            open_editor(PointF{static_cast<double>(p.x), static_cast<double>(p.y)}, nullptr);
            return;
        case Tool::Ruler:
            ruler_a_ = ruler_b_ = p;
            ruler_has_ = true;
            ruler_rect_ = shift;
            sub_ = Sub::Measuring;
            return;
        case Tool::Eyedropper:
            mouse_down_ = false;
            if (GetCapture() == hwnd_) ReleaseCapture();
            update_sample(p);
            if (sample_.valid) {
                set_pen_color(sample_.rgb, true);
                toast(TR(L"Đã lấy màu ") + format_color(sample_.rgb, ColorFormat::Hex) + TR(L" làm màu nét vẽ."));
            } else {
                toast(TR(L"Không có điểm ảnh tại vị trí này."), true);
            }
            return;
        default:
            selected_ = 0;
            live_ = new_annotation(tool_, pc(p));
            has_live_ = true;
            sub_ = Sub::Drawing;
            return;
    }
}

void CaptureSession::on_mouse_move(PointPx p, bool shift) {
    cur_ = p;
    if (!mouse_down_) {
        bool drop = false;
        const int id = state_ == State::Editing ? toolbar_hit(p, &drop) : 0;
        if (id != hover_id_ || drop != hover_drop_) {
            hover_id_ = id;
            hover_drop_ = drop;
            tooltip_on_ = false;
            KillTimer(hwnd_, kTimerTooltip);
            if (id) SetTimer(hwnd_, kTimerTooltip, 450, nullptr);
        }
        if (!in_ui(p)) update_sample(p);  // keep LastValidSample while over toolbar / inspector
        if (state_ == State::Selecting) {
            hover_window_ = window_at(p);
            layout_ui();  // inspector follows the cursor while selecting
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (std::abs(p.x - down_.x) > 2 || std::abs(p.y - down_.y) > 2) moved_ = true;
    if (edit_ && sub_ == Sub::EditingText) {
        const UINT32 pos = text_position_at(editor_annotation(), pc(p));
        SendMessageW(edit_, EM_SETSEL, edit_anchor_, pos);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    const int W = frame_.map.width(), H = frame_.map.height();
    auto clampP = [&](PointPx q) { return PointPx{std::clamp(q.x, 0, W - 1), std::clamp(q.y, 0, H - 1)}; };
    switch (sub_) {
        case Sub::Selecting: update_sample(p); layout_ui(); break;
        case Sub::ResizingCrop: {
            const PointPx q = clampP(p);
            RectPx r;
            if (handle_ == 8) {
                r = moved_ ? rect_from_drag(clampP(down_), q) : before_.crop;
            } else {
                int L = before_.crop.left, T = before_.crop.top, R = before_.crop.right - 1, B = before_.crop.bottom - 1;  // inclusive
                if (handle_ == 0 || handle_ == 6 || handle_ == 7) L = q.x;
                if (handle_ == 2 || handle_ == 3 || handle_ == 4) R = q.x;
                if (handle_ == 0 || handle_ == 1 || handle_ == 2) T = q.y;
                if (handle_ == 4 || handle_ == 5 || handle_ == 6) B = q.y;
                r = rect_from_drag({L, T}, {R, B});
            }
            DocState s = doc_.state();
            s.crop = r;
            doc_.preview(s);
            update_sample(p);
            layout_ui();
            break;
        }
        case Sub::MovingCrop: {
            const RectPx a = crop_anchor_;
            const int dx = std::clamp(p.x - down_.x, -a.left, W - a.right), dy = std::clamp(p.y - down_.y, -a.top, H - a.bottom);
            DocState s = doc_.state();
            s.crop = {a.left + dx, a.top + dy, a.right + dx, a.bottom + dy};
            doc_.preview(s);
            layout_ui();
            break;
        }
        case Sub::MovingAnnotation: {
            DocState s = doc_.state();
            const int i = doc_.index_of(sel_orig_.id);
            if (i >= 0) {
                Annotation a = sel_orig_;
                translate(a, p.x - down_.x, p.y - down_.y);
                s.items[i] = a;
                doc_.preview(s);
            }
            break;
        }
        case Sub::ResizingAnnotation: {
            DocState s = doc_.state();
            const int i = doc_.index_of(sel_orig_.id);
            if (i >= 0) {
                BoundsF b = sel_from_;
                const double x = p.x + 0.5, y = p.y + 0.5;
                if (handle_ == 0 || handle_ == 6 || handle_ == 7) b.l = x;
                if (handle_ == 2 || handle_ == 3 || handle_ == 4) b.r = x;
                if (handle_ == 0 || handle_ == 1 || handle_ == 2) b.t = y;
                if (handle_ == 4 || handle_ == 5 || handle_ == 6) b.b = y;
                Annotation a = sel_orig_;
                resize_to(a, sel_from_, b);
                s.items[i] = a;
                doc_.preview(s);
            }
            break;
        }
        case Sub::Drawing: {
            const PointF q = pc(p);
            if (live_.type == Tool::Pen || live_.type == Tool::Highlighter) {
                if (!(live_.pts.back() == q)) live_.pts.push_back(q);
            } else {
                PointF e = q;
                if (shift && (live_.type == Tool::Rect || live_.type == Tool::Ellipse || live_.type == Tool::Mosaic)) {
                    const double dx = e.x - live_.pts[0].x, dy = e.y - live_.pts[0].y, d = std::max(std::fabs(dx), std::fabs(dy));
                    e = {live_.pts[0].x + (dx < 0 ? -d : d), live_.pts[0].y + (dy < 0 ? -d : d)};
                }
                live_.pts[1] = e;
            }
            break;
        }
        case Sub::Measuring:
            ruler_b_ = p;
            ruler_rect_ = ruler_rect_ || shift;
            update_sample(p);
            break;
        default: break;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void CaptureSession::on_mouse_up(PointPx p, bool) {
    if (!mouse_down_) return;
    mouse_down_ = false;
    if (sub_ == Sub::EditingText) return;  // caret placement / selection inside the editor
    const Sub sub = sub_;
    sub_ = Sub::None;
    switch (sub) {
        case Sub::Selecting: {
            if (mode_ == SessionMode::ColorPick) {  // "Lấy mã màu": copy the sampled source pixel, then close
                update_sample(p);
                if (!sample_.valid) {
                    toast(TR(L"Không có điểm ảnh tại vị trí này."), true);
                    return;
                }
                const std::wstring code = format_color(sample_.rgb, ScreenshotModule::get().settings().color_format);
                ClipPayload pl;
                pl.text = code;
                const std::uint64_t sid = id_;
                auto tok = token_;
                ClipboardService::get().submit(std::move(pl), [tok] { return tok->alive(); }, [sid, code](bool ok, const std::wstring& err) {
                    CaptureSession* s = ScreenshotModule::get().session();
                    if (!s || s->id() != sid) return;
                    if (ok) {
                        ScreenshotModule::get().notify(TR(L"Đã sao chép mã màu"), code);
                        s->close_session();
                    } else if (!err.empty()) {
                        s->toast(err, true);
                    }
                });
                return;
            }
            const int W = frame_.map.width(), H = frame_.map.height();
            RectPx r;
            if (moved_) r = clamp_rect(rect_from_drag(down_, p), W, H);
            else if (hover_window_) r = *hover_window_;  // click: window (or monitor) under the cursor
            if (r.empty()) {
                sub_ = Sub::None;
                return;
            }
            doc_.set_initial_crop(r);
            state_ = State::Editing;
            layout_ui();
            if (mode_ == SessionMode::QuickSave) do_quick_save(true);
            return;
        }
        case Sub::ResizingCrop:
            if (handle_ == 8 && !moved_) doc_.preview(before_);  // plain click outside: nothing
            else if (doc_.crop().empty()) doc_.preview(before_);
            else doc_.commit(before_);  // one undoable command per drag
            break;
        case Sub::MovingCrop:
        case Sub::MovingAnnotation:
        case Sub::ResizingAnnotation:
            if (moved_) doc_.commit(before_);
            else doc_.preview(before_);
            break;
        case Sub::Drawing: {
            has_live_ = false;
            Annotation a = live_;
            bool keep = !a.pts.empty();
            if (a.type != Tool::Pen && a.type != Tool::Highlighter) {
                const BoundsF b = geometry_box(a);
                keep = (b.r - b.l) >= 2 || (b.b - b.t) >= 2;
            }
            if (keep) {
                DocState s = doc_.state();
                s.items.push_back(a);
                doc_.apply(s);
            }
            break;
        }
        default: break;
    }
    layout_ui();
}

void CaptureSession::cancel_drag() {
    if (GetCapture() == hwnd_) ReleaseCapture();
    if (!mouse_down_ && sub_ == Sub::None) return;
    mouse_down_ = false;
    if (sub_ == Sub::EditingText) return;  // keep the editor open; only the mouse selection ends
    if (sub_ == Sub::ResizingCrop || sub_ == Sub::MovingCrop || sub_ == Sub::MovingAnnotation || sub_ == Sub::ResizingAnnotation)
        doc_.preview(before_);
    has_live_ = false;
    if (sub_ == Sub::Measuring) ruler_has_ = false;
    sub_ = Sub::None;
    layout_ui();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void CaptureSession::on_right_click(PointPx p) {
    if (state_ != State::Editing) return;
    if (in_ui(p)) {
        click_inspector(p, true);
        return;
    }
    if (tool_ != Tool::None) set_tool(tool_);  // toggles back to selection mode
    else selected_ = 0;
}

bool CaptureSession::on_key(UINT vk, bool ctrl, bool shift, bool alt) {
    const auto& st = ScreenshotModule::get().settings();
    const Chord c{vk, (ctrl ? Chord::kCtrl : 0u) | (shift ? Chord::kShift : 0u) | (alt ? Chord::kAlt : 0u)};
    if (vk == VK_ESCAPE || c == st.key_cancel) {
        // One interaction layer per press: drag -> text edit -> ruler/eyedropper -> session.
        if (mouse_down_ || sub_ != Sub::None && sub_ != Sub::EditingText) cancel_drag();
        else if (edit_) commit_editor(true);
        else if (tool_ == Tool::Ruler || tool_ == Tool::Eyedropper) set_tool(tool_);
        else cancel();
        return true;
    }
    if (state_ == State::Selecting && (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN)) {  // 1-px pointer nudge
        POINT cp;
        GetCursorPos(&cp);
        SetCursorPos(cp.x + (vk == VK_LEFT ? -1 : vk == VK_RIGHT ? 1 : 0), cp.y + (vk == VK_UP ? -1 : vk == VK_DOWN ? 1 : 0));
        return true;
    }
    if (state_ != State::Editing) return true;  // selecting / output pending: ignore other keys
    if (c == st.key_copy) { do_copy_image(false); return true; }
    if (c == st.key_save) { do_save_as(); return true; }
    if (c == st.key_pin) { do_pin(); return true; }
    if (vk == VK_RETURN && !ctrl && !alt) {
        if (sub_ == Sub::None && !mouse_down_) do_copy_image(true);
        return true;
    }
    if (ctrl && vk == 'Z') {
        if (shift ? doc_.redo() : doc_.undo()) {
            if (selected_ && !doc_.find(selected_)) selected_ = 0;
            layout_ui();
        }
        return true;
    }
    if (ctrl && vk == 'Y') {
        if (doc_.redo()) layout_ui();
        return true;
    }
    if (vk == VK_DELETE || vk == VK_BACK) { delete_selected(); return true; }
    if (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) {
        const int dx = vk == VK_LEFT ? -1 : vk == VK_RIGHT ? 1 : 0, dy = vk == VK_UP ? -1 : vk == VK_DOWN ? 1 : 0;
        if (selected_) {
            DocState s = doc_.state();
            const int i = doc_.index_of(selected_);
            if (i >= 0) {
                translate(s.items[i], dx, dy);
                doc_.apply(s);
            }
        } else {  // move the pointer one physical pixel for precise sampling
            POINT cp;
            GetCursorPos(&cp);
            SetCursorPos(cp.x + dx, cp.y + dy);
        }
        return true;
    }
    if (ctrl || alt) return false;
    switch (vk) {
        case 'P': set_tool(Tool::Pen); return true;
        case 'A': set_tool(Tool::Arrow); return true;
        case 'R': set_tool(Tool::Rect); return true;
        case 'E': set_tool(Tool::Ellipse); return true;
        case 'T': set_tool(Tool::Text); return true;
        case 'H': set_tool(Tool::Highlighter); return true;
        case 'M': set_tool(Tool::Mosaic); return true;
        case 'L': set_tool(Tool::Ruler); return true;
        case 'I': set_tool(Tool::Eyedropper); return true;
        case 'N': {
            auto s = st;
            s.inspector_visible = !s.inspector_visible;
            ScreenshotModule::get().set_settings(s);
            layout_ui();
            return true;
        }
        default: return false;
    }
}

// =============================================================================================
// text editor (native RichEdit: Unicode, IME/TSF; the bộ gõ composes once, we never re-process)
// =============================================================================================
void CaptureSession::open_editor(PointF at, const Annotation* existing) {
    if (edit_) commit_editor(false);
    const auto& st = ScreenshotModule::get().settings();
    edit_before_ = doc_.state();
    edit_id_ = existing ? existing->id : 0;
    edit_at_ = at;
    edit_font_px_ = existing ? existing->font_px : st.text_size_px;
    edit_color_ = existing ? existing->color : st.pen_color;
    std::wstring initial = existing ? existing->text : std::wstring();
    if (existing) {  // hide the committed copy while it is being edited (no duplicate on screen)
        DocState s = doc_.state();
        const int i = doc_.index_of(existing->id);
        if (i >= 0) s.items.erase(s.items.begin() + i);
        doc_.preview(s);
    }
    edit_font_ = CreateFontW(-static_cast<int>(std::lround(edit_font_px_)), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    LoadLibraryW(L"Msftedit.dll");
    edit_ = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN | ES_AUTOHSCROLL | ES_AUTOVSCROLL,
                            static_cast<int>(at.x), static_cast<int>(at.y), 120, static_cast<int>(edit_font_px_ * 1.6) + 8, hwnd_,
                            reinterpret_cast<HMENU>(100), inst_, nullptr);
    if (!edit_) {
        if (existing) doc_.preview(edit_before_);
        edit_id_ = 0;
        toast(TR(L"Không mở được ô nhập chữ."), true);
        return;
    }
    // The control keeps focus, IME/TSF and caret position for candidate windows, but paints
    // nothing: an empty window region. The overlay draws the live text over the image instead.
    SetWindowRgn(edit_, CreateRectRgn(0, 0, 0, 0), FALSE);
    SendMessageW(edit_, EM_SETTEXTMODE, TM_PLAINTEXT | TM_MULTILEVELUNDO, 0);
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(edit_font_), TRUE);
    SendMessageW(edit_, EM_SETTARGETDEVICE, 0, 1);  // no word wrap: same rule as the DirectWrite layout
    SendMessageW(edit_, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_REQUESTRESIZE);
    if (!initial.empty()) {
        for (auto& ch : initial)
            if (ch == L'\n') ch = L'\r';
        SetWindowTextW(edit_, initial.c_str());
        SendMessageW(edit_, EM_SETSEL, 0, -1);
    }
    SetWindowSubclass(edit_, edit_proc, 1, reinterpret_cast<DWORD_PTR>(this));
    sub_ = Sub::EditingText;
    caret_on_ = true;
    SetTimer(hwnd_, 3, 530, nullptr);  // caret blink (repaint only)
    resize_editor();
    SetFocus(edit_);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

Annotation CaptureSession::editor_annotation(DWORD* s, DWORD* e) const {
    Annotation a;
    a.type = Tool::Text;
    a.pts = {edit_at_};
    a.font_px = edit_font_px_;
    a.color = edit_color_;
    if (edit_) {
        // GT_DEFAULT returns CR line breaks: one UTF-16 unit per position, same indices as EM_EXGETSEL.
        GETTEXTLENGTHEX gl{GTL_DEFAULT | GTL_NUMCHARS, 1200};
        const LRESULT n = SendMessageW(edit_, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&gl), 0);
        std::wstring t(static_cast<size_t>(std::max<LRESULT>(n, 0)) + 1, L'\0');
        GETTEXTEX gt{static_cast<DWORD>(t.size() * sizeof(wchar_t)), GT_DEFAULT, 1200, nullptr, nullptr};
        const LRESULT got = SendMessageW(edit_, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&gt), reinterpret_cast<LPARAM>(t.data()));
        t.resize(static_cast<size_t>(std::max<LRESULT>(got, 0)));
        for (auto& ch : t)
            if (ch == L'\r') ch = L'\n';
        a.text = t;
        if (s || e) {
            CHARRANGE cr{0, 0};
            SendMessageW(edit_, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
            if (s) *s = static_cast<DWORD>(std::max<LONG>(0, cr.cpMin));
            if (e) *e = static_cast<DWORD>(std::max<LONG>(0, cr.cpMax));
        }
    }
    measure_text(a);
    return a;
}

bool CaptureSession::in_editor_box(PointPx p) const {
    if (!edit_) return false;
    const Annotation a = editor_annotation();
    const double pad = 8 * S();
    const double w = std::max(a.text_w, a.font_px * 4), h = std::max(a.text_h, a.font_px * 1.3);
    return p.x >= edit_at_.x - pad && p.x <= edit_at_.x + w + pad && p.y >= edit_at_.y - pad && p.y <= edit_at_.y + h + pad;
}

void CaptureSession::resize_editor() {
    if (!edit_) return;
    Annotation a = editor_annotation();
    a.text += L"W";  // room for the caret / next glyph
    measure_text(a);
    const int w = std::max(60, static_cast<int>(a.text_w + a.font_px)), h = std::max(static_cast<int>(a.text_h), static_cast<int>(a.font_px * 1.4)) + 10;
    SetWindowPos(edit_, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowRgn(edit_, CreateRectRgn(0, 0, 0, 0), FALSE);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool CaptureSession::commit_editor(bool show_hint) {
    if (!edit_) return true;
    // Native completion: moving focus away from the edit makes TSF/IMM finish the composition
    // (the text stays in the control). No SendInput/Enter injection.
    SetFocus(hwnd_);
    bool composing = false;
    if (HIMC himc = ImmGetContext(edit_)) {
        composing = ImmGetCompositionStringW(himc, GCS_COMPSTR, nullptr, 0) > 0;
        ImmReleaseContext(edit_, himc);
    }
    if (!composing) {
        IMECOMPTEXT ict{sizeof ict, ICT_RESULTREADSTR};
        wchar_t probe[8] = {};
        composing = SendMessageW(edit_, EM_GETIMECOMPTEXT, reinterpret_cast<WPARAM>(&ict), reinterpret_cast<LPARAM>(probe)) > 0;
    }
    if (composing) {  // never export a half-composed word without its marks
        SetFocus(edit_);
        if (show_hint) toast(TR(L"Bộ gõ đang soạn chữ: hãy gõ xong chữ đó (Space) trước khi xuất ảnh."), true);
        return false;
    }
    const std::wstring text = normalize_newlines(editor_annotation().text);
    DocState s = edit_before_;  // the document as it was when editing started (existing text visible)
    if (edit_id_) {
        int i = -1;
        for (size_t k = 0; k < s.items.size(); ++k)
            if (s.items[k].id == edit_id_) i = static_cast<int>(k);
        if (i >= 0) {
            if (text.empty()) s.items.erase(s.items.begin() + i);
            else {
                s.items[i].text = text;
                measure_text(s.items[i]);
            }
        }
    } else if (!text.empty()) {
        Annotation a = new_annotation(Tool::Text, edit_at_);
        a.font_px = edit_font_px_;
        a.color = edit_color_;
        a.text = text;
        measure_text(a);
        s.items.push_back(a);
        selected_ = 0;
    }
    edit_id_ = 0;        // committed: close_editor must not restore the hidden copy
    close_editor();
    doc_.preview(edit_before_);
    doc_.apply(s);  // one completed text edit = one undo command
    sub_ = Sub::None;
    layout_ui();
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void CaptureSession::close_editor() {
    if (edit_) {
        if (hwnd_) KillTimer(hwnd_, 3);
        RemoveWindowSubclass(edit_, edit_proc, 1);
        HWND e = edit_;
        edit_ = nullptr;
        DestroyWindow(e);
        if (edit_id_) doc_.preview(edit_before_);  // closed without commit: show the original again
        if (hwnd_ && !closed_) SetFocus(hwnd_);
    }
    if (edit_font_) {
        DeleteObject(edit_font_);
        edit_font_ = nullptr;
    }
    edit_id_ = 0;
    if (sub_ == Sub::EditingText) sub_ = Sub::None;
}
LRESULT CALLBACK CaptureSession::edit_proc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    auto* s = reinterpret_cast<CaptureSession*>(ref);
    if (m == WM_KEYDOWN) {
        const bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
        const Chord c{static_cast<unsigned>(wp), (ctrl ? Chord::kCtrl : 0u) | (shift ? Chord::kShift : 0u) | (alt ? Chord::kAlt : 0u)};
        const auto& st = ScreenshotModule::get().settings();
        if (wp == VK_ESCAPE) {
            s->commit_editor(true);
            return 0;
        }
        if (wp == VK_RETURN && ctrl) {
            s->commit_editor(true);
            return 0;
        }
        // Ctrl+C/X/V/A/Z/Y stay text-editing keys here. Save / pin finish the text first.
        if (c == st.key_save && !(c == Chord{'C', Chord::kCtrl})) {
            if (s->commit_editor(true)) s->do_save_as();
            return 0;
        }
        if (c == st.key_pin) {
            if (s->commit_editor(true)) s->do_pin();
            return 0;
        }
        if (wp == VK_TAB) return 0;
    } else if (m == WM_CHAR && (wp == VK_ESCAPE || wp == 0x0A || wp == VK_TAB)) {
        return 0;
    }
    return DefSubclassProc(h, m, wp, lp);
}

// =============================================================================================
// output
// =============================================================================================
bool CaptureSession::ready_for_output() {
    if (closed_ || state_ != State::Editing || mouse_down_) return false;
    if (edit_ && !commit_editor(true)) return false;  // composition first, then the snapshot
    if (doc_.crop().empty()) return false;
    return true;
}

const Raster* CaptureSession::final_raster() {
    if (final_rev_ == doc_.revision() && final_.valid()) return &final_;
    RenderResult r = render_final(frame_.pixels, doc_.crop(), doc_.state().items);
    if (!r.ok) {
        toast(r.error, true);
        return nullptr;
    }
    final_ = std::move(r.raster);
    final_rev_ = doc_.revision();
    return &final_;
}

void CaptureSession::do_copy_image(bool finish) {
    if (!ready_for_output()) return;
    const Raster* r = final_raster();
    if (!r) return;
    ClipPayload p;
    p.dib = make_cf_dib24(*r);
    p.png = encode_png_bytes(*r);
    if (p.dib.empty()) {
        toast(TR(L"Không chuẩn bị được ảnh để sao chép."), true);
        return;
    }
    state_ = finish ? State::FinishPending : State::CopyPending;
    const std::uint64_t sid = id_;
    const int w = r->width, h = r->height;
    auto tok = token_;
    ClipboardService::get().submit(std::move(p), [tok] { return tok->alive(); }, [sid, finish, w, h](bool ok, const std::wstring& err) {
        CaptureSession* s = ScreenshotModule::get().session();
        if (!s || s->id() != sid) return;  // session gone: drop the UI callback only
        s->state_ = State::Editing;
        if (ok) {
            if (finish) s->close_session();  // ✓ closes only after a verified copy
            else s->toast(TR(L"Đã sao chép ảnh ") + std::to_wstring(w) + TR(L" × ") + std::to_wstring(h) + TR(L" px vào clipboard."));
        } else if (!err.empty()) {
            s->toast(err, true);
        }
        if (s->hwnd_) InvalidateRect(s->hwnd_, nullptr, FALSE);
    });
}

void CaptureSession::do_copy_text(const std::wstring& text, const wchar_t* what) {
    if (closed_ || text.empty()) return;
    ClipPayload p;
    p.text = text;
    const std::uint64_t sid = id_;
    auto tok = token_;
    const std::wstring msg = std::wstring(TR(L"Đã sao chép ")) + what + L": " + text;
    ClipboardService::get().submit(std::move(p), [tok] { return tok->alive(); }, [sid, msg](bool ok, const std::wstring& err) {
        CaptureSession* s = ScreenshotModule::get().session();
        if (!s || s->id() != sid) return;
        if (ok) s->toast(msg);
        else if (!err.empty()) s->toast(err, true);
    });
}

void CaptureSession::do_save_as() {
    if (!ready_for_output()) return;
    if (!final_raster()) return;
    auto& mod = ScreenshotModule::get();
    const auto& st = mod.settings();
    SYSTEMTIME t;
    GetLocalTime(&t);
    const std::wstring name = expand_file_pattern(st.file_pattern, {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond});
    state_ = State::SaveDialog;
    std::wstring path;
    ImageFormat fmt = st.export_format;
    const bool ok = choose_save_path(hwnd_, st.export_format, mod.save_dir(), name, path, fmt);
    if (closed_) return;
    state_ = State::Editing;  // cancel: back to exactly the same document
    if (ok) start_save(path, fmt, false);
    if (hwnd_) {
        SetForegroundWindow(hwnd_);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void CaptureSession::do_quick_save(bool close_after) {
    if (!ready_for_output()) return;
    const ImageFormat f = ScreenshotModule::get().settings().export_format;
    const std::wstring path = ScreenshotModule::get().next_quick_path(f);
    if (path.empty()) {
        toast(TR(L"Không tạo được thư mục lưu ảnh."), true);
        return;
    }
    start_save(path, f, close_after);
}

void CaptureSession::start_save(const std::wstring& path, ImageFormat f, bool close_after) {
    const Raster* r = final_raster();
    if (!r) return;
    auto snapshot = std::make_shared<const Raster>(*r);  // immutable copy owned by the job
    state_ = State::SavePending;
    const std::uint64_t job = ++job_seq_;
    pending_job_ = job;
    auto tok = token_;
    const HWND target = ScreenshotModule::get().msg_hwnd();
    const std::uint64_t sid = id_;
    const double q = ScreenshotModule::get().settings().jpeg_quality;
    if (close_after) pending_job_ |= (1ull << 63);
    const std::uint64_t tag = pending_job_;
    std::thread([snapshot, path, f, q, tok, target, sid, tag] {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SaveOutcome o = save_atomic(*snapshot, path, f, q, [tok] { return tok->commit_gate(); });
        if (SUCCEEDED(hr)) CoUninitialize();
        auto* d = new SaveDone{sid, tag, std::move(o), path};
        if (!PostMessageW(target, WM_SHOT_SAVE_DONE, 0, reinterpret_cast<LPARAM>(d))) delete d;
    }).detach();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void CaptureSession::on_save_done(std::uint64_t job, const SaveOutcome& o, const std::wstring& path) {
    if (closed_ || job != pending_job_) return;
    const bool close_after = (job >> 63) != 0;
    pending_job_ = 0;
    state_ = State::Editing;
    if (o.ok) {
        const size_t slash = path.find_last_of(L"\\/");
        if (close_after) {
            ScreenshotModule::get().notify(TR(L"Đã lưu ảnh chụp"), path);
            close_session();
            return;
        }
        toast(TR(L"Đã lưu: ") + (slash == std::wstring::npos ? path : path.substr(slash + 1)));
    } else if (!o.cancelled) {
        toast(o.error.empty() ? TR(L"Lưu ảnh thất bại.") : o.error, true);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void CaptureSession::do_pin() {
    if (!ready_for_output()) return;
    const Raster* r = final_raster();
    if (!r) return;
    state_ = State::PinPending;
    const PointPx d = snapshot_to_desktop({doc_.crop().left, doc_.crop().top}, frame_.map.origin());
    std::wstring err;
    if (ScreenshotModule::get().create_pin(*r, POINT{d.x, d.y}, &err)) {
        close_session();  // only after the pin exists
        return;
    }
    state_ = State::Editing;
    toast(err.empty() ? TR(L"Không tạo được ảnh ghim.") : err, true);
}

void CaptureSession::toast(const std::wstring& t, bool error) {
    toast_ = t;
    toast_error_ = error;
    if (hwnd_) {
        SetTimer(hwnd_, kTimerToast, error ? 4500 : 2500, nullptr);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

}  // namespace bgtv::shot
