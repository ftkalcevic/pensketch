#include "screen_size_dialog.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>

#include "display_metrics.h"

namespace pensketch::win {

namespace {

constexpr wchar_t kDialogClass[] = L"PenSketchScreenSizeDialog";

enum : int {
    kIdInfo = 1000,
    kIdRadioDiagonal,
    kIdDiagonal,
    kIdInches,
    kIdRadioSize,
    kIdWidth,
    kIdTimes,
    kIdHeight,
    kIdMm,
    kIdRadioCard,
    kIdCardHelp,
    kIdNarrower,
    kIdWider,
    kIdPreview,
    kIdAutomatic,
};

enum class Method { Diagonal, Size, Card };

struct State {
    const ScreenSizeDialogInput* in = nullptr;
    HWND hwnd = nullptr;
    HFONT font = nullptr;
    double s = 1.0;  // DPI scale
    Method method = Method::Diagonal;
    RECT cardArea{};  // where the bar is drawn, client pixels
    int barPx = 0;    // the bar's length in physical pixels
    bool dragging = false;
    bool done = false;
    ScreenSizeChoice choice = ScreenSizeChoice::Cancel;
    ScreenOverride result;
};

int px(const State& st, double dip) { return static_cast<int>(std::lround(dip * st.s)); }

std::wstring text(HWND h, int id) {
    wchar_t buf[64] = L"";
    GetDlgItemTextW(h, id, buf, 64);
    return buf;
}

// A number typed by a person: allows a comma for the decimal point.
std::optional<double> number(const std::wstring& t) {
    std::wstring s = t;
    std::replace(s.begin(), s.end(), L',', L'.');
    wchar_t* end = nullptr;
    const double v = std::wcstod(s.c_str(), &end);
    if (end == s.c_str()) return std::nullopt;
    while (*end == L' ' || *end == L'"') ++end;
    if (*end != 0 || !(v > 0) || !std::isfinite(v)) return std::nullopt;
    return v;
}

std::wstring fmt(double v, int decimals) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%.*f", decimals, v);
    return buf;
}

// The size the dialog would save, from whichever method is chosen.
std::optional<PhysicalSize> currentSize(const State& st) {
    const int w = st.in->widthPx, h = st.in->heightPx;
    switch (st.method) {
        case Method::Diagonal:
            if (auto d = number(text(st.hwnd, kIdDiagonal))) return sizeFromDiagonal(*d, w, h);
            return std::nullopt;
        case Method::Size: {
            auto a = number(text(st.hwnd, kIdWidth)), b = number(text(st.hwnd, kIdHeight));
            if (a && b) return PhysicalSize{*a, *b};
            return std::nullopt;
        }
        case Method::Card:
            if (st.barPx > 0) return sizeFromPxPerMm(st.barPx / kCreditCardWidthMm, w, h);
            return std::nullopt;
    }
    return std::nullopt;
}

void updatePreview(State& st) {
    std::wstring t;
    const auto size = currentSize(st);
    if (!size) {
        t = L"Enter a size.";
    } else {
        const SizeCheck c = checkPhysicalSize(size->widthMm, size->heightMm, st.in->widthPx, st.in->heightPx);
        wchar_t buf[256];
        if (c.ok)
            std::swprintf(buf, 256, L"Gives %.0f x %.0f mm (%.1f\"), %.2f px/mm.", c.widthMm, c.heightMm,
                          diagonalInches({c.widthMm, c.heightMm}), c.pxPerMm);
        else
            std::swprintf(buf, 256, L"Does not fit this screen: %ls.", widenUtf8(c.reason).c_str());
        t = buf;
    }
    SetDlgItemTextW(st.hwnd, kIdPreview, t.c_str());
}

void setMethod(State& st, Method m) {
    st.method = m;
    CheckRadioButton(st.hwnd, kIdRadioDiagonal, kIdRadioCard,
                     m == Method::Diagonal ? kIdRadioDiagonal : m == Method::Size ? kIdRadioSize : kIdRadioCard);
    updatePreview(st);
}

HWND add(State& st, const wchar_t* cls, const wchar_t* label, DWORD style, int id, int x, int y, int w, int h,
         DWORD exStyle = 0) {
    HWND c = CreateWindowExW(exStyle, cls, label, WS_CHILD | WS_VISIBLE | style, x, y, w, h, st.hwnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(st.font), TRUE);
    return c;
}

// Builds the controls; returns the client size needed.
SIZE build(State& st, int maxClientW) {
    const ScreenSizeDialogInput& in = *st.in;
    const int m = px(st, 16), rowH = px(st, 34), gap = px(st, 10);
    const int editW = px(st, 90);

    // The bar must be able to reach a card's width on the densest screens, and
    // starts at a card's width by the current estimate.
    const double ppm = in.current.pxPerMm > 0 ? in.current.pxPerMm : 96 / 25.4;
    st.barPx = static_cast<int>(std::lround(kCreditCardWidthMm * ppm));
    if (in.saved && in.saved->method == "card" && in.widthPx > 0)
        st.barPx = static_cast<int>(std::lround(kCreditCardWidthMm * in.widthPx / in.saved->size.widthMm));
    const int areaW = std::min(maxClientW - 2 * m, std::max(px(st, 560), static_cast<int>(st.barPx * 1.6)));
    st.barPx = std::clamp(st.barPx, px(st, 40), areaW);
    const int W = areaW + 2 * m;

    int y = m;
    std::wstring info = L"Monitor: " + in.monitorName + L", " + std::to_wstring(in.widthPx) + L" x " +
                        std::to_wstring(in.heightPx) + L" px.\n";
    wchar_t now[200];
    std::swprintf(now, 200, L"Now using %.0f x %.0f mm (%.1f\"), %.2f px/mm: %hs.", in.current.widthMm,
                  in.current.heightMm, diagonalInches({in.current.widthMm, in.current.heightMm}), in.current.pxPerMm,
                  screenSourceName(in.current.source));
    info += now;
    info += in.remoteSession ? L"\nSaved for all remote sessions." : L"\nSaved for this monitor only (" + in.monitorKey + L").";
    add(st, L"STATIC", info.c_str(), SS_LEFT | SS_NOPREFIX, kIdInfo, m, y, areaW, px(st, 66));
    y += px(st, 66) + gap;

    const int labelW = px(st, 190);
    add(st, L"BUTTON", L"&Diagonal", BS_RADIOBUTTON | WS_GROUP | WS_TABSTOP, kIdRadioDiagonal, m, y, labelW, rowH);
    add(st, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | WS_GROUP, kIdDiagonal, m + labelW, y + px(st, 3), editW,
        rowH - px(st, 6), WS_EX_CLIENTEDGE);
    add(st, L"STATIC", L"inches", SS_LEFT | SS_CENTERIMAGE, kIdInches, m + labelW + editW + gap, y, px(st, 80), rowH);
    y += rowH + gap;

    add(st, L"BUTTON", L"&Width x height", BS_RADIOBUTTON | WS_TABSTOP, kIdRadioSize, m, y, labelW, rowH);
    int x = m + labelW;
    add(st, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | WS_GROUP, kIdWidth, x, y + px(st, 3), editW, rowH - px(st, 6),
        WS_EX_CLIENTEDGE);
    x += editW;
    add(st, L"STATIC", L"x", SS_CENTER | SS_CENTERIMAGE, kIdTimes, x, y, px(st, 24), rowH);
    x += px(st, 24);
    add(st, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, kIdHeight, x, y + px(st, 3), editW, rowH - px(st, 6),
        WS_EX_CLIENTEDGE);
    x += editW + gap;
    add(st, L"STATIC", L"mm (lit area)", SS_LEFT | SS_CENTERIMAGE, kIdMm, x, y, W - m - x, rowH);
    y += rowH + gap;

    add(st, L"BUTTON", L"Match a &credit card", BS_RADIOBUTTON | WS_TABSTOP, kIdRadioCard, m, y, labelW, rowH);
    add(st, L"STATIC", L"Hold a bank card's long edge against the screen and drag the bar's end until it is exactly as long.",
        SS_LEFT, kIdCardHelp, m + labelW, y + px(st, 2), areaW - labelW, px(st, 44));
    y += px(st, 48);
    st.cardArea = {m, y, m + areaW, y + px(st, 56)};
    y += px(st, 56) + gap;
    add(st, L"BUTTON", L"Narrower", BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, kIdNarrower, m, y, px(st, 110), rowH);
    add(st, L"BUTTON", L"Wider", BS_PUSHBUTTON | WS_TABSTOP, kIdWider, m + px(st, 110) + gap, y, px(st, 110), rowH);
    y += rowH + gap;

    add(st, L"STATIC", L"", SS_LEFT | SS_NOPREFIX, kIdPreview, m, y, areaW, rowH);
    y += rowH + gap;

    const int bw = px(st, 120);
    add(st, L"BUTTON", L"&Automatic", BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, kIdAutomatic, m, y, bw + px(st, 40), rowH);
    add(st, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, W - m - 2 * bw - gap, y, bw, rowH);
    add(st, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, IDCANCEL, W - m - bw, y, bw, rowH);
    y += rowH + m;

    // Start the fields from the saved size, or from what is used now.
    PhysicalSize start{in.current.widthMm, in.current.heightMm};
    if (in.saved) start = in.saved->size;
    if (start.widthMm > 0 && start.heightMm > 0) {
        SetDlgItemTextW(st.hwnd, kIdDiagonal, fmt(diagonalInches(start), 1).c_str());
        SetDlgItemTextW(st.hwnd, kIdWidth, fmt(start.widthMm, 0).c_str());
        SetDlgItemTextW(st.hwnd, kIdHeight, fmt(start.heightMm, 0).c_str());
    }
    Method method = Method::Diagonal;
    if (in.saved && in.saved->method == "size") method = Method::Size;
    if (in.saved && in.saved->method == "card") method = Method::Card;
    setMethod(st, method);
    return {W, y};
}

void paintCard(State& st, HDC dc) {
    const RECT& a = st.cardArea;
    HBRUSH back = CreateSolidBrush(RGB(245, 245, 240));
    FillRect(dc, &a, back);
    DeleteObject(back);
    // The bar, with a grip at its end.
    RECT bar{a.left, a.top + px(st, 8), a.left + st.barPx, a.bottom - px(st, 8)};
    HBRUSH fill = CreateSolidBrush(st.method == Method::Card ? RGB(70, 120, 200) : RGB(160, 170, 190));
    FillRect(dc, &bar, fill);
    DeleteObject(fill);
    RECT grip{bar.right - px(st, 6), a.top, bar.right, a.bottom};
    HBRUSH g = CreateSolidBrush(RGB(30, 30, 40));
    FillRect(dc, &grip, g);
    DeleteObject(g);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    HGDIOBJ old = SelectObject(dc, st.font);
    wchar_t label[80];
    std::swprintf(label, 80, L"  %d px = 85.6 mm", st.barPx);
    DrawTextW(dc, label, -1, &bar, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

void setBar(State& st, int barPx) {
    const int maxPx = st.cardArea.right - st.cardArea.left;
    barPx = std::clamp(barPx, px(st, 40), maxPx);
    if (barPx == st.barPx && st.method == Method::Card) return;
    st.barPx = barPx;
    InvalidateRect(st.hwnd, &st.cardArea, FALSE);
    setMethod(st, Method::Card);
}

void accept(State& st) {
    const auto size = currentSize(st);
    if (!size) {
        MessageBoxW(st.hwnd, L"Enter a size first.", L"Screen size", MB_ICONINFORMATION);
        return;
    }
    const SizeCheck c = checkPhysicalSize(size->widthMm, size->heightMm, st.in->widthPx, st.in->heightPx);
    if (!c.ok) {
        const std::wstring msg = L"That size does not fit this screen: " + widenUtf8(c.reason) + L".";
        MessageBoxW(st.hwnd, msg.c_str(), L"Screen size", MB_ICONWARNING);
        return;
    }
    st.result.size = {c.widthMm, c.heightMm};
    st.result.method = st.method == Method::Diagonal ? "diagonal" : st.method == Method::Size ? "size" : "card";
    st.result.name = narrowUtf8(st.in->monitorName);
    st.choice = ScreenSizeChoice::Set;
    st.done = true;
}

LRESULT CALLBACK dialogProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<State*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        st = static_cast<State*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        st->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
    }
    if (!st) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_COMMAND: {
            const int id = LOWORD(wp), code = HIWORD(wp);
            switch (id) {
                case IDOK: accept(*st); return 0;
                case IDCANCEL: st->done = true; return 0;
                case kIdAutomatic:
                    st->choice = ScreenSizeChoice::Automatic;
                    st->done = true;
                    return 0;
                case kIdRadioDiagonal: setMethod(*st, Method::Diagonal); return 0;
                case kIdRadioSize: setMethod(*st, Method::Size); return 0;
                case kIdRadioCard:
                    setMethod(*st, Method::Card);
                    InvalidateRect(h, &st->cardArea, FALSE);
                    return 0;
                case kIdNarrower: setBar(*st, st->barPx - 1); return 0;
                case kIdWider: setBar(*st, st->barPx + 1); return 0;
                case kIdDiagonal:
                case kIdWidth:
                case kIdHeight:
                    if (code == EN_SETFOCUS) {
                        setMethod(*st, id == kIdDiagonal ? Method::Diagonal : Method::Size);
                        InvalidateRect(h, &st->cardArea, FALSE);
                    } else if (code == EN_CHANGE) {
                        updatePreview(*st);
                    }
                    return 0;
            }
            break;
        }
        case WM_LBUTTONDOWN: {
            const POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (PtInRect(&st->cardArea, p)) {
                st->dragging = true;
                SetCapture(h);
                setBar(*st, p.x - st->cardArea.left);
                InvalidateRect(h, &st->cardArea, FALSE);
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            if (st->dragging) setBar(*st, GET_X_LPARAM(lp) - st->cardArea.left);
            return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if (st->dragging) {
                st->dragging = false;
                if (msg == WM_LBUTTONUP) ReleaseCapture();
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(h, &p);
                if (PtInRect(&st->cardArea, p)) {
                    SetCursor(LoadCursor(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
            }
            break;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            paintCard(*st, dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            SetBkColor(reinterpret_cast<HDC>(wp), GetSysColor(COLOR_WINDOW));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        case WM_CLOSE:
            st->done = true;
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

}  // namespace

ScreenSizeChoice showScreenSizeDialog(HWND owner, const ScreenSizeDialogInput& in, ScreenOverride& out) {
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = dialogProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        wc.lpszClassName = kDialogClass;
        if (!RegisterClassExW(&wc)) return ScreenSizeChoice::Cancel;
        registered = true;
    }

    State st;
    st.in = &in;
    const UINT dpi = GetDpiForWindow(owner);
    st.s = (dpi ? dpi : 96) / 96.0;
    st.font = CreateFontW(-MulDiv(11, static_cast<int>(dpi ? dpi : 96), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    // On the owner's monitor: the bar is measured on that glass.
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT work = mi.rcWork;

    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
    HWND h = CreateWindowExW(exStyle, kDialogClass, L"Screen size", style, work.left, work.top, 100, 100, owner,
                             nullptr, inst, &st);
    if (!h) {
        DeleteObject(st.font);
        return ScreenSizeChoice::Cancel;
    }
    const SIZE client = build(st, (work.right - work.left) - 2 * px(st, 40));
    RECT r{0, 0, client.cx, client.cy};
    AdjustWindowRectExForDpi(&r, style, FALSE, exStyle, dpi ? dpi : 96);
    const int w = r.right - r.left, hgt = r.bottom - r.top;
    RECT ow;
    GetWindowRect(owner, &ow);
    int x = (ow.left + ow.right - w) / 2, y = (ow.top + ow.bottom - hgt) / 2;
    x = std::clamp(x, static_cast<int>(work.left), std::max(static_cast<int>(work.left), static_cast<int>(work.right) - w));
    y = std::clamp(y, static_cast<int>(work.top), std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - hgt));
    SetWindowPos(h, nullptr, x, y, w, hgt, SWP_NOZORDER);

    EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW);
    SetFocus(GetDlgItem(h, st.method == Method::Size ? kIdWidth : st.method == Method::Card ? kIdWider : kIdDiagonal));
    MSG msg{};
    bool quit = false;
    while (!st.done) {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got <= 0) {
            quit = got == 0;
            break;
        }
        if (!IsDialogMessageW(h, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);
    DestroyWindow(h);
    DeleteObject(st.font);
    if (quit) PostQuitMessage(static_cast<int>(msg.wParam));
    if (st.choice == ScreenSizeChoice::Set) out = st.result;
    return st.choice;
}

namespace {

constexpr wchar_t kInfoClass[] = L"PenSketchScreenInfo";
constexpr int kIdInfoText = 2000, kIdCopy = 2001;

struct InfoState {
    bool done = false;
    double s = 1.0;
};

bool copyToClipboard(HWND h, const std::wstring& text) {
    if (!OpenClipboard(h)) return false;
    EmptyClipboard();
    bool ok = false;
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = GlobalLock(mem)) {
            std::memcpy(p, text.c_str(), bytes);
            GlobalUnlock(mem);
            ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        }
        if (!ok) GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

LRESULT CALLBACK infoProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<InfoState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        st = static_cast<InfoState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
    }
    if (!st) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_COMMAND:
            if (LOWORD(wp) == kIdCopy) {
                HWND edit = GetDlgItem(h, kIdInfoText);
                std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
                GetWindowTextW(edit, text.data(), static_cast<int>(text.size()));
                text.resize(text.size() - 1);
                SetDlgItemTextW(h, kIdCopy, copyToClipboard(h, text) ? L"Copied" : L"Copy failed");
                return 0;
            }
            if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
                st->done = true;
                return 0;
            }
            break;
        case WM_SIZE: {
            const int w = LOWORD(lp), hh = HIWORD(lp);
            const int m = static_cast<int>(12 * st->s), bh = static_cast<int>(34 * st->s), bw = static_cast<int>(120 * st->s);
            MoveWindow(GetDlgItem(h, kIdInfoText), m, m, w - 2 * m, hh - 3 * m - bh, TRUE);
            MoveWindow(GetDlgItem(h, kIdCopy), w - 2 * bw - 2 * m, hh - m - bh, bw, bh, TRUE);
            MoveWindow(GetDlgItem(h, IDOK), w - bw - m, hh - m - bh, bw, bh, TRUE);
            return 0;
        }
        case WM_CLOSE:
            st->done = true;
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

}  // namespace

void showScreenInfo(HWND owner, const std::wstring& text) {
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = infoProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = kInfoClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }
    InfoState st;
    const UINT dpi = GetDpiForWindow(owner) ? GetDpiForWindow(owner) : 96;
    st.s = dpi / 96.0;
    HFONT mono = CreateFontW(-MulDiv(10, static_cast<int>(dpi), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             FIXED_PITCH | FF_MODERN, L"Consolas");
    HFONT ui = CreateFontW(-MulDiv(11, static_cast<int>(dpi), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    RECT ow;
    GetWindowRect(owner, &ow);
    const int w = static_cast<int>(900 * st.s), hgt = static_cast<int>(620 * st.s);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, kInfoClass, L"Screen info",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, (ow.left + ow.right - w) / 2,
                             (ow.top + ow.bottom - hgt) / 2, w, hgt, owner, nullptr, inst, &st);
    if (!h) {
        DeleteObject(mono);
        DeleteObject(ui);
        return;
    }
    auto child = [&](const wchar_t* cls, const wchar_t* label, DWORD style, int id, HFONT f, DWORD ex = 0) {
        HWND c = CreateWindowExW(ex, cls, label, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, h,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        return c;
    };
    child(L"EDIT", text.c_str(), ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP,
          kIdInfoText, mono, WS_EX_CLIENTEDGE);
    child(L"BUTTON", L"&Copy", BS_PUSHBUTTON | WS_TABSTOP, kIdCopy, ui);
    child(L"BUTTON", L"Close", BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, ui);
    RECT rc;
    GetClientRect(h, &rc);
    SendMessageW(h, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));

    EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW);
    SetFocus(GetDlgItem(h, kIdCopy));
    MSG msg{};
    bool quit = false;
    while (!st.done) {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got <= 0) {
            quit = got == 0;
            break;
        }
        if (!IsDialogMessageW(h, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);
    DestroyWindow(h);
    DeleteObject(mono);
    DeleteObject(ui);
    if (quit) PostQuitMessage(static_cast<int>(msg.wParam));
}

}  // namespace pensketch::win
