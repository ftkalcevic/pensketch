#include "display_metrics.h"

#include <setupapi.h>
#include <shlobj.h>

#include <cstdio>
#include <cwctype>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>

namespace pensketch::win {

namespace {

constexpr DWORD kMaxDeviceId = 200;  // MAX_DEVICE_ID_LEN (cfgmgr32.h)
// GUID_DEVCLASS_MONITOR: the device setup class of monitors
const GUID kMonitorClass = {0x4d36e96e, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};

bool containsNoCase(const std::wstring& hay, const wchar_t* needle) {
    std::wstring h = hay, n = needle;
    for (auto& c : h) c = static_cast<wchar_t>(std::towlower(c));
    for (auto& c : n) c = static_cast<wchar_t>(std::towlower(c));
    return h.find(n) != std::wstring::npos;
}

bool isInternal(DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY t) {
    return t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL || t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED ||
           t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED;
}

const wchar_t* technologyName(DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY t) {
    switch (t) {
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_HD15: return L"VGA";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DVI: return L"DVI";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_HDMI: return L"HDMI";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EXTERNAL: return L"DisplayPort";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED: return L"built-in (eDP)";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED: return L"built-in (UDI)";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL: return L"built-in";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_MIRACAST: return L"Miracast";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INDIRECT_WIRED: return L"indirect (USB/dock)";
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INDIRECT_VIRTUAL: return L"virtual";
        default: return L"other";
    }
}

// One monitor on an active display path, as QueryDisplayConfig reports it.
struct ActiveDisplay {
    std::wstring gdiName;     // the source it shows, \\.\DISPLAY1
    std::wstring devicePath;  // monitor device interface path
    std::wstring friendlyName;
    DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY technology = DISPLAYCONFIG_OUTPUT_TECHNOLOGY_OTHER;
    std::wstring deviceId;
    bool deviceFound = false;
    bool edidRead = false;  // an EDID value was in the registry
    std::optional<EdidSize> edid;
    std::wstring edidName;
};

// The EDID and instance id of exactly the monitor device interface `path`.
bool readMonitorDevice(const std::wstring& path, std::vector<BYTE>& edid, std::wstring& instanceId) {
    edid.clear();
    instanceId.clear();
    if (path.empty()) return false;
    HDEVINFO devs = SetupDiCreateDeviceInfoList(nullptr, nullptr);
    if (devs == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    SP_DEVICE_INTERFACE_DATA iface{};
    iface.cbSize = sizeof iface;
    if (SetupDiOpenDeviceInterfaceW(devs, path.c_str(), 0, &iface)) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(devs, &iface, nullptr, 0, &need, nullptr);
        std::vector<BYTE> buf(need > 0 ? need : sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W));
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof info;
        if (SetupDiGetDeviceInterfaceDetailW(devs, &iface, detail, static_cast<DWORD>(buf.size()), nullptr, &info)) {
            found = true;
            wchar_t id[kMaxDeviceId] = L"";
            if (SetupDiGetDeviceInstanceIdW(devs, &info, id, kMaxDeviceId, nullptr)) instanceId = id;
            HKEY key = SetupDiOpenDevRegKey(devs, &info, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
            if (key != INVALID_HANDLE_VALUE) {
                DWORD size = 0, type = 0;
                if (RegQueryValueExW(key, L"EDID", nullptr, &type, nullptr, &size) == ERROR_SUCCESS && size >= 128) {
                    edid.resize(size);
                    if (RegQueryValueExW(key, L"EDID", nullptr, &type, edid.data(), &size) != ERROR_SUCCESS)
                        edid.clear();
                }
                RegCloseKey(key);
            }
        }
    }
    SetupDiDestroyDeviceInfoList(devs);
    return found;
}

// Every monitor on an active display path: only monitors that are connected
// and in use (never ones Windows merely remembers).
std::vector<ActiveDisplay> activeDisplays() {
    std::vector<ActiveDisplay> out;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG rc = ERROR_INSUFFICIENT_BUFFER;
    for (int tries = 0; rc == ERROR_INSUFFICIENT_BUFFER && tries < 4; ++tries) {
        UINT32 np = 0, nm = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS) return out;
        paths.resize(np);
        modes.resize(nm);
        rc = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr);
        paths.resize(np);
    }
    if (rc != ERROR_SUCCESS) return out;
    for (const auto& p : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};
        src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        src.header.size = sizeof src;
        src.header.adapterId = p.sourceInfo.adapterId;
        src.header.id = p.sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS) continue;
        DISPLAYCONFIG_TARGET_DEVICE_NAME tgt{};
        tgt.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
        tgt.header.size = sizeof tgt;
        tgt.header.adapterId = p.targetInfo.adapterId;
        tgt.header.id = p.targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&tgt.header) != ERROR_SUCCESS) continue;
        ActiveDisplay d;
        d.gdiName = src.viewGdiDeviceName;
        d.devicePath = tgt.monitorDevicePath;
        d.friendlyName = tgt.monitorFriendlyDeviceName;
        d.technology = tgt.outputTechnology;
        std::vector<BYTE> edid;
        d.deviceFound = readMonitorDevice(d.devicePath, edid, d.deviceId);
        d.edidRead = !edid.empty();
        if (d.edidRead) {
            d.edid = parseEdidSize(edid.data(), edid.size());
            d.edidName = widenUtf8(edidMonitorName(edid.data(), edid.size()));
        }
        out.push_back(std::move(d));
    }
    return out;
}

void resolution(const std::wstring& gdiName, const RECT& fallback, int& w, int& h) {
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    if (EnumDisplaySettingsW(gdiName.c_str(), ENUM_CURRENT_SETTINGS, &mode)) {
        w = static_cast<int>(mode.dmPelsWidth);
        h = static_cast<int>(mode.dmPelsHeight);
    } else {
        w = fallback.right - fallback.left;
        h = fallback.bottom - fallback.top;
    }
}

std::wstring sizeText(const std::optional<EdidSize>& e) {
    if (!e) return L"no size";
    wchar_t buf[80];
    std::swprintf(buf, 80, L"%.0f x %.0f mm (%.1f\") %ls", e->widthMm, e->heightMm,
                  diagonalInches({e->widthMm, e->heightMm}), e->fromDetailedTiming ? L"[timing]" : L"[cm]");
    return buf;
}

}  // namespace

std::wstring widenUtf8(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrowUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string MonitorFacts::settingsKey() const {
    if (remoteSession) return kRemoteSessionKey;
    return narrowUtf8(deviceId.empty() ? gdiName : deviceId);
}

MonitorFacts queryMonitorFacts(HWND hwnd, UINT dpi) {
    MonitorFacts f;
    f.dpi = dpi ? dpi : 96;
    f.remoteSession = GetSystemMetrics(SM_REMOTESESSION) != 0;

    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(mon, &mi)) {
        f.edidNote = L"monitor not found";
        return f;
    }
    f.gdiName = mi.szDevice;
    resolution(f.gdiName, mi.rcMonitor, f.widthPx, f.heightPx);

    // Exactly the monitor(s) showing the window's output, never the first EDID found.
    std::vector<ActiveDisplay> mine;
    for (auto& d : activeDisplays())
        if (_wcsicmp(d.gdiName.c_str(), f.gdiName.c_str()) == 0) mine.push_back(std::move(d));
    f.displaysOnOutput = static_cast<int>(mine.size());
    for (const auto& d : mine)
        if (containsNoCase(d.devicePath, L"RDP")) f.remoteSession = true;  // Remote Desktop's virtual display
    if (mine.empty()) {
        f.edidNote = L"no display found for " + f.gdiName;
        return f;
    }
    if (f.remoteSession) {
        f.name = L"Remote Desktop";
        f.edidNote = L"remote session: local EDIDs not used";
        return f;
    }

    // Mirrored ("Duplicate") displays: the laptop's own panel wins.
    std::vector<DisplayCandidate> candidates;
    for (const auto& d : mine) candidates.push_back({isInternal(d.technology), d.edid.has_value()});
    const ActiveDisplay& d = mine[pickDisplay(candidates)];
    f.deviceId = d.deviceId;
    f.name = !d.friendlyName.empty() ? d.friendlyName : !d.edidName.empty() ? d.edidName : f.gdiName;
    if (isInternal(d.technology))
        f.name = (d.friendlyName.empty() && d.edidName.empty()) ? L"Built-in screen" : L"Built-in screen, " + f.name;
    f.edid = d.edid;
    if (!f.edid)
        f.edidNote = !d.deviceFound ? L"monitor device not found"
                     : d.edidRead   ? L"the monitor's EDID gives no size"
                                    : L"the monitor has no EDID";
    return f;
}

DisplayMetrics resolveDisplayMetrics(const MonitorFacts& facts, const AppSettings& settings) {
    ScreenInputs in;
    in.widthPx = facts.widthPx;
    in.heightPx = facts.heightPx;
    in.dpi = facts.dpi;
    in.remoteSession = facts.remoteSession;
    in.edid = facts.edid;
    const auto it = settings.screens.find(facts.settingsKey());
    if (it != settings.screens.end()) in.manual = it->second.size;
    DisplayMetrics d;
    d.monitor = facts;
    d.screen = resolveScreen(in);
    d.pxPerMm = d.screen.pxPerMm;
    return d;
}

std::wstring screenInfoReport(HWND hwnd, const DisplayMetrics& used, const AppSettings& settings) {
    std::wostringstream o;
    wchar_t buf[512];
    wchar_t computer[MAX_COMPUTERNAME_LENGTH + 1] = L"";
    DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
    GetComputerNameW(computer, &n);
    o << L"PenSketch screen info for " << computer << L"\r\n";
    o << L"Remote session (SM_REMOTESESSION): " << (GetSystemMetrics(SM_REMOTESESSION) ? L"yes" : L"no") << L"\r\n";
    o << L"Window DPI: " << GetDpiForWindow(hwnd) << L"\r\n\r\n";

    const ScreenMetrics& sc = used.screen;
    const MonitorFacts& mf = used.monitor;
    std::swprintf(buf, 512, L"Used for this window: %ls on %ls, %d x %d px\r\n  %.0f x %.0f mm (%.1f\"), %.2f px/mm, source: %hs\r\n",
                  mf.name.c_str(), mf.gdiName.c_str(), mf.widthPx, mf.heightPx, sc.widthMm, sc.heightMm,
                  diagonalInches({sc.widthMm, sc.heightMm}), sc.pxPerMm, screenSourceName(sc.source));
    o << buf;
    o << L"  Settings key: " << widenUtf8(mf.settingsKey()) << L"\r\n";
    if (mf.displaysOnOutput > 1) o << L"  Output is duplicated on " << mf.displaysOnOutput << L" displays\r\n";
    if (!sc.note.empty()) o << L"  " << widenUtf8(sc.note) << L"\r\n";
    if (!mf.edidNote.empty()) o << L"  " << mf.edidNote << L"\r\n";
    o << L"\r\n";

    // Every monitor Windows is using now.
    o << L"Connected monitors (active display paths):\r\n";
    std::set<std::wstring> activeIds;
    for (const auto& d : activeDisplays()) {
        int w = 0, h = 0;
        resolution(d.gdiName, RECT{}, w, h);
        activeIds.insert(d.deviceId);
        const bool hasWindow = _wcsicmp(d.gdiName.c_str(), mf.gdiName.c_str()) == 0;
        o << (hasWindow ? L" * " : L"   ") << d.gdiName << L"  " << (d.friendlyName.empty() ? d.edidName : d.friendlyName)
          << L"  [" << technologyName(d.technology) << L"]  " << w << L" x " << h << L" px\r\n";
        o << L"     EDID: " << (d.edidRead ? sizeText(d.edid) : std::wstring(L"none")) << L"  name: " << d.edidName
          << L"\r\n     device: " << d.deviceId << L"\r\n";
    }
    o << L"   (* = the monitor this window is on)\r\n\r\n";

    // Monitors Windows remembers from the past. Listed for diagnosis only:
    // PenSketch never reads these.
    o << L"Monitors Windows remembers but are not connected (never used):\r\n";
    HDEVINFO devs = SetupDiGetClassDevsW(&kMonitorClass, nullptr, nullptr, 0);
    int remembered = 0;
    if (devs != INVALID_HANDLE_VALUE) {
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof info;
        for (DWORD i = 0; SetupDiEnumDeviceInfo(devs, i, &info); ++i) {
            wchar_t id[kMaxDeviceId] = L"";
            if (!SetupDiGetDeviceInstanceIdW(devs, &info, id, kMaxDeviceId, nullptr)) continue;
            if (activeIds.count(id)) continue;
            std::optional<EdidSize> size;
            std::wstring name;
            HKEY key = SetupDiOpenDevRegKey(devs, &info, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
            if (key != INVALID_HANDLE_VALUE) {
                BYTE edid[512];
                DWORD bytes = sizeof edid, type = 0;
                if (RegQueryValueExW(key, L"EDID", nullptr, &type, edid, &bytes) == ERROR_SUCCESS) {
                    size = parseEdidSize(edid, bytes);
                    name = widenUtf8(edidMonitorName(edid, bytes));
                }
                RegCloseKey(key);
            }
            o << L"   " << id << L"  " << name << L"  " << sizeText(size) << L"\r\n";
            ++remembered;
        }
        SetupDiDestroyDeviceInfoList(devs);
    }
    if (remembered == 0) o << L"   none\r\n";
    o << L"\r\nSaved sizes in " << settingsPath().wstring() << L": " << settings.screens.size() << L"\r\n";
    for (const auto& [key, s] : settings.screens) {
        std::swprintf(buf, 512, L"   %ls: %.1f x %.1f mm (%hs)\r\n", widenUtf8(key).c_str(), s.size.widthMm,
                      s.size.heightMm, s.method.c_str());
        o << buf;
    }
    return o.str();
}

std::filesystem::path settingsPath() {
    PWSTR dir = nullptr;
    std::filesystem::path p;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &dir)) && dir) p = dir;
    CoTaskMemFree(dir);
    if (p.empty()) return {};
    return p / L"pensketch" / L"settings.json";
}

AppSettings loadSettings() {
    const auto path = settingsPath();
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return settingsFromJson(ss.str());
}

bool saveSettings(const AppSettings& s) {
    const auto path = settingsPath();
    if (path.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    const auto tmp = std::filesystem::path(path).concat(L".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << settingsToJson(s);
        if (!out) return false;
    }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

}  // namespace pensketch::win
