// Direct2D implementation of the core's Canvas, plus the window's render
// target, the cached bitmap of committed strokes, and the text readout.
#pragma once

#include <windows.h>
#include <d2d1_1.h>
#include <dxgi1_2.h>
#include <dwrite.h>

#include <map>
#include <string>
#include <utility>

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
    // Draws onto a Direct3D swap chain's back buffer (over the 3D scene)
    // instead of its own window target. Call after init.
    void attachSwapChain(IDXGIDevice* device, IDXGISwapChain1* swapChain);
    bool onSwapChain() const { return swapChain_ != nullptr; }
    // Before the swap chain's buffers are resized: lets go of them.
    void releaseTarget();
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
    void strokePolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                        bool closed) override;
    void strokeDashedPolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                              bool closed) override;
    void fillCircle(Vec2 centre, double radius, const Color& color) override;
    void drawLabel(Vec2 centre, double radius, const std::string& text, const Color& textColor,
                   const Color& discColor) override;
    void fillRect(const Rect& r, const Color& color) override;
    void fillRoundedRect(const Rect& r, double radius, const Color& color) override;
    void drawText(const Rect& box, const std::string& text, double sizePx, const Color& color, Font font) override;
    void drawTextLeft(const Rect& box, const std::string& text, double sizePx, const Color& color,
                      const std::string& font = {}, bool bold = false, bool italic = false) override;

private:
    bool createDeviceResources();
    void discardDeviceResources();
    void setBrush(const Color& c);
    void strokePath(const std::vector<Vec2>& points, const Color& color, double lineWidth, bool closed,
                    ID2D1StrokeStyle* style);
    IDWriteTextFormat* centredFormat(Font font, float size);

    HWND hwnd_ = nullptr;
    ID2D1Factory1* factory_ = nullptr;
    IDXGIDevice* dxgiDevice_ = nullptr;        // not owned
    IDXGISwapChain1* swapChain_ = nullptr;     // not owned
    ID2D1Device* d2dDevice_ = nullptr;
    ID2D1DeviceContext* dc_ = nullptr;
    ID2D1Bitmap1* backBitmap_ = nullptr;
    ID2D1HwndRenderTarget* hwndTarget_ = nullptr;
    ID2D1StrokeStyle* dashStyle_ = nullptr;  // for previews
    IDWriteFactory* dwrite_ = nullptr;
    IDWriteTextFormat* textFormat_ = nullptr;
    IDWriteTextFormat* labelFormat_ = nullptr;  // centred, sized to the label radius
    float labelFormatSize_ = 0.f;
    std::map<std::pair<int, int>, IDWriteTextFormat*> centredFormats_;  // (font, size in 1/4 px)
    std::map<std::pair<std::wstring, int>, IDWriteTextFormat*> leftFormats_;  // (family, size in 1/4 px)
    std::wstring iconFamily_;  // "Segoe Fluent Icons", or "Segoe MDL2 Assets" before Windows 11
    ID2D1RenderTarget* target_ = nullptr;  // the window target, or the device context on the swap chain
    ID2D1BitmapRenderTarget* cache_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;       // for target_
    ID2D1SolidColorBrush* cacheBrush_ = nullptr;  // for cache_
    ID2D1RenderTarget* current_ = nullptr;        // where Canvas calls draw
    ID2D1SolidColorBrush* currentBrush_ = nullptr;
    bool cacheValid_ = false;
};

}  // namespace pensketch::win
