#pragma once
#include <windows.h>

#include <vector>

#include "bgtv/input_engine.hpp"
#include "bgtv/teacher_style.hpp"
#include "teacher_painter.hpp"

namespace bgtv::win {

// Teacher bar: layered, click-through, non-activating popup above (or below) the caret rect
// reported by TSF. Rendered with Direct2D/DirectWrite using the style from the RAM snapshot.
class TeacherOverlay {
public:
    TeacherOverlay();
    ~TeacherOverlay();
    void show(const RECT& caret_screen, const std::vector<Suggestion>& chips, const TeacherStyle& style);
    void hide();

private:
    static LRESULT CALLBACK wndproc(HWND, UINT, WPARAM, LPARAM);
    void ensure_window();
    HWND hwnd_ = nullptr;
    TeacherPainter painter_;
};

}  // namespace bgtv::win
