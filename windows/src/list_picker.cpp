#include "list_picker.h"

#include <algorithm>
#include <cwctype>
#include <map>
#include <set>

namespace pensketch::win {

namespace {

constexpr wchar_t kPickerClass[] = L"PenSketchListPicker";
constexpr int kIdList = 3000;

struct PickerState {
    const std::vector<PickItem>* items = nullptr;
    double rowPx = 40;
    double s = 1;
    bool done = false;
    std::optional<std::size_t> result;
    bool ready = false;  // ignore the selection set while filling the list
    std::map<std::wstring, HFONT> fonts;
    HFONT ui = nullptr;
};

HFONT fontFor(PickerState& st, const std::wstring& family) {
    if (family.empty()) return st.ui;
    auto it = st.fonts.find(family);
    if (it != st.fonts.end()) return it->second;
    HFONT f = CreateFontW(-static_cast<int>(st.rowPx * 0.5), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, family.c_str());
    st.fonts[family] = f;
    return f;
}

LRESULT CALLBACK pickerProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<PickerState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        st = static_cast<PickerState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
    }
    if (!st) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_MEASUREITEM: {
            auto* mi = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            mi->itemHeight = static_cast<UINT>(st->rowPx);
            return TRUE;
        }
        case WM_DRAWITEM: {
            auto* di = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (di->itemID == static_cast<UINT>(-1) || di->itemID >= st->items->size()) return TRUE;
            const PickItem& it = (*st->items)[di->itemID];
            const bool sel = (di->itemState & ODS_SELECTED) != 0;
            FillRect(di->hDC, &di->rcItem, GetSysColorBrush(sel ? COLOR_HIGHLIGHT : COLOR_WINDOW));
            SetBkMode(di->hDC, TRANSPARENT);
            SetTextColor(di->hDC, GetSysColor(sel ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
            HGDIOBJ old = SelectObject(di->hDC, fontFor(*st, it.font));
            RECT r = di->rcItem;
            r.left += static_cast<LONG>(14 * st->s);
            DrawTextW(di->hDC, it.text.c_str(), -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
            SelectObject(di->hDC, old);
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == kIdList && HIWORD(wp) == LBN_SELCHANGE && st->ready) {
                const LRESULT i = SendMessageW(reinterpret_cast<HWND>(lp), LB_GETCURSEL, 0, 0);
                if (i >= 0) st->result = static_cast<std::size_t>(i);
                st->done = true;  // a tap picks
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) {
                st->done = true;
                return 0;
            }
            break;
        case WM_SIZE: {
            const int w = LOWORD(lp), hh = HIWORD(lp);
            const int m = static_cast<int>(10 * st->s), bh = static_cast<int>(40 * st->s);
            MoveWindow(GetDlgItem(h, kIdList), m, m, w - 2 * m, hh - 3 * m - bh, TRUE);
            MoveWindow(GetDlgItem(h, IDCANCEL), w - m - static_cast<int>(130 * st->s), hh - m - bh,
                       static_cast<int>(130 * st->s), bh, TRUE);
            return 0;
        }
        case WM_CLOSE:
            st->done = true;
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int CALLBACK addFamily(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM p) {
    auto* names = reinterpret_cast<std::set<std::wstring>*>(p);
    if (lf->lfFaceName[0] != L'@') names->insert(lf->lfFaceName);  // '@' fonts are for vertical text
    return 1;
}

bool lessNoCase(const std::wstring& a, const std::wstring& b) {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                        [](wchar_t x, wchar_t y) { return std::towlower(x) < std::towlower(y); });
}

}  // namespace

std::vector<std::wstring> installedFonts() {
    std::set<std::wstring> names;
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    HDC dc = GetDC(nullptr);
    EnumFontFamiliesExW(dc, &lf, addFamily, reinterpret_cast<LPARAM>(&names), 0);
    ReleaseDC(nullptr, dc);
    std::vector<std::wstring> out;
    // Good ones for drawings first, if installed.
    for (const wchar_t* fav : {L"Segoe UI", L"Arial", L"ISOCPEUR", L"osifont", L"Consolas", L"Calibri"})
        if (names.count(fav)) out.push_back(fav);
    std::vector<std::wstring> rest;
    for (const auto& n : names)
        if (std::find(out.begin(), out.end(), n) == out.end()) rest.push_back(n);
    std::sort(rest.begin(), rest.end(), lessNoCase);
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

std::optional<std::size_t> showListPicker(HWND owner, const std::wstring& title, const std::vector<PickItem>& items,
                                          std::size_t current, double rowPx) {
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = pickerProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = kPickerClass;
        if (!RegisterClassExW(&wc)) return std::nullopt;
        registered = true;
    }
    PickerState st;
    st.items = &items;
    st.rowPx = rowPx;
    const UINT dpi = GetDpiForWindow(owner) ? GetDpiForWindow(owner) : 96;
    st.s = dpi / 96.0;
    st.ui = CreateFontW(-static_cast<int>(rowPx * 0.45), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT work = mi.rcWork;
    const int w = static_cast<int>(std::min(520.0 * st.s, (work.right - work.left) * 0.9));
    const int hgt = static_cast<int>(std::min(rowPx * 12 + 90 * st.s, (work.bottom - work.top) * 0.85));
    RECT ow;
    GetWindowRect(owner, &ow);
    const int x = std::clamp(static_cast<int>((ow.left + ow.right - w) / 2), static_cast<int>(work.left),
                             std::max(static_cast<int>(work.left), static_cast<int>(work.right) - w));
    const int y = std::clamp(static_cast<int>((ow.top + ow.bottom - hgt) / 2), static_cast<int>(work.top),
                             std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - hgt));
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, kPickerClass, title.c_str(),
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, x, y, w, hgt, owner, nullptr, inst, &st);
    if (!h) {
        DeleteObject(st.ui);
        return std::nullopt;
    }
    HWND list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOTIFY |
                                    LBS_NOINTEGRALHEIGHT,
                                0, 0, 10, 10, h, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdList)), inst, nullptr);
    HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 10,
                                  10, h, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDCANCEL)), inst, nullptr);
    SendMessageW(cancel, WM_SETFONT, reinterpret_cast<WPARAM>(st.ui), TRUE);
    for (const auto& it : items) SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(it.text.c_str()));
    if (current < items.size()) {
        SendMessageW(list, LB_SETCURSEL, current, 0);
        SendMessageW(list, LB_SETTOPINDEX, current > 3 ? current - 3 : 0, 0);
    }
    st.ready = true;
    RECT rc;
    GetClientRect(h, &rc);
    SendMessageW(h, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));

    EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW);
    SetFocus(list);
    MSG msg{};
    bool quit = false;
    while (!st.done) {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got <= 0) {
            quit = got == 0;
            break;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            st.done = true;
            continue;
        }
        if (!IsDialogMessageW(h, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);
    DestroyWindow(h);
    for (auto& kv : st.fonts) DeleteObject(kv.second);
    DeleteObject(st.ui);
    if (quit) PostQuitMessage(static_cast<int>(msg.wParam));
    return st.result;
}

}  // namespace pensketch::win
