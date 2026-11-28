// Options > Screen size...: tell PenSketch how big the screen is, for when
// the monitor's EDID is wrong or missing, or in a remote session. Three ways:
// the diagonal in inches, width x height in mm, or stretching a bar on screen
// to the width of a credit card (85.6 mm).
#pragma once

#include <windows.h>

#include <optional>
#include <string>

#include "pensketch/screen_size.h"

namespace pensketch::win {

struct ScreenSizeDialogInput {
    std::wstring monitorName;
    std::wstring monitorKey;  // shown so the user knows what the size is saved against
    int widthPx = 0, heightPx = 0;
    bool remoteSession = false;
    ScreenMetrics current;  // what is used now, to start the fields from
    std::optional<ScreenOverride> saved;
};

enum class ScreenSizeChoice { Cancel, Set, Automatic };

// Modal. On Set, `out` holds the size to save for this monitor.
ScreenSizeChoice showScreenSizeDialog(HWND owner, const ScreenSizeDialogInput& in, ScreenOverride& out);

// Options > Screen info: read-only text with Copy and Close buttons. Modal.
void showScreenInfo(HWND owner, const std::wstring& text);

}  // namespace pensketch::win
