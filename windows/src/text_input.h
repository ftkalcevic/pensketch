// Windows' own handwriting recognition and touch keyboard, for text.
//  - TabletInkRecognizer: the Tablet PC recognizer (COM, msinkaut). It is
//    synchronous, gives alternatives, and can be told to expect a number,
//    so it is the one the app uses.
//  - recognizeWinRT: the newer Windows.UI.Input.Inking recognizer (C++/WinRT),
//    for the trial that compares them.
//  - showTouchKeyboard: brings up the on-screen keyboard for a window.
#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "pensketch/text.h"

namespace pensketch::win {

class TabletInkRecognizer final : public TextRecognizer {
public:
    std::vector<std::string> recognize(const std::vector<Stroke>& strokes, TextHint hint) override;
    // Empty when it worked; otherwise what went wrong (for the trial report).
    const std::wstring& lastError() const { return error_; }

private:
    std::wstring error_;
};

// The WinRT recognizer, run on a worker thread (it is asynchronous). `error`
// is set when it fails.
std::vector<std::string> recognizeWinRT(const std::vector<Stroke>& strokes, std::wstring& error);

// The names of the installed handwriting recognizers.
std::vector<std::wstring> recognizerNames();

// Shows the touch keyboard for this window (Windows 10/11; does nothing elsewhere).
bool showTouchKeyboard(HWND hwnd);

// Runs every recognizer on the strokes (as text and as a number) and reports
// the guesses and the time each took, for Options > Handwriting test.
std::wstring recognizerTrialReport(const std::vector<Stroke>& strokes);

}  // namespace pensketch::win
