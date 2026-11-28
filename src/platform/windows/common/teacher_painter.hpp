#pragma once
// Shared Direct2D/DirectWrite painter for the teacher (suggestion) bar. Used by the TIP overlay
// (layered window, per-pixel alpha) and by the live preview in bogotiengviet.exe.
// Text formats and brushes are cached and reused; nothing here touches SQLite or the engine.
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "bgtv/teacher_style.hpp"

namespace bgtv::win {

struct TeacherCell {
    std::wstring glyph;    // ơ
    std::wstring formula;  // o + w
};

struct TeacherLayout {
    float width = 0, height = 0;          // DIP
    std::vector<D2D1_RECT_F> cells;       // DIP, relative to the bar's top-left
};

// "ơ = o + w" -> {ơ, o + w}
TeacherCell make_cell(const std::wstring& glyph, const std::wstring& full_formula);

class TeacherPainter {
public:
    ~TeacherPainter();
    bool init();
    // Measures every cell with IDWriteTextLayout and wraps rows to max_width (DIP).
    TeacherLayout layout(const TeacherStyle& s, const std::vector<TeacherCell>& cells, float max_width);
    // Draws at origin (DIP) on any render target; alpha multiplies all colours (preview opacity).
    void draw(ID2D1RenderTarget* rt, const TeacherStyle& s, const std::vector<TeacherCell>& cells, const TeacherLayout& lay,
              D2D1_POINT_2F origin, float alpha = 1.f);
    // Renders into a premultiplied 32-bpp DIB and shows it with UpdateLayeredWindow at screen_pos
    // (physical pixels). Opacity is applied through the layered blend.
    bool present_layered(HWND hwnd, POINT screen_pos, UINT dpi, const TeacherStyle& s, const std::vector<TeacherCell>& cells,
                         const TeacherLayout& lay);
    bool font_installed(const std::wstring& family);

private:
    IDWriteTextFormat* format(const std::wstring& family, float size, bool bold);
    ID2D1SolidColorBrush* brush(ID2D1RenderTarget* rt, UINT32 rgb, float alpha);
    D2D1_SIZE_F measure(const std::wstring& text, IDWriteTextFormat* f);
    ID2D1Factory* d2d_ = nullptr;
    IDWriteFactory* dw_ = nullptr;
    ID2D1DCRenderTarget* dcrt_ = nullptr;
    UINT dcrt_dpi_ = 0;
    ID2D1RenderTarget* brush_owner_ = nullptr;
    std::map<std::pair<UINT32, int>, ID2D1SolidColorBrush*> brushes_;
    std::map<std::tuple<std::wstring, int, bool>, IDWriteTextFormat*> formats_;
};

}  // namespace bgtv::win
