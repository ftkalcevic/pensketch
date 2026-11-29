// The parts of text input that use WinRT (C++/WinRT): the newer handwriting
// recognizer, and the touch keyboard. Kept in their own file because the
// C++/WinRT headers are large.
#include <windows.h>

#include <inputpaneinterop.h>
#include <unknwn.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Input.Inking.h>
#include <winrt/Windows.UI.ViewManagement.h>

#include <thread>

#include "display_metrics.h"
#include "text_input.h"

namespace pensketch::win {

std::vector<std::string> recognizeWinRT(const std::vector<Stroke>& strokes, std::wstring& error) {
    std::vector<std::string> out;
    error.clear();
    // It is asynchronous and must not be waited on from the UI thread: run it
    // on a worker in the multithreaded apartment and wait for that.
    std::thread worker([&] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            using namespace winrt::Windows::UI::Input::Inking;
            InkStrokeBuilder builder;
            InkStrokeContainer container;
            for (const auto& s : strokes) {
                if (s.points.size() < 2) continue;
                std::vector<InkPoint> pts;
                for (const auto& p : s.points)
                    pts.emplace_back(winrt::Windows::Foundation::Point{static_cast<float>(p.pos.x * 3.78),
                                                                        static_cast<float>(p.pos.y * 3.78)},
                                     static_cast<float>(p.pressure));
                container.AddStroke(builder.CreateStrokeFromInkPoints(
                    winrt::single_threaded_vector<InkPoint>(std::move(pts)),
                    winrt::Windows::Foundation::Numerics::float3x2::identity()));
            }
            InkRecognizerContainer recognizer;
            const auto results = recognizer.RecognizeAsync(container, InkRecognitionTarget::All).get();
            // One result per word: the best guess is each word's first candidate;
            // alternatives vary the first word when there is only one.
            std::wstring best;
            for (const auto& r : results) {
                const auto c = r.GetTextCandidates();
                if (c.Size() == 0) continue;
                if (!best.empty()) best += L" ";
                best += c.GetAt(0).c_str();
            }
            if (!best.empty()) out.push_back(narrowUtf8(best));
            if (results.Size() == 1) {
                const auto c = results.GetAt(0).GetTextCandidates();
                for (uint32_t i = 1; i < c.Size(); ++i) out.push_back(narrowUtf8(c.GetAt(i).c_str()));
            }
            winrt::uninit_apartment();
        } catch (const winrt::hresult_error& e) {
            error = e.message().c_str();
        } catch (...) {
            error = L"unexpected failure";
        }
    });
    worker.join();
    return out;
}

bool showTouchKeyboard(HWND hwnd) {
    try {
        using winrt::Windows::UI::ViewManagement::InputPane;
        auto interop = winrt::get_activation_factory<InputPane, IInputPaneInterop>();
        InputPane pane{nullptr};
        winrt::check_hresult(interop->GetForWindow(hwnd, winrt::guid_of<InputPane>(), winrt::put_abi(pane)));
        return pane.TryShow();
    } catch (...) {
        return false;
    }
}

}  // namespace pensketch::win
