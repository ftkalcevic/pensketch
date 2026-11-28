// How big the screen is on the glass, so touch targets can be sized in
// millimetres. Platform-free: the platform layer hands over the raw facts
// (EDID bytes, resolution, DPI, whether this is a remote session, any size
// the user entered) and this decides which to believe.
//
// Precedence: a size the user entered for this monitor (or for remote
// sessions) > the monitor's EDID, if it passes a sanity check > the DPI
// setting. In a remote session the local monitors' EDIDs describe the wrong
// glass, so they are never used there; the DPI the client passes is.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "pensketch/json.h"

namespace pensketch {

constexpr double kCreditCardWidthMm = 85.6;  // ISO/IEC 7810 ID-1

// Physical image size from an EDID base block (the first 128 bytes).
struct EdidSize {
    double widthMm = 0, heightMm = 0;
    bool fromDetailedTiming = false;  // false: bytes 21-22, whole centimetres
};

// Checks the header and checksum. Prefers the first detailed timing
// descriptor's millimetre size (bytes 66-68 for the first descriptor) over
// the coarse centimetre size in bytes 21-22. Empty when there is no size
// (projectors report 0) or the block is not a valid EDID.
std::optional<EdidSize> parseEdidSize(const std::uint8_t* data, std::size_t size);

// Display name from the EDID's monitor name descriptor (0xFC), if any.
std::string edidMonitorName(const std::uint8_t* data, std::size_t size);

// Whether a physical size fits a resolution: the aspect ratios agree (the
// size may be given for the panel's other orientation), and the pixel
// density is something a real screen has. On success gives pixels per mm and
// the size turned to match the resolution's orientation.
struct SizeCheck {
    bool ok = false;
    double pxPerMm = 0;
    double widthMm = 0, heightMm = 0;  // in the orientation of the pixels
    std::string reason;                // why not, when !ok
};
SizeCheck checkPhysicalSize(double widthMm, double heightMm, int widthPx, int heightPx);

// Ways the user can give the size; all end up as width x height in mm.
struct PhysicalSize {
    double widthMm = 0, heightMm = 0;
};
// Diagonal in inches; the shape comes from the resolution (square pixels).
PhysicalSize sizeFromDiagonal(double inches, int widthPx, int heightPx);
// A known length measured on screen: e.g. a bar stretched to a credit card.
PhysicalSize sizeFromPxPerMm(double pxPerMm, int widthPx, int heightPx);
double diagonalInches(const PhysicalSize& s);

// When one output is shown on several displays (Windows "Duplicate"), which
// one to read the size from. A laptop's own panel wins: that is where the pen
// is. Otherwise the first with an EDID size, otherwise the first.
struct DisplayCandidate {
    bool internalPanel = false;
    bool hasEdidSize = false;
};
std::size_t pickDisplay(const std::vector<DisplayCandidate>& displays);

enum class ScreenSource { Manual, Edid, RemoteDpi, DpiFallback };
const char* screenSourceName(ScreenSource s);  // "manual", "EDID", ...

struct ScreenInputs {
    int widthPx = 0, heightPx = 0;  // the monitor's current resolution
    double dpi = 96;                // effective DPI for the window
    bool remoteSession = false;
    std::optional<PhysicalSize> manual;  // what the user entered for this monitor
    std::optional<EdidSize> edid;        // ignored in a remote session
};

struct ScreenMetrics {
    double pxPerMm = 96.0 / 25.4;
    ScreenSource source = ScreenSource::DpiFallback;
    double widthMm = 0, heightMm = 0;  // the size used (or implied by the DPI)
    std::string note;                  // e.g. why an EDID or entered size was rejected
};

ScreenMetrics resolveScreen(const ScreenInputs& in);

// User-entered sizes, keyed by monitor device id (or kRemoteSessionKey).
// Stored in settings.json under "screens".
constexpr const char* kRemoteSessionKey = "remote-session";

struct ScreenOverride {
    PhysicalSize size;
    std::string method;  // "diagonal", "size", "card": how it was entered
    std::string name;    // the monitor's name, for people reading the file
};

struct AppSettings {
    std::map<std::string, ScreenOverride> screens;
    json::Value rest;  // other members of the file, written back untouched
};

// A missing or broken file gives defaults.
AppSettings settingsFromJson(const std::string& text);
std::string settingsToJson(const AppSettings& s);

}  // namespace pensketch
