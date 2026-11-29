// PenSketch for Windows: entry point.
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include "main_window.h"

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    // The manifest makes the process per-monitor DPI aware (v2); repeat it
    // here in case the manifest is not embedded.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);  // for the file dialogs 

    pensketch::win::MainWindow window;
    if (!window.create(inst, show)) return 1;

    // A sketch file passed on the command line (or dropped on the exe) opens at start.
    int argc = 0;
    if (wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        if (argc > 1) window.openOnStartup(argv[1]);
        LocalFree(argv);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // While a text box is open, keys are typing, not shortcuts.
        if (window.isEditingText() || !TranslateAcceleratorW(window.hwnd(), window.accelerators(), &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
