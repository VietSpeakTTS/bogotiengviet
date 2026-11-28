#pragma once
// One capture session: frozen frame, overlay window, selection, annotation editing, inspector,
// toolbar and output commands. Owned by ScreenshotModule; at most one exists at a time.
#include <windows.h>

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "shot_core.hpp"
#include "shot_gfx.hpp"

namespace bgtv::shot {

enum class SessionMode { Normal, QuickSave, ColorPick };  // ColorPick: click copies the colour code and closes

// Shared between the UI thread and output workers. commit_gate() and cancel() are serialised:
// a cancel before the gate prevents the external effect; a commit already past the gate stands.
struct OutputToken {
    std::mutex m;
    bool cancelled = false;
    bool commit_gate() {
        std::lock_guard<std::mutex> l(m);
        return !cancelled;
    }
    void cancel() {
        std::lock_guard<std::mutex> l(m);
        cancelled = true;
    }
    bool alive() {
        std::lock_guard<std::mutex> l(m);
        return !cancelled;
    }
};

class CaptureSession {
public:
    enum class State { Idle, Acquiring, Selecting, Editing, SaveDialog, SavePending, CopyPending, FinishPending, PinPending };
    enum class Sub { None, Selecting, Drawing, ResizingCrop, MovingCrop, MovingAnnotation, ResizingAnnotation, EditingText, Measuring };

    CaptureSession(SessionMode mode, std::uint64_t session_id);
    ~CaptureSession();
    // Captures first (before any UI of this session exists), then shows the overlay.
    bool start(HINSTANCE inst, const std::vector<HWND>& hide_during_capture, std::wstring* error);
    void bring_to_front();
    void cancel();  // X / Esc: no new copy/save/pin after this returns
    bool closed() const { return closed_; }
    std::uint64_t id() const { return id_; }
    HWND hwnd() const { return hwnd_; }
    void on_save_done(std::uint64_t job, const SaveOutcome& o, const std::wstring& path);
    State state() const { return state_; }
    // Test / automation hooks (used by the E2E harness through module messages).
    RectPx crop() const { return doc_.crop(); }
    std::size_t annotation_count() const { return doc_.state().items.size(); }

private:
    static LRESULT CALLBACK wndproc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK edit_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT handle(UINT, WPARAM, LPARAM);

    // ---- input ----
    void on_mouse_down(PointPx p, bool shift, bool dbl);
    void on_mouse_move(PointPx p, bool shift);
    void on_mouse_up(PointPx p, bool shift);
    void on_right_click(PointPx p);
    bool on_key(UINT vk, bool ctrl, bool shift, bool alt);
    void cancel_drag();
    void update_sample(PointPx p);
    int crop_handle_at(PointPx p) const;
    int annotation_handle_at(PointPx p) const;
    std::optional<RectPx> window_at(PointPx p) const;
    void set_tool(Tool t);
    Annotation new_annotation(Tool t, PointF at);
    void set_pen_color(std::uint32_t rgb, bool apply_to_selection);
    void set_pen_width(int w);
    void delete_selected();

    // ---- text editor ----
    void open_editor(PointF at, const Annotation* existing);
    bool commit_editor(bool show_hint);  // false if an IME composition is still open
    void resize_editor();
    void close_editor();

    // ---- output ----
    bool ready_for_output();
    const Raster* final_raster();  // cached by document revision
    void do_copy_image(bool finish);
    void do_copy_text(const std::wstring& text, const wchar_t* what);
    void do_save_as();
    void do_quick_save(bool close_after);
    void start_save(const std::wstring& path, ImageFormat f, bool close_after);
    void do_pin();
    void close_session();

    // ---- UI (shot_ui.cpp) ----
    struct TbItem {
        int id = 0;
        D2D1_RECT_F r{};
        D2D1_RECT_F drop{};  // ▾ part (color / copy / save); empty if none
        bool has_drop = false;
        bool sep_after = false;
    };
    void layout_ui();
    void paint();
    void paint_toolbar(ID2D1RenderTarget* rt);
    void paint_inspector(ID2D1RenderTarget* rt);
    void paint_icon(ID2D1RenderTarget* rt, int id, const D2D1_RECT_F& r, UINT32 color);
    void text(ID2D1RenderTarget* rt, const std::wstring& t, const D2D1_RECT_F& r, float size_dip, UINT32 color, bool bold = false,
              DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    void pill(ID2D1RenderTarget* rt, const std::wstring& t, float x, float y, bool above);
    int toolbar_hit(PointPx p, bool* on_drop) const;
    bool in_ui(PointPx p) const;
    void click_toolbar(int id, bool on_drop);
    bool click_inspector(PointPx p, bool right);
    void show_menu_copy();
    void show_menu_save();
    void show_menu_color();
    void show_menu_overflow();
    void show_menu_format();
    void palette_menu(std::size_t index);
    void toast(const std::wstring& t, bool error = false);
    std::wstring tooltip_for(int id) const;
    bool create_device();
    void discard_device();
    struct Tile {
        ID2D1Bitmap* bmp = nullptr;
        RectPx r;
    };
    bool upload(const Raster& src, PointPx at, std::vector<Tile>& out);
    static void release(std::vector<Tile>& v);
    D2D1_RECT_F rf(const RectPx& r) const;
    ID2D1SolidColorBrush* brush(UINT32 rgb, float a = 1.f);
    float S() const { return ui_scale_; }

    // ---- data ----
    SessionMode mode_;
    std::uint64_t id_;
    HINSTANCE inst_ = nullptr;
    HWND hwnd_ = nullptr, edit_ = nullptr, prev_fg_ = nullptr;
    CapturedFrame frame_;
    AnnotationDocument doc_;
    State state_ = State::Idle;
    Sub sub_ = Sub::None;
    Tool tool_ = Tool::None;
    bool closed_ = false, topology_stale_ = false;
    std::shared_ptr<OutputToken> token_ = std::make_shared<OutputToken>();
    std::uint64_t job_seq_ = 0, pending_job_ = 0;

    // interaction
    PointPx down_{}, cur_{}, last_move_{};
    bool mouse_down_ = false, moved_ = false;
    DocState before_;
    int handle_ = -1;
    RectPx crop_anchor_{};
    Annotation live_;
    bool has_live_ = false;
    std::uint64_t selected_ = 0;
    BoundsF sel_from_{};
    Annotation sel_orig_;
    PointPx ruler_a_{}, ruler_b_{};
    bool ruler_has_ = false, ruler_rect_ = false;
    struct Sample {
        PointPx p{};
        bool valid = false;  // false: outside any monitor / topology changed -> "—"
        std::uint32_t rgb = 0;
        bool any = false;
    } sample_;
    std::optional<RectPx> hover_window_;

    // editor
    PointF edit_at_{};
    std::uint64_t edit_id_ = 0;  // existing text annotation being edited (0 = new)
    HFONT edit_font_ = nullptr;
    DocState edit_before_;       // document before editing an existing text (it is hidden while edited)
    bool caret_on_ = true;
    double edit_font_px_ = 24;
    std::uint32_t edit_color_ = 0xC8102E;
    UINT32 edit_anchor_ = 0;
    // The RichEdit keeps focus / IME / TSF but paints nothing (empty window region); the live text,
    // caret and selection are drawn on the overlay with the export layout so the image stays visible.
    Annotation editor_annotation(DWORD* sel_start = nullptr, DWORD* sel_end = nullptr) const;
    bool in_editor_box(PointPx p) const;
    void paint_editor(ID2D1RenderTarget* rt);

    // render
    ID2D1HwndRenderTarget* rt_ = nullptr;
    std::vector<Tile> src_tiles_, comp_tiles_;
    std::uint64_t comp_rev_ = 0;
    RectPx comp_crop_{};
    Raster final_;
    std::uint64_t final_rev_ = 0;
    std::vector<std::pair<UINT64, ID2D1SolidColorBrush*>> brushes_;
    bool software_rt_ = false;

    // ui
    float ui_scale_ = 1.f;
    std::vector<TbItem> tb_;
    D2D1_RECT_F tb_rect_{}, insp_rect_{}, footer_rect_{};
    bool tb_visible_ = false, tb_above_ = false, overflow_ = false;
    D2D1_RECT_F mag_rect_{}, fmt_rect_{}, copy_rect_{}, value_rect_{}, palette_hdr_{}, palette_add_{};
    std::vector<D2D1_RECT_F> palette_cells_;
    int hover_id_ = 0;
    bool hover_drop_ = false;
    bool tooltip_on_ = false;
    std::wstring toast_;
    bool toast_error_ = false;
};

}  // namespace bgtv::shot
