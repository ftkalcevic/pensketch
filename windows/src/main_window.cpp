#include "main_window.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>

#include "pensketch/sketch_io.h"
#include "list_picker.h"
#include "number_pad.h"
#include "pensketch/dimension.h"
#include "screen_size_dialog.h"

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
    kCmdShowInk,
    kCmdShowBoth,
    kCmdShowGeometry,
    kCmdCycleView,
    kCmdShowConstraints,
    kCmdToolDraw = 400,
    kCmdToolSelect,
    kCmdSelectAll,
    kCmdCleanUp,
    kCmdAccept,
    kCmdRejectAll,
    kCmdEscape,
    kCmdToolErase,
    kCmdZoomIn,
    kCmdZoomOut,
    kCmdScreenSize = 500,
    kCmdScreenInfo,
    kCmdFullScreen,
    kCmdAutoJoin,
    kCmdPieceLineArc = 600,
    kCmdPieceMerge,
    kCmdPieceUnconstrain,
    kCmdPieceDelete,
    kCmdPieceToSpline,
    kCmdShapeLine,
    kCmdShapeArc,
    kCmdShapeSpline,
    kCmdShapeNone,
    kCmdSnap,
    kCmdPointDelete,
    kCmdPointAdd,
    kCmdToolText = 700,
    kCmdTextDone,
    kCmdTextCand0,
    kCmdTextCand1,
    kCmdTextCand2,
    kCmdTextCand3,
    kCmdTextCand4,
    kCmdTextInk,
    kCmdTextCancel,
    kCmdTextEdit,
    kCmdTextToInk,
    kCmdTextDelete,
    kCmdTextKeyboard,
    kCmdStrokesToText,
    kCmdHandwritingTest,
    kCmdHelp = 800,
    kCmdAbout,
    kCmdFont = 900,
    kCmdFontSize,
    kCmdTextSmaller,
    kCmdTextBigger,
    kCmdBold,
    kCmdItalic,
    kCmdDimension = 1000,
    kCmdDimEdit,
    kCmdDimDriven,
    kCmdDimDelete,
    kCmdDimTo,
    kCmdDimToCancel,
    kCmdDimAxis,
    kCmdDimFlip,
    kCmdConstrain = 1100,
    kCmdConstruction,       // Tools: new strokes are construction
    kCmdPieceConstruction,  // the selected piece(s): construction or not
    kCmdSuggest,
    kCmdAutoSuggest,
    kCmdMirror,
    kCmdViewSketch = 1200,
    kCmdView3D,
    kCmdFit3D,
    kCmdViewIso,
    kCmdViewFront,
    kCmdViewTop,
    kCmdViewRight,
    kCmdPerspective,
    kCmdTestSolid,
    kCmdCleanUp3D,
};

constexpr wchar_t kHelpUrl[] = L"https://ftkalcevic.github.io/pensketch/help.html";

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
    AppendMenuW(view, MF_STRING, kCmdFullScreen, L"&Full screen\tF11");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, kCmdViewSketch, L"S&ketch (the page)\tF3");
    AppendMenuW(view, MF_STRING, kCmdView3D, L"&3D view\tF4");
    AppendMenuW(view, MF_STRING, kCmdFit3D, L"3D: fit everything\tHome");
    AppendMenuW(view, MF_STRING, kCmdViewIso, L"3D: isometric");
    AppendMenuW(view, MF_STRING, kCmdViewFront, L"3D: front");
    AppendMenuW(view, MF_STRING, kCmdViewTop, L"3D: top");
    AppendMenuW(view, MF_STRING, kCmdViewRight, L"3D: right");
    AppendMenuW(view, MF_STRING, kCmdPerspective, L"3D: perspective");
    AppendMenuW(view, MF_STRING, kCmdTestSolid, L"3D: add a test solid");
    AppendMenuW(view, MF_STRING, kCmdCleanUp3D, L"3D clean up (read 3D drawings into solids)\tCtrl+Shift+C");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, kCmdZoomIn, L"Zoom &in\tCtrl+=");
    AppendMenuW(view, MF_STRING, kCmdZoomOut, L"Zoom &out\tCtrl+-");
    AppendMenuW(view, MF_STRING, kCmdResetView, L"&Reset zoom\tCtrl+0");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, kCmdThinner, L"&Thinner pen\t[");
    AppendMenuW(view, MF_STRING, kCmdThicker, L"T&hicker pen\t]");
    AppendMenuW(view, MF_STRING, kCmdTouchDraws, L"Fingers &draw (when the pen is away)");

    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, kCmdShowInk, L"Show &ink only");
    AppendMenuW(view, MF_STRING, kCmdShowBoth, L"Show ink &and geometry");
    AppendMenuW(view, MF_STRING, kCmdShowGeometry, L"Show &geometry");
    AppendMenuW(view, MF_STRING, kCmdCycleView, L"Next view\tV");
    AppendMenuW(view, MF_STRING, kCmdShowConstraints, L"Show &constraints\tK");

    HMENU sketch = CreatePopupMenu();
    AppendMenuW(sketch, MF_STRING, kCmdToolDraw, L"&Draw\tD");
    AppendMenuW(sketch, MF_STRING, kCmdToolSelect, L"&Select (lasso or tap)\tS");
    AppendMenuW(sketch, MF_STRING, kCmdToolErase, L"&Erase\tE");
    AppendMenuW(sketch, MF_STRING, kCmdToolText, L"&Text (write or tap to type)\tT");
    AppendMenuW(sketch, MF_STRING, kCmdStrokesToText, L"Selected strokes: to te&xt");
    HMENU textMenu = CreatePopupMenu();
    AppendMenuW(textMenu, MF_STRING, kCmdFont, L"&Font...");
    AppendMenuW(textMenu, MF_STRING, kCmdFontSize, L"&Size...");
    AppendMenuW(textMenu, MF_STRING, kCmdTextBigger, L"&Bigger\tCtrl+]");
    AppendMenuW(textMenu, MF_STRING, kCmdTextSmaller, L"S&maller\tCtrl+[");
    AppendMenuW(textMenu, MF_STRING, kCmdBold, L"B&old\tCtrl+B");
    AppendMenuW(textMenu, MF_STRING, kCmdItalic, L"&Italic\tCtrl+I");
    AppendMenuW(sketch, MF_POPUP, reinterpret_cast<UINT_PTR>(textMenu), L"Te&xt style (selected text, or new text)");
    AppendMenuW(sketch, MF_STRING, kCmdSelectAll, L"Select &all\tCtrl+A");
    AppendMenuW(sketch, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sketch, MF_STRING, kCmdCleanUp, L"&Clean up into geometry\tC");
    AppendMenuW(sketch, MF_STRING, kCmdAccept, L"&Accept suggestions\tEnter");
    AppendMenuW(sketch, MF_STRING, kCmdRejectAll, L"&Reject all suggestions\tEsc");
    AppendMenuW(sketch, MF_STRING, kCmdDimension, L"Di&mension the selected piece (length or radius)\tCtrl+D");
    AppendMenuW(sketch, MF_STRING, kCmdDimTo, L"Dimension &to another piece or point\tCtrl+Shift+D");
    AppendMenuW(sketch, MF_STRING, kCmdConstrain, L"C&onstrain to another piece or point (tangent, parallel...)\tCtrl+K");
    AppendMenuW(sketch, MF_STRING, kCmdSuggest, L"S&uggest constraints for what changed\tCtrl+G");
    AppendMenuW(sketch, MF_STRING, kCmdMirror, L"Selected pieces: m&irror across a line\tCtrl+Shift+M");
    AppendMenuW(sketch, MF_STRING, kCmdPieceConstruction, L"Selected piece: constructio&n or not");
    AppendMenuW(sketch, MF_STRING, kCmdConstruction, L"Draw constructio&n lines");
    AppendMenuW(sketch, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sketch, MF_STRING, kCmdPieceLineArc, L"Selected piece: next shape (line, arc, spline, none)\tL");
    HMENU shape = CreatePopupMenu();
    AppendMenuW(shape, MF_STRING, kCmdShapeLine, L"&Line (or circle)");
    AppendMenuW(shape, MF_STRING, kCmdShapeArc, L"&Arc");
    AppendMenuW(shape, MF_STRING, kCmdShapeSpline, L"&Spline");
    AppendMenuW(shape, MF_STRING, kCmdShapeNone, L"&None (back to ink)");
    AppendMenuW(sketch, MF_POPUP, reinterpret_cast<UINT_PTR>(shape), L"Selected piece: ma&ke it");
    AppendMenuW(sketch, MF_STRING, kCmdPieceToSpline, L"Selected pieces: join into one s&pline\tP");
    AppendMenuW(sketch, MF_STRING, kCmdPointAdd, L"Spline: add a control point");
    AppendMenuW(sketch, MF_STRING, kCmdPointDelete, L"Spline: delete the picked control point\tDel");
    AppendMenuW(sketch, MF_STRING, kCmdPieceMerge, L"Selected piece: &merge with neighbour\tM");
    AppendMenuW(sketch, MF_STRING, kCmdPieceUnconstrain, L"Selected piece: remove co&nstraints");
    AppendMenuW(sketch, MF_STRING, kCmdPieceDelete, L"Selected piece: &delete\tDel");

    HMENU options = CreatePopupMenu();
    AppendMenuW(options, MF_STRING, kCmdAutoJoin, L"&Auto join (draw on from line ends)");
    AppendMenuW(options, MF_STRING, kCmdSnap, L"S&nap while dragging");
    AppendMenuW(options, MF_STRING, kCmdAutoSuggest, L"Suggest constraints after a &drag");
    AppendMenuW(options, MF_STRING, kCmdScreenSize, L"&Screen size...");
    AppendMenuW(options, MF_STRING, kCmdScreenInfo, L"Screen &info...");
    AppendMenuW(options, MF_STRING, kCmdHandwritingTest, L"&Handwriting test (selected strokes)...");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, kCmdHelp, L"&User guide\tF1");
    AppendMenuW(help, MF_STRING, kCmdAbout, L"&About PenSketch");

    HMENU bar = CreateMenu();
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&File");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"&Edit");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(sketch), L"&Sketch");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"&View");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(options), L"&Options");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Help");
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
        {FVIRTKEY, VK_F11, kCmdFullScreen},
        {FVIRTKEY, VK_F3, kCmdViewSketch},
        {FVIRTKEY, VK_F4, kCmdView3D},
        {FVIRTKEY, VK_HOME, kCmdFit3D},
        {FCONTROL | FSHIFT | FVIRTKEY, 'C', kCmdCleanUp3D},
        {FVIRTKEY, VK_F1, kCmdHelp},
        {FCONTROL | FVIRTKEY, 'B', kCmdBold},
        {FCONTROL | FVIRTKEY, 'D', kCmdDimension},
        {FCONTROL | FSHIFT | FVIRTKEY, 'D', kCmdDimTo},
        {FCONTROL | FVIRTKEY, 'K', kCmdConstrain},
        {FCONTROL | FVIRTKEY, 'G', kCmdSuggest},
        {FCONTROL | FSHIFT | FVIRTKEY, 'M', kCmdMirror},
        {FCONTROL | FVIRTKEY, 'I', kCmdItalic},
        {FCONTROL | FVIRTKEY, VK_OEM_6, kCmdTextBigger},
        {FCONTROL | FVIRTKEY, VK_OEM_4, kCmdTextSmaller},
        {FCONTROL | FVIRTKEY, '0', kCmdResetView},
        {FVIRTKEY, VK_OEM_4, kCmdThinner},  // [
        {FVIRTKEY, VK_OEM_6, kCmdThicker},  // ]
        {FVIRTKEY, 'D', kCmdToolDraw},
        {FVIRTKEY, 'S', kCmdToolSelect},
        {FVIRTKEY, 'E', kCmdToolErase},
        {FVIRTKEY, 'T', kCmdToolText},
        {FCONTROL | FVIRTKEY, VK_OEM_PLUS, kCmdZoomIn},
        {FCONTROL | FVIRTKEY, VK_ADD, kCmdZoomIn},
        {FCONTROL | FVIRTKEY, VK_OEM_MINUS, kCmdZoomOut},
        {FCONTROL | FVIRTKEY, VK_SUBTRACT, kCmdZoomOut},
        {FCONTROL | FVIRTKEY, 'A', kCmdSelectAll},
        {FVIRTKEY, 'C', kCmdCleanUp},
        {FVIRTKEY, VK_RETURN, kCmdAccept},
        {FVIRTKEY, VK_ESCAPE, kCmdEscape},
        {FVIRTKEY, VK_DELETE, kCmdPieceDelete},
        {FVIRTKEY, 'L', kCmdPieceLineArc},
        {FVIRTKEY, 'M', kCmdPieceMerge},
        {FVIRTKEY, 'P', kCmdPieceToSpline},
        {FVIRTKEY, 'V', kCmdCycleView},
        {FVIRTKEY, 'K', kCmdShowConstraints},
    };
    return CreateAcceleratorTableW(a, static_cast<int>(sizeof a / sizeof a[0]));
}

// One character of the icon font (Segoe Fluent Icons), as UTF-8.
std::string glyph(unsigned cp) {
    std::string s;
    s += static_cast<char>(0xE0 | (cp >> 12));
    s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    s += static_cast<char>(0x80 | (cp & 0x3F));
    return s;
}

// The ribbon: every menu function that matters on a tablet with no keyboard.
std::vector<RibbonGroup> buildRibbonGroups() {
    return {
        {"File", {{kCmdNew, "New", glyph(0xE8A5)},
                  {kCmdOpen, "Open", glyph(0xE838)},
                  {kCmdSave, "Save", glyph(0xE74E)},
                  {kCmdSaveAs, "Save as", glyph(0xE792)}}},
        {"Edit", {{kCmdUndo, "Undo", glyph(0xE7A7)},
                  {kCmdRedo, "Redo", glyph(0xE7A6)},
                  {kCmdClear, "Clear all", glyph(0xE74D)}}},
        {"Tools", {{kCmdToolDraw, "Draw", glyph(0xE70F)},
                   {kCmdToolSelect, "Select", glyph(0xEF20)},
                   {kCmdToolErase, "Erase", glyph(0xE75C)},
                   {kCmdToolText, "Text", glyph(0xE8D2)},
                   {kCmdConstruction, "Construction", glyph(0xE7FD)},
                   {kCmdSelectAll, "Select all", glyph(0xE8B3)}}},
        {"Sketch", {{kCmdCleanUp, "Clean up", glyph(0xEB3C)},
                    {kCmdAccept, "Accept", glyph(0xE8FB)},
                    {kCmdRejectAll, "Reject", glyph(0xE711)},
                    {kCmdDimension, "Dimension", glyph(0xED5E)},
                    {kCmdConstrain, "Constrain", glyph(0xE71B)},
                    {kCmdMirror, "Mirror", glyph(0xE7AD)},
                    {kCmdSuggest, "Suggest", glyph(0xE82F)}}},
        {"View", {{kCmdShowInk, "Ink", glyph(0xEDC6)},
                  {kCmdShowBoth, "Both", glyph(0xE81E)},
                  {kCmdShowGeometry, "Geometry", glyph(0xE15B)},
                  {kCmdShowConstraints, "Labels", glyph(0xE8EC)},
                  {kCmdZoomIn, "Zoom in", glyph(0xE8A3)},
                  {kCmdZoomOut, "Zoom out", glyph(0xE71F)},
                  {kCmdResetView, "100%", glyph(0xE9A6)},
                  {kCmdFullScreen, "Full screen", glyph(0xE740)}}},
        {"3D", {{kCmdCleanUp3D, "3D clean up", glyph(0xF158)},
                {kCmdViewSketch, "Sketch", glyph(0xEE56)},
                {kCmdView3D, "3D", glyph(0xF158)},
                {kCmdFit3D, "Fit", glyph(0xE9A6)},
                {kCmdViewIso, "Iso", glyph(0xE809)},
                {kCmdViewFront, "Front", glyph(0xE8A1)},
                {kCmdViewTop, "Top", glyph(0xE80A)},
                {kCmdViewRight, "Right", glyph(0xE8A0)},
                {kCmdPerspective, "Perspective", glyph(0xE7B3)},
                {kCmdTestSolid, "Test solid", glyph(0xE7B8)}}},
        {"Options", {{kCmdAutoJoin, "Auto join", glyph(0xE71B)},
                     {kCmdSnap, "Snap", glyph(0xE7C9)},
                     {kCmdAutoSuggest, "Auto suggest", glyph(0xE945)},
                     {kCmdTouchDraws, "Fingers draw", glyph(0xE815)},
                     {kCmdReadout, "Readout", glyph(0xE9D9)},
                     {kCmdScreenSize, "Screen size", glyph(0xE7F4)},
                     {kCmdScreenInfo, "Screen info", glyph(0xE946)}}},
        {"Text", {{kCmdFont, "Font", glyph(0xE8D2)},
                  {kCmdFontSize, "Size", glyph(0xE8E9)},
                  {kCmdTextSmaller, "Smaller", glyph(0xE8E7)},
                  {kCmdTextBigger, "Bigger", glyph(0xE8E8)},
                  {kCmdBold, "Bold", glyph(0xE8DD)},
                  {kCmdItalic, "Italic", glyph(0xE8DB)}}},
        {"Help", {{kCmdHelp, "Help", glyph(0xE897)}}},
    };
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
            settings_ = loadSettings();
            ink_.recognizer = &recognizer_;
            const UINT dpi = GetDpiForWindow(hwnd_);
            view_.setDpi(dpi);
            if (!canvas_.init(hwnd_)) {
                MessageBoxW(hwnd_, L"Direct2D could not be started.", kAppName, MB_ICONERROR);
                return -1;
            }
            canvas_.setDpi(static_cast<float>(dpi));
            monitor_ = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            applyDpiSizes();
            ribbon_ = Ribbon(buildRibbonGroups());
            bar_ = ActionBar({{kCmdPieceLineArc, "Line/Arc", glyph(0xE8AB)},
                              {kCmdPieceMerge, "Merge", glyph(0xEA3C)},
                              {kCmdPieceUnconstrain, "Free", glyph(0xE894)},
                              {kCmdPieceDelete, "Delete", glyph(0xE74D)}});
            layoutRibbon();
            view_.setPan({0, ribbon_.height()});  // the page starts below the ribbon
            // Pen and touch arrive as WM_POINTER; the mouse keeps WM_MOUSE*.
            EnableMouseInPointer(FALSE);
            // No press-and-hold rings or tap ripples from Windows: taps and
            // holds are the app's (label taps, slow pen strokes).
            for (FEEDBACK_TYPE f : {FEEDBACK_TOUCH_TAP, FEEDBACK_TOUCH_DOUBLETAP, FEEDBACK_TOUCH_PRESSANDHOLD,
                                    FEEDBACK_TOUCH_RIGHTTAP, FEEDBACK_GESTURE_PRESSANDTAP, FEEDBACK_PEN_TAP,
                                    FEEDBACK_PEN_DOUBLETAP, FEEDBACK_PEN_PRESSANDHOLD, FEEDBACK_PEN_RIGHTTAP}) {
                BOOL off = FALSE;
                SetWindowFeedbackSetting(hwnd_, f, 0, sizeof off, &off);
            }
            SetTimer(hwnd_, kReadoutTimer, 250, nullptr);  // refreshes the rate readout
            updateTitle();
            updateMenu();
            return 0;
        }

        case WM_SIZE:
            canvas_.resize(LOWORD(lp), HIWORD(lp));
            layoutRibbon();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_DISPLAYCHANGE:
        case WM_EXITSIZEMOVE: {
            // Moved to another monitor at the same DPI, or the display changed:
            // its physical size may differ.
            const HMONITOR mon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            if (fullScreen_ && msg == WM_DISPLAYCHANGE) fitFullScreen();  // resolution changed: fill it again
            if (msg == WM_DISPLAYCHANGE || mon != monitor_) {
                monitor_ = mon;
                applyDpiSizes();
                layoutRibbon();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            break;
        }

        case WM_DPICHANGED: {
            // Keep the same document point at the window centre at the new scale.
            const UINT dpi = HIWORD(wp);
            view_.setDpi(dpi);
            canvas_.setDpi(static_cast<float>(dpi));
            applyDpiSizes();
            layoutRibbon();
            canvas_.invalidateCache();
            if (fullScreen_) {
                fitFullScreen();  // full screen stays the whole monitor
                return 0;
            }
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }

        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT cp;
                GetCursorPos(&cp);
                ScreenToClient(hwnd_, &cp);
                if (ribbon_.contains({static_cast<double>(cp.x), static_cast<double>(cp.y)})) {
                    SetCursor(LoadCursor(nullptr, IDC_ARROW));
                    return TRUE;
                }
                SetCursor(LoadCursor(nullptr, ink_.tool() == Tool::Select ? IDC_ARROW : IDC_CROSS));
                return TRUE;
            }
            break;

        case WM_TIMER:
            if (wp == kReadoutTimer) {
                // Handwriting in the Text tool is recognized after a pause.
                if (ink_.tick(input_ ? input_->nowMs() : 0.0)) {
                    afterChange();
                    updateMenu();
                }
                if (showReadout_) InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;

        case WM_APP + 1:  // the text box finished (wParam: 1 keep, 0 cancel)
            closeTextEdit(wp != 0);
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
            if (ribbonPointer(msg, wp, lp)) return 0;
            if (view3d_) {
                if (navPointer(msg, wp, lp)) return 0;
                break;
            }
            if (barPointer(msg, wp, lp) || touchGesture(msg, wp, lp)) return 0;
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
            if (ribbonMouse(msg, wp, lp)) return 0;
            if (view3d_) {
                // Left drag turns the view; right or middle drag moves it (below).
                const POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                if (msg == WM_LBUTTONDOWN) {
                    mouseOrbit_ = true;
                    mouseLast_ = p;
                    SetCapture(hwnd_);
                } else if (msg == WM_LBUTTONUP && mouseOrbit_) {
                    mouseOrbit_ = false;
                    ReleaseCapture();
                } else if (msg == WM_MOUSEMOVE && (mouseOrbit_ || panning_)) {
                    const double dx = p.x - (mouseOrbit_ ? mouseLast_.x : panLast_.x);
                    const double dy = p.y - (mouseOrbit_ ? mouseLast_.y : panLast_.y);
                    if (mouseOrbit_) cam_.orbit(dx, dy);
                    else cam_.pan(dx, dy);
                    mouseLast_ = panLast_ = p;
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return 0;
            }
            if (barMouse(msg, lp)) return 0;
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

        case WM_MOUSELEAVE:
            trackingMouseLeave_ = false;
            if (ribbon_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            if (ribbon_.contains({static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp))}))
                return 0;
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
    if (auto r = ink_.takeTextEditRequest()) openTextEdit(*r);
    if (auto d = ink_.takeDimensionRequest()) enterDimension(*d);
    if (auto c = ink_.takeConstrainRequest()) chooseConstraint(*c);
    if (auto n = ink_.takeMirrorResult()) {
        if (*n > 0) {
            wchar_t s[120];
            std::swprintf(s, 120, L"Mirrored %d piece%s; the copies stay symmetric to the originals.", *n,
                          *n == 1 ? L"" : L"s");
            status_ = s;
        } else {
            status_ = L"Mirror needs a straight line to mirror across (tap a line).";
        }
        canvas_.invalidateCache();
    }
    if (auto r = ink_.takeSymmetricResult()) {
        status_ = *r == InkController::DimensionResult::Ok         ? L""
                  : *r == InkController::DimensionResult::Conflict ? L"Symmetric can't be met with the other constraints."
                                                                   : L"Symmetric needs a line to mirror about (tap a line).";
        canvas_.invalidateCache();
    }
    const unsigned changes = ink_.takeChanges();
    if (changes & kChangeDocument) updateTitle();
    if (changes & kChangeSelection) canvas_.invalidateCache();  // selection colours are in the cache
    if (changes != kChangeNone) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::applyDpiSizes() {
    const double s = view_.dpi() / 96.0;
    renderer_.geometryWidthPx = 2.0 * s;
    // Labels you tap are sized in millimetres on the glass.
    display_ = resolveDisplayMetrics(queryMonitorFacts(hwnd_, static_cast<UINT>(view_.dpi() + 0.5)), settings_);
    const LabelSizes ls = labelSizes(display_.pxPerMm, view_);
    renderer_.labelRadiusPx = std::max(11.0 * s, ls.suggestionRadiusPx);
    renderer_.constraintLabelRadiusPx = std::max(7.7 * s, ls.constraintRadiusPx);
}

double MainWindow::ribbonScale() const {
    // DPI scaling, but buttons never smaller than 9 mm on the glass.
    const double byDpi = view_.dpi() / 96.0;
    const double compactDip = 48.0;
    return std::max(byDpi, 9.0 * display_.pxPerMm / compactDip);
}

void MainWindow::syncInkScale() {
    // Tolerances follow what you see: hand wobble is about the same on screen
    // at any zoom, so in document mm it shrinks as you zoom in.
    const double zoom = view_.zoom();
    ink_.fit.jitterMm = 0.35 / zoom;
    ink_.infer.jitterMm = 0.35 / zoom;
    ink_.tapMaxMm = 1.2 / zoom;
    const LabelSizes ls = labelSizes(display_.pxPerMm, view_);
    ink_.labelRadiusMm = view_.lengthToDocument(renderer_.labelRadiusPx);
    ink_.tapRadiusMm = std::max(ls.tapRadiusDocMm, ink_.labelRadiusMm);
    // Auto join snaps to line ends within 3.5 mm on the glass.
    ink_.cont.snapMm = view_.lengthToDocument(3.5 * display_.pxPerMm);
    renderer_.snapRingPx = std::max(6.0, 1.6 * display_.pxPerMm);
    // Editing: handles are dots ~2 mm across with a ~3.5 mm reach; accepted
    // constraint labels are drawn beside their anchor (see SceneRenderer).
    ink_.handleRadiusMm = view_.lengthToDocument(3.5 * display_.pxPerMm);
    renderer_.handlePx = std::max(4.0, 1.0 * display_.pxPerMm);
    const double clr = renderer_.constraintLabelRadiusPx > 0 ? renderer_.constraintLabelRadiusPx
                                                             : renderer_.labelRadiusPx * 0.7;
    ink_.constraintLabelsShown = renderer_.showConstraints && renderer_.mode != DisplayMode::Ink;
    ink_.constraintLabelOffsetMm = view_.lengthToDocument(clr * 1.6);
    ink_.constraintLabelRadiusMm = view_.lengthToDocument(std::max(clr * 1.3, 4.5 * display_.pxPerMm));
    // Dimension text is about 3 mm high on the glass at any zoom.
    ink_.dimensionTextMm = view_.lengthToDocument(3.0 * display_.pxPerMm);
    if (std::fabs(renderer_.dimensionTextMm - ink_.dimensionTextMm) > 1e-9) {
        renderer_.dimensionTextMm = ink_.dimensionTextMm;
        canvas_.invalidateCache();
    }
    renderer_.paperColor = kPaper;
}

void MainWindow::layoutActionBar() {
    RECT crc;
    GetClientRect(hwnd_, &crc);
    Rect view;
    view.add({0, ribbon_.height()});
    view.add({static_cast<double>(crc.right), static_cast<double>(crc.bottom)});
    const double btnPx = std::max(52.0 * view_.dpi() / 96.0, 11.0 * display_.pxPerMm);
    auto screenRect = [&](const Rect& d) {
        Rect s;
        s.add(view_.toScreen({d.minX, d.minY}));
        s.add(view_.toScreen({d.maxX, d.maxY}));
        return s;
    };
    // Handwriting in the Text tool: Done, then the guesses to pick from.
    if (ink_.writingPending() && !ink_.dragging()) {
        std::vector<RibbonButton> b;
        if (!ink_.writingRecognized()) {
            b.push_back({kCmdTextDone, "Done", glyph(0xE8FB)});
        } else {
            const auto& c = ink_.candidates();
            for (std::size_t i = 0; i < c.size() && i < 5; ++i) b.push_back({kCmdTextCand0 + static_cast<int>(i), c[i], ""});
            if (c.empty()) b.push_back({kCmdTextDone, "Not read", glyph(0xE783)});
            b.push_back({kCmdTextInk, "Keep ink", glyph(0xEDC6)});
        }
        b.push_back({kCmdTextCancel, "Cancel", glyph(0xE711)});
        bar_.setButtons(std::move(b));
        bar_.layout(screenRect(inkBounds(ink_.writing())).inflated(6.0), btnPx, view);
        return;
    }
    // Picking the second piece or point of a dimension: only a way out.
    if (ink_.pickingSecond()) {
        const Primitive* first = doc_.findPrimitive(ink_.selectedPrimitive());
        if (!first && !ink_.selectedPieces().empty()) first = doc_.findPrimitive(ink_.selectedPieces().front());
        if (first) {
            bar_.setButtons({{kCmdDimToCancel, "Cancel", glyph(0xE711)}});
            bar_.layout(screenRect(bounds(*first)).inflated(10.0), btnPx, view);
            return;
        }
    }
    // A selected dimension.
    if (ink_.selectedDimension() && ink_.tool() == Tool::Select && !ink_.dragging()) {
        for (const auto& c : doc_.constraints())
            if (c.id == ink_.selectedDimension()) {
                const DimensionLayout L = layoutDimension(c, doc_.geometry(), ink_.dimensionTextMm);
                Rect r;
                r.add(L.textCentre - Vec2{0.5 * L.textWidth, 0.5 * L.textHeight});
                r.add(L.textCentre + Vec2{0.5 * L.textWidth, 0.5 * L.textHeight});
                std::vector<RibbonButton> b{{kCmdDimEdit, "Edit value", glyph(0xE70F)},
                                            {kCmdDimDriven, "Driven", glyph(0xE72E)}};
                const Primitive* pa = doc_.findPrimitive(c.p1);
                const Primitive* pb = doc_.findPrimitive(c.p2);
                const bool twoPoints = c.type == ConstraintType::PairDistance && pa && pb &&
                                       !(pa->kind == PrimitiveKind::Line && c.r1 == PointRef::Whole) &&
                                       !(pb->kind == PrimitiveKind::Line && c.r2 == PointRef::Whole);
                if (twoPoints) b.push_back({kCmdDimAxis, "Axis", glyph(0xE7AD)});
                if (c.type == ConstraintType::Angle) b.push_back({kCmdDimFlip, "Flip", glyph(0xE8AB)});
                b.push_back({kCmdDimDelete, "Delete", glyph(0xE74D)});
                bar_.setButtons(std::move(b));
                bar_.layout(screenRect(r).inflated(8.0), btnPx, view);
                return;
            }
    }
    // A selected text.
    if (const auto texts = ink_.selectedTexts(); texts.size() > 1 && ink_.tool() == Tool::Select && !ink_.dragging()) {
        Rect r;
        for (TextId id : texts)
            if (const TextItem* t = doc_.findText(id)) r.addRect(ink_.textBox(*t));
        bar_.setButtons({{kCmdFont, "Font", glyph(0xE8D2)},
                         {kCmdFontSize, "Size", glyph(0xE8E9)},
                         {kCmdBold, "Bold", glyph(0xE8DD)},
                         {kCmdItalic, "Italic", glyph(0xE8DB)}});
        bar_.layout(screenRect(r).inflated(6.0), btnPx, view);
        return;
    }
    if (const TextItem* t = doc_.findText(ink_.selectedText()); t && ink_.tool() == Tool::Select && !ink_.dragging()) {
        bar_.setButtons({{kCmdTextEdit, "Edit", glyph(0xE70F)},
                         {kCmdFont, "Font", glyph(0xE8D2)},
                         {kCmdFontSize, "Size", glyph(0xE8E9)},
                         {kCmdTextToInk, "To ink", glyph(0xEDC6)},
                         {kCmdTextDelete, "Delete", glyph(0xE74D)}});
        bar_.layout(screenRect(ink_.textBox(*t)).inflated(6.0), btnPx, view);
        return;
    }
    // Strokes picked with the lasso (and no pieces): they can become text.
    if (ink_.tool() == Tool::Select && !ink_.selection().empty() && ink_.selectedPieces().empty() &&
        !ink_.selectedPrimitive() && !ink_.dragging()) {
        Rect r;
        for (const auto& s : doc_.strokes())
            if (ink_.isSelected(s.id)) r.addRect(s.bounds());
        bar_.setButtons({{kCmdStrokesToText, "To text", glyph(0xE8D2)}, {kCmdCleanUp, "Clean up", glyph(0xEB3C)}});
        bar_.layout(screenRect(r).inflated(6.0), btnPx, view);
        return;
    }
    const Primitive* p = doc_.findPrimitive(ink_.selectedPrimitive());
    const bool group = ink_.selectedPieces().size() >= 2;
    if ((!p && !group) || ink_.tool() != Tool::Select || ink_.dragging() || renderer_.mode == DisplayMode::Ink) {
        bar_.hide();
        return;
    }
    Rect b;
    if (group) {
        bar_.setButtons({{kCmdPieceToSpline, "One spline", glyph(0xE76F)},
                         {kCmdMirror, "Mirror", glyph(0xE7AD)},
                         {kCmdPieceConstruction, "Construction", glyph(0xE7FD)}});
        for (PrimitiveId id : ink_.selectedPieces())
            if (const Primitive* q = doc_.findPrimitive(id)) b.addRect(bounds(*q));
    } else {
        // The shape button says what a tap will make it.
        const std::string next = std::string("To ") + shapeName(ink_.nextShapeOfSelected());
        std::vector<RibbonButton> buttons{{kCmdPieceLineArc, next, glyph(0xE8AB)}};
        if (ink_.canDimensionSelected()) buttons.push_back({kCmdDimension, "Dimension", glyph(0xED5E)});
        if (ink_.canStartPairDimension()) buttons.push_back({kCmdDimTo, "Dim to", glyph(0xE72A)});
        if (ink_.canStartConstrain()) buttons.push_back({kCmdConstrain, "Constrain", glyph(0xE71B)});
        buttons.push_back({kCmdMirror, "Mirror", glyph(0xE7AD)});
        buttons.push_back({kCmdPieceConstruction, "Construction", glyph(0xE7FD)});
        if (p->kind == PrimitiveKind::Spline) {
            buttons.push_back({kCmdPointAdd, "Add point", glyph(0xE710)});
            buttons.push_back({kCmdPointDelete, "Del point", glyph(0xE738)});
        }
        buttons.push_back({kCmdPieceMerge, "Merge", glyph(0xEA3C)});
        buttons.push_back({kCmdPieceUnconstrain, "Free", glyph(0xE894)});
        buttons.push_back({kCmdPieceDelete, "Delete", glyph(0xE74D)});
        bar_.setButtons(std::move(buttons));
        b = bounds(*p);
    }
    Rect anchor;
    anchor.add(view_.toScreen({b.minX, b.minY}));
    anchor.add(view_.toScreen({b.maxX, b.maxY}));
    RECT rc;
    GetClientRect(hwnd_, &rc);
    Rect viewport;
    viewport.add({0, ribbon_.height()});
    viewport.add({static_cast<double>(rc.right), static_cast<double>(rc.bottom)});
    const double buttonPx = std::max(52.0 * view_.dpi() / 96.0, 11.0 * display_.pxPerMm);
    bar_.layout(anchor.inflated(renderer_.handlePx * 2.0), buttonPx, viewport);
}

bool MainWindow::barPointer(UINT msg, WPARAM wp, LPARAM lp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    switch (msg) {
        case WM_POINTERDOWN: {
            const Vec2 p = clientPoint(lp);
            if (!bar_.contains(p)) return false;
            barPointerId_ = id;
            bar_.press(p);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        }
        case WM_POINTERUPDATE:
            if (id == barPointerId_) return true;
            return !IS_POINTER_INCONTACT_WPARAM(wp) && bar_.contains(clientPoint(lp));  // a pen hovering over it
        case WM_POINTERUP: {
            if (id != barPointerId_) return false;
            barPointerId_ = kNoPointer;
            const auto cmd = bar_.release(clientPoint(lp), [this](int c) { return commandState(c); });
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (cmd) onCommand(*cmd);
            return true;
        }
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED:
            if (id != barPointerId_) return false;
            barPointerId_ = kNoPointer;
            bar_.cancelPress();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        default:
            return false;
    }
}

bool MainWindow::barMouse(UINT msg, LPARAM lp) {
    const Vec2 p{static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp))};
    switch (msg) {
        case WM_LBUTTONDOWN:
            if (!bar_.contains(p)) return false;
            barMouseDown_ = true;
            bar_.press(p);
            SetCapture(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        case WM_LBUTTONUP: {
            if (!barMouseDown_) return false;
            barMouseDown_ = false;
            ReleaseCapture();
            const auto cmd = bar_.release(p, [this](int c) { return commandState(c); });
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (cmd) onCommand(*cmd);
            return true;
        }
        case WM_MOUSEMOVE:
            return barMouseDown_;
        default:
            return false;
    }
}

void MainWindow::onMouseWheel(WPARAM wp, LPARAM lp, bool horizontal) {
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    if (view3d_) {
        // The wheel zooms the 3D view about the pointer.
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd_, &p);
        if (!horizontal) {
            sync3dViewport();
            cam_.zoomAbout({static_cast<double>(p.x), static_cast<double>(p.y)},
                           std::pow(1.1, delta / static_cast<double>(WHEEL_DELTA)));
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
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

    syncInkScale();
    if (!canvas_.cacheValid() && canvas_.beginCache()) {
        renderer_.drawDocument(canvas_, doc_, view_, screen, ink_.selection());
        canvas_.endCache();
    }
    if (view3d_ && canvas_.beginFrame(kPaper)) {
        // The 3D view: the solids, a ground grid and an axis triad; the ribbon on top.
        sync3dViewport();
        canvas_.fillRect(screen, kPaper);
        drawGround(canvas_, cam_, 200.0, 10.0);
        drawSolids(canvas_, doc_.solids(), cam_);
        const double s = view_.dpi() / 96.0;
        drawAxisTriad(canvas_, cam_, {50.0 * s, rc.bottom - 50.0 * s}, 34.0 * s);
        if (doc_.solids().empty()) {
            canvas_.drawText(L"3D view: no solids yet. Test solid (3D group) adds one to look at; drag to turn, "
                             L"two fingers or right-drag to move, pinch or the wheel to zoom.",
                             10.f * static_cast<float>(s), static_cast<float>(ribbon_.height()) + 8.f * static_cast<float>(s),
                             900.f * static_cast<float>(s), kText);
        } else if (showReadout_) {
            wchar_t line[200];
            std::swprintf(line, 200, L"3D view   %zu solid%s   %s   %.2f px/mm   F3 back to the sketch",
                          doc_.solids().size(), doc_.solids().size() == 1 ? L"" : L"s",
                          cam_.perspective ? L"perspective" : L"orthographic (true size)", cam_.scale);
            canvas_.drawText(line, 10.f * static_cast<float>(s), static_cast<float>(ribbon_.height()) + 8.f * static_cast<float>(s),
                             900.f * static_cast<float>(s), kText);
        }
        bar_.hide();
        ribbon_.draw(canvas_, [this](int id) { return commandState(id); });
        canvas_.endFrame();
    } else if (canvas_.beginFrame(kPaper)) {
        if (const Stroke* s = ink_.activeStroke()) renderer_.drawStroke(canvas_, *s, view_);
        renderer_.drawLasso(canvas_, ink_.lasso(), view_);
        // Handwriting waiting to be read as text, and a selected text's box.
        for (const auto& s : ink_.writing()) renderer_.drawStroke(canvas_, s, view_, Color{0.1f, 0.25f, 0.7f, 1.f});
        for (const auto& c : doc_.constraints())
            if (c.id == ink_.selectedDimension()) {  // the selected dimension's text
                const DimensionLayout L = layoutDimension(c, doc_.geometry(), ink_.dimensionTextMm);
                const Vec2 h{0.5 * L.textWidth + 0.8, 0.5 * L.textHeight + 0.8};
                std::vector<Vec2> box{view_.toScreen(L.textCentre - h), view_.toScreen({L.textCentre.x + h.x, L.textCentre.y - h.y}),
                                      view_.toScreen(L.textCentre + h), view_.toScreen({L.textCentre.x - h.x, L.textCentre.y + h.y})};
                canvas_.strokeDashedPolyline(box, renderer_.selectionColor, 1.5, true);
            }
        if (const TextItem* t = doc_.findText(ink_.selectedText())) {
            const Rect b = ink_.textBox(*t).inflated(0.8);
            std::vector<Vec2> box{view_.toScreen({b.minX, b.minY}), view_.toScreen({b.maxX, b.minY}),
                                  view_.toScreen({b.maxX, b.maxY}), view_.toScreen({b.minX, b.maxY})};
            canvas_.strokeDashedPolyline(box, renderer_.selectionColor, 1.5, true);
        }
        if (!ink_.suggestions3d().empty()) renderer_.drawSuggestions3D(canvas_, ink_.suggestions3d(), view_);
        if (!ink_.suggestions().empty()) {
            // What Enter would give, as a lighter dashed line, under the labels.
            const auto& preview = ink_.preview();
            if (preview.solve.converged) renderer_.drawPreview(canvas_, preview.geometry, view_);
            renderer_.drawSuggestions(canvas_, doc_, ink_.suggestions(), ink_.suggestionLabels(), view_);
        }
        renderer_.drawSnapTargets(canvas_, ink_.snapTargets(), view_);
        if (renderer_.mode != DisplayMode::Ink) {
            if (const Primitive* sel = doc_.findPrimitive(ink_.selectedPrimitive()))
                renderer_.drawSelectedPrimitive(canvas_, *sel, view_);
            for (PrimitiveId pid : ink_.selectedPieces())
                if (const Primitive* q = doc_.findPrimitive(pid)) renderer_.drawSelectedPrimitive(canvas_, *q, view_);
            renderer_.drawHandles(canvas_, ink_.handles(), ink_.selectedPrimitive(), view_, ink_.activeControl());
            if (auto s = ink_.dragSnap()) renderer_.drawSnap(canvas_, *s, view_);
        }
        if (auto c = ink_.eraserCursor()) renderer_.drawEraserCursor(canvas_, *c, ink_.eraserRadiusMm, view_);
        if (showReadout_) {
            const float scale = static_cast<float>(view_.dpi() / 96.0);
            canvas_.drawText(readoutText(), 10.f * scale, static_cast<float>(ribbon_.height()) + 8.f * scale,
                             900.f * scale, kText);
        }
        layoutActionBar();
        bar_.draw(canvas_, [this](int id) { return commandState(id); });
        ribbon_.draw(canvas_, [this](int id) { return commandState(id); });
        canvas_.endFrame();
    }
    EndPaint(hwnd_, &ps);
}

std::wstring MainWindow::screenText() const {
    const ScreenMetrics& sc = display_.screen;
    const MonitorFacts& mf = display_.monitor;
    wchar_t line[400];
    std::swprintf(line, 400, L"Screen %.0f x %.0f mm (%.1f\"), %d x %d px, %.2f px/mm, source: %hs   [%ls]",
                  sc.widthMm, sc.heightMm, diagonalInches({sc.widthMm, sc.heightMm}), mf.widthPx, mf.heightPx,
                  sc.pxPerMm, screenSourceName(sc.source), mf.name.c_str());
    std::wstring t = line;
    if (mf.displaysOnOutput > 1)
        t += L"   (duplicated on " + std::to_wstring(mf.displaysOnOutput) + L" displays)";
    if (!sc.note.empty()) t += L"\n" + widenUtf8(sc.note);
    if (sc.source != ScreenSource::Edid && !mf.edidNote.empty()) t += L"\nNo EDID size: " + mf.edidNote + L".";
    if (sc.source == ScreenSource::RemoteDpi || sc.source == ScreenSource::DpiFallback)
        t += L"\nTouch sizes may be off: Options > Screen size sets the real size.";
    return t;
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
    std::size_t accepted = 0;
    for (const auto& sg : ink_.suggestions()) accepted += sg.accepted ? 1 : 0;
    wchar_t line3[256];
    std::swprintf(line3, 256, L"%ls tool   %zu selected   %zu lines/arcs/circles   %zu constraints",
                  ink_.tool() == Tool::Draw ? L"Draw" : ink_.tool() == Tool::Select ? L"Select" : ink_.tool() == Tool::Text ? L"Text" : L"Erase",
                  ink_.selection().size(),
                  doc_.geometry().size(), doc_.constraints().size());
    std::wstring text = std::wstring(line1) + L"\n" + line2 + L"\n" + line3 + L"\n" + screenText();
    if (!ink_.suggestions().empty()) {
        wchar_t hint[200];
        std::swprintf(hint, 200, L"\n%zu suggestions (%zu on): tap a label to switch it, Enter accepts, Esc rejects all",
                      ink_.suggestions().size(), accepted);
        text += hint;
        const auto& preview = ink_.preview();
        if (!preview.geometry.empty())
            text += preview.solve.converged ? L"\nDashed: how it will look after Enter."
                                            : L"\nNo preview: the switched-on suggestions can't all be met together (some may conflict).";
    } else if (!status_.empty()) {
        text += L"\n" + status_;
    }
    if (ink_.tool() == Tool::Select)
        text += ink_.selectedPrimitive()
                    ? L"\nPiece selected: drag its dots to reshape; tap it again (or the bar's first button) for the next shape: line, arc, spline, none. Bar: Merge, Free (remove its constraints, keep joins), Delete."
                    : !ink_.selectedPieces().empty()
                        ? L"\nPieces selected: \"One spline\" (P) joins a chain of them into one spline."
                        : L"\nSelect: drag a dot at a line end to reshape (the shape follows); tap a piece to select it; lasso pieces to join them into a spline; tap a constraint label (K) to delete it.";
    return text +
           L"\nC cleans up ink into geometry.  S selects (lasso or tap), D draws, E erases (or the pen's eraser end; mouse: Shift+drag).  "
           L"One finger pans, two fingers zoom (unless fingers draw).  Right-drag pans, Ctrl+wheel zooms.  F2 hides this.";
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
            view_.setPan({0, ribbon_.height()});
            canvas_.invalidateCache();
            break;
        case kCmdZoomIn: zoomBy(1.25); break;
        case kCmdZoomOut: zoomBy(1.0 / 1.25); break;
        case kCmdThinner: ink_.style.widthMm = std::max(0.1, ink_.style.widthMm / 1.25); break;
        case kCmdThicker: ink_.style.widthMm = std::min(10.0, ink_.style.widthMm * 1.25); break;
        case kCmdTouchDraws: ink_.touchDraws = !ink_.touchDraws; break;
        case kCmdScreenSize: screenSizeDialog(); break;
        case kCmdAutoJoin: ink_.autoJoin = !ink_.autoJoin; break;
        case kCmdSnap: ink_.snapDrag = !ink_.snapDrag; break;
        case kCmdPointDelete:
            status_ = ink_.deleteControlPoint() ? L"Deleted the control point; the curve was smoothed with one fewer."
                                                : L"Tap one of the spline's inner control points first (it needs at least 4).";
            break;
        case kCmdPointAdd:
            if (ink_.addControlPoint()) status_ = L"Added a control point (the shape is kept).";
            break;
        case kCmdFullScreen: toggleFullScreen(); break;
        case kCmdViewSketch: setView3d(false); break;
        case kCmdView3D: setView3d(true); break;
        case kCmdFit3D:
            if (!view3d_) setView3d(true);
            fit3d();
            break;
        case kCmdViewIso:
        case kCmdViewFront:
        case kCmdViewTop:
        case kCmdViewRight:
            if (!view3d_) setView3d(true);
            cam_.setView(id == kCmdViewIso     ? Camera3D::StandardView::Iso
                         : id == kCmdViewFront ? Camera3D::StandardView::Front
                         : id == kCmdViewTop   ? Camera3D::StandardView::Top
                                               : Camera3D::StandardView::Right);
            fit3d();
            break;
        case kCmdPerspective:
            cam_.perspective = !cam_.perspective;
            fit3d();
            break;
        case kCmdTestSolid: addTestSolid(); break;
        case kCmdCleanUp3D: {
            if (view3d_) setView3d(false);
            syncInkScale();
            const int n = ink_.cleanUp3D();
            if (n == 0) {
                status_ = L"No 3D objects found. Draw boxes, extruded shapes or cylinders in isometric or oblique view "
                          L"(verticals upright), visible edges only.";
            } else {
                std::wstring names;
                for (const auto& sg : ink_.suggestions3d()) {
                    if (!names.empty()) names += L", ";
                    names += widenUtf8(sg.body.name());
                }
                status_ = std::to_wstring(n) + L" found (" + names +
                          L"). Tap a 3D label to switch it (oblique: then half depth), Enter adds them, Esc drops them.";
            }
            break;
        }
        case kCmdScreenInfo:
            applyDpiSizes();  // fresh facts, in case monitors changed
            showScreenInfo(hwnd_, screenInfoReport(hwnd_, display_, settings_));
            break;
        case kCmdShowInk: setDisplay(DisplayMode::Ink); break;
        case kCmdShowBoth: setDisplay(DisplayMode::InkAndGeometry); break;
        case kCmdShowGeometry: setDisplay(DisplayMode::Geometry); break;
        case kCmdCycleView:
            setDisplay(renderer_.mode == DisplayMode::Ink ? DisplayMode::InkAndGeometry
                       : renderer_.mode == DisplayMode::InkAndGeometry ? DisplayMode::Geometry
                                                                        : DisplayMode::Ink);
            break;
        case kCmdShowConstraints:
            renderer_.showConstraints = !renderer_.showConstraints;
            canvas_.invalidateCache();
            break;
        case kCmdToolDraw:
            ink_.setTool(Tool::Draw);
            break;
        case kCmdToolSelect:
            ink_.setTool(Tool::Select);
            break;
        case kCmdToolErase:
            ink_.setTool(Tool::Erase);
            break;
        case kCmdSelectAll:
            ink_.selectAll();
            break;
        case kCmdCleanUp: {
            syncInkScale();
            const int made = ink_.cleanUp();
            if (renderer_.mode == DisplayMode::Ink) setDisplay(DisplayMode::InkAndGeometry);
            if (made > 0) {
                wchar_t s[120];
                std::swprintf(s, 120, L"Cleaned up into %d lines, arcs and circles.", made);
                status_ = s;
            } else {
                status_ = L"Nothing new to clean up. Select strokes (S) to fit them again.";
            }
            break;
        }
        case kCmdToolText:
            ink_.setTool(Tool::Text);
            status_ = L"Text: write with the pen (read after a 1 s pause, or tap Done), or tap an empty spot to type.";
            break;
        case kCmdTextDone:
            ink_.recognizeWriting();
            if (ink_.candidates().empty()) status_ = L"Couldn't read that. Keep it as ink, or cancel and write it again.";
            break;
        case kCmdTextCand0:
        case kCmdTextCand1:
        case kCmdTextCand2:
        case kCmdTextCand3:
        case kCmdTextCand4:
            if (ink_.acceptWriting(static_cast<std::size_t>(id - kCmdTextCand0))) status_ = L"Text added (To ink brings the handwriting back).";
            break;
        case kCmdTextInk: ink_.writingToInk(); break;
        case kCmdTextCancel: ink_.cancelWriting(); break;
        case kCmdTextEdit:
            if (const TextItem* t = doc_.findText(ink_.selectedText()))
                openTextEdit({ink_.textAnchor(*t), t->id});
            break;
        case kCmdTextToInk:
            if (!ink_.textToInk(ink_.selectedText())) status_ = L"That text was typed: there is no handwriting to go back to.";
            break;
        case kCmdTextDelete: ink_.deleteText(ink_.selectedText()); break;
        case kCmdDimension:
        case kCmdDimEdit:
            if (ink_.canDimensionSelected()) ink_.requestDimension();
            else status_ = L"Select a line (for its length) or an arc or circle (for its radius) first.";
            break;
        case kCmdDimDriven:
            ink_.toggleDimensionDriven(ink_.selectedDimension());
            break;
        case kCmdDimDelete: ink_.deleteDimension(ink_.selectedDimension()); break;
        case kCmdDimTo:
            if (ink_.canStartPairDimension()) {
                ink_.startPairDimension();
                status_ = L"Dimension to: tap the second piece or point (an end, middle or centre). Esc cancels.";
            } else {
                status_ = L"Select a piece first (or tap one of its ends, middle or centre), then Dim to.";
            }
            break;
        case kCmdDimToCancel:
            ink_.cancelPairDimension();
            status_.clear();
            break;
        case kCmdDimAxis: ink_.cycleDimensionAxis(ink_.selectedDimension()); break;
        case kCmdConstrain:
            if (ink_.canStartConstrain()) {
                ink_.startConstrain();
                status_ = L"Constrain: tap the second piece or point (an end, middle or centre), or the same line "
                          L"again for horizontal / vertical. Esc cancels.";
            } else {
                status_ = L"Select a piece first (or tap one of its ends, middle or centre), then Constrain.";
            }
            break;
        case kCmdConstruction: ink_.constructionMode = !ink_.constructionMode; break;
        case kCmdMirror:
            if (ink_.canStartMirror()) {
                ink_.startMirror();
                status_ = L"Mirror: tap the line to mirror across (usually a construction line). Esc cancels.";
            } else {
                status_ = L"Select the pieces to mirror first (tap one, or lasso several), then Mirror.";
            }
            break;
        case kCmdPieceConstruction:
            if (!ink_.toggleConstructionSelected()) status_ = L"Select a piece first.";
            canvas_.invalidateCache();
            break;
        case kCmdSuggest: {
            const int n = ink_.suggestNow();
            wchar_t s[120];
            if (n == 0) std::swprintf(s, 120, L"No constraints to suggest.");
            else std::swprintf(s, 120, L"%d suggested: tap a label to switch it, Enter accepts, Esc rejects.", n);
            status_ = s;
            break;
        }
        case kCmdAutoSuggest: ink_.suggestAfterEdits = !ink_.suggestAfterEdits; break;
        case kCmdDimFlip: ink_.flipDimensionAngle(ink_.selectedDimension()); break;
        case kCmdStrokesToText:
            status_ = ink_.lassoToText() ? L"Pick what it says, or keep it as ink."
                                         : L"Lasso some strokes (not ones already cleaned up) first.";
            break;
        case kCmdHandwritingTest: handwritingTest(); break;
        case kCmdHelp: openHelp(); break;
        case kCmdFont: pickFont(); break;
        case kCmdFontSize: pickTextSize(); break;
        case kCmdTextBigger: {
            TextStyleChange c;
            c.scale = 1.25;
            changeTextStyle(c);
            break;
        }
        case kCmdTextSmaller: {
            TextStyleChange c;
            c.scale = 0.8;
            changeTextStyle(c);
            break;
        }
        case kCmdBold: {
            TextStyleChange c;
            c.bold = !ink_.currentTextStyle().bold;
            changeTextStyle(c);
            break;
        }
        case kCmdItalic: {
            TextStyleChange c;
            c.italic = !ink_.currentTextStyle().italic;
            changeTextStyle(c);
            break;
        }
        case kCmdAbout:
            MessageBoxW(hwnd_,
                        L"PenSketch\n\nSketch mechanical designs with a pen, then carry them into Alibre Design.\n"
                        L"Source and user guide: https://github.com/ftkalcevic/pensketch\n\nF1 opens the user guide.",
                        L"About PenSketch", MB_ICONINFORMATION);
            break;
        case kCmdAccept:
            if (ink_.writingPending()) {  // Enter takes the best guess (reading it first if need be)
                if (!ink_.writingRecognized()) ink_.recognizeWriting();
                ink_.acceptWriting(0);
                break;
            }
            if (!ink_.suggestions3d().empty() && ink_.suggestions().empty()) {
                const int n = ink_.acceptSuggestions();
                status_ = n == 0 ? L"No 3D suggestions were switched on." : L"Solids added: F3 goes back to the page.";
                if (ink_.takeAccepted3D()) {
                    setView3d(true);
                    fit3d();
                }
            } else if (!ink_.suggestions().empty()) {
                const int n = ink_.acceptSuggestions();
                status_ = n == 0 ? L"No suggestions were switched on."
                          : ink_.lastSolve().converged
                              ? L"Constraints added and the geometry tidied."
                              : L"Constraints added, but they could not all be met: some may conflict (Ctrl+Z undoes).";
            }
            break;
        case kCmdRejectAll:
            ink_.dismissSuggestions();
            break;
        case kCmdPieceLineArc:
        case kCmdShapeLine:
        case kCmdShapeArc:
        case kCmdShapeSpline:
        case kCmdShapeNone: {
            ShapeKind k = ink_.nextShapeOfSelected();
            if (id == kCmdShapeArc) k = ShapeKind::Arc;
            if (id == kCmdShapeSpline) k = ShapeKind::Spline;
            if (id == kCmdShapeNone) k = ShapeKind::None;
            if (id == kCmdShapeLine) {
                const Primitive* sel = doc_.findPrimitive(ink_.selectedPrimitive());
                k = sel && !sel->hasEnds() ? ShapeKind::Circle : ShapeKind::Line;
            }
            const bool ok = ink_.setSelectedShape(k);
            status_ = !ok ? L"That shape doesn't fit this piece."
                      : k == ShapeKind::None ? L"Back to ink: the fit was taken away (Clean up fits it again)."
                                             : std::wstring(L"Changed to: ") + widen(shapeName(k)) + L".";
            break;
        }
        case kCmdPieceToSpline:
            status_ = ink_.convertSelectedToSpline() ? L"Joined into one spline."
                                                     : L"Lasso two or more pieces joined end to end first.";
            break;
        case kCmdPieceMerge:
            status_ = ink_.mergeSelected() ? L"Merged with its neighbour."
                                           : L"Nothing to merge: it needs a neighbour in line (or on the same circle).";
            break;
        case kCmdPieceUnconstrain: {
            const int n = ink_.removeSelectedConstraints();
            wchar_t s[80];
            std::swprintf(s, 80, L"Removed %d constraints (joins kept).", n);
            status_ = s;
            break;
        }
        case kCmdPieceDelete:
            // With a spline's control point picked, Del deletes that point.
            if (ink_.selectedText()) {
                ink_.deleteText(ink_.selectedText());
            } else if (ink_.canDeleteControlPoint()) {
                ink_.deleteControlPoint();
                status_ = L"Deleted the control point; the curve was smoothed with one fewer.";
            } else if (ink_.deleteSelectedPrimitive()) {
                status_ = L"Deleted the piece (Ctrl+Z brings it back).";
            }
            break;
        case kCmdEscape:
            if (ink_.pickingSecond()) {
                ink_.cancelPairDimension();
                status_.clear();
            } else if (ink_.writingPending()) ink_.cancelWriting();
            else if (!ink_.suggestions().empty() || !ink_.suggestions3d().empty()) ink_.dismissSuggestions();
            else if (!ink_.selection().empty() || ink_.selectedPrimitive()) ink_.clearSelection();
            else ink_.setTool(Tool::Draw);
            break;
    }
    afterChange();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::openTextEdit(const InkController::TextEditRequest& r) {
    if (textEdit_) closeTextEdit(true);
    textEditFor_ = r;
    const TextItem* existing = r.edit ? doc_.findText(r.edit) : nullptr;
    const double heightMm = existing ? existing->heightMm : ink_.textStyle.heightMm;
    const double hPx = std::max(18.0, view_.lengthToScreen(heightMm));
    const Vec2 at = view_.toScreen(r.at);
    const double s = view_.dpi() / 96.0;
    if (textEditFont_) DeleteObject(textEditFont_);
    textEditFont_ = CreateFontW(-static_cast<int>(hPx * 0.78), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    textEdit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                static_cast<int>(at.x) - 3, static_cast<int>(at.y) - 3,
                                static_cast<int>(std::max(320.0 * s, hPx * 14)), static_cast<int>(hPx + 10), hwnd_,
                                nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!textEdit_) return;
    SendMessageW(textEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(textEditFont_), TRUE);
    styleTextEdit();
    if (existing) {
        SetWindowTextW(textEdit_, widenUtf8(existing->text).c_str());
        SendMessageW(textEdit_, EM_SETSEL, 0, -1);
    }
    SetWindowSubclass(textEdit_, &MainWindow::textEditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    SetFocus(textEdit_);
    showTouchKeyboard(hwnd_);  // the on-screen keyboard (Windows 11 may show it by itself for pen and touch)
    status_ = L"Type the text: Enter keeps it, Esc cancels.";
    InvalidateRect(hwnd_, nullptr, FALSE);
}

LRESULT CALLBACK MainWindow::textEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    auto* self = reinterpret_cast<MainWindow*>(ref);
    switch (msg) {
        case WM_KEYDOWN:
            if (wp == VK_RETURN || wp == VK_ESCAPE) {
                PostMessageW(self->hwnd_, WM_APP + 1, wp == VK_RETURN ? 1 : 0, 0);
                return 0;
            }
            break;
        case WM_CHAR:
            if (wp == L'\r' || wp == 27) return 0;  // no beep
            break;
        case WM_KILLFOCUS:
            if (!self->keepTextEditOpen_) PostMessageW(self->hwnd_, WM_APP + 1, 1, 0);  // tapping elsewhere keeps it
            break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

void MainWindow::closeTextEdit(bool commit) {
    if (!textEdit_) return;
    HWND e = textEdit_;
    textEdit_ = nullptr;  // first: destroying it sends a kill-focus that comes back here
    const int n = GetWindowTextLengthW(e);
    std::wstring w(static_cast<std::size_t>(n) + 1, L'\0');
    GetWindowTextW(e, w.data(), n + 1);
    w.resize(static_cast<std::size_t>(n));
    RemoveWindowSubclass(e, &MainWindow::textEditProc, 1);
    DestroyWindow(e);
    SetFocus(hwnd_);
    if (commit) {
        const std::string text = narrowUtf8(w);
        if (textEditFor_.edit) ink_.setTextString(textEditFor_.edit, text);
        else if (!text.empty()) ink_.addText(textEditFor_.at, text);
    }
    status_.clear();
    afterChange();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::openHelp() {
    // The copy next to the program (the build puts it there), else the one in
    // the source tree above it, else the online copy.
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::filesystem::path dir = std::filesystem::path(exe).parent_path();
    std::filesystem::path found;
    std::error_code ec;
    if (std::filesystem::exists(dir / L"help" / L"help.html", ec)) found = dir / L"help" / L"help.html";
    for (std::filesystem::path d = dir; found.empty() && !d.empty() && d != d.root_path(); d = d.parent_path())
        if (std::filesystem::exists(d / L"docs" / L"help.html", ec)) found = d / L"docs" / L"help.html";
    const std::wstring target = found.empty() ? std::wstring(kHelpUrl) : found.wstring();
    const auto r = reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (r <= 32) {
        const std::wstring msg = L"Couldn't open the user guide:\n" + target;
        MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_ICONWARNING);
    }
}

void MainWindow::handwritingTest() {
    // The selected strokes, or the handwriting being written, or every stroke not cleaned up.
    std::vector<Stroke> strokes = ink_.writing();
    if (strokes.empty())
        for (const auto& s : doc_.strokes())
            if (ink_.isSelected(s.id)) strokes.push_back(s);
    if (strokes.empty())
        for (const auto& s : doc_.strokes())
            if (!doc_.isConverted(s.id)) strokes.push_back(s);
    if (strokes.empty()) {
        MessageBoxW(hwnd_, L"Write something first (Text tool, or lasso some strokes).", kAppName, MB_ICONINFORMATION);
        return;
    }
    showScreenInfo(hwnd_, recognizerTrialReport(strokes));
}

void MainWindow::screenSizeDialog() {
    ink_.cancel();
    const std::string key = display_.monitor.settingsKey();
    ScreenSizeDialogInput in;
    in.monitorName = display_.monitor.name;
    in.monitorKey = widenUtf8(key);
    in.widthPx = display_.monitor.widthPx;
    in.heightPx = display_.monitor.heightPx;
    in.remoteSession = display_.monitor.remoteSession;
    in.current = display_.screen;
    if (auto it = settings_.screens.find(key); it != settings_.screens.end()) in.saved = it->second;

    ScreenOverride chosen;
    const ScreenSizeChoice c = showScreenSizeDialog(hwnd_, in, chosen);
    if (c == ScreenSizeChoice::Cancel) return;
    if (c == ScreenSizeChoice::Set) settings_.screens[key] = chosen;
    else settings_.screens.erase(key);
    if (!saveSettings(settings_)) {
        const std::wstring msg = L"The screen size could not be saved to " + settingsPath().wstring() +
                                 L". It is used until PenSketch closes.";
        MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_ICONWARNING);
    }
    applyDpiSizes();
    layoutRibbon();
    canvas_.invalidateCache();
}

void MainWindow::changeTextStyle(const TextStyleChange& c) {
    // While typing in the text box, the controls change what it edits (or
    // the style for new text); otherwise the selected text, or new text.
    if (textEdit_ && textEditFor_.edit) {
        ink_.setTextStyle(textEditFor_.edit, c);
    } else if (textEdit_) {
        ink_.clearSelection();
        ink_.applyTextStyle(c);
    } else {
        const bool changed = ink_.applyTextStyle(c);
        if (!changed && ink_.selectedTexts().empty()) {
            const TextStyle s = ink_.currentTextStyle();
            wchar_t buf[200];
            std::swprintf(buf, 200, L"New text: %ls, %.1f mm%ls%ls.", widenUtf8(s.font).c_str(), s.heightMm,
                          s.bold ? L", bold" : L"", s.italic ? L", italic" : L"");
            status_ = buf;
        }
    }
    styleTextEdit();
    canvas_.invalidateCache();
}

void MainWindow::pickFont() {
    const std::vector<std::wstring> fonts = installedFonts();
    const std::wstring current = widenUtf8(ink_.currentTextStyle().font);
    std::vector<PickItem> items;
    std::size_t at = 0;
    for (std::size_t i = 0; i < fonts.size(); ++i) {
        items.push_back({fonts[i], fonts[i]});
        if (fonts[i] == current) at = i;
    }
    keepTextEditOpen_ = true;
    const auto pick = showListPicker(hwnd_, L"Font", items, at, std::max(44.0, 9.0 * display_.pxPerMm));
    keepTextEditOpen_ = false;
    if (textEdit_) SetFocus(textEdit_);
    if (!pick) return;
    TextStyleChange c;
    c.font = narrowUtf8(fonts[*pick]);
    changeTextStyle(c);
}

void MainWindow::pickTextSize() {
    std::vector<PickItem> items;
    std::vector<double> sizes;
    const double cur = ink_.currentTextStyle().heightMm;
    std::size_t at = 0;
    for (double mm : kTextSizesMm) {
        wchar_t buf[60];
        std::swprintf(buf, 60, L"%.1f mm   (%.0f pt)", mm, pointsFromTextHeight(mm));
        if (std::fabs(mm - cur) < 0.05) at = sizes.size();
        items.push_back({buf, L""});
        sizes.push_back(mm);
    }
    keepTextEditOpen_ = true;
    const auto pick = showListPicker(hwnd_, L"Text height", items, at, std::max(44.0, 9.0 * display_.pxPerMm));
    keepTextEditOpen_ = false;
    if (textEdit_) SetFocus(textEdit_);
    if (!pick) return;
    TextStyleChange c;
    c.heightMm = sizes[*pick];
    changeTextStyle(c);
}

void MainWindow::updateTextControls() {
    const TextStyle s = ink_.currentTextStyle();
    std::string font = s.font;
    if (font.size() > 14) font = font.substr(0, 13) + "\xE2\x80\xA6";  // ...
    char size[32];
    std::snprintf(size, 32, "%.1f mm", s.heightMm);
    const bool a = ribbon_.setLabel(kCmdFont, font);
    const bool b = ribbon_.setLabel(kCmdFontSize, size);
    if (a || b) {
        layoutRibbon();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainWindow::styleTextEdit() {
    if (!textEdit_) return;
    TextStyle s = ink_.textStyle;
    if (const TextItem* t = textEditFor_.edit ? doc_.findText(textEditFor_.edit) : nullptr)
        s = {t->font.empty() ? std::string(kDefaultTextFont) : t->font, t->heightMm, t->bold, t->italic};
    const double hPx = std::max(18.0, view_.lengthToScreen(s.heightMm));
    if (textEditFont_) DeleteObject(textEditFont_);
    textEditFont_ = CreateFontW(-static_cast<int>(hPx * kTextEmPerHeight), 0, 0, 0, s.bold ? FW_BOLD : FW_NORMAL,
                                s.italic ? TRUE : FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, widenUtf8(s.font).c_str());
    SendMessageW(textEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(textEditFont_), TRUE);
    RECT r;
    GetWindowRect(textEdit_, &r);
    MapWindowPoints(nullptr, hwnd_, reinterpret_cast<POINT*>(&r), 2);
    const double sc = view_.dpi() / 96.0;
    SetWindowPos(textEdit_, nullptr, 0, 0, static_cast<int>(std::max(320.0 * sc, hPx * 14)), static_cast<int>(hPx + 10),
                 SWP_NOMOVE | SWP_NOZORDER);
}

void MainWindow::enterDimension(const InkController::DimensionRequest& r) {
    ink_.cancel();
    status_.clear();
    const bool angle = r.kind == ConstraintType::Angle;
    const wchar_t* title = angle ? L"Angle" : r.radius ? L"Radius" : r.piece2 ? L"Distance" : L"Length";
    const auto v = showNumberPad(hwnd_, title, r.value, r.radius, &recognizer_, display_.pxPerMm,
                                 angle ? L"\u00B0" : L"mm");
    if (!v) return;
    const auto result = r.piece2 ? ink_.setPairDimension(r, *v) : ink_.setDimension(r.piece, *v);
    switch (result) {
        case InkController::DimensionResult::Ok: status_.clear(); break;
        case InkController::DimensionResult::Conflict:
            status_ = L"That size can't be met with the other constraints (try Free on a piece, or another value).";
            break;
        case InkController::DimensionResult::Invalid:
            status_ = angle ? L"An angle between lines is more than 0 and less than 180\u00B0." : L"That isn't a size.";
            break;
    }
    afterChange();
    updateMenu();
    canvas_.invalidateCache();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// Full screen: no caption, borders or menu bar, covering the whole monitor
// (the ribbon stays, so the same button comes back). Again: the window as it
// was (size, place, maximised or not).
void MainWindow::toggleFullScreen() {
    if (!fullScreen_) {
        savedPlacement_.length = sizeof savedPlacement_;
        GetWindowPlacement(hwnd_, &savedPlacement_);
        savedStyle_ = GetWindowLongPtrW(hwnd_, GWL_STYLE);
        fullScreen_ = true;
        SetMenu(hwnd_, nullptr);
        SetWindowLongPtrW(hwnd_, GWL_STYLE,
                          (savedStyle_ & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW)) | WS_POPUP);
        fitFullScreen();
    } else {
        fullScreen_ = false;
        SetWindowLongPtrW(hwnd_, GWL_STYLE, savedStyle_);
        SetMenu(hwnd_, menu_);
        SetWindowPlacement(hwnd_, &savedPlacement_);
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    // The button shows the way back while full screen.
    ribbon_.setLabel(kCmdFullScreen, fullScreen_ ? "Exit full" : "Full screen");
    ribbon_.setGlyph(kCmdFullScreen, glyph(fullScreen_ ? 0xE73F : 0xE740));
    layoutRibbon();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// Covers the whole monitor the window is on, taskbar included.
void MainWindow::fitFullScreen() {
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT& r = mi.rcMonitor;
    SetWindowPos(hwnd_, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
}

// What can hold between the two things picked: a finger-sized list, then add it.
void MainWindow::chooseConstraint(const InkController::ConstrainRequest& r) {
    if (r.choices.empty()) {
        status_ = L"No constraint fits those two (try pieces: lines, arcs, circles; or two points).";
        return;
    }
    std::vector<PickItem> items;
    for (const auto& c : r.choices) items.push_back({widenUtf8(c.label), L""});
    const auto pick = showListPicker(hwnd_, L"Constrain", items, 0, std::max(44.0, 9.0 * display_.pxPerMm));
    if (!pick) {
        status_.clear();
        return;
    }
    if (r.choices[*pick].type == ConstraintType::Symmetric) {
        ink_.applyConstrain(r, *pick);
        status_ = L"Symmetric: tap the line to mirror about (usually a construction line). Esc cancels.";
    } else {
        switch (ink_.applyConstrain(r, *pick)) {
            case InkController::DimensionResult::Ok: status_.clear(); break;
            case InkController::DimensionResult::Conflict:
                status_ = L"That can't be met with the other constraints (try Free on a piece).";
                break;
            case InkController::DimensionResult::Invalid: status_ = L"That doesn't apply here."; break;
        }
    }
    afterChange();
    updateMenu();
    canvas_.invalidateCache();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ---- The 3D view ----

void MainWindow::sync3dViewport() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const double top = ribbon_.height();
    cam_.centre = {0.5 * rc.right, 0.5 * (top + rc.bottom)};
    cam_.viewportHeight = std::max(1.0, rc.bottom - top);
}

void MainWindow::setView3d(bool on) {
    if (on == view3d_) return;
    ink_.cancel();
    view3d_ = on;
    nav_.clear();
    if (on) {
        static bool framed = false;  // the first time: frame what there is
        if (!framed) {
            framed = true;
            fit3d();
        }
    }
    canvas_.invalidateCache();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::fit3d() {
    sync3dViewport();
    Box3 b;
    for (const auto& s : doc_.solids()) {
        const Box3 sb = s.bounds();
        b.add(sb.min);
        b.add(sb.max);
    }
    if (b.empty()) {  // nothing yet: a 100 mm cube's worth of space around the origin
        b.add({-50, -50, 0});
        b.add({50, 50, 50});
    }
    RECT rc;
    GetClientRect(hwnd_, &rc);
    cam_.fit(b, rc.right, std::max(1.0, rc.bottom - ribbon_.height()));
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::addTestSolid() {
    // A plate with a boss on top and a motor-like cylinder lying beside it.
    std::vector<Solid> after = doc_.solids();
    Solid plate = Solid::box({0, 0, 0}, {80, 50, 10});
    Solid boss = Solid::cylinder({22, 25, 10}, {0, 0, 1}, 12, 20);
    Solid motor = Solid::cylinder({42, 25, 22}, {1, 0, 0}, 12, 34);
    for (Solid* s : {&plate, &boss, &motor}) {
        s->id = doc_.newSolidId();
        after.push_back(*s);
    }
    undo_.execute(std::make_unique<SolidsCommand>("Test solid", doc_.solids(), after), doc_);
    if (!view3d_) setView3d(true);
    fit3d();
    updateTitle();
}

bool MainWindow::navPointer(UINT msg, WPARAM wp, LPARAM lp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    const Vec2 p = clientPoint(lp);
    switch (msg) {
        case WM_POINTERDOWN: {
            NavPointer np;
            np.last = p;
            POINTER_INPUT_TYPE type = PT_POINTER;
            GetPointerType(id, &type);
            if (type == PT_PEN) {
                np.pen = true;
                POINTER_PEN_INFO pi{};
                if (GetPointerPenInfo(id, &pi)) np.barrel = (pi.penFlags & PEN_FLAG_BARREL) != 0;
            }
            nav_[id] = np;
            return true;
        }
        case WM_POINTERUPDATE: {
            auto it = nav_.find(id);
            if (it == nav_.end()) return true;  // hovering: nothing to do
            sync3dViewport();
            if (nav_.size() >= 2) {
                // Two fingers: move with their middle, zoom with their spread.
                auto a = nav_.begin();
                auto b = std::next(a);
                const Vec2 oldMid = (a->second.last + b->second.last) * 0.5;
                const double oldGap = distance(a->second.last, b->second.last);
                it->second.last = p;
                const Vec2 mid = (a->second.last + b->second.last) * 0.5;
                const double gap = distance(a->second.last, b->second.last);
                cam_.pan(mid.x - oldMid.x, mid.y - oldMid.y);
                if (oldGap > 1.0 && gap > 1.0) cam_.zoomAbout(mid, gap / oldGap);
            } else {
                const Vec2 d = p - it->second.last;
                it->second.last = p;
                if (it->second.pen) {
                    POINTER_PEN_INFO pi{};
                    if (GetPointerPenInfo(id, &pi)) it->second.barrel = (pi.penFlags & PEN_FLAG_BARREL) != 0;
                }
                // One finger or the pen turns the view; the pen with its barrel button moves it.
                if (it->second.barrel) cam_.pan(d.x, d.y);
                else cam_.orbit(d.x, d.y);
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        }
        case WM_POINTERUP:
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED:
            nav_.erase(id);
            return true;
        default:
            return true;  // enter and the rest: the 3D view keeps them
    }
}

void MainWindow::updateMenu() {
    updateTextControls();
    if (!menu_) return;
    static const int kItems[] = {kCmdUndo,       kCmdRedo,        kCmdClear,           kCmdReadout,
                                 kCmdTouchDraws, kCmdAutoJoin, kCmdShowInk,     kCmdShowBoth,        kCmdShowGeometry,
                                 kCmdShowConstraints, kCmdToolDraw, kCmdToolSelect,    kCmdToolErase,
                                 kCmdAccept,     kCmdRejectAll,   kCmdPieceLineArc,    kCmdPieceMerge,
                                 kCmdPieceUnconstrain, kCmdPieceDelete, kCmdPieceToSpline, kCmdSnap,
                                 kCmdPointAdd,   kCmdPointDelete, kCmdToolText, kCmdStrokesToText, kCmdBold,
                                 kCmdItalic,     kCmdDimension, kCmdDimTo, kCmdFullScreen,
                                 kCmdConstrain, kCmdConstruction, kCmdPieceConstruction, kCmdAutoSuggest, kCmdMirror,
                                 kCmdViewSketch, kCmdView3D, kCmdPerspective};
    for (int id : kItems) {
        const RibbonButtonState st = commandState(id);
        EnableMenuItem(menu_, static_cast<UINT>(id), MF_BYCOMMAND | (st.enabled ? MF_ENABLED : MF_GRAYED));
        CheckMenuItem(menu_, static_cast<UINT>(id), MF_BYCOMMAND | (st.checked ? MF_CHECKED : MF_UNCHECKED));
    }
}

RibbonButtonState MainWindow::commandState(int id) const {
    RibbonButtonState st;
    switch (id) {
        case kCmdUndo: st.enabled = undo_.canUndo(); break;
        case kCmdRedo: st.enabled = undo_.canRedo(); break;
        case kCmdClear:
        case kCmdSelectAll:
        case kCmdCleanUp: st.enabled = !doc_.empty(); break;
        case kCmdAccept:
        case kCmdRejectAll: st.enabled = !ink_.suggestions().empty() || !ink_.suggestions3d().empty(); break;
        case kCmdCleanUp3D: st.enabled = !doc_.empty(); break;
        case kCmdReadout: st.checked = showReadout_; break;
        case kCmdTouchDraws: st.checked = ink_.touchDraws; break;
        case kCmdAutoJoin: st.checked = ink_.autoJoin; break;
        case kCmdSnap: st.checked = ink_.snapDrag; break;
        case kCmdAutoSuggest: st.checked = ink_.suggestAfterEdits; break;
        case kCmdConstruction: st.checked = ink_.constructionMode; break;
        case kCmdPieceConstruction:
            st.enabled = ink_.selectedPrimitive() != 0 || !ink_.selectedPieces().empty();
            st.checked = ink_.selectedIsConstruction();
            break;
        case kCmdConstrain: st.enabled = ink_.canStartConstrain(); break;
        case kCmdMirror: st.enabled = ink_.canStartMirror(); break;
        case kCmdPointDelete: st.enabled = ink_.canDeleteControlPoint(); break;
        case kCmdPointAdd: {
            const Primitive* p = doc_.findPrimitive(ink_.selectedPrimitive());
            st.enabled = p && p->kind == PrimitiveKind::Spline;
            break;
        }
        case kCmdPieceLineArc: {
            const Primitive* p = doc_.findPrimitive(ink_.selectedPrimitive());
            st.enabled = p != nullptr;  // every piece has a next shape (a circle: spline, none)
            break;
        }
        case kCmdPieceMerge: st.enabled = ink_.canMergeSelected(); break;
        case kCmdPieceToSpline: st.enabled = ink_.canConvertToSpline(); break;
        case kCmdShapeLine:
        case kCmdShapeSpline:
        case kCmdShapeNone: st.enabled = ink_.selectedPrimitive() != 0; break;
        case kCmdShapeArc: {
            const Primitive* p = doc_.findPrimitive(ink_.selectedPrimitive());
            st.enabled = p && p->hasEnds();
            break;
        }
        case kCmdPieceUnconstrain:
        case kCmdPieceDelete: st.enabled = ink_.selectedPrimitive() != 0; break;
        case kCmdShowInk: st.checked = renderer_.mode == DisplayMode::Ink; break;
        case kCmdShowBoth: st.checked = renderer_.mode == DisplayMode::InkAndGeometry; break;
        case kCmdShowGeometry: st.checked = renderer_.mode == DisplayMode::Geometry; break;
        case kCmdShowConstraints: st.checked = renderer_.showConstraints; break;
        case kCmdToolDraw: st.checked = ink_.shownTool() == Tool::Draw; break;
        case kCmdToolSelect: st.checked = ink_.shownTool() == Tool::Select; break;
        case kCmdToolErase: st.checked = ink_.shownTool() == Tool::Erase; break;
        case kCmdToolText: st.checked = ink_.shownTool() == Tool::Text; break;
        case kCmdBold: st.checked = ink_.currentTextStyle().bold; break;
        case kCmdDimension: st.enabled = ink_.canDimensionSelected(); break;
        case kCmdDimTo: st.enabled = ink_.canStartPairDimension(); break;
        case kCmdFullScreen: st.checked = fullScreen_; break;
        case kCmdViewSketch: st.checked = !view3d_; break;
        case kCmdView3D: st.checked = view3d_; break;
        case kCmdPerspective: st.checked = cam_.perspective; break;
        case kCmdDimDriven:
            for (const auto& c : doc_.constraints())
                if (c.id == ink_.selectedDimension()) st.checked = c.driven;
            break;
        case kCmdItalic: st.checked = ink_.currentTextStyle().italic; break;
        case kCmdTextToInk: {
            const TextItem* t = doc_.findText(ink_.selectedText());
            st.enabled = t && !t->ink.empty();
            break;
        }
        case kCmdStrokesToText: st.enabled = !ink_.selection().empty(); break;
        default: break;
    }
    return st;
}

void MainWindow::layoutRibbon() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const double before = ribbon_.height();
    ribbon_.layout(static_cast<double>(rc.right - rc.left), ribbonScale());
    // Keep the page where it was relative to the ribbon's lower edge.
    if (before > 0 && ribbon_.height() != before) {
        view_.panBy({0, ribbon_.height() - before});
        canvas_.invalidateCache();
    }
}

Vec2 MainWindow::clientPoint(LPARAM screenLp) const {
    POINT pt{GET_X_LPARAM(screenLp), GET_Y_LPARAM(screenLp)};
    ScreenToClient(hwnd_, &pt);
    return {static_cast<double>(pt.x), static_cast<double>(pt.y)};
}

bool MainWindow::ribbonPointer(UINT msg, WPARAM wp, LPARAM lp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    switch (msg) {
        case WM_POINTERDOWN: {
            const Vec2 p = clientPoint(lp);
            if (!ribbon_.contains(p)) return false;
            ribbonPointerId_ = id;
            ribbon_.press(p);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        }
        case WM_POINTERUPDATE: {
            if (id == ribbonPointerId_) return true;  // pressed: wait for the release
            if (IS_POINTER_INCONTACT_WPARAM(wp)) return false;
            const Vec2 p = clientPoint(lp);
            if (ribbon_.contains(p)) {  // a pen held above a button
                if (ribbon_.hover(p)) InvalidateRect(hwnd_, nullptr, FALSE);
                return true;
            }
            if (ribbon_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            return false;
        }
        case WM_POINTERUP: {
            if (id != ribbonPointerId_) return false;
            ribbonPointerId_ = kNoPointer;
            const auto cmd = ribbon_.release(clientPoint(lp), [this](int c) { return commandState(c); });
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (cmd) onCommand(*cmd);
            return true;
        }
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED:
            if (ribbon_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            if (id != ribbonPointerId_) return false;
            ribbonPointerId_ = kNoPointer;
            ribbon_.cancelPress();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        default:
            return false;
    }
}

bool MainWindow::ribbonMouse(UINT msg, WPARAM wp, LPARAM lp) {
    const Vec2 p{static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp))};
    switch (msg) {
        case WM_LBUTTONDOWN:
            if (!ribbon_.contains(p)) return false;
            ribbonMouseDown_ = true;
            ribbon_.press(p);
            SetCapture(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        case WM_LBUTTONUP: {
            if (!ribbonMouseDown_) return false;
            ribbonMouseDown_ = false;
            ReleaseCapture();
            const auto cmd = ribbon_.release(p, [this](int c) { return commandState(c); });
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (cmd) onCommand(*cmd);
            return true;
        }
        case WM_MOUSEMOVE:
            if (ribbonMouseDown_) return true;
            if (ribbon_.contains(p) && !(wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON))) {
                if (!trackingMouseLeave_) {
                    TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
                    trackingMouseLeave_ = TrackMouseEvent(&t) != FALSE;
                }
                if (ribbon_.hover(p)) InvalidateRect(hwnd_, nullptr, FALSE);
                return true;
            }
            if (ribbon_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            return false;
        default:
            return false;
    }
}

bool MainWindow::touchGesture(UINT msg, WPARAM wp, LPARAM lp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    const double now = input_ ? input_->nowMs() : 0.0;
    if (!gesture_.tracking(id)) {
        if (msg != WM_POINTERDOWN) return false;
        POINTER_INPUT_TYPE type = PT_POINTER;
        if (!GetPointerType(id, &type) || type != PT_TOUCH) return false;
        const Vec2 p = clientPoint(lp);
        // A finger on a handle (Select tool) drags it, through the ink controller.
        syncInkScale();
        const Vec2 doc = view_.toDocument(p);
        if (gesture_.fingers() == 0 && !ink_.penInRange() && ink_.handleAt(doc)) return false;
        // A finger on a suggestion label, a constraint label or a piece may be
        // a tap, so it must not start a pan (or a stroke) until it has moved off.
        const bool onLabel = ink_.tappableAt(doc);
        // Fingers that draw go to the ink; a palm while the pen is near is ignored.
        if (ink_.touchDraws && !onLabel && gesture_.fingers() == 0) return false;
        if (ink_.penInRange()) return true;
        gesture_.params.slopPx = 3.0 * display_.pxPerMm;  // 3 mm on the glass
        gesture_.down(id, p, now, onLabel);
        return true;
    }
    TouchGesture::Output out;
    switch (msg) {
        case WM_POINTERUPDATE: out = gesture_.move(id, clientPoint(lp), now); break;
        case WM_POINTERUP: out = gesture_.up(id, clientPoint(lp), now); break;
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED: gesture_.cancel(id); return true;
        default: return true;
    }
    if (out.changed()) {
        view_.panBy(out.pan);
        if (out.zoom != 1.0) view_.zoomAbout(out.zoomCentre, out.zoom);
        canvas_.invalidateCache();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    if (out.tap && ink_.tapAt(view_.toDocument(*out.tap))) {
        afterChange();
        updateMenu();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    return true;
}

void MainWindow::zoomBy(double factor) {
    // About the middle of the page area (below the ribbon).
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const double top = ribbon_.height();
    view_.zoomAbout({0.5 * rc.right, 0.5 * (top + rc.bottom)}, factor);
    canvas_.invalidateCache();
}

void MainWindow::setDisplay(DisplayMode m) {
    renderer_.mode = m;
    canvas_.invalidateCache();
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
    status_.clear();
    ink_.dismissSuggestions();
    ink_.clearSelection();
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
        status_.clear();
        ink_.dismissSuggestions();
        ink_.clearSelection();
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
