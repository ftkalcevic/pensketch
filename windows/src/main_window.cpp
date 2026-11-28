#include "main_window.h"

#include <commdlg.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>

#include "pensketch/sketch_io.h"

namespace pensketch::win {

namespace {

constexpr wchar_t kClassName[] = L"PenSketchMainWindow";
constexpr wchar_t kAppName[] = L"PenSketch";

enum CommandId : int {
    kCmdNew = 100,
    kCmdOpen,
    kCmdSave,
    kCmdSaveAs,
    kCmdExit,
    kCmdUndo = 200,
    kCmdRedo,
    kCmdClear,
    kCmdReadout = 300,
    kCmdResetView,
    kCmdThinner,
    kCmdThicker,
    kCmdTouchDraws,
};

constexpr UINT_PTR kReadoutTimer = 1;

const Color kPaper{0.98f, 0.98f, 0.96f, 1.f};
const Color kText{0.35f, 0.35f, 0.40f, 1.f};

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

HMENU buildMenu() {
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, kCmdNew, L"&New\tCtrl+N");
    AppendMenuW(file, MF_STRING, kCmdOpen, L"&Open...\tCtrl+O");
    AppendMenuW(file, MF_STRING, kCmdSave, L"&Save\tCtrl+S");
    AppendMenuW(file, MF_STRING, kCmdSaveAs, L"Save &As...\tCtrl+Shift+S");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, kCmdExit, L"E&xit");

    HMENU edit = CreatePopupMenu();
    AppendMenuW(edit, MF_STRING, kCmdUndo, L"&Undo\tCtrl+Z");
    AppendMenuW(edit, MF_STRING, kCmdRedo, L"&Redo\tCtrl+Y");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, kCmdClear, L"&Clear all\tCtrl+Del");

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, kCmdReadout, L"Pen &readout\tF2");
    AppendMenuW(view, MF_STRING, kCmdResetView, L"&Reset zoom\tCtrl+0");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, kCmdThinner, L"&Thinner pen\t[");
    AppendMenuW(view, MF_STRING, kCmdThicker, L"T&hicker pen\t]");
    AppendMenuW(view, MF_STRING, kCmdTouchDraws, L"Fingers &draw (when the pen is away)");

    HMENU bar = CreateMenu();
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&File");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"&Edit");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"&View");
    return bar;
}

HACCEL buildAccelerators() {
    ACCEL a[] = {
        {FCONTROL | FVIRTKEY, 'N', kCmdNew},
        {FCONTROL | FVIRTKEY, 'O', kCmdOpen},
        {FCONTROL | FVIRTKEY, 'S', kCmdSave},
        {FCONTROL | FSHIFT | FVIRTKEY, 'S', kCmdSaveAs},
        {FCONTROL | FVIRTKEY, 'Z', kCmdUndo},
        {FCONTROL | FVIRTKEY, 'Y', kCmdRedo},
        {FCONTROL | FSHIFT | FVIRTKEY, 'Z', kCmdRedo},
        {FCONTROL | FVIRTKEY, VK_DELETE, kCmdClear},
        {FVIRTKEY, VK_F2, kCmdReadout},
        {FCONTROL | FVIRTKEY, '0', kCmdResetView},
        {FVIRTKEY, VK_OEM_4, kCmdThinner},  // [
        {FVIRTKEY, VK_OEM_6, kCmdThicker},  // ]
    };
    return CreateAcceleratorTableW(a, static_cast<int>(sizeof a / sizeof a[0]));
}

}  // namespace

MainWindow::MainWindow() {
    // Sensible defaults for mechanical sketching: a fine pen, gentle curve.
    ink_.style.widthMm = 0.6;
    ink_.eraserRadiusMm = 2.0;
    renderer_.curve = ink_.curve;
}

bool MainWindow::create(HINSTANCE inst, int show) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &MainWindow::wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_CROSS);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) return false;

    menu_ = buildMenu();
    accel_ = buildAccelerators();

    hwnd_ = CreateWindowExW(0, kClassName, kAppName, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, nullptr, menu_, inst, this);
    if (!hwnd_) return false;
    ShowWindow(hwnd_, show);
    UpdateWindow(hwnd_);
    return true;
}

LRESULT CALLBACK MainWindow::wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        self->hwnd_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    }
    return self ? self->handle(msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
}

LRESULT MainWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
    std::vector<PenEvent> events;

    switch (msg) {
        case WM_CREATE: {
            input_ = std::make_unique<PointerInput>(hwnd_);
            const UINT dpi = GetDpiForWindow(hwnd_);
            view_.setDpi(dpi);
            if (!canvas_.init(hwnd_)) {
                MessageBoxW(hwnd_, L"Direct2D could not be started.", kAppName, MB_ICONERROR);
                return -1;
            }
            canvas_.setDpi(static_cast<float>(dpi));
            // Pen and touch arrive as WM_POINTER; the mouse keeps WM_MOUSE*.
            EnableMouseInPointer(FALSE);
            SetTimer(hwnd_, kReadoutTimer, 250, nullptr);  // refreshes the rate readout
            updateTitle();
            updateMenu();
            return 0;
        }

        case WM_SIZE:
            canvas_.resize(LOWORD(lp), HIWORD(lp));
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_DPICHANGED: {
            // Keep the same document point at the window centre at the new scale.
            const UINT dpi = HIWORD(wp);
            view_.setDpi(dpi);
            canvas_.setDpi(static_cast<float>(dpi));
            canvas_.invalidateCache();
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }

        case WM_TIMER:
            if (wp == kReadoutTimer && showReadout_) InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_ERASEBKGND:
            return 1;  // Direct2D paints everything

        case WM_PAINT:
            onPaint();
            return 0;

        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP:
        case WM_POINTERENTER:
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED: {
            int samples = 0;
            if (input_ && input_->translatePointer(msg, wp, lp, view_, events, samples)) {
                if (samples > 0) stats_.addMessage(input_->nowMs(), samples);
                deliver(events);
                return 0;
            }
            break;
        }

        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_MOUSEMOVE:
            if (panning_ && msg == WM_MOUSEMOVE) {
                const POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                view_.panBy({static_cast<double>(p.x - panLast_.x), static_cast<double>(p.y - panLast_.y)});
                panLast_ = p;
                canvas_.invalidateCache();
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (input_ && input_->translateMouse(msg, wp, lp, view_, events)) {
                deliver(events);
                return 0;
            }
            break;

        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            panning_ = true;
            panLast_ = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            SetCapture(hwnd_);
            return 0;

        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
            if (panning_) {
                panning_ = false;
                ReleaseCapture();
            }
            return 0;

        case WM_MOUSEWHEEL:
            onMouseWheel(wp, lp, false);
            return 0;
        case WM_MOUSEHWHEEL:
            onMouseWheel(wp, lp, true);
            return 0;

        case WM_KILLFOCUS:
        case WM_CANCELMODE:
            ink_.cancel();
            afterChange();
            break;

        case WM_COMMAND:
            onCommand(LOWORD(wp));
            return 0;

        case WM_INITMENUPOPUP:
            updateMenu();
            return 0;

        case WM_CLOSE:
            if (confirmDiscard()) DestroyWindow(hwnd_);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

void MainWindow::deliver(const std::vector<PenEvent>& events) {
    ink_.handle(events);
    afterChange();
}

void MainWindow::afterChange() {
    const unsigned changes = ink_.takeChanges();
    if (changes & kChangeDocument) updateTitle();
    if (changes != kChangeNone) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::onMouseWheel(WPARAM wp, LPARAM lp, bool horizontal) {
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    if (!horizontal && (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL)) {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};  // screen coordinates
        ScreenToClient(hwnd_, &p);
        view_.zoomAbout({static_cast<double>(p.x), static_cast<double>(p.y)},
                        std::pow(1.1, delta / static_cast<double>(WHEEL_DELTA)));
    } else {
        const double step = delta / static_cast<double>(WHEEL_DELTA) * 60.0;
        const bool sideways = horizontal || (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT);
        view_.panBy(sideways ? Vec2{horizontal ? -step : step, 0} : Vec2{0, step});
    }
    canvas_.invalidateCache();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::onPaint() {
    PAINTSTRUCT ps;
    BeginPaint(hwnd_, &ps);

    renderer_.curve = ink_.curve;
    if (cachedRevision_ != doc_.revision()) {
        canvas_.invalidateCache();
        cachedRevision_ = doc_.revision();
    }
    RECT rc;
    GetClientRect(hwnd_, &rc);
    Rect screen;
    screen.add({0, 0});
    screen.add({static_cast<double>(rc.right), static_cast<double>(rc.bottom)});

    if (!canvas_.cacheValid() && canvas_.beginCache()) {
        renderer_.drawDocument(canvas_, doc_, view_, screen);
        canvas_.endCache();
    }
    if (canvas_.beginFrame(kPaper)) {
        if (const Stroke* s = ink_.activeStroke()) renderer_.drawStroke(canvas_, *s, view_);
        if (auto c = ink_.eraserCursor()) renderer_.drawEraserCursor(canvas_, *c, ink_.eraserRadiusMm, view_);
        if (showReadout_) {
            const float scale = static_cast<float>(view_.dpi() / 96.0);
            canvas_.drawText(readoutText(), 10.f * scale, 8.f * scale, 900.f * scale, kText);
        }
        canvas_.endFrame();
    }
    EndPaint(hwnd_, &ps);
}

std::wstring MainWindow::readoutText() {
    const PenState& s = ink_.penState();
    const double now = input_ ? input_->nowMs() : 0.0;
    const wchar_t* kind = s.kind == PointerKind::Pen ? L"Pen" : s.kind == PointerKind::Touch ? L"Touch" : L"Mouse";
    wchar_t line1[256];
    std::swprintf(line1, 256, L"%ls %ls   pressure %.3f%ls   tilt %+.0f° %+.0f°%ls%ls%ls",
                  s.inRange ? kind : L"No pen", s.inRange ? (s.inContact ? L"touching" : L"hovering") : L"",
                  s.pressure, s.hasPressure ? L"" : L" (none)", s.tiltX, s.tiltY,
                  s.hasTilt ? L"" : L" (none)", s.eraser ? L"   ERASER" : L"",
                  (s.buttons & kButtonBarrel) ? L"   BARREL" : L"");
    wchar_t line2[256];
    std::swprintf(line2, 256,
                  L"x %.2f  y %.2f mm   %.0f msg/s  %.0f points/s   %zu strokes   pen %.2f mm   zoom %.0f%%",
                  s.pos.x, s.pos.y, stats_.messagesPerSecond(now), stats_.pointsPerSecond(now),
                  doc_.size(), ink_.style.widthMm, view_.zoom() * 100.0);
    return std::wstring(line1) + L"\n" + line2 +
           L"\nPen draws, eraser end erases (mouse: Shift+drag).  Right-drag pans, Ctrl+wheel zooms.  F2 hides this.";
}

void MainWindow::onCommand(int id) {
    switch (id) {
        case kCmdNew: fileNew(); break;
        case kCmdOpen: fileOpen(); break;
        case kCmdSave: fileSave(false); break;
        case kCmdSaveAs: fileSave(true); break;
        case kCmdExit: PostMessageW(hwnd_, WM_CLOSE, 0, 0); break;
        case kCmdUndo: ink_.undo(); break;
        case kCmdRedo: ink_.redo(); break;
        case kCmdClear: ink_.clear(); break;
        case kCmdReadout: showReadout_ = !showReadout_; break;
        case kCmdResetView:
            view_.setZoom(1.0);
            view_.setPan({});
            canvas_.invalidateCache();
            break;
        case kCmdThinner: ink_.style.widthMm = std::max(0.1, ink_.style.widthMm / 1.25); break;
        case kCmdThicker: ink_.style.widthMm = std::min(10.0, ink_.style.widthMm * 1.25); break;
        case kCmdTouchDraws: ink_.touchDraws = !ink_.touchDraws; break;
    }
    afterChange();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::updateMenu() {
    if (!menu_) return;
    EnableMenuItem(menu_, kCmdUndo, MF_BYCOMMAND | (undo_.canUndo() ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(menu_, kCmdRedo, MF_BYCOMMAND | (undo_.canRedo() ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(menu_, kCmdClear, MF_BYCOMMAND | (doc_.empty() ? MF_GRAYED : MF_ENABLED));
    CheckMenuItem(menu_, kCmdReadout, MF_BYCOMMAND | (showReadout_ ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu_, kCmdTouchDraws, MF_BYCOMMAND | (ink_.touchDraws ? MF_CHECKED : MF_UNCHECKED));
}

void MainWindow::updateTitle() {
    std::wstring title = filePath_.empty() ? L"Untitled" : filePath_.filename().wstring();
    if (!undo_.isClean()) title += L" *";
    title += L" - ";
    title += kAppName;
    SetWindowTextW(hwnd_, title.c_str());
}

bool MainWindow::confirmDiscard() {
    ink_.cancel();
    if (undo_.isClean()) return true;
    const int r = MessageBoxW(hwnd_, L"Save changes to this sketch?", kAppName,
                              MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return false;
    if (r == IDYES) return fileSave(false);
    return true;
}

void MainWindow::fileNew() {
    if (!confirmDiscard()) return;
    doc_ = Document{};
    undo_.clear();
    filePath_.clear();
    cachedRevision_ = ~0ull;  // a new document can repeat an old revision number
    InvalidateRect(hwnd_, nullptr, FALSE);
    updateTitle();
}

void MainWindow::fileOpen() {
    if (!confirmDiscard()) return;
    wchar_t name[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"PenSketch sketches (*.json)\0*.json\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = name;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return;
    loadFile(name);
}

void MainWindow::openOnStartup(const std::filesystem::path& path) { loadFile(path); }

void MainWindow::loadFile(const std::filesystem::path& path) {
    try {
        doc_ = loadFromFile(path);
        undo_.clear();
        cachedRevision_ = ~0ull;
        filePath_ = path;
        updateTitle();
        InvalidateRect(hwnd_, nullptr, FALSE);
    } catch (const std::exception& e) {
        showError(L"Could not open the sketch.", e);
    }
}

bool MainWindow::fileSave(bool askName) {
    ink_.cancel();
    std::filesystem::path path = filePath_;
    if (askName || path.empty()) {
        wchar_t name[MAX_PATH] = L"sketch.json";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof ofn;
        ofn.hwndOwner = hwnd_;
        ofn.lpstrFilter = L"PenSketch sketches (*.json)\0*.json\0";
        ofn.lpstrFile = name;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"json";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ofn)) return false;
        path = name;
    }
    try {
        saveToFile(doc_, path);
        filePath_ = path;
        undo_.markClean();
        updateTitle();
        return true;
    } catch (const std::exception& e) {
        showError(L"Could not save the sketch.", e);
        return false;
    }
}

void MainWindow::showError(const std::wstring& what, const std::exception& e) {
    const std::wstring msg = what + L"\n\n" + widen(e.what());
    MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_ICONERROR);
}

}  // namespace pensketch::win
