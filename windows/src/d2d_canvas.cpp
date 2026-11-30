#include "d2d_canvas.h"

namespace pensketch::win {

namespace {
D2D1_COLOR_F toD2D(const Color& c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }
D2D1_POINT_2F toD2D(Vec2 p) { return D2D1::Point2F(static_cast<float>(p.x), static_cast<float>(p.y)); }
}  // namespace

D2DCanvas::~D2DCanvas() {
    discardDeviceResources();
    for (auto& kv : centredFormats_) safeRelease(kv.second);
    safeRelease(labelFormat_);
    safeRelease(textFormat_);
    safeRelease(dwrite_);
    safeRelease(dashStyle_);
    safeRelease(factory_);
}

bool D2DCanvas::init(HWND hwnd) {
    hwnd_ = hwnd;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr,
                                 reinterpret_cast<void**>(&factory_))))
        return false;
    // Dashes 4 line widths long with gaps of 3, rounded ends.
    const float dashes[] = {4.f, 3.f};
    factory_->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                            D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.f,
                                                            D2D1_DASH_STYLE_CUSTOM, 0.f),
                                dashes, 2, &dashStyle_);
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&dwrite_))))
        return false;
    setDpi(96.f);
    // The icon font: Windows 11 has Segoe Fluent Icons; Windows 10 has the
    // older Segoe MDL2 Assets with the same code points for these icons.
    iconFamily_ = L"Segoe MDL2 Assets";
    IDWriteFontCollection* fonts = nullptr;
    if (SUCCEEDED(dwrite_->GetSystemFontCollection(&fonts))) {
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(fonts->FindFamilyName(L"Segoe Fluent Icons", &index, &exists)) && exists)
            iconFamily_ = L"Segoe Fluent Icons";
        fonts->Release();
    }
    return textFormat_ != nullptr;
}

void D2DCanvas::setDpi(float dpi) {
    if (!dwrite_) return;
    safeRelease(textFormat_);
    dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                              DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                              13.0f * dpi / 96.f, L"", &textFormat_);
}

void D2DCanvas::attachSwapChain(IDXGIDevice* device, IDXGISwapChain1* swapChain) {
    discardDeviceResources();
    dxgiDevice_ = device;
    swapChain_ = swapChain;
}

void D2DCanvas::releaseTarget() {
    safeRelease(cacheBrush_);
    safeRelease(cache_);
    if (dc_) dc_->SetTarget(nullptr);
    safeRelease(backBitmap_);
    safeRelease(brush_);
    target_ = nullptr;
    cacheValid_ = false;
}

bool D2DCanvas::createDeviceResources() {
    if (target_) return true;
    if (swapChain_) {
        // Direct2D over Direct3D: a device context drawing on the back buffer.
        if (!d2dDevice_ && FAILED(factory_->CreateDevice(dxgiDevice_, &d2dDevice_))) return false;
        if (!dc_ && FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc_))) return false;
        IDXGISurface* surface = nullptr;
        if (FAILED(swapChain_->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(&surface)))) return false;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                                   96.f, 96.f);
        const HRESULT hr = dc_->CreateBitmapFromDxgiSurface(surface, &props, &backBitmap_);
        surface->Release();
        if (FAILED(hr)) return false;
        dc_->SetTarget(backBitmap_);
        dc_->SetDpi(96.f, 96.f);
        dc_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target_ = dc_;
        if (FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_))) return false;
        cacheValid_ = false;
        return true;
    }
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
            &hwndTarget_)))
        return false;
    target_ = hwndTarget_;
    if (FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_))) return false;
    cacheValid_ = false;
    return true;
}

void D2DCanvas::discardDeviceResources() {
    safeRelease(cacheBrush_);
    safeRelease(cache_);
    safeRelease(brush_);
    if (dc_) dc_->SetTarget(nullptr);
    safeRelease(backBitmap_);
    safeRelease(dc_);
    safeRelease(d2dDevice_);
    safeRelease(hwndTarget_);
    target_ = nullptr;
    current_ = nullptr;
    currentBrush_ = nullptr;
    cacheValid_ = false;
}

void D2DCanvas::resize(UINT width, UINT height) {
    if (hwndTarget_) hwndTarget_->Resize(D2D1::SizeU(width, height));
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
    if (!swapChain_) target_->Clear(toD2D(paper));  // on the swap chain, Direct3D has drawn the scene already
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

void D2DCanvas::strokePolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                               bool closed) {
    strokePath(points, color, lineWidth, closed, nullptr);
}

void D2DCanvas::strokeDashedPolyline(const std::vector<Vec2>& points, const Color& color, double lineWidth,
                                     bool closed) {
    strokePath(points, color, lineWidth, closed, dashStyle_);
}

void D2DCanvas::strokePath(const std::vector<Vec2>& points, const Color& color, double lineWidth, bool closed,
                           ID2D1StrokeStyle* style) {
    if (!current_ || points.size() < 2) return;
    ID2D1PathGeometry* geom = nullptr;
    if (FAILED(factory_->CreatePathGeometry(&geom))) return;
    ID2D1GeometrySink* sink = nullptr;
    if (SUCCEEDED(geom->Open(&sink))) {
        sink->BeginFigure(toD2D(points[0]), D2D1_FIGURE_BEGIN_HOLLOW);
        for (std::size_t i = 1; i < points.size(); ++i) sink->AddLine(toD2D(points[i]));
        sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        sink->Close();
        sink->Release();
        setBrush(color);
        current_->DrawGeometry(geom, currentBrush_, static_cast<float>(lineWidth), style);
    }
    geom->Release();
}

void D2DCanvas::fillCircle(Vec2 centre, double radius, const Color& color) {
    if (!current_) return;
    setBrush(color);
    const float r = static_cast<float>(radius);
    current_->FillEllipse(D2D1::Ellipse(toD2D(centre), r, r), currentBrush_);
}

void D2DCanvas::drawLabel(Vec2 centre, double radius, const std::string& text, const Color& textColor,
                          const Color& discColor) {
    if (!current_ || !dwrite_) return;
    fillCircle(centre, radius, discColor);
    const float size = static_cast<float>(radius * 1.15);
    if (!labelFormat_ || labelFormatSize_ != size) {
        safeRelease(labelFormat_);
        if (FAILED(dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                             DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"",
                                             &labelFormat_)))
            return;
        labelFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        labelFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        labelFormatSize_ = size;
    }
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), w.data(), n);
    setBrush(textColor);
    const float r = static_cast<float>(radius);
    const float x = static_cast<float>(centre.x), y = static_cast<float>(centre.y);
    current_->DrawText(w.c_str(), static_cast<UINT32>(w.size()), labelFormat_,
                       D2D1::RectF(x - r * 2, y - r, x + r * 2, y + r), currentBrush_);
}

void D2DCanvas::drawText(const std::wstring& text, float x, float y, float width,
                         const Color& color) {
    if (!current_ || !textFormat_) return;
    setBrush(color);
    current_->DrawText(text.c_str(), static_cast<UINT32>(text.size()), textFormat_,
                       D2D1::RectF(x, y, x + width, y + 400.f), currentBrush_);
}

void D2DCanvas::fillRect(const Rect& r, const Color& color) {
    if (!current_ || r.empty()) return;
    setBrush(color);
    current_->FillRectangle(D2D1::RectF(static_cast<float>(r.minX), static_cast<float>(r.minY),
                                        static_cast<float>(r.maxX), static_cast<float>(r.maxY)),
                            currentBrush_);
}

void D2DCanvas::fillRoundedRect(const Rect& r, double radius, const Color& color) {
    if (!current_ || r.empty()) return;
    setBrush(color);
    const float rr = static_cast<float>(radius);
    current_->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(static_cast<float>(r.minX), static_cast<float>(r.minY),
                                      static_cast<float>(r.maxX), static_cast<float>(r.maxY)),
                          rr, rr),
        currentBrush_);
}

IDWriteTextFormat* D2DCanvas::centredFormat(Font font, float size) {
    const auto key = std::make_pair(static_cast<int>(font), static_cast<int>(size * 4.f + 0.5f));
    auto it = centredFormats_.find(key);
    if (it != centredFormats_.end()) return it->second;
    IDWriteTextFormat* f = nullptr;
    const wchar_t* family = font == Font::Icons ? iconFamily_.c_str() : L"Segoe UI";
    if (FAILED(dwrite_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                         DWRITE_FONT_STRETCH_NORMAL, size, L"", &f)))
        return nullptr;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    centredFormats_[key] = f;
    return f;
}

void D2DCanvas::drawTextLeft(const Rect& box, const std::string& text, double sizePx, const Color& color,
                             const std::string& font, bool bold, bool italic) {
    if (!current_ || !dwrite_ || text.empty() || box.empty() || sizePx < 1.0) return;
    // Cached per family and size; left-aligned and top-aligned.
    std::wstring family = L"Segoe UI";
    if (!font.empty()) {
        const int fn = MultiByteToWideChar(CP_UTF8, 0, font.data(), static_cast<int>(font.size()), nullptr, 0);
        family.assign(static_cast<std::size_t>(fn), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, font.data(), static_cast<int>(font.size()), family.data(), fn);
    }
    const auto key = std::make_pair(family, static_cast<int>(sizePx * 4.0 + 0.5) * 4 + (bold ? 1 : 0) + (italic ? 2 : 0));
    IDWriteTextFormat* f = nullptr;
    auto it = leftFormats_.find(key);
    if (it != leftFormats_.end()) {
        f = it->second;
    } else {
        if (FAILED(dwrite_->CreateTextFormat(family.c_str(), nullptr,
                                             bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                             italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(sizePx), L"", &f)))
            return;
        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (leftFormats_.size() > 200) {  // zooming makes many sizes: don't keep them all
            for (auto& kv : leftFormats_) kv.second->Release();
            leftFormats_.clear();
        }
        leftFormats_[key] = f;
    }
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), w.data(), n);
    setBrush(color);
    current_->DrawText(w.c_str(), static_cast<UINT32>(w.size()), f,
                       D2D1::RectF(static_cast<float>(box.minX), static_cast<float>(box.minY),
                                   static_cast<float>(box.maxX) + static_cast<float>(sizePx) * 20.f,
                                   static_cast<float>(box.maxY) + static_cast<float>(sizePx)),
                       currentBrush_, D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void D2DCanvas::drawText(const Rect& box, const std::string& text, double sizePx, const Color& color, Font font) {
    if (!current_ || !dwrite_ || text.empty() || box.empty()) return;
    IDWriteTextFormat* f = centredFormat(font, static_cast<float>(sizePx));
    if (!f) return;
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), w.data(), n);
    setBrush(color);
    current_->DrawText(w.c_str(), static_cast<UINT32>(w.size()), f,
                       D2D1::RectF(static_cast<float>(box.minX), static_cast<float>(box.minY),
                                   static_cast<float>(box.maxX), static_cast<float>(box.maxY)),
                       currentBrush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

}  // namespace pensketch::win
