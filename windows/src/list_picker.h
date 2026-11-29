// A finger-sized list to pick from (fonts, text sizes): large rows, scrolls
// with a finger or the pen, a tap picks. Fonts are shown in themselves.
#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

namespace pensketch::win {

struct PickItem {
    std::wstring text;
    std::wstring font;  // draw this row in this font (empty: the UI font)
};

// Modal. Returns the index picked, or nothing if cancelled.
std::optional<std::size_t> showListPicker(HWND owner, const std::wstring& title, const std::vector<PickItem>& items,
                                          std::size_t current, double rowPx);

// The installed font families: a few good ones for drawings first, then all
// the rest in alphabetical order.
std::vector<std::wstring> installedFonts();

}  // namespace pensketch::win
