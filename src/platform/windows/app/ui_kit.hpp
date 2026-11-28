#pragma once
// Minimal retained widget kit rendered with Direct2D/DirectWrite (DIP coordinates).
// Native EDIT/RichEdit/ListView controls are used for text entry and lists.
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace bgtv::ui {

namespace color {
inline constexpr UINT32 kRed = 0xC60024, kRedDark = 0xB50020, kBg = 0xF3F4F6, kSurface = 0xFFFFFF, kText = 0x161719,
                        kTextSub = 0x5E626A, kLine = 0xD4D7DC, kChipBg = 0xFFF0F3, kChipLine = 0xEAB8C1, kDisabled = 0xA9ADB4,
                        kHover = 0xF7E6EA, kFocus = 0x0F6CBD, kWarnBg = 0xFFF4CE, kWarn = 0x7A5B00, kOk = 0x107C10;
}

enum class Icon { None, Home, Keyboard, Cap, Doc, Grid, Gear, Speaker, Window, File, Check, Camera };

enum class Kind { Label, Toggle, Segment, Checkbox, Radio, Button, LinkButton, Card, Divider, Chip, IconOnly, Tab, NavItem, Banner, Custom };

struct Widget {
    int id = 0;
    Kind kind = Kind::Label;
    D2D1_RECT_F r{};
    std::wstring text;
    std::wstring sub;  // secondary text (descriptions, examples)
    bool checked = false;
    bool enabled = true;
    bool primary = true;      // Button style
    bool bold = false;
    float size = 14.f;        // font size (DIP)
    UINT32 fg = color::kText;
    Icon icon = Icon::None;
    bool focusable = false;
    std::function<void()> on_click;
    std::function<void(ID2D1RenderTarget*, const D2D1_RECT_F&)> paint;  // Kind::Custom
};

class Renderer {
public:
    bool init();
    bool ensure_target(HWND hwnd, UINT dpi);
    void discard();
    ID2D1HwndRenderTarget* rt() const { return rt_; }
    ID2D1SolidColorBrush* brush(UINT32 rgb, float alpha = 1.f);
    IDWriteTextFormat* font(float size, bool bold, bool center = false);
    void text(const std::wstring& s, const D2D1_RECT_F& r, float size, UINT32 rgb, bool bold = false, bool center = false,
              bool vcenter = true);
    float measure(const std::wstring& s, float size, bool bold = false);
    float measure_height(const std::wstring& s, float size, float width);  // wrapped height (DirectWrite layout)
    void fill(const D2D1_RECT_F& r, UINT32 rgb, float radius = 0, float alpha = 1.f);
    void stroke(const D2D1_RECT_F& r, UINT32 rgb, float radius = 0, float width = 1.f);
    void line(float x1, float y1, float x2, float y2, UINT32 rgb, float width = 1.f);
    void icon(Icon ic, const D2D1_RECT_F& r, UINT32 rgb);
    void draw(const Widget& w, bool hover, bool pressed, bool focused);
    // Target text coloured per grapheme (status 0 pending, 1 correct, 2 wrong, 3 being typed).
    void draw_compare(const std::wstring& text, const std::vector<std::pair<UINT32, UINT32>>& ranges,
                      const std::vector<uint8_t>& status, const D2D1_RECT_F& r, float size);

private:
    ID2D1Factory* f_ = nullptr;
    IDWriteFactory* dw_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    HWND hwnd_ = nullptr;
    std::map<std::pair<UINT32, int>, ID2D1SolidColorBrush*> brushes_;
    std::map<std::tuple<int, bool, bool>, IDWriteTextFormat*> fonts_;
};

}  // namespace bgtv::ui
