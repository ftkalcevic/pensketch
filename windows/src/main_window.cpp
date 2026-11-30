#include "main_window.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>

#include "pensketch/kernel.h"
#include "pensketch/plane_canvas.h"
#include "pensketch/profile.h"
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
    kCmdEnterSketch = 1200,  // sketch on the selected plane or face, or edit the selected sketch
    kCmdFinishSketch,
    kCmdModelTree,
    kCmdFit3D,
    kCmdViewIso,
    kCmdViewFront,
    kCmdViewTop,
    kCmdViewRight,
    kCmdPerspective,
    kCmdTestSolid,
    kCmdCleanUp3D,
    kCmdExtrude = 1300,
    kCmdCut,
    kCmdDelete,
    kCmdFeatureOk,
    kCmdFeatureCancel,
    kCmdFeatureFlip,
    kCmdFeatureDepth,
    kCmdFeatureSymmetric,
    kCmdFeatureThrough,
    kCmdAxisGuides = 1400,
    kCmdInkToSpline,
    kCmdInkAsSpline,
    kCmdKeep3DInk,
};

constexpr wchar_t kHelpUrl[] = L"https://ftkalcevic.github.io/pensketch/help.html";

constexpr UINT_PTR kReadoutTimer = 1;
constexpr UINT_PTR kAnimTimer = 2;  // camera moves into and out of sketch mode
constexpr UINT_PTR kTipTimer = 3;   // ribbon tooltips (hover and long press)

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
    AppendMenuW(view, MF_STRING, kCmdModelTree, L"&Model tree");
    AppendMenuW(view, MF_STRING, kCmdAxisGuides, L"Axis guides while drawing in 3D");
    AppendMenuW(view, MF_STRING, kCmdKeep3DInk, L"Keep 3D ink after 3D clean up");
    AppendMenuW(view, MF_STRING, kCmdFit3D, L"Fit everything\tHome");
    AppendMenuW(view, MF_STRING, kCmdViewIso, L"Isometric");
    AppendMenuW(view, MF_STRING, kCmdViewFront, L"Front");
    AppendMenuW(view, MF_STRING, kCmdViewTop, L"Top");
    AppendMenuW(view, MF_STRING, kCmdViewRight, L"Right");
    AppendMenuW(view, MF_STRING, kCmdPerspective, L"Perspective");
    AppendMenuW(view, MF_STRING, kCmdTestSolid, L"Add a test solid");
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
    AppendMenuW(sketch, MF_STRING, kCmdEnterSketch, L"S&ketch on the selected plane or face (or edit the selected sketch)");
    AppendMenuW(sketch, MF_STRING, kCmdFinishSketch, L"&Finish sketch\tEsc");
    AppendMenuW(sketch, MF_STRING, kCmdExtrude, L"E&xtrude the selected sketch");
    AppendMenuW(sketch, MF_STRING, kCmdCut, L"C&ut with the selected sketch");
    AppendMenuW(sketch, MF_STRING, kCmdDelete, L"Delete the selected feature or sketch");
    AppendMenuW(sketch, MF_SEPARATOR, 0, nullptr);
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
    AppendMenuW(sketch, MF_STRING, kCmdInkToSpline, L"Ink straight to s&plines (selected strokes, or all new ink)");
    AppendMenuW(sketch, MF_STRING, kCmdInkAsSpline, L"Ink as spline (Clean up makes splines)");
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
std::vector<RibbonGroup> buildRibbonGroups(bool sketchMode) {
    // Each button: command, label, icon, then its tooltip: what it does, its
    // key (if any), and why it can be greyed out.
    // Outside sketch mode: the workspace (planes, solids, the camera).
    if (!sketchMode)
        return {
            {"File", {{kCmdNew, "New", glyph(0xE8A5), "Start a new, empty design", "Ctrl+N", ""},
                      {kCmdOpen, "Open", glyph(0xE838), "Open a design (or an older sketch file)", "Ctrl+O", ""},
                      {kCmdSave, "Save", glyph(0xE74E), "Save the design", "Ctrl+S", ""},
                      {kCmdSaveAs, "Save as", glyph(0xE792), "Save the design under a new name", "Ctrl+Shift+S", ""}}},
            {"Edit", {{kCmdUndo, "Undo", glyph(0xE7A7), "Take back the last change", "Ctrl+Z", "there is nothing to undo"},
                      {kCmdRedo, "Redo", glyph(0xE7A6), "Put back what Undo took back", "Ctrl+Y", "there is nothing to redo"}}},
            {"Model", {{kCmdEnterSketch, "Sketch", glyph(0xEE56),
                        "Sketch on the selected plane or flat face, or edit the selected sketch", "",
                        "tap a plane, a flat face or a sketch first"},
                       {kCmdExtrude, "Extrude", glyph(0xE74A), "Make the selected sketch's closed shapes solid", "",
                        "select a sketch with closed shapes first"},
                       {kCmdCut, "Cut", glyph(0xE8C6), "Cut the selected sketch's shapes out of the part", "",
                        "select a sketch, and extrude a part to cut first"},
                       {kCmdDelete, "Delete", glyph(0xE74D), "Delete the selected feature (or an unused sketch)", "",
                        "select a feature or a sketch in the model tree first"},
                       {kCmdModelTree, "Model tree", glyph(0xE8FD), "Show or fold away the list of planes, sketches and features", "", ""},
                       {kCmdCleanUp3D, "3D clean up", glyph(0xF158), "Read 3D drawings in the free ink into solids", "Ctrl+Shift+C",
                        "draw a box, an extruded shape or a cylinder with the pen first"},
                       {kCmdAccept, "Accept", glyph(0xE8FB), "Keep what is suggested (or the feature being made)", "Enter",
                        "there is nothing waiting to be accepted"},
                       {kCmdRejectAll, "Reject", glyph(0xE711), "Drop what is suggested (or the feature being made)", "Esc",
                        "there is nothing waiting to be rejected"},
                       {kCmdTestSolid, "Test solid", glyph(0xE7B8), "Add a plate with a boss and a cylinder, to try things on", "", ""}}},
            {"View", {{kCmdFit3D, "Fit", glyph(0xE9A6), "Frame everything without turning the view", "Home", ""},
                      {kCmdViewIso, "Iso", glyph(0xE809), "The isometric view, from the front right and above", "", ""},
                      {kCmdViewFront, "Front", glyph(0xE8A1), "Look straight at the front", "", ""},
                      {kCmdViewTop, "Top", glyph(0xE80A), "Look straight down", "", ""},
                      {kCmdViewRight, "Right", glyph(0xE8A0), "Look straight at the right side", "", ""},
                      {kCmdPerspective, "Perspective", glyph(0xE7B3), "Perspective (on) or true-size orthographic (off)", "", ""},
                      {kCmdFullScreen, "Full screen", glyph(0xE740), "Fill the whole screen (again to go back)", "F11", ""}}},
            {"Options", {{kCmdAxisGuides, "Axis guides", glyph(0xE7AE), "Faint X, Y and Z lines through the pen as you draw in 3D", "", ""},
                         {kCmdKeep3DInk, "Keep 3D ink", glyph(0xEDC6), "After 3D clean up, keep your ink in 3D on the new feature", "", ""},
                         {kCmdReadout, "Readout", glyph(0xE9D9), "Show or hide the text readout and hints", "F2", ""},
                         {kCmdScreenSize, "Screen size", glyph(0xE7F4), "Set the screen's real size, for true-size touch targets", "", ""},
                         {kCmdScreenInfo, "Screen info", glyph(0xE946), "What Windows reports about the monitors", "", ""}}},
            {"Help", {{kCmdHelp, "Help", glyph(0xE897), "Open the user guide", "F1", ""}}},
        };
    // Sketch mode: every 2D tool, on the sketch's plane.
    return {
        {"Sketch mode", {{kCmdFinishSketch, "Finish sketch", glyph(0xE73E), "Leave sketch mode and go back to the 3D view", "Esc", ""},
                         {kCmdExtrude, "Extrude", glyph(0xE74A), "Finish the sketch and make its closed shapes solid", "", ""},
                         {kCmdCut, "Cut", glyph(0xE8C6), "Finish the sketch and cut its shapes out of the part", "",
                          "extrude a part to cut first"}}},
        {"File", {{kCmdSave, "Save", glyph(0xE74E), "Save the design", "Ctrl+S", ""}}},
        {"Edit", {{kCmdUndo, "Undo", glyph(0xE7A7), "Take back the last change to this sketch", "Ctrl+Z", "there is nothing to undo"},
                  {kCmdRedo, "Redo", glyph(0xE7A6), "Put back what Undo took back", "Ctrl+Y", "there is nothing to redo"},
                  {kCmdClear, "Clear all", glyph(0xE74D), "Remove everything in this sketch", "Ctrl+Del", "the sketch is empty"}}},
        {"Tools", {{kCmdToolDraw, "Draw", glyph(0xE70F), "The pen draws ink", "D", ""},
                   {kCmdToolSelect, "Select", glyph(0xEF20), "Lasso or tap to select; drag dots to reshape", "S", ""},
                   {kCmdToolErase, "Erase", glyph(0xE75C), "The pen, a finger or the mouse erases", "E", ""},
                   {kCmdToolText, "Text", glyph(0xE8D2), "Write text with the pen, or tap to type", "T", ""},
                   {kCmdConstruction, "Construction", glyph(0xE7FD), "New strokes are construction lines (guides)", "", ""},
                   {kCmdSelectAll, "Select all", glyph(0xE8B3), "Select every stroke", "Ctrl+A", "the sketch is empty"}}},
        {"Sketch", {{kCmdCleanUp, "Clean up", glyph(0xEB3C), "Turn ink into lines, arcs and circles, and suggest constraints", "C",
                     "draw something first"},
                    {kCmdInkToSpline, "Spline", glyph(0xE76F), "Turn ink straight into smooth splines (Enter keeps them)", "",
                     "draw something first"},
                    {kCmdAccept, "Accept", glyph(0xE8FB), "Keep the suggestions that are switched on", "Enter",
                     "there are no suggestions waiting"},
                    {kCmdRejectAll, "Reject", glyph(0xE711), "Drop all the suggestions", "Esc", "there are no suggestions waiting"},
                    {kCmdDimension, "Dimension", glyph(0xED5E), "Give the selected line a length, or an arc or circle a radius",
                     "Ctrl+D", "select a line, arc or circle first (Select tool)"},
                    {kCmdConstrain, "Constrain", glyph(0xE71B), "Constrain the selected piece to another (tangent, parallel...)",
                     "Ctrl+K", "select a piece or one of its points first"},
                    {kCmdMirror, "Mirror", glyph(0xE7AD), "Mirror the selected pieces across a line you tap", "Ctrl+Shift+M",
                     "select the pieces to mirror first"},
                    {kCmdSuggest, "Suggest", glyph(0xE82F), "Suggest constraints for what changed", "Ctrl+G", ""},
                    {kCmdCleanUp3D, "3D clean up", glyph(0xF158), "Read 3D drawings into solids", "Ctrl+Shift+C", "draw something first"}}},
        {"View", {{kCmdShowInk, "Ink", glyph(0xEDC6), "Show only the ink", "V cycles", ""},
                  {kCmdShowBoth, "Both", glyph(0xE81E), "Show geometry over faded ink", "V cycles", ""},
                  {kCmdShowGeometry, "Geometry", glyph(0xE15B), "Show the geometry (and ink not yet fitted)", "V cycles", ""},
                  {kCmdShowConstraints, "Labels", glyph(0xE8EC), "Show the accepted constraints' labels", "K", ""},
                  {kCmdZoomIn, "Zoom in", glyph(0xE8A3), "Zoom in", "Ctrl+=", ""},
                  {kCmdZoomOut, "Zoom out", glyph(0xE71F), "Zoom out", "Ctrl+-", ""},
                  {kCmdResetView, "100%", glyph(0xE9A6), "True size: 1 mm on the plane is 1 mm on the glass", "Ctrl+0", ""},
                  {kCmdFullScreen, "Full screen", glyph(0xE740), "Fill the whole screen (again to go back)", "F11", ""}}},
        {"Options", {{kCmdInkAsSpline, "Ink as spline", glyph(0xEDFB), "Clean up makes splines instead of lines and arcs", "", ""},
                     {kCmdAutoJoin, "Auto join", glyph(0xE71B), "A stroke started on a line end is fitted and joined there", "", ""},
                     {kCmdSnap, "Snap", glyph(0xE7C9), "Dragged points snap to ends, centres and lines", "", ""},
                     {kCmdAutoSuggest, "Auto suggest", glyph(0xE945), "Suggest constraints after each drag", "", ""},
                     {kCmdTouchDraws, "Fingers draw", glyph(0xE815), "A finger draws like the pen when the pen is away", "", ""},
                     {kCmdReadout, "Readout", glyph(0xE9D9), "Show or hide the text readout and hints", "F2", ""},
                     {kCmdScreenSize, "Screen size", glyph(0xE7F4), "Set the screen's real size, for true-size touch targets", "", ""},
                     {kCmdScreenInfo, "Screen info", glyph(0xE946), "What Windows reports about the monitors", "", ""}}},
        {"Text", {{kCmdFont, "Font", glyph(0xE8D2), "The font of the selected text, or of new text", "", ""},
                  {kCmdFontSize, "Size", glyph(0xE8E9), "The height of the selected text, or of new text", "", ""},
                  {kCmdTextSmaller, "Smaller", glyph(0xE8E7), "Make the text smaller", "Ctrl+[", ""},
                  {kCmdTextBigger, "Bigger", glyph(0xE8E8), "Make the text bigger", "Ctrl+]", ""},
                  {kCmdBold, "Bold", glyph(0xE8DD), "Bold text", "Ctrl+B", ""},
                  {kCmdItalic, "Italic", glyph(0xE8DB), "Italic text", "Ctrl+I", ""}}},
        {"Help", {{kCmdHelp, "Help", glyph(0xE897), "Open the user guide", "F1", ""}}},
    };
}

}  // namespace

MainWindow::MainWindow() {
    scratch_ = std::make_unique<SketchSession>();
    scratch_->doc = &scratch_->own;
    scratch_->ink = std::make_unique<InkController>(scratch_->own, scratch_->undo);
    // Sensible defaults for mechanical sketching: a fine pen, gentle curve.
    ink().style.widthMm = 0.6;
    ink().eraserRadiusMm = 2.0;
    renderer_.curve = ink().curve;
    if (auto k = makeGeometryKernel()) kernelName_ = k->name();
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
            ink().recognizer = &recognizer_;
            const UINT dpi = GetDpiForWindow(hwnd_);
            view_.setDpi(dpi);
            if (!canvas_.init(hwnd_)) {
                MessageBoxW(hwnd_, L"Direct2D could not be started.", kAppName, MB_ICONERROR);
                return -1;
            }
            canvas_.setDpi(static_cast<float>(dpi));
            // Direct3D 11 for the solids, Direct2D on top on the same swap
            // chain; Direct2D alone (painter's order) if Direct3D isn't there.
            if (d3d_.init(hwnd_)) canvas_.attachSwapChain(d3d_.dxgiDevice(), d3d_.swapChain());
            kernel_ = makeGeometryKernel();
            monitor_ = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            applyDpiSizes();
            ribbon_ = Ribbon(buildRibbonGroups(false));
            bar_ = ActionBar({{kCmdPieceLineArc, "Line/Arc", glyph(0xE8AB)},
                              {kCmdPieceMerge, "Merge", glyph(0xEA3C)},
                              {kCmdPieceUnconstrain, "Free", glyph(0xE894)},
                              {kCmdPieceDelete, "Delete", glyph(0xE74D)}});
            layoutRibbon();
            // The workspace opens in an isometric view of the origin and its planes.
            cam().setView(Camera3D::StandardView::Iso);
            fit3d();
            tree_.setItems(ModelTree::itemsFor(design_));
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
            if (d3d_.ready()) {
                canvas_.releaseTarget();
                d3d_.resize(LOWORD(lp), HIWORD(lp));
            }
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
                const Vec2 at{static_cast<double>(cp.x), static_cast<double>(cp.y)};
                if (ribbon_.contains(at) || tree_.contains(at) || !sketchMode_) {
                    SetCursor(LoadCursor(nullptr, IDC_ARROW));
                    return TRUE;
                }
                SetCursor(LoadCursor(nullptr, ink().tool() == Tool::Select ? IDC_ARROW : IDC_CROSS));
                return TRUE;
            }
            break;

        case WM_TIMER:
            if (wp == kTipTimer) {
                if (ribbon_.tickTip(input_ ? input_->nowMs() : 0.0)) InvalidateRect(hwnd_, nullptr, FALSE);
                if (!ribbon_.tipPending()) KillTimer(hwnd_, kTipTimer);
                return 0;
            }
            if (wp == kAnimTimer) {
                stepAnimation();
                return 0;
            }
            if (wp == kReadoutTimer) {
                // Handwriting in the Text tool is recognized after a pause.
                if (ink().tick(input_ ? input_->nowMs() : 0.0)) {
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
            if (treePointer(msg, wp, lp)) return 0;
            syncView();
            if (!sketchMode_) {
                if (edit_.active) {
                    if (barPointer(msg, wp, lp)) return 0;
                    const UINT32 pid = GET_POINTERID_WPARAM(wp);
                    const Vec2 at = clientPoint(lp);
                    if (msg == WM_POINTERDOWN && featurePointerDown(at, pid)) return 0;
                    if (edit_.dragging && edit_.dragId == pid) {
                        if (msg == WM_POINTERUPDATE) featurePointerMove(at, pid);
                        else if (msg == WM_POINTERUP || msg == WM_POINTERCAPTURECHANGED) featurePointerUp(at, pid);
                        return 0;
                    }
                }
                if (navPointer(msg, wp, lp) || workspacePen(msg, wp, lp)) return 0;
                break;
            }
            if (barPointer(msg, wp, lp) || touchGesture(msg, wp, lp)) return 0;
            int samples = 0;
            inputPlane_ = inkPlane();
            if (input_ && input_->translatePointer(msg, wp, lp, [this](Vec2 p) { return toSketch(p); }, events, samples)) {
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
            if (treeMouse(msg, wp, lp)) return 0;
            if (panning_ && msg == WM_MOUSEMOVE) {
                const POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                panView({static_cast<double>(p.x - panLast_.x), static_cast<double>(p.y - panLast_.y)});
                panLast_ = p;
                return 0;
            }
            syncView();
            if (!sketchMode_) {
                // Left drag turns the view, a click picks; right or middle drag moves it.
                const POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                const Vec2 at{static_cast<double>(p.x), static_cast<double>(p.y)};
                constexpr UINT32 kMouse = kNoPointer - 1;
                if (edit_.active) {
                    if (barMouse(msg, lp)) return 0;
                    if (msg == WM_LBUTTONDOWN && featurePointerDown(at, kMouse)) {
                        SetCapture(hwnd_);
                        return 0;
                    }
                    if (edit_.dragging && edit_.dragId == kMouse) {
                        if (msg == WM_MOUSEMOVE) featurePointerMove(at, kMouse);
                        else if (msg == WM_LBUTTONUP) {
                            featurePointerUp(at, kMouse);
                            ReleaseCapture();
                        }
                        return 0;
                    }
                }
                if (msg == WM_LBUTTONDOWN) {
                    mouseOrbit_ = true;
                    mouseMoved_ = false;
                    mouseLast_ = mouseDown_ = p;
                    SetCapture(hwnd_);
                } else if (msg == WM_LBUTTONUP && mouseOrbit_) {
                    mouseOrbit_ = false;
                    ReleaseCapture();
                    if (!mouseMoved_) selectPick(pickUnder(at), at, input_ ? input_->nowMs() : 0.0);
                } else if (msg == WM_MOUSEMOVE && mouseOrbit_) {
                    if (std::abs(p.x - mouseDown_.x) + std::abs(p.y - mouseDown_.y) > 3) mouseMoved_ = true;
                    if (mouseMoved_) {
                        cam().orbit(p.x - mouseLast_.x, p.y - mouseLast_.y);
                        InvalidateRect(hwnd_, nullptr, FALSE);
                    }
                    mouseLast_ = p;
                } else if (msg == WM_MOUSEMOVE) {
                    if (!trackingMouseLeave_) {
                        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
                        trackingMouseLeave_ = TrackMouseEvent(&t) != FALSE;
                    }
                    setHover(pickUnder(at));
                }
                return 0;
            }
            if (barMouse(msg, lp)) return 0;
            inputPlane_ = inkPlane();
            if (input_ && input_->translateMouse(msg, wp, lp, [this](Vec2 q) { return toSketch(q); }, events)) {
                deliver(events);
                return 0;
            }
            break;

        case WM_MOUSELEAVE:
            trackingMouseLeave_ = false;
            ribbon_.hideTip();
            if (ribbon_.leave() || tree_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            setHover({});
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
            ink().cancel();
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
    ink().handle(events);
    afterChange();
}

void MainWindow::afterChange() {
    if (auto r = ink().takeTextEditRequest()) openTextEdit(*r);
    if (auto d = ink().takeDimensionRequest()) enterDimension(*d);
    if (auto c = ink().takeConstrainRequest()) chooseConstraint(*c);
    if (auto n = ink().takeMirrorResult()) {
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
    if (auto r = ink().takeSymmetricResult()) {
        status_ = *r == InkController::DimensionResult::Ok         ? L""
                  : *r == InkController::DimensionResult::Conflict ? L"Symmetric can't be met with the other constraints."
                                                                   : L"Symmetric needs a line to mirror about (tap a line).";
        canvas_.invalidateCache();
    }
    const unsigned changes = ink().takeChanges();
    if (changes & kChangeDocument) updateTitle();
    if (changes & (kChangeSelection | kChangeSuggestions)) canvas_.invalidateCache();  // selection colours, ink shown in 3D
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
    ink().fit.jitterMm = 0.35 / zoom;
    ink().infer.jitterMm = 0.35 / zoom;
    ink().tapMaxMm = 1.2 / zoom;
    const LabelSizes ls = labelSizes(display_.pxPerMm, view_);
    ink().labelRadiusMm = view_.lengthToDocument(renderer_.labelRadiusPx);
    ink().tapRadiusMm = std::max(ls.tapRadiusDocMm, ink().labelRadiusMm);
    // Auto join snaps to line ends within 3.5 mm on the glass.
    ink().cont.snapMm = view_.lengthToDocument(3.5 * display_.pxPerMm);
    renderer_.snapRingPx = std::max(6.0, 1.6 * display_.pxPerMm);
    // Editing: handles are dots ~2 mm across with a ~3.5 mm reach; accepted
    // constraint labels are drawn beside their anchor (see SceneRenderer).
    ink().handleRadiusMm = view_.lengthToDocument(3.5 * display_.pxPerMm);
    renderer_.handlePx = std::max(4.0, 1.0 * display_.pxPerMm);
    const double clr = renderer_.constraintLabelRadiusPx > 0 ? renderer_.constraintLabelRadiusPx
                                                             : renderer_.labelRadiusPx * 0.7;
    ink().constraintLabelsShown = renderer_.showConstraints && renderer_.mode != DisplayMode::Ink;
    ink().constraintLabelOffsetMm = view_.lengthToDocument(clr * 1.6);
    ink().constraintLabelRadiusMm = view_.lengthToDocument(std::max(clr * 1.3, 4.5 * display_.pxPerMm));
    // Dimension text is about 3 mm high on the glass at any zoom.
    ink().dimensionTextMm = view_.lengthToDocument(3.0 * display_.pxPerMm);
    if (std::fabs(renderer_.dimensionTextMm - ink().dimensionTextMm) > 1e-9) {
        renderer_.dimensionTextMm = ink().dimensionTextMm;
        canvas_.invalidateCache();
    }
    renderer_.paperColor = kPaper;
}

void MainWindow::layoutActionBar() {
    if (edit_.active) {
        RECT rc;
        GetClientRect(hwnd_, &rc);
        Rect viewport;
        viewport.add({0, ribbon_.height()});
        viewport.add({static_cast<double>(rc.right), static_cast<double>(rc.bottom)});
        std::string why;
        featureReady(edit_.f, edit_.regions, &why);
        if (!why.empty()) why[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(why[0])));
        std::vector<RibbonButton> b{
            {kCmdFeatureOk, "OK", glyph(0xE8FB), "Keep it", "Enter", why},
            {kCmdFeatureCancel, "Cancel", glyph(0xE711), "Leave it as it was", "Esc", ""},
            {kCmdFeatureDepth, "Depth", glyph(0xED5E), "Type or write the depth", "", ""},
            {kCmdFeatureFlip, "Flip", glyph(0xE8AB), "Go the other way from the sketch", "", ""}};
        if (edit_.f.kind == FeatureKind::Cut)
            b.push_back({kCmdFeatureThrough, "Through all", glyph(0xE8C6), "Cut right through the part", "", ""});
        else
            b.push_back({kCmdFeatureSymmetric, "Symmetric", glyph(0xE7AD), "Half the depth each side of the sketch", "", ""});
        bar_.setButtons(std::move(b));
        // Clear of the arrow and its depth label.
        Rect anchor = depthLabelRect();
        Vec2 base, tip;
        Vec3 bw, tw;
        if (arrowGeometry(base, tip, bw, tw)) {
            const double r = std::max(14.0, 3.5 * display_.pxPerMm);
            anchor.add(base);
            anchor.addRect(Rect{tip.x - r, tip.y - r, tip.x + r, tip.y + r});
        }
        if (anchor.empty()) anchor.add({0.5 * rc.right, 0.5 * (ribbon_.height() + rc.bottom)});
        bar_.layout(anchor.inflated(8.0), std::max(52.0 * view_.dpi() / 96.0, 11.0 * display_.pxPerMm), viewport);
        return;
    }
    if (!sketchMode_) {
        bar_.hide();
        return;
    }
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
    if (ink().writingPending() && !ink().dragging()) {
        std::vector<RibbonButton> b;
        if (!ink().writingRecognized()) {
            b.push_back({kCmdTextDone, "Done", glyph(0xE8FB)});
        } else {
            const auto& c = ink().candidates();
            for (std::size_t i = 0; i < c.size() && i < 5; ++i) b.push_back({kCmdTextCand0 + static_cast<int>(i), c[i], ""});
            if (c.empty()) b.push_back({kCmdTextDone, "Not read", glyph(0xE783)});
            b.push_back({kCmdTextInk, "Keep ink", glyph(0xEDC6)});
        }
        b.push_back({kCmdTextCancel, "Cancel", glyph(0xE711)});
        bar_.setButtons(std::move(b));
        bar_.layout(screenRect(inkBounds(ink().writing())).inflated(6.0), btnPx, view);
        return;
    }
    // Picking the second piece or point of a dimension: only a way out.
    if (ink().pickingSecond()) {
        const Primitive* first = doc().findPrimitive(ink().selectedPrimitive());
        if (!first && !ink().selectedPieces().empty()) first = doc().findPrimitive(ink().selectedPieces().front());
        if (first) {
            bar_.setButtons({{kCmdDimToCancel, "Cancel", glyph(0xE711)}});
            bar_.layout(screenRect(bounds(*first)).inflated(10.0), btnPx, view);
            return;
        }
    }
    // A selected dimension.
    if (ink().selectedDimension() && ink().tool() == Tool::Select && !ink().dragging()) {
        for (const auto& c : doc().constraints())
            if (c.id == ink().selectedDimension()) {
                const DimensionLayout L = layoutDimension(c, doc().geometry(), ink().dimensionTextMm);
                Rect r;
                r.add(L.textCentre - Vec2{0.5 * L.textWidth, 0.5 * L.textHeight});
                r.add(L.textCentre + Vec2{0.5 * L.textWidth, 0.5 * L.textHeight});
                std::vector<RibbonButton> b{{kCmdDimEdit, "Edit value", glyph(0xE70F)},
                                            {kCmdDimDriven, "Driven", glyph(0xE72E)}};
                const Primitive* pa = doc().findPrimitive(c.p1);
                const Primitive* pb = doc().findPrimitive(c.p2);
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
    if (const auto texts = ink().selectedTexts(); texts.size() > 1 && ink().tool() == Tool::Select && !ink().dragging()) {
        Rect r;
        for (TextId id : texts)
            if (const TextItem* t = doc().findText(id)) r.addRect(ink().textBox(*t));
        bar_.setButtons({{kCmdFont, "Font", glyph(0xE8D2)},
                         {kCmdFontSize, "Size", glyph(0xE8E9)},
                         {kCmdBold, "Bold", glyph(0xE8DD)},
                         {kCmdItalic, "Italic", glyph(0xE8DB)}});
        bar_.layout(screenRect(r).inflated(6.0), btnPx, view);
        return;
    }
    if (const TextItem* t = doc().findText(ink().selectedText()); t && ink().tool() == Tool::Select && !ink().dragging()) {
        bar_.setButtons({{kCmdTextEdit, "Edit", glyph(0xE70F)},
                         {kCmdFont, "Font", glyph(0xE8D2)},
                         {kCmdFontSize, "Size", glyph(0xE8E9)},
                         {kCmdTextToInk, "To ink", glyph(0xEDC6)},
                         {kCmdTextDelete, "Delete", glyph(0xE74D)}});
        bar_.layout(screenRect(ink().textBox(*t)).inflated(6.0), btnPx, view);
        return;
    }
    // Strokes picked with the lasso (and no pieces): they can become text.
    if (ink().tool() == Tool::Select && !ink().selection().empty() && ink().selectedPieces().empty() &&
        !ink().selectedPrimitive() && !ink().dragging()) {
        Rect r;
        for (const auto& s : doc().strokes())
            if (ink().isSelected(s.id)) r.addRect(s.bounds());
        bar_.setButtons({{kCmdStrokesToText, "To text", glyph(0xE8D2)},
                         {kCmdCleanUp, "Clean up", glyph(0xEB3C)},
                         {kCmdInkToSpline, "Spline", glyph(0xE76F)}});
        bar_.layout(screenRect(r).inflated(6.0), btnPx, view);
        return;
    }
    const Primitive* p = doc().findPrimitive(ink().selectedPrimitive());
    const bool group = ink().selectedPieces().size() >= 2;
    if ((!p && !group) || ink().tool() != Tool::Select || ink().dragging() || renderer_.mode == DisplayMode::Ink) {
        bar_.hide();
        return;
    }
    Rect b;
    if (group) {
        bar_.setButtons({{kCmdPieceToSpline, "One spline", glyph(0xE76F)},
                         {kCmdMirror, "Mirror", glyph(0xE7AD)},
                         {kCmdPieceConstruction, "Construction", glyph(0xE7FD)}});
        for (PrimitiveId id : ink().selectedPieces())
            if (const Primitive* q = doc().findPrimitive(id)) b.addRect(bounds(*q));
    } else {
        // The shape button says what a tap will make it.
        const std::string next = std::string("To ") + shapeName(ink().nextShapeOfSelected());
        std::vector<RibbonButton> buttons{{kCmdPieceLineArc, next, glyph(0xE8AB)}};
        if (ink().canDimensionSelected()) buttons.push_back({kCmdDimension, "Dimension", glyph(0xED5E)});
        if (ink().canStartPairDimension()) buttons.push_back({kCmdDimTo, "Dim to", glyph(0xE72A)});
        if (ink().canStartConstrain()) buttons.push_back({kCmdConstrain, "Constrain", glyph(0xE71B)});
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
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};  // screen coordinates
    ScreenToClient(hwnd_, &p);
    const Vec2 at{static_cast<double>(p.x), static_cast<double>(p.y)};
    if (!sketchMode_ || (!horizontal && (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL))) {
        // The wheel zooms about the pointer (in sketch mode with Ctrl, as on the page).
        if (!horizontal) zoomView(at, std::pow(1.1, delta / static_cast<double>(WHEEL_DELTA)));
        return;
    }
    const double step = delta / static_cast<double>(WHEEL_DELTA) * 60.0;
    const bool sideways = horizontal || (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT);
    panView(sideways ? Vec2{horizontal ? -step : step, 0} : Vec2{0, step});
}

void MainWindow::onPaint() {
    PAINTSTRUCT ps;
    BeginPaint(hwnd_, &ps);

    renderer_.curve = ink().curve;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    Rect screen;
    screen.add({0, 0});
    screen.add({static_cast<double>(rc.right), static_cast<double>(rc.bottom)});

    syncView();
    syncInkScale();
    regenerateIfNeeded();
    if (d3d_.ready()) drawD3D();  // the solids, with depth, under everything else
    // The cache holds the scene (planes, solids, every sketch's committed
    // content); it is drawn again when any of that or the camera changes.
    CacheKey key;
    key.content = design_.contentRevision();
    key.target = cam().target;
    key.yaw = cam().yaw;
    key.pitch = cam().pitch;
    key.scale = cam().scale;
    key.perspective = cam().perspective;
    key.sketchMode = sketchMode_;
    key.centre = cam().centre;
    key.ink = inkSketch_;
    key.content = key.content * 7 + regenKey_;
    if (!(key == cacheKey_)) {
        canvas_.invalidateCache();
        cacheKey_ = key;
    }
    if (!canvas_.cacheValid() && canvas_.beginCache()) {
        drawScene(canvas_);
        canvas_.endCache();
    }
    if (canvas_.beginFrame(kPaper)) {
        drawLive(canvas_);
        if (!sketchMode_) drawHighlights(canvas_);
        if (edit_.active) drawFeatureEdit(canvas_);
        drawAxisGuides(canvas_);
        const double s = view_.dpi() / 96.0;
        drawAxisTriad(canvas_, cam(), {50.0 * s, rc.bottom - 50.0 * s}, 34.0 * s);
        layoutTree();
        tree_.setItems(ModelTree::itemsFor(design_, &regen_.results));
        const TreeItem::Kind selKind = selected_.kind == Pick::Kind::Sketch    ? TreeItem::Kind::Sketch
                                       : selected_.kind == Pick::Kind::Feature ? TreeItem::Kind::Feature
                                                                               : TreeItem::Kind::Plane;
        const std::uint64_t selId = selected_.kind == Pick::Kind::Sketch    ? selected_.sketch
                                    : selected_.kind == Pick::Kind::Plane   ? selected_.plane
                                    : selected_.kind == Pick::Kind::Feature ? selected_.feature
                                                                            : 0;
        tree_.draw(canvas_, selKind, selId, sketchMode_ ? design_.activeSketch : 0);
        if (showReadout_) {
            const float scale = static_cast<float>(s);
            const float left = static_cast<float>(tree_.bounds().maxX) + 10.f * scale;
            canvas_.drawText(readoutText(), left, static_cast<float>(ribbon_.height()) + 8.f * scale, 900.f * scale, kText);
        }
        layoutActionBar();
        bar_.draw(canvas_, [this](int id) { return commandState(id); });
        ribbon_.draw(canvas_, [this](int id) { return commandState(id); });
        // The tooltip: text about 2.8 mm high on the glass, clear of a finger by 12 mm.
        ribbon_.drawTip(canvas_, [this](int id) { return commandState(id); }, std::max(13.0 * s, 2.8 * display_.pxPerMm),
                        12.0 * display_.pxPerMm, {static_cast<double>(rc.right), static_cast<double>(rc.bottom)});
        canvas_.endFrame();
        if (d3d_.ready()) d3d_.present();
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
    if (!sketchMode_) {
        // The workspace: what is selected and what the pen and fingers do here.
        std::wstring sel = L"Nothing selected";
        if (selected_.kind == Pick::Kind::Plane) {
            if (const Plane* p = design_.findPlane(selected_.plane)) sel = widenUtf8(p->name) + L" plane selected";
        } else if (selected_.kind == Pick::Kind::Sketch) {
            if (const Sketch* k = design_.findSketch(selected_.sketch)) sel = widenUtf8(k->name) + L" selected (double-tap to edit)";
        } else if (selected_.kind == Pick::Kind::Face || selected_.kind == Pick::Kind::BodyFace) {
            sel = L"Face selected";
        } else if (selected_.kind == Pick::Kind::Feature) {
            if (const Feature* f = design_.findFeature(selected_.feature)) {
                sel = widenUtf8(f->name) + L" selected (double-tap to edit, Delete removes it)";
                if (const FeatureResult* r = regen_.resultFor(f->id); r && !r->ok)
                    sel += L"\nFailed: " + widenUtf8(r->message) + L".";
            }
        }
        const std::size_t solids = design_.allSolids().size();
        wchar_t line[300];
        std::swprintf(line, 300, L"3D workspace   %zu sketch%ls   %zu solid%ls   %ls   %.2f px/mm",
                      design_.sketches().size(), design_.sketches().size() == 1 ? L"" : L"es", solids,
                      solids == 1 ? L"" : L"s", cam().perspective ? L"perspective" : L"orthographic", cam().scale);
        std::wstring text = std::wstring(line) + L"\n" + sel;
        if (selected_.kind != Pick::Kind::None && selected_.kind != Pick::Kind::Feature)
            text += L":  Sketch (Model group) starts a sketch on it.";
        if (!regen_.mesh.empty() || !design_.features().empty()) {
            int failed = 0;
            for (const auto& r : regen_.results) failed += r.ok ? 0 : 1;
            wchar_t part[200];
            std::swprintf(part, 200, L"\nPart: %zu feature%ls, %.0f mm\u00B3%ls   kernel: %hs", design_.features().size(),
                          design_.features().size() == 1 ? L"" : L"s", regen_.mesh.volume,
                          failed ? L"  (some features failed: see the tree)" : L"", kernel_ ? kernel_->name().c_str() : "none");
            text += part;
        }
        if (edit_.active)
            text += L"\nTap the shapes to use (blue), drag the orange arrow or tap the depth to type it; OK (Enter) keeps it, Cancel (Esc) drops it.";
        if (!ink().suggestions3d().empty())
            text += L"\n3D clean up: tap a 3D label to switch it, Enter adds them, Esc drops them." +
                    (ink().note3d.empty() ? std::wstring() : L" (" + widenUtf8(ink().note3d) + L")");
        else if (!status_.empty())
            text += L"\n" + status_;
        return text +
               L"\nTap a plane or face to select it, then Sketch.  The pen draws free ink on the screen (3D clean up reads it).  "
               L"One finger turns the view, two fingers move and zoom.  Mouse: drag turns, right-drag moves, wheel zooms.  F2 hides this.";
    }
    const PenState& s = ink().penState();
    const double now = input_ ? input_->nowMs() : 0.0;
    const wchar_t* kind = s.kind == PointerKind::Pen ? L"Pen" : s.kind == PointerKind::Touch ? L"Touch" : L"Mouse";
    wchar_t line1[256];
    std::swprintf(line1, 256, L"%ls %ls   pressure %.3f%ls   tilt %+.0fÂ° %+.0fÂ°%ls%ls%ls",
                  s.inRange ? kind : L"No pen", s.inRange ? (s.inContact ? L"touching" : L"hovering") : L"",
                  s.pressure, s.hasPressure ? L"" : L" (none)", s.tiltX, s.tiltY,
                  s.hasTilt ? L"" : L" (none)", s.eraser ? L"   ERASER" : L"",
                  (s.buttons & kButtonBarrel) ? L"   BARREL" : L"");
    const Sketch* editing = design_.findSketch(design_.activeSketch);
    const std::wstring where = editing ? widenUtf8(editing->name) + L" on " + widenUtf8(design_.planeOf(*editing).name) : L"";
    wchar_t line2[300];
    std::swprintf(line2, 300,
                  L"%ls   x %.2f  y %.2f mm   %.0f msg/s  %.0f points/s   %zu strokes   pen %.2f mm   zoom %.0f%%",
                  where.c_str(), s.pos.x, s.pos.y, stats_.messagesPerSecond(now), stats_.pointsPerSecond(now),
                  doc().size(), ink().style.widthMm, view_.zoom() * 100.0);
    std::size_t accepted = 0;
    for (const auto& sg : ink().suggestions()) accepted += sg.accepted ? 1 : 0;
    wchar_t line3[256];
    std::swprintf(line3, 256, L"%ls tool   %zu selected   %zu lines/arcs/circles   %zu constraints",
                  ink().tool() == Tool::Draw ? L"Draw" : ink().tool() == Tool::Select ? L"Select" : ink().tool() == Tool::Text ? L"Text" : L"Erase",
                  ink().selection().size(),
                  doc().geometry().size(), doc().constraints().size());
    std::wstring text = std::wstring(line1) + L"\n" + line2 + L"\n" + line3 + L"\n" + screenText();
    if (!ink().suggestions().empty()) {
        wchar_t hint[200];
        std::swprintf(hint, 200, L"\n%zu suggestions (%zu on): tap a label to switch it, Enter accepts, Esc rejects all",
                      ink().suggestions().size(), accepted);
        text += hint;
        const auto& preview = ink().preview();
        if (!preview.geometry.empty())
            text += preview.solve.converged ? L"\nDashed: how it will look after Enter."
                                            : L"\nNo preview: the switched-on suggestions can't all be met together (some may conflict).";
    } else if (!status_.empty()) {
        text += L"\n" + status_;
    }
    if (ink().tool() == Tool::Select)
        text += ink().selectedPrimitive()
                    ? L"\nPiece selected: drag its dots to reshape; tap it again (or the bar's first button) for the next shape: line, arc, spline, none. Bar: Merge, Free (remove its constraints, keep joins), Delete."
                    : !ink().selectedPieces().empty()
                        ? L"\nPieces selected: \"One spline\" (P) joins a chain of them into one spline."
                        : L"\nSelect: drag a dot at a line end to reshape (the shape follows); tap a piece to select it; lasso pieces to join them into a spline; tap a constraint label (K) to delete it.";
    return text +
           L"\nC cleans up ink into geometry.  S selects (lasso or tap), D draws, E erases (or the pen's eraser end; mouse: Shift+drag).  "
           L"One finger pans, two fingers zoom (unless fingers draw).  Right-drag pans, Ctrl+wheel zooms.  Finish sketch (or Esc) goes back to 3D.  F2 hides this.";
}

void MainWindow::onCommand(int id) {
    switch (id) {
        case kCmdNew: fileNew(); break;
        case kCmdOpen: fileOpen(); break;
        case kCmdSave: fileSave(false); break;
        case kCmdSaveAs: fileSave(true); break;
        case kCmdExit: PostMessageW(hwnd_, WM_CLOSE, 0, 0); break;
        case kCmdUndo:
            // Outside sketch mode: the design's history (features, Test solid) when it was last, else the free ink.
            if (edit_.active) {
                cancelFeature();
            } else if (!sketchMode_ && history_.canUndo() && (designUndoLast_ || !undo().canUndo())) {
                history_.undo(design_);
                designUndoLast_ = history_.canUndo();
                selected_ = {};
                updateTitle();
            } else {
                ink().undo();
            }
            break;
        case kCmdRedo:
            if (!sketchMode_ && history_.canRedo() && !undo().canRedo()) {
                history_.redo(design_);
                designUndoLast_ = true;
                updateTitle();
            } else {
                ink().redo();
            }
            break;
        case kCmdClear: ink().clear(); break;
        case kCmdReadout: showReadout_ = !showReadout_; break;
        case kCmdResetView: {
            // True size: 1 mm on the plane is 1 mm on the glass at 100% zoom.
            RECT rc;
            GetClientRect(hwnd_, &rc);
            zoomView({0.5 * rc.right, 0.5 * (ribbon_.height() + rc.bottom)}, (view_.dpi() / 25.4) / std::max(cam().scale, 1e-9));
            break;
        }
        case kCmdZoomIn: zoomBy(1.25); break;
        case kCmdZoomOut: zoomBy(1.0 / 1.25); break;
        case kCmdThinner: ink().style.widthMm = std::max(0.1, ink().style.widthMm / 1.25); break;
        case kCmdThicker: ink().style.widthMm = std::min(10.0, ink().style.widthMm * 1.25); break;
        case kCmdTouchDraws: ink().touchDraws = !ink().touchDraws; break;
        case kCmdScreenSize: screenSizeDialog(); break;
        case kCmdAutoJoin: ink().autoJoin = !ink().autoJoin; break;
        case kCmdSnap: ink().snapDrag = !ink().snapDrag; break;
        case kCmdPointDelete:
            status_ = ink().deleteControlPoint() ? L"Deleted the control point; the curve was smoothed with one fewer."
                                                : L"Tap one of the spline's inner control points first (it needs at least 4).";
            break;
        case kCmdPointAdd:
            if (ink().addControlPoint()) status_ = L"Added a control point (the shape is kept).";
            break;
        case kCmdFullScreen: toggleFullScreen(); break;
        case kCmdEnterSketch: sketchOnSelection(); break;
        case kCmdExtrude: startFeature(FeatureKind::Extrude); break;
        case kCmdCut: startFeature(FeatureKind::Cut); break;
        case kCmdDelete: deleteSelected(); break;
        case kCmdFeatureOk: commitFeature(); break;
        case kCmdFeatureCancel: cancelFeature(); break;
        case kCmdFeatureFlip: edit_.f.flipped = !edit_.f.flipped; break;
        case kCmdFeatureDepth: enterFeatureDepth(); break;
        case kCmdFeatureSymmetric:
            edit_.f.depthType = edit_.f.depthType == DepthType::Symmetric ? DepthType::Blind : DepthType::Symmetric;
            break;
        case kCmdFeatureThrough:
            edit_.f.depthType = edit_.f.depthType == DepthType::ThroughAll ? DepthType::Blind : DepthType::ThroughAll;
            break;
        case kCmdFinishSketch: finishSketch(); break;
        case kCmdModelTree:
            tree_.toggle();
            break;
        case kCmdAxisGuides: axisGuides_ = !axisGuides_; break;
        case kCmdKeep3DInk: keep3dInk_ = !keep3dInk_; break;
        case kCmdFit3D:
            fit3d();
            break;
        case kCmdViewIso:
        case kCmdViewFront:
        case kCmdViewTop:
        case kCmdViewRight:
            if (sketchMode_) break;  // sketch mode looks straight at the plane
            cam().setView(id == kCmdViewIso     ? Camera3D::StandardView::Iso
                         : id == kCmdViewFront ? Camera3D::StandardView::Front
                         : id == kCmdViewTop   ? Camera3D::StandardView::Top
                                               : Camera3D::StandardView::Right);
            fit3d();
            break;
        case kCmdPerspective:
            cam().perspective = !cam().perspective;
            cam().syncScaleAndDistance(true);
            break;
        case kCmdTestSolid: addTestSolid(); break;
        case kCmdCleanUp3D: {
            syncView();
            syncInkScale();
            // Free ink lies on the screen plane it was drawn on: read it against
            // that view's X, Y and Z. Other sketches: as drawings on the page.
            const Sketch* sk = design_.findSketch(inkSketch_);
            if (sk && sk->freeInk) ink().interpret3d.view = viewAxesFor(design_.planeOf(*sk));
            else ink().interpret3d.view.reset();
            const int n = ink().cleanUp3D();
            if (n == 0) {
                status_ = L"No 3D objects found. Draw boxes, extruded shapes or cylinders in isometric or oblique view "
                          L"(verticals upright), visible edges only.";
            } else {
                std::wstring names;
                for (const auto& sg : ink().suggestions3d()) {
                    if (!names.empty()) names += L", ";
                    names += widenUtf8(sg.body.name());
                }
                status_ = std::to_wstring(n) + L" found (" + names +
                          L"). Tap a 3D label to switch it (oblique: then half depth), Enter adds them, Esc drops them.";
            }
            if (!ink().note3d.empty()) status_ += L"\n3D clean up " + widenUtf8(ink().note3d) + L".";
            if (ink().interpret3d.view) {
                const ViewAxes v = *ink().interpret3d.view;
                auto hit = [&](const Ray3& r) { return restHit(r, v); };
                for (auto& sg : ink().suggestions3dToEdit()) {
                    if (sg.body.fromView) restBody(sg.body, v, hit);
                    if (sg.cabinet && sg.cabinet->fromView) restBody(*sg.cabinet, v, hit);
                }
            }
            canvas_.invalidateCache();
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
            ink().setTool(Tool::Draw);
            break;
        case kCmdToolSelect:
            ink().setTool(Tool::Select);
            break;
        case kCmdToolErase:
            ink().setTool(Tool::Erase);
            break;
        case kCmdSelectAll:
            ink().selectAll();
            break;
        case kCmdInkToSpline: {
            syncInkScale();
            const int n = ink().inkToSplines();
            status_ = n == 0 ? L"No ink to make into splines (select strokes, or draw some)."
                             : std::to_wstring(n) + L" spline" + (n == 1 ? L"" : L"s") +
                                   L" shown dashed: Enter keeps them, Esc drops them.";
            break;
        }
        case kCmdInkAsSpline: ink().inkAsSpline = !ink().inkAsSpline; break;
        case kCmdCleanUp: {
            syncInkScale();
            if (ink().inkAsSpline) {
                onCommand(kCmdInkToSpline);
                return;
            }
            const int made = ink().cleanUp();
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
            ink().setTool(Tool::Text);
            status_ = L"Text: write with the pen (read after a 1 s pause, or tap Done), or tap an empty spot to type.";
            break;
        case kCmdTextDone:
            ink().recognizeWriting();
            if (ink().candidates().empty()) status_ = L"Couldn't read that. Keep it as ink, or cancel and write it again.";
            break;
        case kCmdTextCand0:
        case kCmdTextCand1:
        case kCmdTextCand2:
        case kCmdTextCand3:
        case kCmdTextCand4:
            if (ink().acceptWriting(static_cast<std::size_t>(id - kCmdTextCand0))) status_ = L"Text added (To ink brings the handwriting back).";
            break;
        case kCmdTextInk: ink().writingToInk(); break;
        case kCmdTextCancel: ink().cancelWriting(); break;
        case kCmdTextEdit:
            if (const TextItem* t = doc().findText(ink().selectedText()))
                openTextEdit({ink().textAnchor(*t), t->id});
            break;
        case kCmdTextToInk:
            if (!ink().textToInk(ink().selectedText())) status_ = L"That text was typed: there is no handwriting to go back to.";
            break;
        case kCmdTextDelete: ink().deleteText(ink().selectedText()); break;
        case kCmdDimension:
        case kCmdDimEdit:
            if (ink().canDimensionSelected()) ink().requestDimension();
            else status_ = L"Select a line (for its length) or an arc or circle (for its radius) first.";
            break;
        case kCmdDimDriven:
            ink().toggleDimensionDriven(ink().selectedDimension());
            break;
        case kCmdDimDelete: ink().deleteDimension(ink().selectedDimension()); break;
        case kCmdDimTo:
            if (ink().canStartPairDimension()) {
                ink().startPairDimension();
                status_ = L"Dimension to: tap the second piece or point (an end, middle or centre). Esc cancels.";
            } else {
                status_ = L"Select a piece first (or tap one of its ends, middle or centre), then Dim to.";
            }
            break;
        case kCmdDimToCancel:
            ink().cancelPairDimension();
            status_.clear();
            break;
        case kCmdDimAxis: ink().cycleDimensionAxis(ink().selectedDimension()); break;
        case kCmdConstrain:
            if (ink().canStartConstrain()) {
                ink().startConstrain();
                status_ = L"Constrain: tap the second piece or point (an end, middle or centre), or the same line "
                          L"again for horizontal / vertical. Esc cancels.";
            } else {
                status_ = L"Select a piece first (or tap one of its ends, middle or centre), then Constrain.";
            }
            break;
        case kCmdConstruction: ink().constructionMode = !ink().constructionMode; break;
        case kCmdMirror:
            if (ink().canStartMirror()) {
                ink().startMirror();
                status_ = L"Mirror: tap the line to mirror across (usually a construction line). Esc cancels.";
            } else {
                status_ = L"Select the pieces to mirror first (tap one, or lasso several), then Mirror.";
            }
            break;
        case kCmdPieceConstruction:
            if (!ink().toggleConstructionSelected()) status_ = L"Select a piece first.";
            canvas_.invalidateCache();
            break;
        case kCmdSuggest: {
            const int n = ink().suggestNow();
            wchar_t s[120];
            if (n == 0) std::swprintf(s, 120, L"No constraints to suggest.");
            else std::swprintf(s, 120, L"%d suggested: tap a label to switch it, Enter accepts, Esc rejects.", n);
            status_ = s;
            break;
        }
        case kCmdAutoSuggest: ink().suggestAfterEdits = !ink().suggestAfterEdits; break;
        case kCmdDimFlip: ink().flipDimensionAngle(ink().selectedDimension()); break;
        case kCmdStrokesToText:
            status_ = ink().lassoToText() ? L"Pick what it says, or keep it as ink."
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
            c.bold = !ink().currentTextStyle().bold;
            changeTextStyle(c);
            break;
        }
        case kCmdItalic: {
            TextStyleChange c;
            c.italic = !ink().currentTextStyle().italic;
            changeTextStyle(c);
            break;
        }
        case kCmdAbout: {
            const std::wstring about =
                L"PenSketch\n\nSketch mechanical designs with a pen, then carry them into Alibre Design.\n"
                L"Source and user guide: https://github.com/ftkalcevic/pensketch\n\nGeometry kernel: " +
                (kernelName_.empty() ? std::wstring(L"none (built without OpenCASCADE)") : widenUtf8(kernelName_)) +
                L"\n\nF1 opens the user guide.";
            MessageBoxW(hwnd_, about.c_str(), L"About PenSketch", MB_ICONINFORMATION);
            break;
        }
        case kCmdAccept:
            if (edit_.active) {
                commitFeature();
                break;
            }
            if (!ink().pendingSplines().empty()) {
                const int n = ink().acceptPendingSplines();
                status_ = std::to_wstring(n) + L" spline" + (n == 1 ? L"" : L"s") +
                          L" added: tap one (Select) to drag its control points.";
                break;
            }
            if (ink().writingPending()) {  // Enter takes the best guess (reading it first if need be)
                if (!ink().writingRecognized()) ink().recognizeWriting();
                ink().acceptWriting(0);
                break;
            }
            if (!ink().suggestions3d().empty() && ink().suggestions().empty() && acceptViewBodies()) {
                // done: they are features now
            } else if (!ink().suggestions3d().empty() && ink().suggestions().empty()) {
                const int n = ink().acceptSuggestions();
                status_ = n == 0          ? L"No 3D suggestions were switched on."
                          : sketchMode_ ? L"Solids added: Finish sketch to see them in 3D."
                                        : L"Solids added.";
                if (ink().takeAccepted3D() && !sketchMode_) fit3d();
            } else if (!ink().suggestions().empty()) {
                const int n = ink().acceptSuggestions();
                status_ = n == 0 ? L"No suggestions were switched on."
                          : ink().lastSolve().converged
                              ? L"Constraints added and the geometry tidied."
                              : L"Constraints added, but they could not all be met: some may conflict (Ctrl+Z undoes).";
            }
            break;
        case kCmdRejectAll:
            if (edit_.active) cancelFeature();
            ink().dismissSuggestions();
            break;
        case kCmdPieceLineArc:
        case kCmdShapeLine:
        case kCmdShapeArc:
        case kCmdShapeSpline:
        case kCmdShapeNone: {
            ShapeKind k = ink().nextShapeOfSelected();
            if (id == kCmdShapeArc) k = ShapeKind::Arc;
            if (id == kCmdShapeSpline) k = ShapeKind::Spline;
            if (id == kCmdShapeNone) k = ShapeKind::None;
            if (id == kCmdShapeLine) {
                const Primitive* sel = doc().findPrimitive(ink().selectedPrimitive());
                k = sel && !sel->hasEnds() ? ShapeKind::Circle : ShapeKind::Line;
            }
            const bool ok = ink().setSelectedShape(k);
            status_ = !ok ? L"That shape doesn't fit this piece."
                      : k == ShapeKind::None ? L"Back to ink: the fit was taken away (Clean up fits it again)."
                                             : std::wstring(L"Changed to: ") + widen(shapeName(k)) + L".";
            break;
        }
        case kCmdPieceToSpline:
            status_ = ink().convertSelectedToSpline() ? L"Joined into one spline."
                                                     : L"Lasso two or more pieces joined end to end first.";
            break;
        case kCmdPieceMerge:
            status_ = ink().mergeSelected() ? L"Merged with its neighbour."
                                           : L"Nothing to merge: it needs a neighbour in line (or on the same circle).";
            break;
        case kCmdPieceUnconstrain: {
            const int n = ink().removeSelectedConstraints();
            wchar_t s[80];
            std::swprintf(s, 80, L"Removed %d constraints (joins kept).", n);
            status_ = s;
            break;
        }
        case kCmdPieceDelete:
            // With a spline's control point picked, Del deletes that point.
            if (ink().selectedText()) {
                ink().deleteText(ink().selectedText());
            } else if (ink().canDeleteControlPoint()) {
                ink().deleteControlPoint();
                status_ = L"Deleted the control point; the curve was smoothed with one fewer.";
            } else if (ink().deleteSelectedPrimitive()) {
                status_ = L"Deleted the piece (Ctrl+Z brings it back).";
            }
            break;
        case kCmdEscape:
            if (edit_.active) {
                cancelFeature();
            } else if (ink().pickingSecond()) {
                ink().cancelPairDimension();
                status_.clear();
            } else if (ink().writingPending()) ink().cancelWriting();
            else if (!ink().suggestions().empty() || !ink().suggestions3d().empty() || !ink().pendingSplines().empty())
                ink().dismissSuggestions();
            else if (!ink().selection().empty() || ink().selectedPrimitive()) ink().clearSelection();
            else if (sketchMode_ && ink().tool() != Tool::Draw) ink().setTool(Tool::Draw);
            else if (sketchMode_) finishSketch();  // nothing pending: back to 3D
            else {
                selected_ = {};
                status_.clear();
            }
            break;
    }
    afterChange();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::openTextEdit(const InkController::TextEditRequest& r) {
    if (textEdit_) closeTextEdit(true);
    textEditFor_ = r;
    const TextItem* existing = r.edit ? doc().findText(r.edit) : nullptr;
    const double heightMm = existing ? existing->heightMm : ink().textStyle.heightMm;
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
        if (textEditFor_.edit) ink().setTextString(textEditFor_.edit, text);
        else if (!text.empty()) ink().addText(textEditFor_.at, text);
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
    std::vector<Stroke> strokes = ink().writing();
    if (strokes.empty())
        for (const auto& s : doc().strokes())
            if (ink().isSelected(s.id)) strokes.push_back(s);
    if (strokes.empty())
        for (const auto& s : doc().strokes())
            if (!doc().isConverted(s.id)) strokes.push_back(s);
    if (strokes.empty()) {
        MessageBoxW(hwnd_, L"Write something first (Text tool, or lasso some strokes).", kAppName, MB_ICONINFORMATION);
        return;
    }
    showScreenInfo(hwnd_, recognizerTrialReport(strokes));
}

void MainWindow::screenSizeDialog() {
    ink().cancel();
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
        ink().setTextStyle(textEditFor_.edit, c);
    } else if (textEdit_) {
        ink().clearSelection();
        ink().applyTextStyle(c);
    } else {
        const bool changed = ink().applyTextStyle(c);
        if (!changed && ink().selectedTexts().empty()) {
            const TextStyle s = ink().currentTextStyle();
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
    const std::wstring current = widenUtf8(ink().currentTextStyle().font);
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
    const double cur = ink().currentTextStyle().heightMm;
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
    const TextStyle s = ink().currentTextStyle();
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
    TextStyle s = ink().textStyle;
    if (const TextItem* t = textEditFor_.edit ? doc().findText(textEditFor_.edit) : nullptr)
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
    ink().cancel();
    status_.clear();
    const bool angle = r.kind == ConstraintType::Angle;
    const wchar_t* title = angle ? L"Angle" : r.radius ? L"Radius" : r.piece2 ? L"Distance" : L"Length";
    const auto v = showNumberPad(hwnd_, title, r.value, r.radius, &recognizer_, display_.pxPerMm,
                                 angle ? L"\u00B0" : L"mm");
    if (!v) return;
    const auto result = r.piece2 ? ink().setPairDimension(r, *v) : ink().setDimension(r.piece, *v);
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
        ink().applyConstrain(r, *pick);
        status_ = L"Symmetric: tap the line to mirror about (usually a construction line). Esc cancels.";
    } else {
        switch (ink().applyConstrain(r, *pick)) {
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

// ---- The 3D workspace ----

void MainWindow::sync3dViewport() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const double top = ribbon_.height();
    cam().centre = {0.5 * rc.right, 0.5 * (top + rc.bottom)};
    cam().viewportHeight = std::max(1.0, rc.bottom - top);
}



void MainWindow::fit3d() {
    sync3dViewport();
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const double w = rc.right, h = std::max(1.0, rc.bottom - ribbon_.height());
    if (sketchMode_) {
        // The sketch's content, still looking straight at its plane.
        const Sketch* sk = design_.findSketch(design_.activeSketch);
        Rect r = doc().bounds();
        for (const auto& g : doc().geometry()) r.addRect(bounds(g));
        if (!sk || r.empty()) return;
        const Plane& pl = design_.planeOf(*sk);
        const Vec2 c{0.5 * (r.minX + r.maxX), 0.5 * (r.minY + r.maxY)};
        cam().target = pl.sketchToWorld(c);
        cam().scale = 0.85 * std::min(w / std::max(r.width(), 10.0), h / std::max(r.height(), 10.0));
        cam().syncScaleAndDistance(true);
        clampSketchZoom();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    // Everything there is and the origin; with nothing yet, the origin planes.
    Box3 b = design_.bounds();
    if (b.empty()) {
        const double half = design_.planeDisplayHalfSize();
        b.add({-half, -half, -half});
        b.add({half, half, half});
    }
    b.add({0, 0, 0});
    cam().fit(b, w, h);
    cam().scale *= 1.3;  // fit leaves room for a sphere round it; boxes fill less
    cam().syncScaleAndDistance(true);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::addTestSolid() {
    // A plate with a boss on top and a motor-like cylinder lying beside it:
    // the design's own solids (one undo step outside sketch mode).
    Document& root = design_.designContent();
    const DesignSnapshot before = snapshotOf(design_);
    std::vector<Solid> after = root.solids();
    Solid plate = Solid::box({0, 0, 0}, {80, 50, 10});
    Solid boss = Solid::cylinder({22, 25, 10}, {0, 0, 1}, 12, 20);
    Solid motor = Solid::cylinder({42, 25, 22}, {1, 0, 0}, 12, 34);
    for (Solid* s : {&plate, &boss, &motor}) {
        s->id = root.newSolidId() + 1000000;  // apart from sketch solids' ids
        after.push_back(*s);
    }
    root.setSolids(after);
    history_.record("Test solid", before, snapshotOf(design_));
    designUndoLast_ = true;
    if (!sketchMode_) fit3d();
    updateTitle();
}

bool MainWindow::navPointer(UINT msg, WPARAM wp, LPARAM lp) {
    // Fingers outside sketch mode: one turns the view, two move and pinch to
    // zoom; a quick tap picks (selects a plane, face or sketch).
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    const Vec2 p = clientPoint(lp);
    const double now = input_ ? input_->nowMs() : 0.0;
    auto it = nav_.find(id);
    if (it == nav_.end()) {
        if (msg != WM_POINTERDOWN) return false;
        POINTER_INPUT_TYPE type = PT_POINTER;
        if (!GetPointerType(id, &type) || type != PT_TOUCH) return false;
        if (ink().penInRange() || pending_.id != kNoPointer) return true;  // a palm while the pen is near
        NavPointer np;
        np.last = np.down = p;
        np.downMs = now;
        nav_[id] = np;
        return true;
    }
    switch (msg) {
        case WM_POINTERUPDATE: {
            sync3dViewport();
            if (distance(p, it->second.down) > 3.0 * display_.pxPerMm) it->second.moved = true;
            if (nav_.size() >= 2) {
                auto a = nav_.begin();
                auto b = std::next(a);
                const Vec2 oldMid = (a->second.last + b->second.last) * 0.5;
                const double oldGap = distance(a->second.last, b->second.last);
                it->second.last = p;
                const Vec2 mid = (a->second.last + b->second.last) * 0.5;
                const double gap = distance(a->second.last, b->second.last);
                a->second.moved = b->second.moved = true;
                panView(mid - oldMid);
                if (oldGap > 1.0 && gap > 1.0) zoomView(mid, gap / oldGap);
            } else {
                const Vec2 d = p - it->second.last;
                it->second.last = p;
                if (it->second.moved) {
                    cam().orbit(d.x, d.y);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
            }
            return true;
        }
        case WM_POINTERUP: {
            const NavPointer np = it->second;
            const bool alone = nav_.size() == 1;
            nav_.erase(it);
            if (alone && !np.moved && now - np.downMs < 600.0) selectPick(pickUnder(np.down), np.down, now);
            return true;
        }
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED:
            nav_.erase(it);
            return true;
        default:
            return true;
    }
}

// ---- Sketches and their ink controllers ----

MainWindow::SketchSession& MainWindow::sessionFor(SketchId id) {
    auto it = sessions_.find(id);
    if (it != sessions_.end()) return *it->second;
    Sketch* sk = design_.findSketch(id);
    if (!sk) return *scratch_;
    auto s = std::make_unique<SketchSession>();
    s->doc = &sk->content;
    s->ink = std::make_unique<InkController>(sk->content, s->undo);
    SketchSession& r = *s;
    sessions_[id] = std::move(s);
    return r;
}

MainWindow::SketchSession& MainWindow::current() const {
    if (inkSketch_) {
        auto it = sessions_.find(inkSketch_);
        if (it != sessions_.end()) return *it->second;
    }
    return *scratch_;
}

void MainWindow::activateInk(SketchId id) {
    if (id && !design_.findSketch(id)) id = 0;
    if (id == inkSketch_) return;
    InkController& from = ink();
    from.cancel();
    InkController& to = id ? *sessionFor(id).ink : *scratch_->ink;
    // The user's settings go with the pen from sketch to sketch.
    to.style = from.style;
    to.curve = from.curve;
    to.eraserRadiusMm = from.eraserRadiusMm;
    to.touchDraws = from.touchDraws;
    to.autoJoin = from.autoJoin;
    to.snapDrag = from.snapDrag;
    to.suggestAfterEdits = from.suggestAfterEdits;
    to.constructionMode = from.constructionMode;
    to.textStyle = from.textStyle;
    to.textPauseMs = from.textPauseMs;
    to.recognizer = from.recognizer;
    to.interpret3d = from.interpret3d;
    to.inkAsSpline = from.inkAsSpline;
    if (!sketchMode_ && to.tool() != Tool::Draw) to.setTool(Tool::Draw);  // free ink is drawn
    inkSketch_ = id;
    syncView();
    canvas_.invalidateCache();
}

const Plane& MainWindow::inkPlane() const {
    if (const Sketch* s = design_.findSketch(inkSketch_)) return design_.planeOf(*s);
    return scratchPlane_;
}

Vec2 MainWindow::toSketch(Vec2 screenPx) const {
    if (const auto q = screenToSketch(cam(), inputPlane_, screenPx)) return *q;
    return view_.toDocument(screenPx);  // the plane seen edge on: the nearest sensible answer
}

void MainWindow::syncView() {
    sync3dViewport();
    scratchPlane_ = Plane::facing(cam());
    view_ = sketchView(cam(), inkPlane(), view_.dpi());
    inputPlane_ = inkPlane();
}

bool MainWindow::dirty() const {
    if (designDirty_ || !history_.isClean() || !scratch_->undo.isClean()) return true;
    for (const auto& [id, s] : sessions_)
        if (!s->undo.isClean()) return true;
    return false;
}

void MainWindow::markClean() {
    designDirty_ = false;
    history_.markClean();
    scratch_->undo.markClean();
    for (auto& [id, s] : sessions_) s->undo.markClean();
    updateTitle();
}

void MainWindow::resetDesign(Design d) {
    ink().cancel();
    animating_ = false;
    KillTimer(hwnd_, kAnimTimer);
    activateInk(0);
    sessions_.clear();  // before the sketches they point into go
    scratch_->ink->dismissSuggestions();
    scratch_->ink->clearSelection();
    scratch_->undo.clear();
    design_ = std::move(d);
    design_.activeSketch = 0;
    sketchMode_ = false;
    freeInk_ = 0;
    history_.clear();
    designUndoLast_ = false;
    edit_ = {};
    regenKey_ = ~0ull;
    designDirty_ = false;
    selected_ = hover_ = lastTap_ = {};
    pending_ = {};
    nav_.clear();
    status_.clear();
    cacheKey_ = {};
    setRibbonMode();
    canvas_.invalidateCache();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ---- Sketch mode ----

void MainWindow::clampSketchZoom() {
    // The 2D tools' zoom range (the ViewTransform's), so the plane and the page agree.
    const double ppmAt100 = view_.dpi() / 25.4;
    const double lo = ViewTransform::kMinZoom * ppmAt100, hi = ViewTransform::kMaxZoom * ppmAt100;
    const double clamped = std::clamp(cam().scale, lo, hi);
    if (clamped != cam().scale) {
        cam().scale = clamped;
        cam().syncScaleAndDistance(true);
    }
}

void MainWindow::enterSketch(SketchId id) {
    Sketch* sk = design_.findSketch(id);
    if (!sk) return;
    ink().cancel();
    if (!sketchMode_) savedCamera_ = animating_ ? animTo_ : cam();
    sketchMode_ = true;
    design_.activeSketch = id;
    activateInk(id);
    ink().setTool(Tool::Draw);
    selected_ = hover_ = {};
    nav_.clear();
    pending_ = {};
    gesture_.reset();

    // Look straight at the plane (its X to the right): at the sketch's
    // content, or at the point of the plane nearest where we were looking.
    const Plane& pl = design_.planeOf(*sk);
    Camera3D to = lookingAt(cam(), pl, pl.toWorld(pl.fromWorld(cam().target)));
    Rect r = sk->content.bounds();
    for (const auto& g : sk->content.geometry()) r.addRect(bounds(g));
    if (!r.empty()) {
        RECT rc;
        GetClientRect(hwnd_, &rc);
        const double w = rc.right, h = std::max(1.0, rc.bottom - ribbon_.height());
        to.target = pl.sketchToWorld({0.5 * (r.minX + r.maxX), 0.5 * (r.minY + r.maxY)});
        to.scale = 0.85 * std::min(w / std::max(r.width(), 20.0), h / std::max(r.height(), 20.0));
    }
    const double ppmAt100 = view_.dpi() / 25.4;
    to.scale = std::clamp(to.scale, ViewTransform::kMinZoom * ppmAt100, ViewTransform::kMaxZoom * ppmAt100);
    to.syncScaleAndDistance(true);
    animateTo(to);

    setRibbonMode();
    status_ = L"Sketching on " + widenUtf8(pl.name) + L": every 2D tool works here. Finish sketch (or Esc) goes back to 3D.";
    updateTitle();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::sketchOnSelection() {
    if (sketchMode_) return;
    switch (selected_.kind) {
        case Pick::Kind::Sketch: enterSketch(selected_.sketch); return;
        case Pick::Kind::Plane: {
            Sketch& s = design_.addSketch(selected_.plane);
            designDirty_ = true;
            enterSketch(s.id);
            return;
        }
        case Pick::Kind::Face: {
            const auto solids = design_.allSolids();
            const Solid* solid = findSolid(solids, selected_.solid);
            const auto fp = solid ? facePlane(*solid, selected_.face) : std::nullopt;
            if (!fp) {
                status_ = L"That face isn't flat: pick a flat face or a plane.";
                return;
            }
            Plane p = *fp;
            p.name = "Face plane " + std::to_string(design_.planes().size() - 2);
            const PlaneId pid = design_.addPlane(p);
            Sketch& s = design_.addSketch(pid);
            designDirty_ = true;
            enterSketch(s.id);
            return;
        }
        case Pick::Kind::BodyFace: {
            const auto& faces = regen_.mesh.faces;
            if (selected_.face < 0 || selected_.face >= static_cast<int>(faces.size()) ||
                !faces[static_cast<std::size_t>(selected_.face)].planar) {
                status_ = L"That face isn't flat: pick a flat face or a plane.";
                return;
            }
            Plane p = faces[static_cast<std::size_t>(selected_.face)].plane;
            p.attached = true;  // it follows the face when the part is rebuilt
            p.face = faces[static_cast<std::size_t>(selected_.face)].tag;
            p.name = "Face plane " + std::to_string(design_.planes().size() - 2);
            const PlaneId pid = design_.addPlane(p);
            Sketch& s = design_.addSketch(pid);
            designDirty_ = true;
            enterSketch(s.id);
            return;
        }
        case Pick::Kind::Feature:
            if (const Feature* f = design_.findFeature(selected_.feature)) enterSketch(f->sketch);
            return;
        case Pick::Kind::None:
            status_ = L"Tap a plane (or a flat face of a solid) first, then Sketch.";
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
    }
}

void MainWindow::finishSketch() {
    if (!sketchMode_) return;
    ink().cancel();
    ink().dismissSuggestions();
    if (ink().writingPending()) ink().cancelWriting();
    ink().clearSelection();
    if (textEdit_) closeTextEdit(true);
    const SketchId id = design_.activeSketch;
    sketchMode_ = false;
    design_.activeSketch = 0;
    Sketch* sk = design_.findSketch(id);
    const bool empty = sk && sk->content.empty() && sk->content.geometry().empty() && sk->content.texts().empty() &&
                       sk->content.solids().empty() && !sessionFor(id).undo.canUndo();
    activateInk(freeInk_);
    if (empty) {  // started and never drawn in: it goes again
        sessions_.erase(id);
        design_.removeSketch(id);
        if (freeInk_ == id) freeInk_ = 0;
    }
    animateTo(savedCamera_);
    setRibbonMode();
    selected_ = {};
    if (!empty && design_.findSketch(id)) {
        selected_.kind = Pick::Kind::Sketch;
        selected_.sketch = id;
    }
    status_.clear();
    updateTitle();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

SketchId MainWindow::freeInkForView(bool create) {
    if (const Sketch* f = design_.findSketch(freeInk_); f && facesPlane(cam(), design_.planeOf(*f), 0.5))
        return freeInk_;
    if (!create) return 0;
    Plane p = Plane::facing(cam());
    p.name = "Screen plane " + std::to_string(design_.planes().size() - 2);
    const PlaneId pid = design_.addPlane(p);
    freeInk_ = design_.addSketch(pid, {}, true).id;
    designDirty_ = true;
    return freeInk_;
}

void MainWindow::setRibbonMode() {
    ribbon_ = Ribbon(buildRibbonGroups(sketchMode_));
    ribbon_.setLabel(kCmdFullScreen, fullScreen_ ? "Exit full" : "Full screen");
    ribbon_.setGlyph(kCmdFullScreen, glyph(fullScreen_ ? 0xE73F : 0xE740));
    layoutRibbon();
    updateTextControls();
}

// ---- The camera ----

void MainWindow::animateTo(const Camera3D& to) {
    sync3dViewport();
    animFrom_ = cam();
    animTo_ = to;
    animTo_.centre = cam().centre;
    animTo_.viewportHeight = cam().viewportHeight;
    animStartMs_ = input_ ? input_->nowMs() : 0.0;
    animating_ = true;
    SetTimer(hwnd_, kAnimTimer, 15, nullptr);
    stepAnimation();
}

void MainWindow::stepAnimation() {
    if (!animating_) {
        KillTimer(hwnd_, kAnimTimer);
        return;
    }
    const double t = ((input_ ? input_->nowMs() : 0.0) - animStartMs_) / kAnimMs;
    const Vec2 centre = cam().centre;
    const double vh = cam().viewportHeight;
    cam() = t >= 1.0 ? animTo_ : blendCameras(animFrom_, animTo_, easeInOut(t));
    cam().centre = centre;
    cam().viewportHeight = vh;
    if (t >= 1.0) {
        animating_ = false;
        KillTimer(hwnd_, kAnimTimer);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::panView(Vec2 d) {
    animating_ = false;
    sync3dViewport();
    cam().pan(d.x, d.y);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::zoomView(Vec2 at, double factor) {
    animating_ = false;
    sync3dViewport();
    cam().zoomAbout(at, factor);
    if (sketchMode_) clampSketchZoom();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ---- Picking and the model tree ----

void MainWindow::layoutTree() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const double s = view_.dpi() / 96.0;
    const double row = std::max(34.0 * s, 8.0 * display_.pxPerMm);    // a finger's width on the glass
    const double width = std::max(210.0 * s, 46.0 * display_.pxPerMm);
    tree_.layout({6.0 * s, ribbon_.height() + 6.0 * s}, width, row, rc.bottom - 8.0 * s);
}

bool MainWindow::treePointer(UINT msg, WPARAM wp, LPARAM lp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    const Vec2 p = clientPoint(lp);
    switch (msg) {
        case WM_POINTERDOWN:
            if (!tree_.contains(p)) return false;
            treePointerId_ = id;
            treePressed_ = tree_.hitTest(p);
            return true;
        case WM_POINTERUPDATE:
            if (id == treePointerId_) return true;
            if (IS_POINTER_INCONTACT_WPARAM(wp)) return false;
            if (tree_.contains(p)) {  // a pen held above a row
                if (tree_.hover(p)) InvalidateRect(hwnd_, nullptr, FALSE);
                return true;
            }
            if (tree_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            return false;
        case WM_POINTERUP: {
            if (id != treePointerId_) return false;
            treePointerId_ = kNoPointer;
            const int row = tree_.hitTest(p);
            if (row == treePressed_ && row != ModelTree::kNone) treeTap(row, input_ ? input_->nowMs() : 0.0);
            treePressed_ = ModelTree::kNone;
            return true;
        }
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED:
            if (tree_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            if (id != treePointerId_) return false;
            treePointerId_ = kNoPointer;
            return true;
        default:
            return false;
    }
}

bool MainWindow::treeMouse(UINT msg, WPARAM wp, LPARAM lp) {
    const Vec2 p{static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp))};
    switch (msg) {
        case WM_LBUTTONDOWN:
            if (!tree_.contains(p)) return false;
            treeMouseDown_ = true;
            treePressed_ = tree_.hitTest(p);
            SetCapture(hwnd_);
            return true;
        case WM_LBUTTONUP: {
            if (!treeMouseDown_) return false;
            treeMouseDown_ = false;
            ReleaseCapture();
            const int row = tree_.hitTest(p);
            if (row == treePressed_ && row != ModelTree::kNone) treeTap(row, input_ ? input_->nowMs() : 0.0);
            treePressed_ = ModelTree::kNone;
            return true;
        }
        case WM_MOUSEMOVE:
            if (treeMouseDown_) return true;
            if (tree_.contains(p) && !(wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON))) {
                if (!trackingMouseLeave_) {
                    TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
                    trackingMouseLeave_ = TrackMouseEvent(&t) != FALSE;
                }
                if (tree_.hover(p)) InvalidateRect(hwnd_, nullptr, FALSE);
                setHover({});
                return true;
            }
            if (tree_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            return false;
        default:
            return false;
    }
}

void MainWindow::treeTap(int row, double nowMs) {
    if (row == ModelTree::kHeader) {
        tree_.toggle();
        InvalidateRect(hwnd_, nullptr, FALSE);
        updateMenu();
        return;
    }
    if (row < 0 || static_cast<std::size_t>(row) >= tree_.items().size()) return;
    const TreeItem& it = tree_.items()[static_cast<std::size_t>(row)];
    Pick p;
    if (it.kind == TreeItem::Kind::Plane) {
        p.kind = Pick::Kind::Plane;
        p.plane = it.id;
    } else if (it.kind == TreeItem::Kind::Sketch) {
        p.kind = Pick::Kind::Sketch;
        p.sketch = it.id;
    } else if (it.kind == TreeItem::Kind::Feature) {
        p.kind = Pick::Kind::Feature;
        p.feature = it.id;
    } else {
        return;
    }
    const Rect r = tree_.rowRect(row);
    selectPick(p, {0.5 * (r.minX + r.maxX), 0.5 * (r.minY + r.maxY)}, nowMs);
}

Pick MainWindow::pickUnder(Vec2 screenPx) const {
    if (ribbon_.contains(screenPx) || tree_.contains(screenPx)) return {};
    PickOptions o;
    o.sketchTolPx = std::max(6.0, 2.0 * display_.pxPerMm);
    o.part = &regen_.mesh;
    return pickAt(design_, cam(), screenPx, o);
}

void MainWindow::setHover(const Pick& p) {
    if (p == hover_) return;
    hover_ = p;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::selectPick(const Pick& p, Vec2 at, double nowMs) {
    if (edit_.active) {
        toggleRegionAt(at);
        return;
    }
    // A second tap on the same sketch (or feature) soon after edits it.
    const bool twice = (p.kind == Pick::Kind::Sketch || p.kind == Pick::Kind::Feature) && lastTap_ == p && nowMs - lastTapMs_ < 550.0 &&
                       distance(at, lastTapAt_) < 6.0 * display_.pxPerMm;
    lastTap_ = p;
    lastTapMs_ = nowMs;
    lastTapAt_ = at;
    if (twice && p.kind == Pick::Kind::Feature) {
        lastTap_ = {};
        editFeature(p.feature);
        return;
    }
    if (twice) {
        lastTap_ = {};
        if (sketchMode_ && design_.activeSketch == p.sketch) return;
        if (sketchMode_) finishSketch();
        enterSketch(p.sketch);
        return;
    }
    if (sketchMode_) return;  // in sketch mode the pen and fingers belong to the sketch
    selected_ = p;
    status_.clear();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ---- Drawing the workspace ----

namespace {

const Color kPlaneColours[3] = {{0.20f, 0.42f, 0.85f, 1.f}, {0.20f, 0.60f, 0.32f, 1.f}, {0.85f, 0.32f, 0.28f, 1.f}};
const Color kHoverColour{0.16f, 0.42f, 0.80f, 1.f};
const Color kSelectColour{0.95f, 0.55f, 0.10f, 1.f};

Color withAlpha(Color c, float a) {
    c.a = a;
    return c;
}

bool projectAll(const Camera3D& cam, const std::vector<Vec3>& pts, std::vector<Vec2>& out) {
    out.clear();
    for (const Vec3& p : pts) {
        const auto q = cam.project(p);
        if (cam.perspective && q.depth <= 1e-6) return false;
        out.push_back(q.screen);
    }
    return true;
}

std::vector<Vec3> planeSquare(const Plane& p, double h) {
    return {p.toWorld({-h, -h}), p.toWorld({h, -h}), p.toWorld({h, h}), p.toWorld({-h, h})};
}

}  // namespace

void MainWindow::drawPlanes(Canvas& c) {
    const double h = design_.planeDisplayHalfSize();
    const double s = view_.dpi() / 96.0;
    const float fillA = sketchMode_ ? 0.02f : 0.045f, edgeA = sketchMode_ ? 0.18f : 0.45f;
    std::vector<Vec2> scr;
    for (const Plane& p : design_.planes()) {
        if (!p.isOrigin()) continue;
        if (sketchMode_ && p.id == inkPlane().id) continue;  // the grid shows it
        const Color col = kPlaneColours[p.id - kPlaneXY];
        if (!projectAll(cam(), planeSquare(p, h), scr)) continue;
        if (!d3d_.ready()) {  // with Direct3D the squares are drawn there, behind solids as they should be
            c.fillPolygon(scr, withAlpha(col, fillA));
            c.strokePolyline(scr, withAlpha(col, edgeA), 1.2 * s, true);
        }
        // Its name, inside the corner at +X +Y.
        const auto at = cam().project(p.toWorld({h * 0.86, h * 0.90}));
        if (!sketchMode_ && (!cam().perspective || at.depth > 0)) {
            Rect box;
            box.add(at.screen - Vec2{22 * s, 9 * s});
            box.add(at.screen + Vec2{22 * s, 9 * s});
            c.drawText(box, p.name, 12.0 * s, withAlpha(col, 0.85f), Canvas::Font::Ui);
        }
    }
    // The origin: a dot and short X / Y / Z axes.
    const double ax = h * 0.22;
    const Vec2 o = cam().project({0, 0, 0}).screen;
    const Color axes[3] = {{0.85f, 0.2f, 0.2f, 0.9f}, {0.2f, 0.65f, 0.25f, 0.9f}, {0.2f, 0.35f, 0.9f, 0.9f}};
    const Vec3 dirs[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; ++i) c.strokePolyline({o, cam().project(dirs[i] * ax).screen}, axes[i], 1.6 * s, false);
    c.fillCircle(o, 3.0 * s, Color{0.2f, 0.2f, 0.25f, 0.9f});
}

void MainWindow::drawPlaneGrid(Canvas& c) {
    // A grid on the sketch's plane, every 1, 2 or 5 x 10^n mm, at least ~12 px apart.
    const Plane& pl = inkPlane();
    const double ppm = std::max(view_.pixelsPerMm(), 1e-6);
    const double target = 12.0 * view_.dpi() / 96.0 / ppm;
    double step = 1.0;
    for (double base = 0.001; base < 1e6; base *= 10) {
        bool done = false;
        for (double m : {1.0, 2.0, 5.0})
            if (base * m >= target) {
                step = base * m;
                done = true;
                break;
            }
        if (done) break;
    }
    RECT rc;
    GetClientRect(hwnd_, &rc);
    Rect area;
    for (Vec2 corner : {Vec2{0, ribbon_.height()}, Vec2{static_cast<double>(rc.right), ribbon_.height()},
                        Vec2{static_cast<double>(rc.right), static_cast<double>(rc.bottom)},
                        Vec2{0, static_cast<double>(rc.bottom)}})
        if (const auto q = screenToSketch(cam(), pl, corner)) area.add(*q);
    if (area.empty()) return;
    const double x0 = std::floor(area.minX / step) * step, x1 = std::ceil(area.maxX / step) * step;
    const double y0 = std::floor(area.minY / step) * step, y1 = std::ceil(area.maxY / step) * step;
    if ((x1 - x0) / step > 600 || (y1 - y0) / step > 600) return;
    const Color minor{0.90f, 0.90f, 0.92f, 1.f}, major{0.80f, 0.81f, 0.86f, 1.f};
    auto line = [&](Vec2 a, Vec2 b, const Color& col, double w) {
        c.strokePolyline({sketchToScreen(cam(), pl, a), sketchToScreen(cam(), pl, b)}, col, w, false);
    };
    for (double x = x0; x <= x1 + 1e-9; x += step) {
        const bool big = std::fabs(std::remainder(x, step * 5)) < step * 0.01;
        line({x, y0}, {x, y1}, big ? major : minor, 1.0);
    }
    for (double y = y0; y <= y1 + 1e-9; y += step) {
        const bool big = std::fabs(std::remainder(y, step * 5)) < step * 0.01;
        line({x0, y}, {x1, y}, big ? major : minor, 1.0);
    }
    // The plane's own axes through its origin.
    line({x0, 0}, {x1, 0}, Color{0.85f, 0.45f, 0.45f, 0.8f}, 1.4);
    line({0, y0}, {0, y1}, Color{0.40f, 0.70f, 0.45f, 0.8f}, 1.4);
}

void MainWindow::drawScene(Canvas& c) {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    Rect screen;
    screen.add({0, 0});
    screen.add({static_cast<double>(rc.right), static_cast<double>(rc.bottom)});
    if (sketchMode_) drawPlaneGrid(c);
    drawPlanes(c);
    if (!d3d_.ready()) {
        drawSolids(c, design_.allSolids(), cam());
        drawMesh(c, regen_.mesh.positions, regen_.mesh.normals, regen_.mesh.indices, cam());
    }
    // Every sketch on its plane, through the camera; others dimmed while one is edited.
    for (const Sketch& sk : design_.sketches()) {
        const Plane& pl = design_.planeOf(sk);
        const bool mine = sk.id == inkSketch_;
        const ViewTransform flat = mine ? view_ : sketchView(cam(), pl, view_.dpi());
        PlaneCanvas pc(c, cam(), pl, flat);
        SceneRenderer r = renderer_;
        r.showConstraints = renderer_.showConstraints && mine && sketchMode_;
        r.hiddenStrokes = strokesShownIn3D(sk.id);
        if (sketchMode_ && !mine) pc.setFade(0.6f, kPaper);
        else if (!sketchMode_ && !design_.featuresUsing(sk.id).empty()) pc.setFade(0.45f, kPaper);  // made into a feature
        const bool headOn = mine && sketchMode_ && facesPlane(cam(), pl);
        r.drawDocument(pc, sk.content, flat, headOn ? screen : Rect{},
                       mine ? ink().selection() : std::vector<StrokeId>{});
    }
    drawKeptInk3D(c);
}

std::vector<StrokeId> MainWindow::strokesShownIn3D(SketchId sketch) const {
    std::vector<StrokeId> out;
    for (const Ink3D& k : design_.ink3d)
        if (k.sketch == sketch && design_.findFeature(k.feature)) out.insert(out.end(), k.strokeIds.begin(), k.strokeIds.end());
    // While 3D clean up's suggestions wait: their ink is shown lifted onto them.
    if (sketch == inkSketch_ && !sketchMode_)
        for (const auto& sg : ink().suggestions3d())
            if (sg.state != 2 && sg.shown().fromView) out.insert(out.end(), sg.shown().strokes.begin(), sg.shown().strokes.end());
    return out;
}

const Sketch* MainWindow::freeInkSketchInUse() const {
    const Sketch* s = design_.findSketch(inkSketch_);
    return s && s->freeInk ? s : nullptr;
}

std::optional<double> MainWindow::restHit(const Ray3& ray, const ViewAxes& view) const {
    std::optional<double> best;
    auto take = [&](std::optional<double> t) {
        if (t && (!best || *t < *best)) best = t;
    };
    // Only what faces up: a drawing rests on its lowest face, so the upright
    // XZ and YZ planes, and the walls of the part, are not under it.
    constexpr double kUp = 0.5;
    if (!regen_.mesh.empty())
        if (const auto h = rayMesh(ray, regen_.mesh)) {
            const auto& faces = regen_.mesh.faces;
            const bool flat = h->face >= 0 && static_cast<std::size_t>(h->face) < faces.size() &&
                              faces[static_cast<std::size_t>(h->face)].planar;
            if (!flat || faces[static_cast<std::size_t>(h->face)].plane.normal.z > kUp) take(h->t);
        }
    for (const Solid& so : design_.allSolids())
        if (const auto h = raySolid(ray, so); h && h->normal.z > kUp) take(h->t);
    // The ground (everywhere, not only its square), seen from above.
    if (ray.dir.z < -1e-9) take(-ray.origin.z / ray.dir.z);
    if (!best) {
        const double d = dot(ray.dir, view.toViewer);
        if (std::fabs(d) > 1e-9) take(-dot(ray.origin, view.toViewer) / d);
    }
    return best;
}

void MainWindow::drawSuggestionsIn3D(Canvas& c) {
    if (ink().suggestions3d().empty()) return;
    const double s = view_.dpi() / 96.0;
    const Vec3 toViewer = -cam().forward();
    const Sketch* fsk = freeInkSketchInUse();
    std::vector<Vec2> scr;
    auto project = [&](const std::vector<Vec3>& pts) {
        scr.clear();
        for (const Vec3& p : pts) {
            const auto q = cam().project(p);
            if (cam().perspective && q.depth <= 1e-6) return false;
            scr.push_back(q.screen);
        }
        return true;
    };
    for (const auto& sg : ink().suggestions3d()) {
        const Body3D& b = sg.shown();
        const bool on = sg.state != 2;
        const Color col = on ? renderer_.suggestionColor : renderer_.rejectedColor;
        // Faint faces towards the viewer, then the edges: seen dashed, hidden fainter.
        if (on)
            for (const Facet& f : tessellate(b.solid, 32).facets)
                if (dot(f.normal, toViewer) > 0 && project(f.pts)) c.fillPolygon(scr, Color{col.r, col.g, col.b, 0.10f});
        for (const auto& e : wireframe(b.solid, toViewer)) {
            if (!project(e.pts)) continue;
            if (e.visible) c.strokeDashedPolyline(scr, col, (on ? 2.2 : 1.2) * s, false);
            else c.strokeDashedPolyline(scr, Color{col.r, col.g, col.b, 0.35f}, 1.0 * s, false);
        }
        // The ink lifted onto it, so turning the view shows it on the solid.
        if (on && b.fromView && fsk) {
            const ViewAxes v = viewAxesFor(design_.planeOf(*fsk));
            const auto lifted = liftInk(b, doc().strokes(), v);
            for (const auto& pl : lifted)
                if (pl.size() >= 2 && project(pl)) c.strokePolyline(scr, Color{0.12f, 0.12f, 0.16f, 0.9f}, 1.6 * s, false);
        }
    }
}

void MainWindow::drawKeptInk3D(Canvas& c) {
    const double s = view_.dpi() / 96.0;
    std::vector<Vec2> scr;
    for (const Ink3D& k : design_.ink3d) {
        if (!design_.findFeature(k.feature)) continue;
        for (const auto& pl : k.strokes) {
            scr.clear();
            bool ok = pl.size() >= 2;
            for (const Vec3& p : pl) {
                const auto q = cam().project(p);
                if (cam().perspective && q.depth <= 1e-6) ok = false;
                scr.push_back(q.screen);
            }
            if (ok) c.strokePolyline(scr, renderer_.fadedInkColor, 1.4 * s, false);
        }
    }
}

void MainWindow::drawHighlights(Canvas& c) {
    const double s = view_.dpi() / 96.0;
    auto draw = [&](const Pick& p, const Color& col, double width) {
        std::vector<Vec2> scr;
        switch (p.kind) {
            case Pick::Kind::Plane:
                if (const Plane* pl = design_.findPlane(p.plane);
                    pl && projectAll(cam(), planeSquare(*pl, design_.planeDisplayHalfSize()), scr)) {
                    c.fillPolygon(scr, withAlpha(col, 0.10f));
                    c.strokePolyline(scr, col, width, true);
                }
                break;
            case Pick::Kind::BodyFace:
                if (!d3d_.ready())
                    for (const auto& t : meshFaceTriangles(regen_.mesh, p.face))
                        if (projectAll(cam(), {t[0], t[1], t[2]}, scr)) c.fillPolygon(scr, withAlpha(col, 0.3f));
                break;
            case Pick::Kind::Feature: break;
            case Pick::Kind::Face: {
                if (d3d_.ready()) break;
                const auto solids = design_.allSolids();
                if (const Solid* so = findSolid(solids, p.solid); so && projectAll(cam(), faceOutline(*so, p.face), scr)) {
                    c.fillPolygon(scr, withAlpha(col, 0.22f));
                    c.strokePolyline(scr, col, width, true);
                }
                break;
            }
            case Pick::Kind::Sketch:
                if (const Sketch* sk = design_.findSketch(p.sketch))
                    for (const auto& w : sketchGeometryInWorld(*sk, design_.planeOf(*sk)))
                        if (projectAll(cam(), w.points, scr)) c.strokePolyline(scr, withAlpha(col, 0.75f), width + 1.5 * s, false);
                break;
            case Pick::Kind::None: break;
        }
    };
    if (hover_ != selected_) draw(hover_, kHoverColour, 2.0 * s);
    draw(selected_, kSelectColour, 2.5 * s);
}

void MainWindow::drawLive(Canvas& canvas) {
    // What changes while drawing, on the plane of the sketch taking the pen.
    PlaneCanvas c(canvas, cam(), inkPlane(), view_);
    InkController& in = ink();
    Document& d = doc();
    if (const Stroke* s = in.activeStroke()) renderer_.drawStroke(c, *s, view_);
    renderer_.drawLasso(c, in.lasso(), view_);
    // Handwriting waiting to be read as text, and a selected text's box.
    for (const auto& s : in.writing()) renderer_.drawStroke(c, s, view_, Color{0.1f, 0.25f, 0.7f, 1.f});
    for (const auto& k : d.constraints())
        if (k.id == in.selectedDimension()) {  // the selected dimension's text
            const DimensionLayout L = layoutDimension(k, d.geometry(), in.dimensionTextMm);
            const Vec2 h{0.5 * L.textWidth + 0.8, 0.5 * L.textHeight + 0.8};
            std::vector<Vec2> box{view_.toScreen(L.textCentre - h), view_.toScreen({L.textCentre.x + h.x, L.textCentre.y - h.y}),
                                  view_.toScreen(L.textCentre + h), view_.toScreen({L.textCentre.x - h.x, L.textCentre.y + h.y})};
            c.strokeDashedPolyline(box, renderer_.selectionColor, 1.5, true);
        }
    if (const TextItem* t = d.findText(in.selectedText())) {
        const Rect b = in.textBox(*t).inflated(0.8);
        std::vector<Vec2> box{view_.toScreen({b.minX, b.minY}), view_.toScreen({b.maxX, b.minY}),
                              view_.toScreen({b.maxX, b.maxY}), view_.toScreen({b.minX, b.maxY})};
        c.strokeDashedPolyline(box, renderer_.selectionColor, 1.5, true);
    }
    if (!in.suggestions3d().empty()) {
        // As a true 3D wireframe through the live camera; on the page only the labels.
        drawSuggestionsIn3D(canvas);
        renderer_.drawSuggestions3D(c, in.suggestions3d(), view_, false);
    }
    if (!in.suggestions().empty()) {
        // What Enter would give, as a lighter dashed line, under the labels.
        const auto& preview = in.preview();
        if (preview.solve.converged) renderer_.drawPreview(c, preview.geometry, view_);
        renderer_.drawSuggestions(c, d, in.suggestions(), in.suggestionLabels(), view_);
    }
    if (!in.pendingSplines().empty()) renderer_.drawPreview(c, in.pendingSplines(), view_);  // ink to spline, before Enter
    renderer_.drawSnapTargets(c, in.snapTargets(), view_);
    if (renderer_.mode != DisplayMode::Ink) {
        if (const Primitive* sel = d.findPrimitive(in.selectedPrimitive())) renderer_.drawSelectedPrimitive(c, *sel, view_);
        for (PrimitiveId pid : in.selectedPieces())
            if (const Primitive* q = d.findPrimitive(pid)) renderer_.drawSelectedPrimitive(c, *q, view_);
        renderer_.drawHandles(c, in.handles(), in.selectedPrimitive(), view_, in.activeControl());
        if (auto s = in.dragSnap()) renderer_.drawSnap(c, *s, view_);
    }
    if (auto e = in.eraserCursor()) renderer_.drawEraserCursor(c, *e, in.eraserRadiusMm, view_);
}

// ---- The pen outside sketch mode ----

void MainWindow::deliverTo(const std::vector<PenEvent>& events) {
    ink().handle(events);
    afterChange();
}

bool MainWindow::workspacePen(UINT msg, WPARAM wp, LPARAM lp) {
    // A tap picks (a plane, a face, a sketch; twice on a sketch edits it);
    // a stroke is free ink on the screen plane (its own sketch, which 3D
    // clean up reads); the barrel button turns the view; the eraser end
    // erases free ink.
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INPUT_TYPE type = PT_POINTER;
    if (!input_ || !GetPointerType(id, &type) || type != PT_PEN) return false;
    const Vec2 at = clientPoint(lp);
    const double now = input_->nowMs();
    POINTER_PEN_INFO pi{};
    GetPointerPenInfo(id, &pi);
    const bool eraser = (pi.penFlags & (PEN_FLAG_INVERTED | PEN_FLAG_ERASER)) != 0;
    const bool barrel = (pi.penFlags & PEN_FLAG_BARREL) != 0;
    const double slop = 2.0 * display_.pxPerMm;

    if (msg == WM_POINTERDOWN && barrel && !eraser && pending_.id == kNoPointer) {
        NavPointer np;
        np.last = np.down = at;
        np.downMs = now;
        np.pen = np.barrel = true;
        nav_[id] = np;  // navPointer turns the view from here on
        return true;
    }

    // The plane the pen draws on: the free ink sketch's if it still faces
    // the screen, else the screen plane (a new free ink sketch on the first stroke).
    const SketchId fi = freeInkForView(false);
    inputPlane_ = fi ? design_.planeOf(*design_.findSketch(fi)) : Plane::facing(cam());
    std::vector<PenEvent> ev;
    int samples = 0;
    if (!input_->translatePointer(msg, wp, lp, [this](Vec2 p) { return toSketch(p); }, ev, samples)) return false;
    if (samples > 0) stats_.addMessage(now, samples);
    const bool lifted = msg == WM_POINTERUP || msg == WM_POINTERCAPTURECHANGED || msg == WM_POINTERLEAVE;

    if (pending_.id == id) {
        if (!pending_.drawing) {
            pending_.events.insert(pending_.events.end(), ev.begin(), ev.end());
            if (msg == WM_POINTERUP && distance(at, pending_.downPx) <= slop) {
                const Vec2 down = pending_.downPx;
                pending_ = {};
                selectPick(pickUnder(down), down, now);
                return true;
            }
            if (lifted && msg != WM_POINTERUP) {
                pending_ = {};
                return true;
            }
            if (edit_.active) {  // no free ink while a feature is being edited
                if (distance(at, pending_.downPx) > slop || lifted) pending_ = {};
                return true;
            }
            if (distance(at, pending_.downPx) > slop || lifted) {
                activateInk(freeInkForView(true));
                pending_.drawing = true;
                std::vector<PenEvent> buffered;
                buffered.swap(pending_.events);
                deliverTo(buffered);
                selected_ = {};
            }
            if (lifted) pending_ = {};
            return true;
        }
        deliverTo(ev);
        if (lifted) pending_ = {};
        return true;
    }
    if (msg == WM_POINTERDOWN) {
        pending_ = {};
        pending_.id = id;
        pending_.downPx = at;
        pending_.downMs = now;
        if (eraser) {
            if (!fi || edit_.active) {
                pending_ = {};
                return true;  // no free ink here to erase
            }
            activateInk(fi);
            pending_.drawing = true;
            deliverTo(ev);
            return true;
        }
        pending_.events = ev;
        setHover({});
        return true;
    }
    // Hovering: show what a tap would pick; the ink controller hears it too
    // (pen in range, for palm rejection and the readout).
    setHover(msg == WM_POINTERLEAVE ? Pick{} : pickUnder(at));
    if (!ev.empty()) deliverTo(ev);
    return true;
}

// ---- 3D features: rebuilding the part ----

std::uint64_t MainWindow::previewKey() const {
    if (!edit_.active) return 0;
    const Feature& f = edit_.f;
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&](double v) {
        std::uint64_t b;
        std::memcpy(&b, &v, sizeof b);
        h = (h ^ b) * 1099511628211ull;
    };
    mix(f.depth);
    mix(static_cast<double>(f.depthType));
    mix(f.flipped ? 1 : 0);
    mix(static_cast<double>(f.id));
    for (Vec2 p : f.regions) {
        mix(p.x);
        mix(p.y);
    }
    return h | 1;
}

void MainWindow::regenerateIfNeeded() {
    if (!kernel_) return;
    const std::uint64_t key = design_.contentRevision() * 31 + previewKey();
    if (key == regenKey_) return;
    regen_ = pensketch::regenerate(design_, *kernel_, edit_.active ? &edit_.f : nullptr);
    // Planes on faces follow them (sketches on them move too).
    for (const Plane& p : regen_.movedPlanes) design_.updatePlane(p);
    regenKey_ = design_.contentRevision() * 31 + previewKey();
    meshesDirty_ = true;
    canvas_.invalidateCache();
}

// ---- 3D features: editing one (extrude or cut) ----

const Plane* MainWindow::editPlane() const {
    if (!edit_.active) return nullptr;
    const Sketch* sk = design_.findSketch(edit_.f.sketch);
    return sk ? &design_.planeOf(*sk) : nullptr;
}

void MainWindow::startFeature(FeatureKind kind) {
    SketchId sid = 0;
    if (sketchMode_) {
        sid = design_.activeSketch;
        finishSketch();
    } else if (selected_.kind == Pick::Kind::Sketch) {
        sid = selected_.sketch;
    } else if (inkSketch_ && freeInk_ != inkSketch_) {
        sid = inkSketch_;
    }
    const Sketch* sk = design_.findSketch(sid);
    if (!sk) {
        status_ = L"Select a sketch first (tap it, or its row in the model tree), then Extrude or Cut.";
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (kind == FeatureKind::Cut && regen_.mesh.empty()) {
        status_ = L"There is nothing to cut yet: Extrude something first.";
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    edit_ = {};
    edit_.regions = findRegions(sk->content);
    if (edit_.regions.empty()) {
        status_ = L"That sketch has no closed shapes (lines, arcs and circles joined end to end) to " +
                  std::wstring(kind == FeatureKind::Cut ? L"cut." : L"extrude.");
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    edit_.active = true;
    edit_.isNew = true;
    Feature& f = edit_.f;
    f.id = design_.newFeatureId();
    f.kind = kind;
    f.sketch = sid;
    int n = 1;
    for (const auto& g : design_.features()) n += g.kind == kind ? 1 : 0;
    f.name = (kind == FeatureKind::Cut ? "Cut " : "Extrude ") + std::to_string(n);
    for (int ri : chosenRegions(edit_.regions, {})) f.regions.push_back(edit_.regions[static_cast<std::size_t>(ri)].inside);
    f.depthType = kind == FeatureKind::Cut ? DepthType::ThroughAll : DepthType::Blind;
    f.depth = 10.0;
    selected_ = hover_ = {};
    status_.clear();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::editFeature(FeatureId id) {
    const Feature* f = design_.findFeature(id);
    if (!f) return;
    if (sketchMode_) finishSketch();
    const Sketch* sk = design_.findSketch(f->sketch);
    if (!sk) {
        status_ = L"That feature's sketch is gone: Delete removes the feature.";
        return;
    }
    edit_ = {};
    edit_.active = true;
    edit_.isNew = false;
    edit_.f = *f;
    edit_.regions = findRegions(sk->content);
    // "Every outer shape" (as 3D clean up makes them) as the shapes themselves,
    // so they show as chosen and can be tapped off.
    edit_.f.regions = explicitRegions(edit_.regions, edit_.f.regions);
    selected_ = hover_ = {};
    status_ = L"Editing " + widenUtf8(f->name) + L": tap shapes to add or take away, drag the arrow or tap the depth, then OK.";
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::commitFeature() {
    if (!edit_.active) return;
    const DesignSnapshot before = snapshotOf(design_);
    std::vector<Feature> list = design_.features();
    bool replaced = false;
    for (auto& g : list)
        if (g.id == edit_.f.id) {
            g = edit_.f;
            replaced = true;
        }
    if (!replaced) list.push_back(edit_.f);
    design_.setFeatures(std::move(list));
    history_.record(edit_.isNew ? edit_.f.name : "Edit " + edit_.f.name, before, snapshotOf(design_));
    designUndoLast_ = true;
    const FeatureId id = edit_.f.id;
    edit_ = {};
    regenerateIfNeeded();
    const FeatureResult* r = regen_.resultFor(id);
    status_ = r && !r->ok ? L"That feature couldn't be built: " + widenUtf8(r->message) + L"." : L"";
    selected_ = {};
    selected_.kind = Pick::Kind::Feature;
    selected_.feature = id;
    updateTitle();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::cancelFeature() {
    if (!edit_.active) return;
    edit_ = {};
    status_.clear();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::deleteSelected() {
    if (selected_.kind == Pick::Kind::Feature) {
        const DesignSnapshot before = snapshotOf(design_);
        std::vector<Feature> list;
        std::string name;
        for (const auto& f : design_.features()) {
            if (f.id == selected_.feature) name = f.name;
            else list.push_back(f);
        }
        design_.setFeatures(std::move(list));
        history_.record("Delete " + name, before, snapshotOf(design_));
        designUndoLast_ = true;
        selected_ = {};
        status_ = L"Deleted " + widenUtf8(name) + L" (Undo brings it back).";
        updateTitle();
    } else if (selected_.kind == Pick::Kind::Sketch) {
        if (!design_.featuresUsing(selected_.sketch).empty()) {
            status_ = L"Features use that sketch: delete them first.";
        } else if (MessageBoxW(hwnd_, L"Delete this sketch? This can't be undone.", kAppName, MB_YESNO | MB_ICONQUESTION) ==
                   IDYES) {
            const SketchId id = selected_.sketch;
            if (inkSketch_ == id) activateInk(0);
            sessions_.erase(id);
            design_.removeSketch(id);
            if (freeInk_ == id) freeInk_ = 0;
            designDirty_ = true;
            selected_ = {};
            updateTitle();
        }
    } else {
        status_ = L"Select a feature or a sketch (in the model tree) to delete.";
    }
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MainWindow::arrowGeometry(Vec2& base, Vec2& tip, Vec3& baseW, Vec3& tipW) const {
    const Plane* pl = editPlane();
    if (!pl || edit_.f.regions.empty()) return false;
    Vec2 c{0, 0};
    for (Vec2 p : edit_.f.regions) c += p;
    c = c / static_cast<double>(edit_.f.regions.size());
    const Vec3 dir = featureDirection(edit_.f, *pl);
    double reach = edit_.f.depth;
    if (edit_.f.depthType == DepthType::Symmetric) reach *= 0.5;
    if (edit_.f.depthType == DepthType::ThroughAll) reach = std::max(15.0, 60.0 / std::max(cam().scale, 1e-6));
    baseW = pl->sketchToWorld(c);
    tipW = baseW + dir * reach;
    const auto b = cam().project(baseW), t = cam().project(tipW);
    if (cam().perspective && (b.depth <= 0 || t.depth <= 0)) return false;
    base = b.screen;
    tip = t.screen;
    return true;
}

Rect MainWindow::depthLabelRect() const {
    Vec2 base, tip;
    Vec3 bw, tw;
    Rect r;
    if (!arrowGeometry(base, tip, bw, tw)) return r;
    const double h = std::max(28.0, 7.0 * display_.pxPerMm), w = h * 3.4;
    const Vec2 away = normalized(tip - base);
    const Vec2 c = tip + (length(away) > 0.5 ? away : Vec2{0, -1}) * (h * 1.1) + Vec2{h * 0.6, 0};
    r.add({c.x - 0.5 * w, c.y - 0.5 * h});
    r.add({c.x + 0.5 * w, c.y + 0.5 * h});
    return r;
}

bool MainWindow::onArrow(Vec2 p) const {
    Vec2 base, tip;
    Vec3 bw, tw;
    if (!arrowGeometry(base, tip, bw, tw)) return false;
    return distance(p, tip) <= std::max(22.0, 5.0 * display_.pxPerMm);
}

bool MainWindow::featurePointerDown(Vec2 p, UINT32 id) {
    if (!edit_.active) return false;
    if (depthLabelRect().contains(p)) {
        enterFeatureDepth();
        return true;
    }
    if (!onArrow(p)) return false;
    edit_.dragging = true;
    edit_.dragId = id;
    edit_.dragStart = p;
    edit_.startDepth = edit_.f.depthType == DepthType::Symmetric ? edit_.f.depth * 0.5 : edit_.f.depth;
    if (edit_.f.depthType == DepthType::ThroughAll) {
        Vec2 b, t;
        Vec3 bw, tw;
        arrowGeometry(b, t, bw, tw);
        edit_.startDepth = distance(bw, tw);
        edit_.f.depthType = DepthType::Blind;
        edit_.f.depth = edit_.startDepth;
    }
    return true;
}

bool MainWindow::featurePointerMove(Vec2 p, UINT32 id) {
    if (!edit_.active || !edit_.dragging || edit_.dragId != id) return false;
    Vec2 base, tip;
    Vec3 bw, tw;
    const Plane* pl = editPlane();
    if (!pl || !arrowGeometry(base, tip, bw, tw)) return true;
    // How far along the arrow (on screen) the pointer has moved, in mm.
    const Vec3 dir = featureDirection(edit_.f, *pl);
    const Vec2 a = cam().project(bw).screen, b = cam().project(bw + dir).screen;
    const double pxPerMm = distance(a, b);
    if (pxPerMm < 1e-3) return true;  // looking straight along it
    const Vec2 axis = (b - a) / pxPerMm;
    double reach = edit_.startDepth + dot(p - edit_.dragStart, axis) / pxPerMm;
    const double step = pxPerMm > 8 ? 0.1 : pxPerMm > 2 ? 0.5 : 1.0;
    reach = std::max(step, std::round(reach / step) * step);
    edit_.f.depth = edit_.f.depthType == DepthType::Symmetric ? reach * 2 : reach;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

bool MainWindow::featurePointerUp(Vec2 p, UINT32 id) {
    if (!edit_.active || !edit_.dragging || edit_.dragId != id) return false;
    featurePointerMove(p, id);
    edit_.dragging = false;
    edit_.dragId = kNoPointer;
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MainWindow::toggleRegionAt(Vec2 screenPx) {
    const Plane* pl = editPlane();
    if (!pl) return;
    const auto q = screenToSketch(cam(), *pl, screenPx);
    if (!q) return;
    const int ri = regionAt(edit_.regions, *q);
    if (ri < 0) return;
    auto& pts = edit_.f.regions;
    const std::size_t before = pts.size();
    pts.erase(std::remove_if(pts.begin(), pts.end(), [&](Vec2 p) { return regionAt(edit_.regions, p) == ri; }), pts.end());
    if (pts.size() == before) pts.push_back(edit_.regions[static_cast<std::size_t>(ri)].inside);
    status_ = pts.empty() ? L"No shapes chosen: tap one to use it." : L"";
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::enterFeatureDepth() {
    if (!edit_.active) return;
    const double cur = edit_.f.depthType == DepthType::ThroughAll ? 10.0 : edit_.f.depth;
    const auto v = showNumberPad(hwnd_, edit_.f.depthType == DepthType::Symmetric ? L"Depth (in all)" : L"Depth", cur,
                                 false, &recognizer_, display_.pxPerMm, L"mm");
    if (v && *v > 0) {
        edit_.f.depth = *v;
        if (edit_.f.depthType == DepthType::ThroughAll) edit_.f.depthType = DepthType::Blind;
    }
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::drawFeatureEdit(Canvas& c) {
    // The sketch's closed shapes (chosen ones blue), the arrow and the depth.
    const Plane* pl = editPlane();
    if (!pl) return;
    const ViewTransform flat = sketchView(cam(), *pl, view_.dpi());
    PlaneCanvas pc(c, cam(), *pl, flat);
    for (std::size_t i = 0; i < edit_.regions.size(); ++i) {
        bool on = false;
        for (Vec2 p : edit_.f.regions) on = on || regionAt(edit_.regions, p) == static_cast<int>(i);
        std::vector<Vec2> poly;
        for (Vec2 q : regionFillPolygon(edit_.regions[i])) poly.push_back(flat.toScreen(q));
        pc.fillPolygon(poly, on ? Color{0.16f, 0.42f, 0.80f, 0.28f} : Color{0.5f, 0.5f, 0.55f, 0.08f});
        std::vector<Vec2> outline;
        for (Vec2 q : edit_.regions[i].outer.polygon) outline.push_back(flat.toScreen(q));
        pc.strokePolyline(outline, on ? Color{0.16f, 0.42f, 0.80f, 0.9f} : Color{0.5f, 0.5f, 0.55f, 0.5f}, 1.5, true);
    }
    Vec2 base, tip;
    Vec3 bw, tw;
    if (!arrowGeometry(base, tip, bw, tw)) return;
    const double s = view_.dpi() / 96.0;
    const Color arrow{0.95f, 0.55f, 0.10f, 1.f};
    c.strokePolyline({base, tip}, arrow, 3.0 * s, false);
    c.fillCircle(base, 4.0 * s, arrow);
    const double r = std::max(14.0, 3.5 * display_.pxPerMm);
    c.fillCircle(tip, r, Color{1, 1, 1, 0.9f});
    c.strokeCircle(tip, r, arrow, 3.0 * s);
    const Vec2 d = normalized(tip - base);
    if (length(d) > 0.5) {
        const Vec2 n{-d.y, d.x};
        c.fillPolygon({tip + d * (r * 0.6), tip - d * (r * 0.4) + n * (r * 0.5), tip - d * (r * 0.4) - n * (r * 0.5)}, arrow);
    }
    const Rect lab = depthLabelRect();
    char text[64];
    if (edit_.f.depthType == DepthType::ThroughAll) std::snprintf(text, sizeof text, "Through all");
    else std::snprintf(text, sizeof text, "%.4g mm%s", edit_.f.depth, edit_.f.depthType == DepthType::Symmetric ? " (sym)" : "");
    c.fillRoundedRect(lab, lab.height() * 0.25, Color{1, 1, 1, 0.95f});
    c.strokePolyline({{lab.minX, lab.minY}, {lab.maxX, lab.minY}, {lab.maxX, lab.maxY}, {lab.minX, lab.maxY}}, arrow, 1.5 * s, true);
    c.drawText(lab, text, lab.height() * 0.45, Color{0.15f, 0.15f, 0.2f, 1.f}, Canvas::Font::Ui);
}

// ---- Direct3D ----

namespace {

void addTriangles(std::vector<SceneVertex>& v, std::vector<std::uint32_t>& idx, const std::vector<Vec3>& pos,
                  const std::vector<Vec3>& nrm, const std::vector<std::uint32_t>& tri) {
    const auto base = static_cast<std::uint32_t>(v.size());
    for (std::size_t i = 0; i < pos.size(); ++i) {
        const Vec3 n = i < nrm.size() ? nrm[i] : Vec3{0, 0, 1};
        v.push_back({static_cast<float>(pos[i].x), static_cast<float>(pos[i].y), static_cast<float>(pos[i].z),
                     static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
    }
    for (auto i : tri) idx.push_back(base + i);
}

void addPolyline(std::vector<SceneVertex>& v, std::vector<std::uint32_t>& idx, const std::vector<Vec3>& pts, bool closed) {
    if (pts.size() < 2) return;
    const auto base = static_cast<std::uint32_t>(v.size());
    for (Vec3 p : pts) v.push_back({static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z), 0, 0, 1});
    const auto n = static_cast<std::uint32_t>(pts.size());
    for (std::uint32_t i = 0; i + 1 < n; ++i) idx.insert(idx.end(), {base + i, base + i + 1});
    if (closed) idx.insert(idx.end(), {base + n - 1, base});
}

}  // namespace

void MainWindow::updateGpuMeshes() {
    if (!d3d_.ready()) return;
    if (meshesDirty_) {
        meshesDirty_ = false;
        std::vector<SceneVertex> v;
        std::vector<std::uint32_t> idx;
        addTriangles(v, idx, regen_.mesh.positions, regen_.mesh.normals, regen_.mesh.indices);
        d3d_.upload(gpuPart_, v, idx, false);
        v.clear();
        idx.clear();
        for (const auto& e : regen_.mesh.edges) addPolyline(v, idx, e, false);
        d3d_.upload(gpuPartEdges_, v, idx, true);
        // The design's own solids and 3D clean up's.
        v.clear();
        idx.clear();
        std::vector<SceneVertex> ev;
        std::vector<std::uint32_t> eidx;
        for (const Solid& s : design_.allSolids()) {
            const Mesh m = tessellate(s);
            for (const Facet& f : m.facets) {
                std::vector<Vec3> nrm(f.pts.size(), f.normal);
                std::vector<std::uint32_t> fan;
                for (std::uint32_t i = 1; i + 1 < f.pts.size(); ++i) fan.insert(fan.end(), {0u, i, i + 1});
                addTriangles(v, idx, f.pts, nrm, fan);
                for (std::size_t i = 0; i < f.pts.size(); ++i)
                    if (f.edge[i] == -1) addPolyline(ev, eidx, {f.pts[i], f.pts[(i + 1) % f.pts.size()]}, false);
            }
        }
        d3d_.upload(gpuSolids_, v, idx, false);
        d3d_.upload(gpuSolidEdges_, ev, eidx, true);
        // The origin planes' squares.
        v.clear();
        idx.clear();
        ev.clear();
        eidx.clear();
        const double h = design_.planeDisplayHalfSize();
        for (const Plane& p : design_.planes()) {
            if (!p.isOrigin()) continue;
            const std::vector<Vec3> sq{p.toWorld({-h, -h}), p.toWorld({h, -h}), p.toWorld({h, h}), p.toWorld({-h, h})};
            addTriangles(v, idx, sq, std::vector<Vec3>(4, p.normal), {0, 1, 2, 0, 2, 3});
            addPolyline(ev, eidx, sq, true);
        }
        d3d_.upload(gpuPlanes_, v, idx, false);
        d3d_.upload(gpuPlaneEdges_, ev, eidx, true);
        gpuHighlightFor_ = gpuHoverFor_ = Pick{};
        gpuHighlightFor_.face = -2;  // force the highlights to be made again
        gpuHoverFor_.face = -2;
    }
    // Highlighted faces (selected and hovered).
    auto faceTris = [&](const Pick& p, GpuMesh& out) {
        std::vector<SceneVertex> v;
        std::vector<std::uint32_t> idx;
        if (p.kind == Pick::Kind::BodyFace) {
            for (const auto& t : meshFaceTriangles(regen_.mesh, p.face))
                addTriangles(v, idx, {t[0], t[1], t[2]}, {}, {0, 1, 2});
        } else if (p.kind == Pick::Kind::Face) {
            const auto solids = design_.allSolids();
            if (const Solid* so = findSolid(solids, p.solid)) {
                const auto outline = faceOutline(*so, p.face);
                std::vector<std::uint32_t> fan;
                for (std::uint32_t i = 1; i + 1 < outline.size(); ++i) fan.insert(fan.end(), {0u, i, i + 1});
                addTriangles(v, idx, outline, {}, fan);
            }
        }
        d3d_.upload(out, v, idx, false);
    };
    if (!(selected_ == gpuHighlightFor_) || gpuHighlightFor_.face == -2) {
        gpuHighlightFor_ = selected_;
        faceTris(selected_, gpuHighlight_);
    }
    if (!(hover_ == gpuHoverFor_) || gpuHoverFor_.face == -2) {
        gpuHoverFor_ = hover_;
        faceTris(hover_, gpuHover_);
    }
}

void MainWindow::drawD3D() {
    updateGpuMeshes();
    Box3 b = design_.bounds();
    const Box3 mb = regen_.mesh.bounds();
    if (!mb.empty()) {
        b.add(mb.min);
        b.add(mb.max);
    }
    const double h = design_.planeDisplayHalfSize();
    b.add({-h, -h, -h});
    b.add({h, h, h});
    d3d_.begin(cam(), b, kPaper);
    const Color body{0.70f, 0.76f, 0.86f, 1.f}, edge{0.10f, 0.12f, 0.18f, 1.f};
    if (sketchMode_) {
        // See-through while sketching, so the sketch's plane and grid read clearly.
        const Color glass{0.70f, 0.76f, 0.86f, 0.35f}, glassEdge{0.10f, 0.12f, 0.18f, 0.35f};
        d3d_.draw(gpuPartEdges_, glassEdge, false, 0.0004f, true);
        d3d_.draw(gpuSolidEdges_, glassEdge, false, 0.0004f, true);
        d3d_.draw(gpuPart_, glass, true, 0.f, true);
        d3d_.draw(gpuSolids_, glass, true, 0.f, true);
    } else {
        d3d_.draw(gpuPart_, body, true);
        d3d_.draw(gpuSolids_, body, true);
        d3d_.draw(gpuPartEdges_, edge, false, 0.0004f);
        d3d_.draw(gpuSolidEdges_, edge, false, 0.0004f);
    }
    if (!sketchMode_) {
        if (hover_ != selected_) d3d_.draw(gpuHover_, Color{0.16f, 0.42f, 0.80f, 0.35f}, false, 0.0002f, true);
        d3d_.draw(gpuHighlight_, Color{0.95f, 0.55f, 0.10f, 0.45f}, false, 0.0002f, true);
    }
    // The origin planes last: see-through, not hiding anything.
    const float fillA = sketchMode_ ? 0.03f : 0.06f;
    d3d_.draw(gpuPlanes_, Color{0.35f, 0.45f, 0.75f, fillA}, false, 0.f, true);
    d3d_.draw(gpuPlaneEdges_, Color{0.35f, 0.45f, 0.75f, sketchMode_ ? 0.2f : 0.45f}, false, 0.f, true);
    d3d_.end();
}

// ---- 3D clean up read against the view: bodies into features ----

bool MainWindow::acceptViewBodies() {
    const Sketch* sk = design_.findSketch(inkSketch_);
    if (!sk || !sk->freeInk) return false;
    bool any = false;
    for (const auto& sg : ink().suggestions3d()) any = any || (sg.state != 2 && sg.shown().fromView);
    if (!any) return false;
    const ViewAxes view = viewAxesFor(design_.planeOf(*sk));
    auto hit = [&](const Ray3& ray) { return restHit(ray, view); };
    std::vector<Ink3D> kept;
    const DesignSnapshot before = snapshotOf(design_);
    std::vector<Feature> features = design_.features();
    std::vector<std::pair<StrokeId, SolidId>> marks;
    int made = 0, left = 0;
    const SketchId inkId = inkSketch_;
    for (const auto& sg : ink().suggestions3d()) {
        if (sg.state == 2) continue;
        Body3D b = sg.shown();
        if (!b.fromView) {
            ++left;
            continue;
        }
        restBody(b, view, hit);
        // The part's flat faces, for a body sitting on one.
        std::vector<Plane> faces;
        std::vector<FaceTag> tags;
        for (const KernelFace& kf : regen_.mesh.faces)
            if (kf.planar) {
                faces.push_back(kf.plane);
                tags.push_back(kf.tag);
            }
        const auto bf = featureFromBody(b, 0.01, faces);
        if (!bf) {
            ++left;
            continue;
        }
        // The sketch's plane: an origin plane, a flat face of the part it sits
        // on (it follows the face), or a new plane.
        PlaneId pid = bf->planeId;
        if (!pid) {
            Plane p = bf->plane;
            if (bf->face >= 0) {  // on a face of the part: it follows the face
                p.attached = true;
                p.face = tags[static_cast<std::size_t>(bf->face)];
                p.name = "Face plane " + std::to_string(design_.planes().size() - 2);
            } else if (p.name.empty() || p.name == "Plane") {
                p.name = "Plane " + std::to_string(design_.planes().size() - 2);
            }
            pid = design_.addPlane(p);
        }
        Sketch& s = design_.addSketch(pid);
        // A closed, joined, constrained sketch, as an accepted Clean up leaves it.
        s.content.setGeometry(bf->geometry, bf->constraints);
        Feature f;
        f.id = 1;
        for (const auto& g : features) f.id = std::max(f.id, g.id + 1);
        f.kind = FeatureKind::Extrude;
        f.sketch = s.id;
        int n = 1;
        for (const auto& g : features) n += g.kind == FeatureKind::Extrude ? 1 : 0;
        f.name = "Extrude " + std::to_string(n);
        f.depthType = DepthType::Blind;
        f.depth = bf->depth;
        f.flipped = bf->flipped;
        f.regions = explicitRegions(findRegions(s.content), {});
        features.push_back(f);
        for (StrokeId id : b.strokes) marks.push_back({id, f.id});
        if (keep3dInk_) {
            // The ink, lifted onto the body, kept with the feature.
            Ink3D k;
            k.feature = f.id;
            k.sketch = inkId;
            std::vector<Stroke> used;
            for (const auto& st : doc().strokes())
                if (std::find(b.strokes.begin(), b.strokes.end(), st.id) != b.strokes.end()) used.push_back(st);
            k.strokes = liftInk(b, used, view);
            for (const auto& st : used) k.strokeIds.push_back(st.id);
            kept.push_back(std::move(k));
        }
        ++made;
    }
    if (made == 0) return false;
    design_.setFeatures(std::move(features));
    design_.ink3d.insert(design_.ink3d.end(), kept.begin(), kept.end());
    history_.record(made == 1 ? "3D clean up" : "3D clean up (" + std::to_string(made) + ")", before, snapshotOf(design_));
    designUndoLast_ = true;
    designDirty_ = true;
    // The ink they came from is shown faded, as read.
    if (Sketch* inkSk = design_.findSketch(inkId); inkSk && !marks.empty())
        sessionFor(inkId).undo.execute(std::make_unique<MarkStrokesCommand>(marks), inkSk->content);
    ink().dismissSuggestions();
    wchar_t msg[200];
    std::swprintf(msg, 200, L"%d made into sketches and extrudes (double-tap one in the tree to change it)%ls.", made,
                  left ? L"; the rest weren't read against the view" : L"");
    status_ = msg;
    updateTitle();
    updateMenu();
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MainWindow::drawAxisGuides(Canvas& c) {
    // While a stroke goes down on the 3D view: the world X, Y and Z
    // directions through the pen, faint, to draw along.
    if (!axisGuides_ || sketchMode_ || pending_.id == kNoPointer || edit_.active) return;
    const Plane screen = Plane::facing(cam());
    const auto at = screenToSketch(cam(), screen, pending_.downPx);
    if (!at) return;
    const Vec3 p = screen.sketchToWorld(*at);
    const Vec2 o = cam().project(p).screen;
    const double reach = std::max(60.0, 35.0 * display_.pxPerMm);
    const Color cols[3] = {{0.85f, 0.2f, 0.2f, 0.35f}, {0.2f, 0.65f, 0.25f, 0.35f}, {0.2f, 0.35f, 0.9f, 0.35f}};
    const Vec3 dirs[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; ++i) {
        const Vec2 d = cam().project(p + dirs[i]).screen - o;
        if (length(d) < 1e-6) continue;
        const Vec2 u = normalized(d);
        c.strokeDashedPolyline({o - u * reach, o + u * reach}, cols[i], 1.2 * view_.dpi() / 96.0, false);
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
                                 kCmdEnterSketch, kCmdFinishSketch, kCmdModelTree, kCmdPerspective,
                                 kCmdViewIso, kCmdViewFront, kCmdViewTop, kCmdViewRight, kCmdCleanUp3D,
                                 kCmdInkToSpline, kCmdInkAsSpline, kCmdAxisGuides};
    for (int id : kItems) {
        const RibbonButtonState st = commandState(id);
        EnableMenuItem(menu_, static_cast<UINT>(id), MF_BYCOMMAND | (st.enabled ? MF_ENABLED : MF_GRAYED));
        CheckMenuItem(menu_, static_cast<UINT>(id), MF_BYCOMMAND | (st.checked ? MF_CHECKED : MF_UNCHECKED));
    }
}

RibbonButtonState MainWindow::commandState(int id) const {
    RibbonButtonState st;
    switch (id) {
        case kCmdUndo: st.enabled = edit_.active || undo().canUndo() || (!sketchMode_ && history_.canUndo()); break;
        case kCmdRedo: st.enabled = undo().canRedo() || (!sketchMode_ && history_.canRedo()); break;
        case kCmdExtrude:
            st.enabled = !edit_.active && (sketchMode_ || selected_.kind == Pick::Kind::Sketch);
            break;
        case kCmdCut:
            st.enabled = !edit_.active && (sketchMode_ || selected_.kind == Pick::Kind::Sketch) && !regen_.mesh.empty();
            break;
        case kCmdDelete:
            st.enabled = !edit_.active && (selected_.kind == Pick::Kind::Feature || selected_.kind == Pick::Kind::Sketch);
            break;
        case kCmdFeatureOk: st.enabled = edit_.active && featureReady(edit_.f, edit_.regions); break;
        case kCmdFeatureSymmetric: st.checked = edit_.f.depthType == DepthType::Symmetric; break;
        case kCmdFeatureThrough: st.checked = edit_.f.depthType == DepthType::ThroughAll; break;
        case kCmdFeatureFlip: st.checked = edit_.f.flipped; break;
        case kCmdEnterSketch: st.enabled = !sketchMode_ && !edit_.active && selected_.kind != Pick::Kind::None; break;
        case kCmdFinishSketch: st.enabled = sketchMode_; break;
        case kCmdModelTree: st.checked = !tree_.collapsed(); break;
        case kCmdAxisGuides: st.checked = axisGuides_; break;
        case kCmdKeep3DInk: st.checked = keep3dInk_; break;
        case kCmdViewIso:
        case kCmdViewFront:
        case kCmdViewTop:
        case kCmdViewRight: st.enabled = !sketchMode_; break;
        case kCmdClear:
        case kCmdSelectAll:
        case kCmdCleanUp: st.enabled = !doc().empty(); break;
        case kCmdAccept:
        case kCmdRejectAll:
            st.enabled = edit_.active || !ink().suggestions().empty() || !ink().suggestions3d().empty() ||
                         !ink().pendingSplines().empty();
            break;
        case kCmdCleanUp3D: st.enabled = !doc().empty(); break;
        case kCmdInkToSpline: st.enabled = !doc().empty(); break;
        case kCmdInkAsSpline: st.checked = ink().inkAsSpline; break;
        case kCmdReadout: st.checked = showReadout_; break;
        case kCmdTouchDraws: st.checked = ink().touchDraws; break;
        case kCmdAutoJoin: st.checked = ink().autoJoin; break;
        case kCmdSnap: st.checked = ink().snapDrag; break;
        case kCmdAutoSuggest: st.checked = ink().suggestAfterEdits; break;
        case kCmdConstruction: st.checked = ink().constructionMode; break;
        case kCmdPieceConstruction:
            st.enabled = ink().selectedPrimitive() != 0 || !ink().selectedPieces().empty();
            st.checked = ink().selectedIsConstruction();
            break;
        case kCmdConstrain: st.enabled = ink().canStartConstrain(); break;
        case kCmdMirror: st.enabled = ink().canStartMirror(); break;
        case kCmdPointDelete: st.enabled = ink().canDeleteControlPoint(); break;
        case kCmdPointAdd: {
            const Primitive* p = doc().findPrimitive(ink().selectedPrimitive());
            st.enabled = p && p->kind == PrimitiveKind::Spline;
            break;
        }
        case kCmdPieceLineArc: {
            const Primitive* p = doc().findPrimitive(ink().selectedPrimitive());
            st.enabled = p != nullptr;  // every piece has a next shape (a circle: spline, none)
            break;
        }
        case kCmdPieceMerge: st.enabled = ink().canMergeSelected(); break;
        case kCmdPieceToSpline: st.enabled = ink().canConvertToSpline(); break;
        case kCmdShapeLine:
        case kCmdShapeSpline:
        case kCmdShapeNone: st.enabled = ink().selectedPrimitive() != 0; break;
        case kCmdShapeArc: {
            const Primitive* p = doc().findPrimitive(ink().selectedPrimitive());
            st.enabled = p && p->hasEnds();
            break;
        }
        case kCmdPieceUnconstrain:
        case kCmdPieceDelete: st.enabled = ink().selectedPrimitive() != 0; break;
        case kCmdShowInk: st.checked = renderer_.mode == DisplayMode::Ink; break;
        case kCmdShowBoth: st.checked = renderer_.mode == DisplayMode::InkAndGeometry; break;
        case kCmdShowGeometry: st.checked = renderer_.mode == DisplayMode::Geometry; break;
        case kCmdShowConstraints: st.checked = renderer_.showConstraints; break;
        case kCmdToolDraw: st.checked = ink().shownTool() == Tool::Draw; break;
        case kCmdToolSelect: st.checked = ink().shownTool() == Tool::Select; break;
        case kCmdToolErase: st.checked = ink().shownTool() == Tool::Erase; break;
        case kCmdToolText: st.checked = ink().shownTool() == Tool::Text; break;
        case kCmdBold: st.checked = ink().currentTextStyle().bold; break;
        case kCmdDimension: st.enabled = ink().canDimensionSelected(); break;
        case kCmdDimTo: st.enabled = ink().canStartPairDimension(); break;
        case kCmdFullScreen: st.checked = fullScreen_; break;
        case kCmdPerspective: st.checked = cam().perspective; break;
        case kCmdDimDriven:
            for (const auto& c : doc().constraints())
                if (c.id == ink().selectedDimension()) st.checked = c.driven;
            break;
        case kCmdItalic: st.checked = ink().currentTextStyle().italic; break;
        case kCmdTextToInk: {
            const TextItem* t = doc().findText(ink().selectedText());
            st.enabled = t && !t->ink.empty();
            break;
        }
        case kCmdStrokesToText: st.enabled = !ink().selection().empty(); break;
        default: break;
    }
    return st;
}

void MainWindow::layoutRibbon() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    ribbon_.layout(static_cast<double>(rc.right - rc.left), ribbonScale());
    canvas_.invalidateCache();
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
            if (!ribbon_.contains(p)) {
                if (ribbon_.tipButton() >= 0 || ribbon_.tipPending()) {  // a tap elsewhere puts the tooltip away
                    ribbon_.hideTip();
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return false;
            }
            ribbonPointerId_ = id;
            ribbon_.press(p);
            // A finger held on a button shows its tooltip (and then doesn't press it).
            POINTER_INPUT_TYPE type = PT_POINTER;
            if (GetPointerType(id, &type) && type == PT_TOUCH) {
                ribbon_.pressTip(p, input_ ? input_->nowMs() : 0.0);
                SetTimer(hwnd_, kTipTimer, 100, nullptr);
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        }
        case WM_POINTERUPDATE: {
            if (id == ribbonPointerId_) return true;  // pressed: wait for the release
            if (IS_POINTER_INCONTACT_WPARAM(wp)) return false;
            const Vec2 p = clientPoint(lp);
            if (ribbon_.contains(p)) {  // a pen held above a button: its tooltip after a moment
                if (ribbon_.hover(p)) InvalidateRect(hwnd_, nullptr, FALSE);
                const bool wasShown = ribbon_.tipButton() >= 0;
                ribbon_.hoverTip(p, input_ ? input_->nowMs() : 0.0);
                if (wasShown && ribbon_.tipButton() < 0) InvalidateRect(hwnd_, nullptr, FALSE);
                SetTimer(hwnd_, kTipTimer, 100, nullptr);
                return true;
            }
            if (ribbon_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            if (ribbon_.tipButton() >= 0 || ribbon_.tipPending()) {
                ribbon_.hideTip();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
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
            if (!ribbon_.tipFromPress() && (ribbon_.tipButton() >= 0 || ribbon_.tipPending())) {  // the pen lifted away
                ribbon_.hideTip();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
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
                const bool wasShown = ribbon_.tipButton() >= 0;
                ribbon_.hoverTip(p, input_ ? input_->nowMs() : 0.0);
                if (wasShown && ribbon_.tipButton() < 0) InvalidateRect(hwnd_, nullptr, FALSE);
                SetTimer(hwnd_, kTipTimer, 100, nullptr);
                return true;
            }
            if (ribbon_.leave()) InvalidateRect(hwnd_, nullptr, FALSE);
            if (ribbon_.tipButton() >= 0 || ribbon_.tipPending()) {
                ribbon_.hideTip();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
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
        inputPlane_ = inkPlane();
        const Vec2 doc = toSketch(p);
        if (gesture_.fingers() == 0 && !ink().penInRange() && ink().handleAt(doc)) return false;
        // A finger on a suggestion label, a constraint label or a piece may be
        // a tap, so it must not start a pan (or a stroke) until it has moved off.
        const bool onLabel = ink().tappableAt(doc);
        // Fingers that draw go to the ink; a palm while the pen is near is ignored.
        if (ink().touchDraws && !onLabel && gesture_.fingers() == 0) return false;
        if (ink().penInRange()) return true;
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
        panView(out.pan);
        if (out.zoom != 1.0) zoomView(out.zoomCentre, out.zoom);
    }
    if (out.tap && ink().tapAt(toSketch(*out.tap))) {
        afterChange();
        updateMenu();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    return true;
}

void MainWindow::zoomBy(double factor) {
    // About the middle of the view (below the ribbon).
    RECT rc;
    GetClientRect(hwnd_, &rc);
    zoomView({0.5 * rc.right, 0.5 * (ribbon_.height() + rc.bottom)}, factor);
}

void MainWindow::setDisplay(DisplayMode m) {
    renderer_.mode = m;
    canvas_.invalidateCache();
}

void MainWindow::updateTitle() {
    std::wstring title = filePath_.empty() ? L"Untitled" : filePath_.filename().wstring();
    if (dirty()) title += L" *";
    if (sketchMode_)
        if (const Sketch* k = design_.findSketch(design_.activeSketch)) title += L" - " + widenUtf8(k->name);
    title += L" - ";
    title += kAppName;
    SetWindowTextW(hwnd_, title.c_str());
}

bool MainWindow::confirmDiscard() {
    ink().cancel();
    if (!dirty()) return true;
    const int r = MessageBoxW(hwnd_, L"Save changes to this design?", kAppName, MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return false;
    if (r == IDYES) return fileSave(false);
    return true;
}

void MainWindow::fileNew() {
    if (!confirmDiscard()) return;
    resetDesign(Design{});
    filePath_.clear();
    cam().setView(Camera3D::StandardView::Iso);
    fit3d();
    updateTitle();
}

void MainWindow::fileOpen() {
    if (!confirmDiscard()) return;
    wchar_t name[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"PenSketch designs and sketches (*.json)\0*.json\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = name;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return;
    loadFile(name);
}

void MainWindow::openOnStartup(const std::filesystem::path& path) { loadFile(path); }

void MainWindow::loadFile(const std::filesystem::path& path) {
    try {
        Design d = loadDesignFromFile(path);
        repairFeatureSketches(d);  // sketches 3D clean up made before it joined their corners
        const bool hadCamera = d.cameraSaved;
        resetDesign(std::move(d));
        filePath_ = path;
        if (!hadCamera) {  // an older file: show it from the iso view
            cam().setView(Camera3D::StandardView::Iso);
            fit3d();
        }
        updateTitle();
        InvalidateRect(hwnd_, nullptr, FALSE);
    } catch (const std::exception& e) {
        showError(L"Could not open the file.", e);
    }
}

bool MainWindow::fileSave(bool askName) {
    ink().cancel();
    std::filesystem::path path = filePath_;
    if (askName || path.empty()) {
        wchar_t name[MAX_PATH] = L"design.json";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof ofn;
        ofn.hwndOwner = hwnd_;
        ofn.lpstrFilter = L"PenSketch designs (*.json)\0*.json\0";
        ofn.lpstrFile = name;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"json";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ofn)) return false;
        path = name;
    }
    try {
        // Saved with the 3D view (in sketch mode, the view from before it), so it reopens in 3D.
        const Camera3D live = cam();
        if (sketchMode_) design_.camera = savedCamera_;
        try {
            saveDesignToFile(design_, path);
        } catch (...) {
            design_.camera = live;
            throw;
        }
        design_.camera = live;
        filePath_ = path;
        markClean();
        updateTitle();
        return true;
    } catch (const std::exception& e) {
        showError(L"Could not save the design.", e);
        return false;
    }
}

void MainWindow::showError(const std::wstring& what, const std::exception& e) {
    const std::wstring msg = what + L"\n\n" + widen(e.what());
    MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_ICONERROR);
}

}  // namespace pensketch::win
