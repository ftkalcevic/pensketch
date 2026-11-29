#include "number_pad.h"

#include <windowsx.h>

#include <algorithm>
#include <vector>

#include "display_metrics.h"
#include "pensketch/dimension.h"

namespace pensketch::win {

namespace {

constexpr wchar_t kPadClass[] = L"PenSketchNumberPad";
constexpr wchar_t kWriteClass[] = L"PenSketchWriteArea";
constexpr int kIdValue = 4000, kIdKey0 = 4010, kIdPoint = 4020, kIdBack = 4021, kIdClear = 4022, kIdWrite = 4030;
constexpr UINT_PTR kReadTimer = 7;

struct PadState {
    bool done = false;
    bool ok = false;
    bool radius = false;
    double result = 0;
    double s = 1;
    double pxPerMm = 3.78;
    HWND hwnd = nullptr;
    HFONT big = nullptr, keys = nullptr, small = nullptr;
    TextRecognizer* recognizer = nullptr;
    // The writing area
    std::vector<std::vector<POINT>> strokes;
    bool writing = false;
};

PadState* stateOf(HWND h) { return reinterpret_cast<PadState*>(GetWindowLongPtrW(h, GWLP_USERDATA)); }

void insert(PadState& st, const wchar_t* t) {
    HWND e = GetDlgItem(st.hwnd, kIdValue);
    SendMessageW(e, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(t));
    SetFocus(e);
}

std::wstring valueText(PadState& st) {
    HWND e = GetDlgItem(st.hwnd, kIdValue);
    const int n = GetWindowTextLengthW(e);
    std::wstring w(static_cast<std::size_t>(n) + 1, L'\0');
    GetWindowTextW(e, w.data(), n + 1);
    w.resize(static_cast<std::size_t>(n));
    return w;
}

void accept(PadState& st) {
    const auto v = parseDimensionValue(narrowUtf8(valueText(st)), st.radius);
    if (!v) {
        MessageBeep(MB_ICONWARNING);
        SetFocus(GetDlgItem(st.hwnd, kIdValue));
        return;
    }
    st.result = *v;
    st.ok = true;
    st.done = true;
}

// Reads the writing as a number and puts the first guess that is one in the box.
void readWriting(PadState& st, HWND area) {
    KillTimer(area, kReadTimer);
    if (st.strokes.empty() || !st.recognizer) return;
    std::vector<Stroke> ink;
    for (const auto& s : st.strokes) {
        Stroke k;
        for (POINT p : s) {
            StrokePoint sp;
            sp.pos = {p.x / st.pxPerMm, p.y / st.pxPerMm};
            sp.pressure = 0.5;
            k.points.push_back(sp);
        }
        ink.push_back(k);
    }
    for (const auto& guess : st.recognizer->recognize(ink, TextHint::Number))
        if (parseDimensionValue(guess, st.radius)) {
            SetWindowTextW(GetDlgItem(st.hwnd, kIdValue), widenUtf8(guess).c_str());
            break;
        }
    st.strokes.clear();
    InvalidateRect(area, nullptr, TRUE);
}

LRESULT CALLBACK writeProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    PadState* st = stateOf(GetParent(h));
    if (!st) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_LBUTTONDOWN:
            SetCapture(h);
            KillTimer(h, kReadTimer);
            st->writing = true;
            st->strokes.push_back({POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}});
            return 0;
        case WM_MOUSEMOVE:
            if (st->writing && !st->strokes.empty()) {
                st->strokes.back().push_back(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (st->writing) {
                st->writing = false;
                ReleaseCapture();
                SetTimer(h, kReadTimer, 800, nullptr);  // read it after a short pause
            }
            return 0;
        case WM_TIMER:
            if (wp == kReadTimer) readWriting(*st, h);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc;
            GetClientRect(h, &rc);
            FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));
            FrameRect(dc, &rc, GetSysColorBrush(COLOR_GRAYTEXT));
            if (st->strokes.empty()) {
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
                HGDIOBJ old = SelectObject(dc, st->small);
                DrawTextW(dc, L"or write the number here", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(dc, old);
            }
            HPEN pen = CreatePen(PS_SOLID, std::max(2, static_cast<int>(2 * st->s)), RGB(30, 60, 170));
            HGDIOBJ oldPen = SelectObject(dc, pen);
            for (const auto& s : st->strokes)
                if (s.size() >= 2) Polyline(dc, s.data(), static_cast<int>(s.size()));
            SelectObject(dc, oldPen);
            DeleteObject(pen);
            EndPaint(h, &ps);
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

LRESULT CALLBACK padProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    PadState* st = stateOf(h);
    if (msg == WM_NCCREATE) {
        st = static_cast<PadState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        st->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
    }
    if (!st) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            if (id >= kIdKey0 && id <= kIdKey0 + 9) {
                const wchar_t d[2] = {static_cast<wchar_t>(L'0' + (id - kIdKey0)), 0};
                insert(*st, d);
                return 0;
            }
            switch (id) {
                case kIdPoint: insert(*st, L"."); return 0;
                case kIdBack: {
                    std::wstring t = valueText(*st);
                    if (!t.empty()) t.pop_back();
                    SetWindowTextW(GetDlgItem(h, kIdValue), t.c_str());
                    SendMessageW(GetDlgItem(h, kIdValue), EM_SETSEL, t.size(), t.size());
                    SetFocus(GetDlgItem(h, kIdValue));
                    return 0;
                }
                case kIdClear:
                    SetWindowTextW(GetDlgItem(h, kIdValue), L"");
                    SetFocus(GetDlgItem(h, kIdValue));
                    return 0;
                case IDOK: accept(*st); return 0;
                case IDCANCEL: st->done = true; return 0;
            }
            break;
        }
        case WM_CLOSE:
            st->done = true;
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND child(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id, int x, int y, int w, int hgt,
           HFONT font, DWORD ex = 0) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, hgt, parent,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    if (font) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return c;
}

}  // namespace

std::optional<double> showNumberPad(HWND owner, const std::wstring& title, double initial, bool radius,
                                    TextRecognizer* recognizer, double pxPerMm, const std::wstring& unit) {
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = padProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = kPadClass;
        RegisterClassExW(&wc);
        wc.lpfnWndProc = writeProc;
        wc.hCursor = LoadCursor(nullptr, IDC_CROSS);
        wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        wc.lpszClassName = kWriteClass;
        RegisterClassExW(&wc);
        registered = true;
    }
    PadState st;
    st.radius = radius;
    st.recognizer = recognizer;
    st.pxPerMm = pxPerMm > 0 ? pxPerMm : 3.78;
    const UINT dpi = GetDpiForWindow(owner) ? GetDpiForWindow(owner) : 96;
    st.s = dpi / 96.0;
    const int key = std::max(static_cast<int>(56 * st.s), static_cast<int>(12.0 * st.pxPerMm));  // ~12 mm keys
    const int gap = static_cast<int>(6 * st.s), m = static_cast<int>(12 * st.s);
    auto font = [&](double px, int weight) {
        return CreateFontW(-static_cast<int>(px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    };
    st.big = font(key * 0.55, FW_SEMIBOLD);
    st.keys = font(key * 0.42, FW_NORMAL);
    st.small = font(key * 0.28, FW_NORMAL);

    const int padW = 4 * key + 3 * gap;
    const int writeW = static_cast<int>(std::max(4.0 * key, 70.0 * st.pxPerMm));
    const int clientW = m + padW + m + writeW + m;
    const int valueH = static_cast<int>(key * 1.1);
    const int clientH = m + valueH + gap + 4 * key + 3 * gap + m;
    RECT r{0, 0, clientW, clientH};
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU, exStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
    AdjustWindowRectExForDpi(&r, style, FALSE, exStyle, dpi);
    RECT ow;
    GetWindowRect(owner, &ow);
    const int w = r.right - r.left, hgt = r.bottom - r.top;
    HWND h = CreateWindowExW(exStyle, kPadClass, title.c_str(), style, (ow.left + ow.right - w) / 2,
                             (ow.top + ow.bottom - hgt) / 2, w, hgt, owner, nullptr, inst, &st);
    if (!h) return std::nullopt;

    const std::wstring init = widenUtf8(formatMm(initial));
    child(h, L"EDIT", init.c_str(), WS_TABSTOP | ES_AUTOHSCROLL | ES_RIGHT, kIdValue, m, m, padW - key - gap, valueH, st.big,
          WS_EX_CLIENTEDGE);
    child(h, L"STATIC", unit.c_str(), SS_CENTERIMAGE | SS_CENTER, 0, m + padW - key, m, key, valueH, st.keys);
    const int y0 = m + valueH + gap;
    auto at = [&](int col, int row) { return POINT{m + col * (key + gap), y0 + row * (key + gap)}; };
    const int digits[4][3] = {{7, 8, 9}, {4, 5, 6}, {1, 2, 3}, {0, -1, -1}};
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 3; ++col) {
            const int d = digits[row][col];
            if (d < 0) continue;
            const POINT p = at(col, row);
            const wchar_t t[2] = {static_cast<wchar_t>(L'0' + d), 0};
            child(h, L"BUTTON", t, BS_PUSHBUTTON, kIdKey0 + d, p.x, p.y, key, key, st.keys);
        }
    POINT p = at(1, 3);
    child(h, L"BUTTON", L".", BS_PUSHBUTTON, kIdPoint, p.x, p.y, key, key, st.keys);
    p = at(2, 3);
    child(h, L"BUTTON", L"C", BS_PUSHBUTTON, kIdClear, p.x, p.y, key, key, st.keys);
    p = at(3, 0);
    child(h, L"BUTTON", L"\x232B", BS_PUSHBUTTON, kIdBack, p.x, p.y, key, key, st.keys);  // ⌫
    p = at(3, 1);
    child(h, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, p.x, p.y, key, 2 * key + gap, st.keys);
    p = at(3, 3);
    child(h, L"BUTTON", L"\x2715", BS_PUSHBUTTON, IDCANCEL, p.x, p.y, key, key, st.keys);  // ✕ cancel
    // The writing area, beside the keys.
    child(h, kWriteClass, L"", 0, kIdWrite, m + padW + m, m, writeW, clientH - 2 * m, nullptr);

    EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW);
    HWND edit = GetDlgItem(h, kIdValue);
    SetFocus(edit);
    SendMessageW(edit, EM_SETSEL, 0, -1);  // typing replaces it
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
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            accept(st);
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
    DeleteObject(st.big);
    DeleteObject(st.keys);
    DeleteObject(st.small);
    if (quit) PostQuitMessage(static_cast<int>(msg.wParam));
    if (!st.ok) return std::nullopt;
    return st.result;
}

}  // namespace pensketch::win
