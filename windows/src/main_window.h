// The app window: wires Win32 messages to the core (InkController, Document,
// UndoStack, SceneRenderer) and draws through D2DCanvas. Keep logic out of
// here; if it can be written without Windows, it belongs in core/.
#pragma once

#include <windows.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "d2d_canvas.h"
#include "display_metrics.h"
#include "text_input.h"
#include "pensketch/action_bar.h"
#include "pensketch/camera3d.h"
#include "pensketch/document.h"
#include "pensketch/ink_controller.h"
#include "pensketch/pen_stats.h"
#include "pensketch/ribbon.h"
#include "pensketch/scene_renderer.h"
#include "pensketch/touch_gesture.h"
#include "pensketch/touch_sizes.h"
#include "pensketch/undo.h"
#include "pensketch/view_transform.h"
#include "pointer_input.h"

namespace pensketch::win {

// "No pointer pressed": pointer ids can be 0, so 0 cannot mean none.
constexpr UINT32 kNoPointer = 0xFFFFFFFFu;

class MainWindow {
public:
    MainWindow();
    bool create(HINSTANCE inst, int show);
    HWND hwnd() const { return hwnd_; }
    HACCEL accelerators() const { return accel_; }
    bool isEditingText() const { return textEdit_ != nullptr; }

    // Opens a file given on the command line.
    void openOnStartup(const std::filesystem::path& path);

private:
    static LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

    void onCommand(int id);
    void onPaint();
    void onMouseWheel(WPARAM wp, LPARAM lp, bool horizontal);
    void deliver(const std::vector<PenEvent>& events);
    void afterChange();
    void updateTitle();
    void updateMenu();
    std::wstring readoutText();
    std::wstring screenText() const;  // the readout's screen size line(s)
    void screenSizeDialog();          // Options > Screen size...
    void applyDpiSizes();
    void syncInkScale();
    void setDisplay(DisplayMode m);

    // Ribbon (the large-button strip at the top, for pen and finger)
    void layoutRibbon();
    double ribbonScale() const;  // DPI scale, raised so buttons are at least 9 mm on the glass
    RibbonButtonState commandState(int id) const;  // also drives the menu ticks and greying
    Vec2 clientPoint(LPARAM screenLp) const;
    bool ribbonPointer(UINT msg, WPARAM wp, LPARAM lp);  // true = the ribbon took the message
    bool ribbonMouse(UINT msg, WPARAM wp, LPARAM lp);
    // The floating bar beside a selected piece (Line/Arc, Merge, ...).
    void layoutActionBar();
    // Text: the box for typing (and the touch keyboard), and the handwriting test.
    void openTextEdit(const InkController::TextEditRequest& r);
    void closeTextEdit(bool commit);
    static LRESULT CALLBACK textEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
    void handwritingTest();
    void openHelp();  // the user guide in the default browser
    // The Text controls (ribbon and bar): font, size, bigger/smaller, bold, italic.
    void changeTextStyle(const TextStyleChange& c);
    void pickFont();
    void pickTextSize();
    void updateTextControls();  // the ribbon's Font and Size buttons show the current style
    void styleTextEdit();       // the text box in the style of what it edits
    void enterDimension(const InkController::DimensionRequest& r);
    void chooseConstraint(const InkController::ConstrainRequest& r);  // the list, then add it  // the number pad, then set it
    bool barPointer(UINT msg, WPARAM wp, LPARAM lp);
    bool barMouse(UINT msg, LPARAM lp);
    // Fingers pan (one) and zoom (two) when they don't draw, and tap
    // suggestion labels whether or not they draw.
    bool touchGesture(UINT msg, WPARAM wp, LPARAM lp);
    void zoomBy(double factor);

    // Files
    bool confirmDiscard();  // true = ok to throw away current changes
    void fileNew();
    void fileOpen();
    bool fileSave(bool askName);
    void loadFile(const std::filesystem::path& path);
    void showError(const std::wstring& what, const std::exception& e);

    HWND hwnd_ = nullptr;
    HMENU menu_ = nullptr;
    void toggleFullScreen();
    void fitFullScreen();
    bool fullScreen_ = false;
    WINDOWPLACEMENT savedPlacement_{};
    LONG_PTR savedStyle_ = 0;
    HACCEL accel_ = nullptr;

    Document doc_;
    UndoStack undo_;
    InkController ink_{doc_, undo_};
    SceneRenderer renderer_;
    ViewTransform view_;
    PenStats stats_;
    D2DCanvas canvas_;
    std::unique_ptr<PointerInput> input_;

    std::filesystem::path filePath_;
    std::uint64_t cachedRevision_ = ~0ull;
    bool showReadout_ = true;
    std::wstring status_;  // last clean up / accept result, shown in the readout

    // Panning with the right or middle mouse button.
    bool panning_ = false;
    POINT panLast_{};

    // ---- The 3D view ----
    bool view3d_ = false;
    Camera3D cam_;
    struct NavPointer {
        Vec2 last;
        bool pen = false;
        bool barrel = false;
    };
    std::map<UINT32, NavPointer> nav_;  // pointers turning, moving or zooming the 3D view
    bool mouseOrbit_ = false;           // left button dragging in the 3D view
    POINT mouseLast_{};
    bool navPointer(UINT msg, WPARAM wp, LPARAM lp);  // true = the 3D view took it
    void setView3d(bool on);
    void fit3d();
    void sync3dViewport();
    void addTestSolid();

    Ribbon ribbon_;
    ActionBar bar_;
    TabletInkRecognizer recognizer_;
    HWND textEdit_ = nullptr;
    HFONT textEditFont_ = nullptr;
    InkController::TextEditRequest textEditFor_;
    bool keepTextEditOpen_ = false;  // a picker is up: the text box losing focus doesn't close it
    UINT32 barPointerId_ = kNoPointer;
    bool barMouseDown_ = false;
    AppSettings settings_;        // %APPDATA%\pensketch\settings.json
    DisplayMetrics display_;      // pixels per mm on the glass, for touch sizes
    HMONITOR monitor_ = nullptr;
    UINT32 ribbonPointerId_ = kNoPointer;   // pen or finger pressed on the ribbon
    bool ribbonMouseDown_ = false;
    bool trackingMouseLeave_ = false;
    TouchGesture gesture_;  // fingers panning/zooming, or tapping a label
};

}  // namespace pensketch::win
