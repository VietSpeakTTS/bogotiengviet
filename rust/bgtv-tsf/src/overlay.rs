//! Teacher bar: layered, click-through, non-activating popup above (or below) the caret rect
//! reported by TSF (port of tsf/overlay.cpp).
use std::cell::{Cell, RefCell};
use std::sync::OnceLock;

use bgtv_core::vn_text::u32_to_u16;
use bgtv_core::{Suggestion, TeacherStyle};
use windows::core::{w, PCWSTR};
use windows::Win32::Foundation::{HINSTANCE, HMODULE, HWND, LPARAM, LRESULT, POINT, RECT, WPARAM};
use windows::Win32::Graphics::Gdi::{GetMonitorInfoW, MonitorFromRect, HMONITOR, MONITORINFO, MONITOR_DEFAULTTONEAREST};
use windows::Win32::System::LibraryLoader::{GetProcAddress, LoadLibraryExW, LOAD_LIBRARY_SEARCH_SYSTEM32};
use windows::Win32::UI::HiDpi::{
    GetAwarenessFromDpiAwarenessContext, GetDpiForSystem, GetThreadDpiAwarenessContext, DPI_AWARENESS_SYSTEM_AWARE,
    DPI_AWARENESS_UNAWARE,
};
use windows::Win32::UI::WindowsAndMessaging::{
    CreateWindowExW, DefWindowProcW, DestroyWindow, GetClassInfoExW, IsWindowVisible, LoadCursorW, RegisterClassExW, SetWindowPos,
    ShowWindow, HTTRANSPARENT, HWND_TOPMOST, IDC_ARROW, MA_NOACTIVATE, SWP_NOACTIVATE, SW_HIDE, SW_SHOWNOACTIVATE, WM_MOUSEACTIVATE,
    WM_NCHITTEST, WNDCLASSEXW, WS_EX_LAYERED, WS_EX_NOACTIVATE, WS_EX_TOOLWINDOW, WS_EX_TOPMOST, WS_EX_TRANSPARENT, WS_POPUP,
};

use crate::painter::{make_cell, TeacherCell, TeacherPainter};

pub const CLASS_NAME: &str = "BoGoTiengViet.TeacherBar.v2";

/// Physical size of the bar for a DIP layout.
pub fn bar_size(lay_w: f32, lay_h: f32, scale: f32) -> (i32, i32) {
    ((lay_w * scale).ceil() as i32 + 1, (lay_h * scale).ceil() as i32 + 1)
}

/// Widest row the layout may use (DIP).
pub fn max_row_width(work: &RECT, scale: f32) -> f32 {
    let margin = 8f32;
    120f32.max((work.right - work.left) as f32 / scale - 2.0 * margin)
}

/// Prefer above the caret, else below; never leave the work area.
pub fn place_bar(caret: &RECT, work: &RECT, bw: i32, bh: i32, off: i32) -> (i32, i32) {
    let mut x = caret.left;
    let mut y = caret.top - bh - off;
    if y < work.top {
        y = caret.bottom + off;
    }
    if y + bh > work.bottom {
        y = work.bottom - bh;
    }
    if y < work.top {
        y = work.top;
    }
    if x + bw > work.right {
        x = work.right - bw;
    }
    if x < work.left {
        x = work.left;
    }
    (x, y)
}

pub fn rect_empty(r: &RECT) -> bool {
    r.right <= r.left || r.bottom <= r.top
}

type GetDpiForMonitorFn = unsafe extern "system" fn(HMONITOR, i32, *mut u32, *mut u32) -> windows::core::HRESULT;

/// DPI to render with, matching how the host interprets screen coordinates:
/// per-monitor aware hosts get the monitor DPI, system-aware the system DPI, unaware 96.
fn render_dpi(mon: HMONITOR) -> u32 {
    unsafe {
        let a = GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext());
        if a == DPI_AWARENESS_UNAWARE {
            return 96;
        }
        if a == DPI_AWARENESS_SYSTEM_AWARE {
            return GetDpiForSystem();
        }
        static FN: OnceLock<usize> = OnceLock::new();
        let f = *FN.get_or_init(|| match LoadLibraryExW(w!("shcore.dll"), None, LOAD_LIBRARY_SEARCH_SYSTEM32) {
            Ok(m) => GetProcAddress(m, windows::core::s!("GetDpiForMonitor")).map(|p| p as usize).unwrap_or(0),
            Err(_) => 0,
        });
        let (mut x, mut y) = (96u32, 96u32);
        if f != 0 {
            let f: GetDpiForMonitorFn = std::mem::transmute(f);
            if f(mon, 0 /* MDT_EFFECTIVE_DPI */, &mut x, &mut y).is_ok() {
                return y;
            }
        }
        GetDpiForSystem()
    }
}

unsafe extern "system" fn wndproc(h: HWND, m: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    if m == WM_MOUSEACTIVATE {
        return LRESULT(MA_NOACTIVATE as isize);
    }
    if m == WM_NCHITTEST {
        return LRESULT(HTTRANSPARENT as isize);
    }
    unsafe { DefWindowProcW(h, m, wp, lp) }
}

#[derive(Default)]
pub struct TeacherOverlay {
    hwnd: Cell<Option<HWND>>,
    painter: RefCell<TeacherPainter>,
}

impl Drop for TeacherOverlay {
    fn drop(&mut self) {
        if let Some(h) = self.hwnd.get() {
            let _ = unsafe { DestroyWindow(h) };
        }
    }
}

impl TeacherOverlay {
    pub fn new() -> Self {
        Self::default()
    }

    fn ensure_window(&self) {
        if self.hwnd.get().is_some() {
            return;
        }
        let module: HMODULE = crate::module_handle();
        let inst = HINSTANCE(module.0);
        let class = crate::win::wz(CLASS_NAME);
        unsafe {
            let mut wc = WNDCLASSEXW { cbSize: std::mem::size_of::<WNDCLASSEXW>() as u32, ..Default::default() };
            if GetClassInfoExW(Some(inst), PCWSTR(class.as_ptr()), &mut wc).is_err() {
                let wc = WNDCLASSEXW {
                    cbSize: std::mem::size_of::<WNDCLASSEXW>() as u32,
                    lpfnWndProc: Some(wndproc),
                    hInstance: inst,
                    lpszClassName: PCWSTR(class.as_ptr()),
                    hCursor: LoadCursorW(None, IDC_ARROW).unwrap_or_default(),
                    ..Default::default()
                };
                RegisterClassExW(&wc);
            }
            // Layered + transparent to the mouse + never activated: the bar can never take focus or a click.
            let h = CreateWindowExW(
                WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                PCWSTR(class.as_ptr()),
                w!(""),
                WS_POPUP,
                0,
                0,
                1,
                1,
                None,
                None,
                Some(inst),
                None,
            );
            self.hwnd.set(h.ok().filter(|h| !h.is_invalid()));
        }
    }

    pub fn show(&self, caret: &RECT, chips: &[Suggestion], style: &TeacherStyle) {
        if chips.is_empty() || rect_empty(caret) {
            self.hide();
            return;
        }
        self.ensure_window();
        let Some(hwnd) = self.hwnd.get() else { return };
        let cells: Vec<TeacherCell> = chips.iter().map(|c| make_cell(&u32_to_u16(&c.result), &u32_to_u16(&c.full_formula))).collect();
        let shown = unsafe {
            let mon = MonitorFromRect(caret, MONITOR_DEFAULTTONEAREST);
            let mut mi = MONITORINFO { cbSize: std::mem::size_of::<MONITORINFO>() as u32, ..Default::default() };
            let _ = GetMonitorInfoW(mon, &mut mi);
            let dpi = render_dpi(mon);
            let scale = dpi as f32 / 96.0;
            let Ok(mut painter) = self.painter.try_borrow_mut() else { return };
            // wraps into rows when the text is large
            let lay = painter.layout(style, &cells, max_row_width(&mi.rcWork, scale));
            let (bw, bh) = bar_size(lay.width, lay.height, scale);
            let off = (7.0 * scale) as i32;
            let (x, y) = place_bar(caret, &mi.rcWork, bw, bh, off);
            let _ = SetWindowPos(hwnd, Some(HWND_TOPMOST), x, y, bw, bh, SWP_NOACTIVATE);
            painter.present_layered(hwnd, POINT { x, y }, dpi, style, &cells, &lay)
        };
        if shown {
            let _ = unsafe { ShowWindow(hwnd, SW_SHOWNOACTIVATE) };
        } else {
            self.hide();
        }
    }

    pub fn hide(&self) {
        if let Some(h) = self.hwnd.get() {
            unsafe {
                if IsWindowVisible(h).as_bool() {
                    let _ = ShowWindow(h, SW_HIDE);
                }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const WORK: RECT = RECT { left: 0, top: 0, right: 1920, bottom: 1040 };

    #[test]
    fn prefers_above_the_caret() {
        let caret = RECT { left: 500, top: 400, right: 502, bottom: 420 };
        assert_eq!(place_bar(&caret, &WORK, 100, 60, 7), (500, 400 - 60 - 7));
    }

    #[test]
    fn goes_below_when_no_room_above() {
        let caret = RECT { left: 500, top: 30, right: 502, bottom: 50 };
        assert_eq!(place_bar(&caret, &WORK, 100, 60, 7), (500, 57));
    }

    #[test]
    fn stays_inside_the_work_area() {
        // Right edge.
        let caret = RECT { left: 1900, top: 400, right: 1902, bottom: 420 };
        assert_eq!(place_bar(&caret, &WORK, 100, 60, 7).0, 1820);
        // Left edge of a secondary monitor with negative coordinates.
        let work2 = RECT { left: -1280, top: 0, right: 0, bottom: 1000 };
        let caret = RECT { left: -1300, top: 500, right: -1298, bottom: 520 };
        assert_eq!(place_bar(&caret, &work2, 100, 60, 7).0, -1280);
        // Taller than the space above and below: clamped to the bottom, then the top.
        let caret = RECT { left: 10, top: 20, right: 12, bottom: 1000 };
        assert_eq!(place_bar(&caret, &WORK, 100, 60, 7), (10, 980));
        assert_eq!(place_bar(&caret, &WORK, 100, 2000, 7), (10, 0));
    }

    #[test]
    fn size_and_width_math() {
        assert_eq!(bar_size(100.0, 50.0, 1.0), (101, 51));
        assert_eq!(bar_size(100.2, 50.0, 1.5), (152, 76));
        assert_eq!(max_row_width(&WORK, 1.0), 1904.0);
        assert_eq!(max_row_width(&WORK, 2.0), 944.0);
        assert_eq!(max_row_width(&RECT { left: 0, top: 0, right: 100, bottom: 100 }, 1.0), 120.0);
        assert_eq!((7.0f32 * 1.25) as i32, 8);
    }

    #[test]
    fn empty_rect() {
        assert!(rect_empty(&RECT::default()));
        assert!(rect_empty(&RECT { left: 5, top: 5, right: 5, bottom: 10 }));
        assert!(!rect_empty(&RECT { left: 5, top: 5, right: 6, bottom: 10 }));
    }
}
