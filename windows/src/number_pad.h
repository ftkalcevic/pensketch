// A finger-sized number entry for dimension values: big keys (digits, point,
// backspace), a text box (so the keyboard, the touch keyboard and Windows'
// pen writing into text boxes also work), and an area to write the number
// with the pen, read by the handwriting recognizer as a number.
#pragma once

#include <windows.h>

#include <optional>
#include <string>

#include "pensketch/text.h"

namespace pensketch::win {

// Modal. `radius`: the value is a radius (a written "Ø10" means 5). `unit`
// is shown beside the value ("mm", or "°" for an angle).
std::optional<double> showNumberPad(HWND owner, const std::wstring& title, double initial, bool radius,
                                    TextRecognizer* recognizer, double pxPerMm, const std::wstring& unit = L"mm");

}  // namespace pensketch::win
