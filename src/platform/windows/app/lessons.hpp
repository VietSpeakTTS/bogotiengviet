#pragma once
#include <string>
#include <vector>

namespace bgtv::app {
struct Lesson {
    std::string id;
    std::wstring title;
    std::wstring target;
    std::wstring hint;
};
const std::vector<Lesson>& lessons();
}  // namespace bgtv::app
