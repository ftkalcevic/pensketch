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
#include "pensketch/document.h"
#include "pensketch/ink_controller.h"
#include "pensketch/pen_stats.h"
#include "pensketch/ribbon.h"
#include "pensketch/scene_renderer.h"
#include "pensketch/touch_sizes.h"
#include "pensketch/undo.h"
#include "pensketch/view_transform.h"
#include "pointer_input.h"

namespace pensketch::win {

class MainWindow {
public:
    MainWindow();
    bool create(HINSTANCE inst, int show);
    HWND hwnd() const { return hwnd_; }
    HACCEL accelerators() const { return accel_; }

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
    // Fingers pan (one) and zoom (two) when they don't draw.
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

    Ribbon ribbon_;
    AppSettings settings_;        // %APPDATA%\pensketch\settings.json
    DisplayMetrics display_;      // pixels per mm on the glass, for touch sizes
    HMONITOR monitor_ = nullptr;
    UINT32 ribbonPointerId_ = 0;   // pen or finger pressed on the ribbon
    bool ribbonMouseDown_ = false;
    bool trackingMouseLeave_ = false;
    std::map<UINT32, Vec2> touches_;  // fingers panning/zooming, client pixels
};

}  // namespace pensketch::win
