// The app window: wires Win32 messages to the core (InkController, Document,
// UndoStack, SceneRenderer) and draws through D2DCanvas. Keep logic out of
// here; if it can be written without Windows, it belongs in core/.
#pragma once

#include <windows.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "d2d_canvas.h"
#include "pensketch/document.h"
#include "pensketch/ink_controller.h"
#include "pensketch/pen_stats.h"
#include "pensketch/scene_renderer.h"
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

    // Panning with the right or middle mouse button.
    bool panning_ = false;
    POINT panLast_{};
};

}  // namespace pensketch::win
