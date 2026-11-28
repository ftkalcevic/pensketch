// Direct2D implementation of the core's Canvas, plus the window's render
// target, the cached bitmap of committed strokes, and the text readout.
#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <string>

#include "pensketch/canvas.h"

namespace pensketch::win {

template <typename T>
void safeRelease(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

class D2DCanvas final : public Canvas {
public:
    D2DCanvas() = default;
    ~D2DCanvas() override;
    D2DCanvas(const D2DCanvas&) = delete;
    D2DCanvas& operator=(const D2DCanvas&) = delete;

    bool init(HWND hwnd);  // creates the factories
    void resize(UINT width, UINT height);
    void setDpi(float dpi);  // scales the readout text

    // Frame structure:
    //   if (beginCache()) { ...draw committed strokes...; endCache(); }
    //   beginFrame(); ...draw live content...; endFrame();
    bool cacheValid() const { return cacheValid_; }
    void invalidateCache() { cacheValid_ = false; }
    bool beginCache();
    void endCache();
    bool beginFrame(const Color& paper);
    void endFrame();  // recreates device resources if the device was lost

    void drawText(const std::wstring& text, float x, float y, float width, const Color& color);

    // Canvas
    void fillPolygon(const std::vector<Vec2>& points, const Color& color) override;
    void strokeCircle(Vec2 centre, double radius, const Color& color, double lineWidth) override;

private:
    bool createDeviceResources();
    void discardDeviceResources();
    void setBrush(const Color& c);

    HWND hwnd_ = nullptr;
    ID2D1Factory* factory_ = nullptr;
    IDWriteFactory* dwrite_ = nullptr;
    IDWriteTextFormat* textFormat_ = nullptr;
    ID2D1HwndRenderTarget* target_ = nullptr;
    ID2D1BitmapRenderTarget* cache_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;       // for target_
    ID2D1SolidColorBrush* cacheBrush_ = nullptr;  // for cache_
    ID2D1RenderTarget* current_ = nullptr;        // where Canvas calls draw
    ID2D1SolidColorBrush* currentBrush_ = nullptr;
    bool cacheValid_ = false;
};

}  // namespace pensketch::win
