//! Direct2D/DirectWrite painter for the teacher (suggestion) bar (port of common/teacher_painter).
//! Text formats and brushes are cached and reused.
use std::collections::HashMap;

use bgtv_core::{clamp_teacher_style, TeacherStyle};
use windows::core::{w, Interface, PCWSTR};
use windows::Win32::Foundation::{COLORREF, HWND, POINT, RECT, SIZE};
use windows::Win32::Graphics::Direct2D::Common::{D2D1_ALPHA_MODE_PREMULTIPLIED, D2D1_COLOR_F, D2D1_PIXEL_FORMAT, D2D_RECT_F};
use windows::Win32::Graphics::Direct2D::{
    D2D1CreateFactory, ID2D1DCRenderTarget, ID2D1Factory, ID2D1RenderTarget, ID2D1SolidColorBrush, ID2D1StrokeStyle,
    D2D1_DRAW_TEXT_OPTIONS_NONE, D2D1_FACTORY_TYPE_SINGLE_THREADED, D2D1_FEATURE_LEVEL_DEFAULT, D2D1_RENDER_TARGET_PROPERTIES,
    D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_ROUNDED_RECT, D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE,
};
use windows::Win32::Graphics::DirectWrite::{
    DWriteCreateFactory, IDWriteFactory, IDWriteFontCollection, IDWriteTextFormat, DWRITE_FACTORY_TYPE_SHARED,
    DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_WEIGHT_NORMAL,
    DWRITE_MEASURING_MODE_NATURAL, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_TEXT_METRICS,
    DWRITE_WORD_WRAPPING_NO_WRAP,
};
use windows::Win32::Graphics::Dxgi::Common::DXGI_FORMAT_B8G8R8A8_UNORM;
use windows::Win32::Graphics::Gdi::{
    CreateCompatibleDC, CreateDIBSection, DeleteDC, DeleteObject, GetDC, ReleaseDC, SelectObject, AC_SRC_ALPHA, AC_SRC_OVER,
    BITMAPINFO, BITMAPINFOHEADER, BLENDFUNCTION, DIB_RGB_COLORS, HBITMAP, HGDIOBJ,
};
use windows::Win32::UI::WindowsAndMessaging::{UpdateLayeredWindow, ULW_ALPHA};

/// D2DERR_RECREATE_TARGET
const D2DERR_RECREATE_TARGET: i32 = 0x8899_000Cu32 as i32;

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct TeacherCell {
    /// ơ
    pub glyph: Vec<u16>,
    /// o + w
    pub formula: Vec<u16>,
}

#[derive(Debug, Clone, PartialEq, Default)]
pub struct TeacherLayout {
    /// DIP
    pub width: f32,
    pub height: f32,
    /// DIP, relative to the bar's top-left
    pub cells: Vec<D2D_RECT_F>,
}

/// "ơ = o + w" -> {ơ, o + w}
pub fn make_cell(glyph: &[u16], full: &[u16]) -> TeacherCell {
    let eq = full.windows(2).position(|p| p == [b'=' as u16, b' ' as u16]);
    TeacherCell { glyph: glyph.to_vec(), formula: match eq { Some(i) => full[i + 2..].to_vec(), None => full.to_vec() } }
}

pub fn pad_x(s: &TeacherStyle) -> f32 {
    6f32.max(s.glyph_size as f32 * 0.28)
}
pub fn pad_y(s: &TeacherStyle) -> f32 {
    3f32.max(s.glyph_size as f32 * 0.12)
}

/// Cell box from the measured glyph/formula sizes (DIP).
pub fn cell_size(g: (f32, f32), f: (f32, f32), px: f32, py: f32) -> (f32, f32) {
    ((g.0.max(f.0) + 2.0 * px).ceil(), (g.1 + f.1 + 2.0 * py).ceil())
}

/// All cells share the tallest height; rows wrap when the next cell would exceed max_width.
pub fn wrap_cells(sizes: &[(f32, f32)], gap: f32, max_width: f32) -> TeacherLayout {
    let mut lay = TeacherLayout::default();
    let row_h_max = sizes.iter().fold(0f32, |m, s| m.max(s.1));
    let (mut x, mut y) = (0f32, 0f32);
    for &(w, _) in sizes {
        if x > 0.0 && x + w > max_width {
            x = 0.0;
            y += row_h_max + gap;
        }
        lay.cells.push(D2D_RECT_F { left: x, top: y, right: x + w, bottom: y + row_h_max });
        lay.width = lay.width.max(x + w);
        x += w + gap;
    }
    lay.height = y + row_h_max;
    lay
}

fn col(c: u32, a: f32) -> D2D1_COLOR_F {
    D2D1_COLOR_F { r: ((c >> 16) & 0xFF) as f32 / 255.0, g: ((c >> 8) & 0xFF) as f32 / 255.0, b: (c & 0xFF) as f32 / 255.0, a }
}

fn wz16(s: &[u16]) -> Vec<u16> {
    let mut v = s.to_vec();
    v.push(0);
    v
}

type FormatKey = (Vec<u16>, i32, bool);

#[derive(Default)]
pub struct TeacherPainter {
    d2d: Option<ID2D1Factory>,
    dw: Option<IDWriteFactory>,
    dcrt: Option<ID2D1DCRenderTarget>,
    dcrt_dpi: u32,
    brush_owner: usize,
    brushes: HashMap<(u32, i32), Option<ID2D1SolidColorBrush>>,
    formats: HashMap<FormatKey, Option<IDWriteTextFormat>>,
}

impl TeacherPainter {
    pub fn init(&mut self) -> bool {
        if self.d2d.is_some() && self.dw.is_some() {
            return true;
        }
        if self.d2d.is_none() {
            match unsafe { D2D1CreateFactory::<ID2D1Factory>(D2D1_FACTORY_TYPE_SINGLE_THREADED, None) } {
                Ok(f) => self.d2d = Some(f),
                Err(_) => return false,
            }
        }
        if self.dw.is_none() {
            match unsafe { DWriteCreateFactory::<IDWriteFactory>(DWRITE_FACTORY_TYPE_SHARED) } {
                Ok(f) => self.dw = Some(f),
                Err(_) => return false,
            }
        }
        true
    }

    pub fn font_installed(&mut self, family: &[u16]) -> bool {
        if !self.init() {
            return false;
        }
        let Some(dw) = &self.dw else { return false };
        let mut fc: Option<IDWriteFontCollection> = None;
        if unsafe { dw.GetSystemFontCollection(&mut fc, false) }.is_err() {
            return false;
        }
        let Some(fc) = fc else { return false };
        let name = wz16(family);
        let mut idx = 0u32;
        let mut exists = windows::core::BOOL(0);
        let _ = unsafe { fc.FindFamilyName(PCWSTR(name.as_ptr()), &mut idx, &mut exists) };
        exists.as_bool()
    }

    fn format(&mut self, family: &[u16], size: f32, bold: bool) -> Option<IDWriteTextFormat> {
        let key: FormatKey = (family.to_vec(), (size * 10.0).round() as i32, bold);
        if let Some(f) = self.formats.get(&key) {
            return f.clone();
        }
        // Fallback keeps Vietnamese glyphs.
        let fam: Vec<u16> = if self.font_installed(family) { wz16(family) } else { crate::win::wz("Segoe UI") };
        let dw = self.dw.as_ref()?;
        let f = unsafe {
            dw.CreateTextFormat(
                PCWSTR(fam.as_ptr()),
                None::<&IDWriteFontCollection>,
                if bold { DWRITE_FONT_WEIGHT_BOLD } else { DWRITE_FONT_WEIGHT_NORMAL },
                DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                size,
                w!("vi-VN"),
            )
        }
        .ok();
        if let Some(f) = &f {
            unsafe {
                let _ = f.SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                let _ = f.SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                let _ = f.SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            }
        }
        if self.formats.len() > 32 {
            // bounded cache: sliders can create many sizes
            self.formats.clear();
        }
        self.formats.insert(key, f.clone());
        f
    }

    fn measure(&self, text: &[u16], f: Option<&IDWriteTextFormat>) -> (f32, f32) {
        let (Some(f), Some(dw)) = (f, self.dw.as_ref()) else { return (0.0, 0.0) };
        let Ok(l) = (unsafe { dw.CreateTextLayout(text, f, 10000.0, 10000.0) }) else { return (0.0, 0.0) };
        let mut m = DWRITE_TEXT_METRICS::default();
        let _ = unsafe { l.GetMetrics(&mut m) };
        (m.widthIncludingTrailingWhitespace, m.height)
    }

    /// Measures every cell with IDWriteTextLayout and wraps rows to max_width (DIP).
    pub fn layout(&mut self, style: &TeacherStyle, cells: &[TeacherCell], max_width: f32) -> TeacherLayout {
        if !self.init() || cells.is_empty() {
            return TeacherLayout::default();
        }
        let s = clamp_teacher_style(style.clone());
        let fam = crate::win::w(&s.font_family);
        let gf = self.format(&fam, s.glyph_size as f32, s.bold);
        let ff = self.format(&fam, s.formula_size as f32, false);
        let (px, py, gap) = (pad_x(&s), pad_y(&s), s.gap as f32);
        let sizes: Vec<(f32, f32)> = cells
            .iter()
            .map(|c| cell_size(self.measure(&c.glyph, gf.as_ref()), self.measure(&c.formula, ff.as_ref()), px, py))
            .collect();
        wrap_cells(&sizes, gap, max_width)
    }

    fn brush(&mut self, rt: &ID2D1RenderTarget, rgb: u32, a: f32) -> Option<ID2D1SolidColorBrush> {
        let owner = rt.as_raw() as usize;
        if owner != self.brush_owner {
            // brushes are device resources of one render target
            self.brushes.clear();
            self.brush_owner = owner;
        }
        let key = (rgb, (a * 1000.0) as i32);
        if let Some(b) = self.brushes.get(&key) {
            return b.clone();
        }
        let b = unsafe { rt.CreateSolidColorBrush(&col(rgb, a), None) }.ok();
        self.brushes.insert(key, b.clone());
        b
    }

    /// Draws at origin (DIP); alpha multiplies all colours.
    pub fn draw(&mut self, rt: &ID2D1RenderTarget, style: &TeacherStyle, cells: &[TeacherCell], lay: &TeacherLayout, o: (f32, f32), alpha: f32) {
        if cells.len() != lay.cells.len() {
            return;
        }
        let s = clamp_teacher_style(style.clone());
        let fam = crate::win::w(&s.font_family);
        let gf = self.format(&fam, s.glyph_size as f32, s.bold);
        let ff = self.format(&fam, s.formula_size as f32, false);
        let (r, py) = (s.radius as f32, pad_y(&s));
        for (i, cell) in cells.iter().enumerate() {
            let c = lay.cells[i];
            let rc = D2D_RECT_F { left: o.0 + c.left, top: o.1 + c.top, right: o.0 + c.right, bottom: o.1 + c.bottom };
            let rr = D2D1_ROUNDED_RECT {
                rect: D2D_RECT_F { left: rc.left + 0.5, top: rc.top + 0.5, right: rc.right - 0.5, bottom: rc.bottom - 0.5 },
                radiusX: r,
                radiusY: r,
            };
            unsafe {
                if let Some(b) = self.brush(rt, s.bg_color, alpha) {
                    rt.FillRoundedRectangle(&rr, &b);
                }
                if let Some(b) = self.brush(rt, s.border_color, alpha) {
                    rt.DrawRoundedRectangle(&rr, &b, 1.0, None::<&ID2D1StrokeStyle>);
                }
            }
            let g = self.measure(&cell.glyph, gf.as_ref());
            let f = self.measure(&cell.formula, ff.as_ref());
            let content_h = g.1 + f.1;
            let top = rc.top + py.max((rc.bottom - rc.top - content_h) / 2.0);
            if let Some(gf) = &gf {
                if let Some(b) = self.brush(rt, s.glyph_color, alpha) {
                    let lr = D2D_RECT_F { left: rc.left, top, right: rc.right, bottom: top + g.1 };
                    unsafe { rt.DrawText(&cell.glyph, gf, &lr, &b, D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL) };
                }
            }
            if let Some(ff) = &ff {
                if let Some(b) = self.brush(rt, s.formula_color, alpha) {
                    let lr = D2D_RECT_F { left: rc.left, top: top + g.1, right: rc.right, bottom: top + g.1 + f.1 };
                    unsafe { rt.DrawText(&cell.formula, ff, &lr, &b, D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL) };
                }
            }
        }
    }

    /// Renders into a premultiplied 32-bpp DIB and shows it with UpdateLayeredWindow at screen_pos
    /// (physical pixels). Opacity is applied through the layered blend.
    pub fn present_layered(&mut self, hwnd: HWND, pos: POINT, dpi: u32, s: &TeacherStyle, cells: &[TeacherCell], lay: &TeacherLayout) -> bool {
        if !self.init() || hwnd.is_invalid() {
            return false;
        }
        let w = 1.max((lay.width * dpi as f32 / 96.0).ceil() as i32 + 1);
        let h = 1.max((lay.height * dpi as f32 / 96.0).ceil() as i32 + 1);
        if self.dcrt.is_none() || self.dcrt_dpi != dpi {
            self.dcrt = None;
            let props = D2D1_RENDER_TARGET_PROPERTIES {
                r#type: D2D1_RENDER_TARGET_TYPE_DEFAULT,
                pixelFormat: D2D1_PIXEL_FORMAT { format: DXGI_FORMAT_B8G8R8A8_UNORM, alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED },
                dpiX: dpi as f32,
                dpiY: dpi as f32,
                usage: D2D1_RENDER_TARGET_USAGE_NONE,
                minLevel: D2D1_FEATURE_LEVEL_DEFAULT,
            };
            let Some(d2d) = &self.d2d else { return false };
            match unsafe { d2d.CreateDCRenderTarget(&props) } {
                Ok(t) => self.dcrt = Some(t),
                Err(_) => return false,
            }
            self.dcrt_dpi = dpi;
        }
        let Some(dcrt) = self.dcrt.clone() else { return false };
        unsafe {
            let screen = GetDC(None);
            let mem = CreateCompatibleDC(Some(screen));
            let bi = BITMAPINFO {
                bmiHeader: BITMAPINFOHEADER {
                    biSize: std::mem::size_of::<BITMAPINFOHEADER>() as u32,
                    biWidth: w,
                    biHeight: -h,
                    biPlanes: 1,
                    biBitCount: 32,
                    ..Default::default()
                },
                ..Default::default()
            };
            let mut bits: *mut core::ffi::c_void = std::ptr::null_mut();
            let dib = CreateDIBSection(Some(mem), &bi, DIB_RGB_COLORS, &mut bits, None, 0).unwrap_or(HBITMAP::default());
            let old = SelectObject(mem, HGDIOBJ(dib.0));
            let rc = RECT { left: 0, top: 0, right: w, bottom: h };
            let mut ok = dcrt.BindDC(mem, &rc).is_ok();
            if ok {
                dcrt.BeginDraw();
                // ClearType is invalid on transparent pixels
                dcrt.SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                dcrt.Clear(Some(&D2D1_COLOR_F { r: 0.0, g: 0.0, b: 0.0, a: 0.0 }));
                let rt: &ID2D1RenderTarget = &dcrt;
                self.draw(rt, s, cells, lay, (0.0, 0.0), 1.0);
                match dcrt.EndDraw(None, None) {
                    Ok(()) => {}
                    Err(e) if e.code().0 == D2DERR_RECREATE_TARGET => {
                        self.dcrt = None;
                        ok = false;
                    }
                    Err(_) => ok = false,
                }
            }
            if ok {
                let sz = SIZE { cx: w, cy: h };
                let src = POINT { x: 0, y: 0 };
                let bf = BLENDFUNCTION {
                    BlendOp: AC_SRC_OVER as u8,
                    BlendFlags: 0,
                    SourceConstantAlpha: (clamp_teacher_style(s.clone()).opacity * 255 / 100) as u8,
                    AlphaFormat: AC_SRC_ALPHA as u8,
                };
                ok = UpdateLayeredWindow(hwnd, Some(screen), Some(&pos), Some(&sz), Some(mem), Some(&src), COLORREF(0), Some(&bf), ULW_ALPHA)
                    .is_ok();
            }
            SelectObject(mem, old);
            let _ = DeleteObject(HGDIOBJ(dib.0));
            let _ = DeleteDC(mem);
            ReleaseDC(None, screen);
            ok
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::win::w;

    #[test]
    fn make_cell_splits_formula() {
        let c = make_cell(&w("ơ"), &w("ơ = o + w"));
        assert_eq!(c.glyph, w("ơ"));
        assert_eq!(c.formula, w("o + w"));
        let c = make_cell(&w("ế"), &w("e + e + s"));
        assert_eq!(c.formula, w("e + e + s"));
        let c = make_cell(&w("x"), &w("a=b"));
        assert_eq!(c.formula, w("a=b"));
        let c = make_cell(&w("x"), &w("= "));
        assert!(c.formula.is_empty());
    }

    #[test]
    fn paddings_follow_glyph_size() {
        let mut s = TeacherStyle::default();
        s.glyph_size = 16;
        assert_eq!(pad_x(&s), 6.0);
        assert_eq!(pad_y(&s), 3.0);
        s.glyph_size = 50;
        assert!((pad_x(&s) - 14.0).abs() < 1e-4);
        assert!((pad_y(&s) - 6.0).abs() < 1e-4);
    }

    #[test]
    fn wrap_layout() {
        let sizes = [(40.0, 50.0), (30.0, 60.0), (50.0, 40.0)];
        let lay = wrap_cells(&sizes, 6.0, 1000.0);
        assert_eq!(lay.cells.len(), 3);
        assert_eq!(lay.width, 40.0 + 6.0 + 30.0 + 6.0 + 50.0);
        assert_eq!(lay.height, 60.0);
        assert_eq!(lay.cells[1], D2D_RECT_F { left: 46.0, top: 0.0, right: 76.0, bottom: 60.0 });
        // Narrow: wraps after each cell that would overflow; the first cell of a row never wraps.
        let lay = wrap_cells(&sizes, 6.0, 80.0);
        assert_eq!(lay.cells[0], D2D_RECT_F { left: 0.0, top: 0.0, right: 40.0, bottom: 60.0 });
        assert_eq!(lay.cells[1], D2D_RECT_F { left: 46.0, top: 0.0, right: 76.0, bottom: 60.0 });
        assert_eq!(lay.cells[2], D2D_RECT_F { left: 0.0, top: 66.0, right: 50.0, bottom: 126.0 });
        assert_eq!(lay.width, 76.0);
        assert_eq!(lay.height, 126.0);
        let lay = wrap_cells(&[(200.0, 10.0)], 0.0, 120.0);
        assert_eq!(lay.width, 200.0);
        assert!(wrap_cells(&[], 6.0, 100.0).cells.is_empty());
    }

    #[test]
    fn cell_size_rounds_up() {
        assert_eq!(cell_size((10.2, 20.1), (30.5, 10.0), 6.0, 3.0), (43.0, 37.0));
    }
}
