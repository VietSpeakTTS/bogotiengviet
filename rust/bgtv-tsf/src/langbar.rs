//! GUID_LBI_INPUTMODE button: shows "VI"/"EN" in the taskbar input indicator; click toggles
//! (port of tsf/langbar.cpp).
use std::cell::{Cell, RefCell};

use windows::core::{implement, w, ComObject, Interface, Ref, Result, BOOL, BSTR, GUID};
use windows::Win32::Foundation::{COLORREF, E_FAIL, E_INVALIDARG, E_NOINTERFACE, E_NOTIMPL, E_OUTOFMEMORY, POINT, RECT};
use windows::Win32::Graphics::Gdi::{
    CreateBitmap, CreateCompatibleDC, CreateDIBSection, CreateFontW, CreateSolidBrush, DeleteDC, DeleteObject, DrawTextW, FillRect,
    GetDC, ReleaseDC, SelectObject, SetBkMode, SetTextColor, ANTIALIASED_QUALITY, BITMAPINFO, BITMAPINFOHEADER, DEFAULT_CHARSET,
    DIB_RGB_COLORS, DT_CENTER, DT_SINGLELINE, DT_VCENTER, FONT_CLIP_PRECISION, FONT_OUTPUT_PRECISION, FW_BOLD, HBITMAP, HGDIOBJ,
    TRANSPARENT,
};
use windows::Win32::System::Ole::{CONNECT_E_ADVISELIMIT, CONNECT_E_CANNOTCONNECT, CONNECT_E_NOCONNECTION};
use windows::Win32::UI::TextServices::{
    ITfLangBarItemButton,ITfLangBarItemButton_Impl, ITfLangBarItemMgr, ITfLangBarItemSink, ITfLangBarItem_Impl,
    ITfMenu, ITfSource, ITfSource_Impl, ITfThreadMgr, TfLBIClick, GUID_LBI_INPUTMODE, TF_LANGBARITEMINFO, TF_LBI_CLK_LEFT,
    TF_LBI_ICON, TF_LBI_STYLE_BTN_BUTTON, TF_LBI_STYLE_SHOWNINTRAY, TF_LBI_TEXT, TF_LBI_TOOLTIP,
};
use windows::Win32::UI::WindowsAndMessaging::{CreateIconIndirect, GetSystemMetrics, HICON, ICONINFO, SM_CXSMICON};

use crate::text_service::TextService_Impl;
use crate::win::{w as wide, CLSID_TEXT_SERVICE};

pub const DESCRIPTION: &str = "Chế độ gõ tiếng Việt";
pub const TOOLTIP_ON: &str = "Tiếng Việt đang bật — bấm để chuyển sang tiếng Anh";
pub const TOOLTIP_OFF: &str = "Tiếng Việt đang tắt — bấm để bật";
const SINK_COOKIE: u32 = 0x4247;

const fn rgb(r: u8, g: u8, b: u8) -> COLORREF {
    COLORREF(r as u32 | (g as u32) << 8 | (b as u32) << 16)
}

/// lstrcpynW into a fixed buffer: at most len-1 units, always NUL-terminated.
pub fn copy_truncated(dst: &mut [u16], src: &str) {
    let src = wide(src);
    let n = src.len().min(dst.len().saturating_sub(1));
    dst[..n].copy_from_slice(&src[..n]);
    if n < dst.len() {
        dst[n] = 0;
    }
}

/// Draws a small "VI"/"EN" badge icon at runtime (no third-party artwork).
fn make_badge(vn: bool) -> HICON {
    unsafe {
        let m = GetSystemMetrics(SM_CXSMICON);
        let sz = if m > 0 { m } else { 16 };
        let screen = GetDC(None);
        let dc = CreateCompatibleDC(Some(screen));
        let bi = BITMAPINFO {
            bmiHeader: BITMAPINFOHEADER {
                biSize: std::mem::size_of::<BITMAPINFOHEADER>() as u32,
                biWidth: sz,
                biHeight: -sz,
                biPlanes: 1,
                biBitCount: 32,
                ..Default::default()
            },
            ..Default::default()
        };
        let mut bits: *mut core::ffi::c_void = std::ptr::null_mut();
        let color = CreateDIBSection(Some(dc), &bi, DIB_RGB_COLORS, &mut bits, None, 0).unwrap_or(HBITMAP::default());
        let old = SelectObject(dc, HGDIOBJ(color.0));
        let mut rc = RECT { left: 0, top: 0, right: sz, bottom: sz };
        let bg = CreateSolidBrush(if vn { rgb(0xC6, 0x00, 0x24) } else { rgb(0x5E, 0x62, 0x6A) });
        FillRect(dc, &rc, bg);
        let _ = DeleteObject(HGDIOBJ(bg.0));
        let f = CreateFontW(
            -(sz * 11 / 16),
            0,
            0,
            0,
            FW_BOLD.0 as i32,
            0,
            0,
            0,
            DEFAULT_CHARSET,
            FONT_OUTPUT_PRECISION(0),
            FONT_CLIP_PRECISION(0),
            ANTIALIASED_QUALITY,
            0,
            w!("Segoe UI"),
        );
        let of = SelectObject(dc, HGDIOBJ(f.0));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, rgb(255, 255, 255));
        let mut text = wide(if vn { "VI" } else { "EN" });
        DrawTextW(dc, &mut text, &mut rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, of);
        let _ = DeleteObject(HGDIOBJ(f.0));
        SelectObject(dc, old);
        // Opaque alpha for every pixel.
        if !bits.is_null() {
            let px = std::slice::from_raw_parts_mut(bits as *mut u32, (sz * sz) as usize);
            for p in px {
                *p |= 0xFF00_0000;
            }
        }
        let mask = CreateBitmap(sz, sz, 1, 1, None);
        let ii = ICONINFO { fIcon: BOOL(1), xHotspot: 0, yHotspot: 0, hbmMask: mask, hbmColor: color };
        let icon = CreateIconIndirect(&ii).unwrap_or_default();
        let _ = DeleteObject(HGDIOBJ(mask.0));
        let _ = DeleteObject(HGDIOBJ(color.0));
        let _ = DeleteDC(dc);
        ReleaseDC(None, screen);
        icon
    }
}

// Agile = false: apartment-threaded like the C++ object (no IAgileObject / free-threaded IMarshal).
#[implement(ITfLangBarItemButton, ITfSource, Agile = false)]
pub struct LangBarButton {
    ts: Cell<*const TextService_Impl>,
    sink: RefCell<Option<ITfLangBarItemSink>>,
    vn: Cell<bool>,
    added: Cell<bool>,
}

impl LangBarButton {
    pub fn create(ts: *const TextService_Impl, vietnamese_on: bool, tm: Option<&ITfThreadMgr>) -> ComObject<LangBarButton> {
        let b = ComObject::new(LangBarButton {
            ts: Cell::new(ts),
            sink: RefCell::new(None),
            vn: Cell::new(vietnamese_on),
            added: Cell::new(false),
        });
        if let Some(tm) = tm {
            if let Ok(mgr) = tm.cast::<ITfLangBarItemMgr>() {
                let item: ITfLangBarItemButton = b.to_interface();
                b.added.set(unsafe { mgr.AddItem(&item) }.is_ok());
            }
        }
        b
    }

    pub fn remove(this: &ComObject<LangBarButton>, tm: Option<&ITfThreadMgr>) {
        if this.added.get() {
            if let Some(tm) = tm {
                if let Ok(mgr) = tm.cast::<ITfLangBarItemMgr>() {
                    let item: ITfLangBarItemButton = this.to_interface();
                    let _ = unsafe { mgr.RemoveItem(&item) };
                }
            }
        }
        this.added.set(false);
        this.ts.set(std::ptr::null());
    }

    pub fn refresh(&self, vn: bool) {
        self.vn.set(vn);
        let sink = self.sink.borrow().clone();
        if let Some(s) = sink {
            let _ = unsafe { s.OnUpdate(TF_LBI_ICON | TF_LBI_TEXT | TF_LBI_TOOLTIP) };
        }
    }
}

impl ITfLangBarItem_Impl for LangBarButton_Impl {
    fn GetInfo(&self, info: *mut TF_LANGBARITEMINFO) -> Result<()> {
        if info.is_null() {
            return Err(E_INVALIDARG.into());
        }
        let info = unsafe { &mut *info };
        info.clsidService = CLSID_TEXT_SERVICE;
        info.guidItem = GUID_LBI_INPUTMODE;
        info.dwStyle = TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_SHOWNINTRAY;
        info.ulSort = 0;
        copy_truncated(&mut info.szDescription, DESCRIPTION);
        Ok(())
    }
    fn GetStatus(&self) -> Result<u32> {
        Ok(0)
    }
    fn Show(&self, _fshow: BOOL) -> Result<()> {
        Err(E_NOTIMPL.into())
    }
    fn GetTooltipString(&self) -> Result<BSTR> {
        let s = BSTR::from(if self.vn.get() { TOOLTIP_ON } else { TOOLTIP_OFF });
        if s.is_empty() {
            Err(E_OUTOFMEMORY.into())
        } else {
            Ok(s)
        }
    }
}

impl ITfLangBarItemButton_Impl for LangBarButton_Impl {
    fn OnClick(&self, click: TfLBIClick, _pt: &POINT, _area: *const RECT) -> Result<()> {
        crate::guard_unit(|| {
            let ts = self.ts.get();
            if click == TF_LBI_CLK_LEFT && !ts.is_null() {
                // SAFETY: the text service clears this pointer (remove) before it goes away.
                unsafe { (*ts).toggle_vietnamese() };
            }
        });
        Ok(())
    }
    fn InitMenu(&self, _menu: Ref<ITfMenu>) -> Result<()> {
        Ok(())
    }
    fn OnMenuSelect(&self, _wid: u32) -> Result<()> {
        Ok(())
    }
    fn GetIcon(&self) -> Result<HICON> {
        let icon = make_badge(self.vn.get());
        if icon.is_invalid() {
            Err(E_FAIL.into())
        } else {
            Ok(icon)
        }
    }
    fn GetText(&self) -> Result<BSTR> {
        let s = BSTR::from(if self.vn.get() { "VI" } else { "EN" });
        if s.is_empty() {
            Err(E_OUTOFMEMORY.into())
        } else {
            Ok(s)
        }
    }
}

impl ITfSource_Impl for LangBarButton_Impl {
    fn AdviseSink(&self, riid: *const GUID, punk: Ref<windows::core::IUnknown>) -> Result<u32> {
        if riid.is_null() || unsafe { *riid } != ITfLangBarItemSink::IID {
            return Err(CONNECT_E_CANNOTCONNECT.into());
        }
        if self.sink.borrow().is_some() {
            return Err(CONNECT_E_ADVISELIMIT.into());
        }
        let Some(punk) = punk.as_ref() else { return Err(E_INVALIDARG.into()) };
        match punk.cast::<ITfLangBarItemSink>() {
            Ok(s) => {
                *self.sink.borrow_mut() = Some(s);
                Ok(SINK_COOKIE)
            }
            Err(_) => Err(E_NOINTERFACE.into()),
        }
    }
    fn UnadviseSink(&self, cookie: u32) -> Result<()> {
        if cookie != SINK_COOKIE || self.sink.borrow().is_none() {
            return Err(CONNECT_E_NOCONNECTION.into());
        }
        let old = self.sink.borrow_mut().take();
        drop(old);
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn strings_identical_to_cpp() {
        assert_eq!(DESCRIPTION.encode_utf16().count(), 20);
        let mut buf = [0xFFFFu16; 32];
        copy_truncated(&mut buf, DESCRIPTION);
        assert_eq!(&buf[..20], wide(DESCRIPTION).as_slice());
        assert_eq!(buf[20], 0);
        let mut small = [0xFFFFu16; 4];
        copy_truncated(&mut small, "abcdef");
        assert_eq!(small, [b'a' as u16, b'b' as u16, b'c' as u16, 0]);
        assert!(TOOLTIP_ON.contains('—'));
        assert_eq!(rgb(0xC6, 0x00, 0x24).0, 0x002400C6);
    }
}
