#include "d2d_canvas.h"

namespace pensketch::win {

namespace {
D2D1_COLOR_F toD2D(const Color& c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }
D2D1_POINT_2F toD2D(Vec2 p) { return D2D1::Point2F(static_cast<float>(p.x), static_cast<float>(p.y)); }
}  // namespace

D2DCanvas::~D2DCanvas() {
    discardDeviceResources();
    safeRelease(textFormat_);
    safeRelease(dwrite_);
    safeRelease(factory_);
}

bool D2DCanvas::init(HWND hwnd) {
    hwnd_ = hwnd;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory_))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&dwrite_))))
        return false;
    setDpi(96.f);
    return textFormat_ != nullptr;
}

void D2DCanvas::setDpi(float dpi) {
    if (!dwrite_) return;
    safeRelease(textFormat_);
    dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                              DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                              13.0f * dpi / 96.f, L"", &textFormat_);
}

bool D2DCanvas::createDeviceResources() {
    if (target_) return true;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(rc.right - rc.left),
                                         static_cast<UINT32>(rc.bottom - rc.top));
    // 96 DPI so one unit is one physical pixel (the app is per-monitor DPI
    // aware and does its own mm <-> pixel mapping). IMMEDIATELY: don't wait
    // for vsync in Present, for lower latency.
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                    D2D1::PixelFormat(), 96.f, 96.f);
    if (FAILED(factory_->CreateHwndRenderTarget(
            props, D2D1::HwndRenderTargetProperties(hwnd_, size, D2D1_PRESENT_OPTIONS_IMMEDIATELY),
            &target_)))
        return false;
    if (FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_))) return false;
    cacheValid_ = false;
    return true;
}

void D2DCanvas::discardDeviceResources() {
    safeRelease(cacheBrush_);
    safeRelease(cache_);
    safeRelease(brush_);
    safeRelease(target_);
    current_ = nullptr;
    currentBrush_ = nullptr;
    cacheValid_ = false;
}

void D2DCanvas::resize(UINT width, UINT height) {
    if (target_) target_->Resize(D2D1::SizeU(width, height));
    safeRelease(cacheBrush_);
    safeRelease(cache_);
    cacheValid_ = false;
}

bool D2DCanvas::beginCache() {
    if (!createDeviceResources()) return false;
    if (!cache_) {
        const D2D1_SIZE_F size = target_->GetSize();
        if (FAILED(target_->CreateCompatibleRenderTarget(size, &cache_))) return false;
        if (FAILED(cache_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &cacheBrush_))) return false;
    }
    cache_->BeginDraw();
    cache_->Clear(D2D1::ColorF(0, 0, 0, 0));
    current_ = cache_;
    currentBrush_ = cacheBrush_;
    return true;
}

void D2DCanvas::endCache() {
    if (!cache_) return;
    const HRESULT hr = cache_->EndDraw();
    current_ = nullptr;
    currentBrush_ = nullptr;
    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
        discardDeviceResources();
        return;
    }
    cacheValid_ = SUCCEEDED(hr);
}

bool D2DCanvas::beginFrame(const Color& paper) {
    if (!createDeviceResources()) return false;
    target_->BeginDraw();
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    target_->Clear(toD2D(paper));
    if (cache_ && cacheValid_) {
        ID2D1Bitmap* bmp = nullptr;
        if (SUCCEEDED(cache_->GetBitmap(&bmp))) {
            target_->DrawBitmap(bmp);
            bmp->Release();
        }
    }
    current_ = target_;
    currentBrush_ = brush_;
    return true;
}

void D2DCanvas::endFrame() {
    if (!target_) return;
    const HRESULT hr = target_->EndDraw();
    current_ = nullptr;
    currentBrush_ = nullptr;
    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) discardDeviceResources();
}

void D2DCanvas::setBrush(const Color& c) {
    if (currentBrush_) currentBrush_->SetColor(toD2D(c));
}

void D2DCanvas::fillPolygon(const std::vector<Vec2>& points, const Color& color) {
    if (!current_ || points.size() < 3) return;
    ID2D1PathGeometry* geom = nullptr;
    if (FAILED(factory_->CreatePathGeometry(&geom))) return;
    ID2D1GeometrySink* sink = nullptr;
    if (SUCCEEDED(geom->Open(&sink))) {
        sink->SetFillMode(D2D1_FILL_MODE_WINDING);
        sink->BeginFigure(toD2D(points[0]), D2D1_FIGURE_BEGIN_FILLED);
        for (std::size_t i = 1; i < points.size(); ++i) sink->AddLine(toD2D(points[i]));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        sink->Release();
        setBrush(color);
        current_->FillGeometry(geom, currentBrush_);
    }
    geom->Release();
}

void D2DCanvas::strokeCircle(Vec2 centre, double radius, const Color& color, double lineWidth) {
    if (!current_) return;
    setBrush(color);
    const float r = static_cast<float>(radius);
    current_->DrawEllipse(D2D1::Ellipse(toD2D(centre), r, r), currentBrush_,
                          static_cast<float>(lineWidth));
}

void D2DCanvas::drawText(const std::wstring& text, float x, float y, float width,
                         const Color& color) {
    if (!current_ || !textFormat_) return;
    setBrush(color);
    current_->DrawText(text.c_str(), static_cast<UINT32>(text.size()), textFormat_,
                       D2D1::RectF(x, y, x + width, y + 400.f), currentBrush_);
}

}  // namespace pensketch::win
