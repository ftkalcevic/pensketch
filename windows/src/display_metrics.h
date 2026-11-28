// How big a screen pixel is on the glass, so touch targets can be sized in
// millimetres. This file only asks Windows: which monitor the window is on,
// that exact monitor's EDID, its resolution, the DPI, and whether this is a
// remote session. Deciding what to believe is core (pensketch/screen_size.h).
#pragma once

#include <windows.h>

#include <filesystem>
#include <optional>
#include <string>

#include "pensketch/screen_size.h"

namespace pensketch::win {

// What Windows says about the monitor a window is (mostly) on.
struct MonitorFacts {
    std::wstring gdiName;    // \\.\DISPLAY1
    std::wstring deviceId;   // device instance id, e.g. DISPLAY\BNQ8025\5&7e85f2f&4&UID413953
    std::wstring name;       // e.g. "BenQ PD3200U"
    int widthPx = 0, heightPx = 0;  // current resolution
    UINT dpi = 96;
    bool remoteSession = false;     // Remote Desktop: local EDIDs describe the wrong glass
    int displaysOnOutput = 0;       // more than 1: duplicated ("mirror") displays
    std::optional<EdidSize> edid;
    std::wstring edidNote;          // why there is no EDID size, when there isn't

    // The key a size entered by the user is saved under.
    std::string settingsKey() const;
};

MonitorFacts queryMonitorFacts(HWND hwnd, UINT dpi);

struct DisplayMetrics {
    MonitorFacts monitor;
    ScreenMetrics screen;
    double pxPerMm = 96.0 / 25.4;
};

// Facts plus any size saved for this monitor, resolved by core.
DisplayMetrics resolveDisplayMetrics(const MonitorFacts& facts, const AppSettings& settings);

// Options > Screen info: every monitor Windows reports, which one the window
// is on, and what was used, as text to copy and send.
std::wstring screenInfoReport(HWND hwnd, const DisplayMetrics& used, const AppSettings& settings);

// %APPDATA%\pensketch\settings.json
std::filesystem::path settingsPath();
AppSettings loadSettings();
bool saveSettings(const AppSettings& s);

std::wstring widenUtf8(const std::string& s);
std::string narrowUtf8(const std::wstring& s);

}  // namespace pensketch::win
