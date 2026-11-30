#include "d3d_scene.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pensketch::win {

namespace {

template <typename T>
void rel(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

const char kShader[] = R"(
cbuffer Frame : register(b0) {
    row_major float4x4 viewProj;
    float4 colour;
    float4 lightDir;   // xyz; w: 1 lit, 0 flat
    float4 bias;       // x: depth bias
};
struct VSIn { float3 pos : POSITION; float3 nrm : NORMAL; };
struct VSOut { float4 pos : SV_POSITION; float3 nrm : NORMAL; };
VSOut vsMain(VSIn i) {
    VSOut o;
    o.pos = mul(viewProj, float4(i.pos, 1));
    o.pos.z -= bias.x * o.pos.w;
    o.nrm = i.nrm;
    return o;
}
float4 psMain(VSOut i) : SV_TARGET {
    if (lightDir.w < 0.5) return colour;
    float3 n = normalize(i.nrm);
    float d = dot(n, lightDir.xyz);
    float shade = 0.42 + 0.58 * max(d, 0) + 0.12 * max(-d, 0);
    return float4(colour.rgb * shade, colour.a);
}
)";

struct FrameCB {
    float viewProj[16];
    float colour[4];
    float light[4];
    float bias[4];
};

}  // namespace

void GpuMesh::release() {
    rel(vb_);
    rel(ib_);
    count_ = 0;
}

D3DScene::~D3DScene() {
    releaseTargets();
    rel(blend_);
    rel(depthNoWrite_);
    rel(depthOn_);
    rel(raster_);
    rel(cb_);
    rel(layout_);
    rel(ps_);
    rel(vs_);
    rel(swapChain_);
    rel(dxgiDevice_);
    rel(ctx_);
    rel(device_);
}

bool D3DScene::init(HWND hwnd) {
    hwnd_ = hwnd;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                        D3D_FEATURE_LEVEL_10_0};
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                 4, D3D11_SDK_VERSION, &device_, nullptr, &ctx_)))
        return false;
    if (FAILED(device_->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice_)))) return false;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory2* factory = nullptr;
    dxgiDevice_->GetAdapter(&adapter);
    if (adapter) adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&factory));
    rel(adapter);
    if (!factory) return false;
    RECT rc;
    GetClientRect(hwnd, &rc);
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = static_cast<UINT>(std::max(1L, rc.right - rc.left));
    sd.Height = static_cast<UINT>(std::max(1L, rc.bottom - rc.top));
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    const HRESULT hr = factory->CreateSwapChainForHwnd(device_, hwnd, &sd, nullptr, nullptr, &swapChain_);
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    rel(factory);
    if (FAILED(hr)) return false;

    // Shaders.
    ID3DBlob* vsb = nullptr;
    ID3DBlob* psb = nullptr;
    ID3DBlob* err = nullptr;
    if (FAILED(D3DCompile(kShader, sizeof kShader - 1, "scene", nullptr, nullptr, "vsMain", "vs_4_0", 0, 0, &vsb, &err)) ||
        FAILED(D3DCompile(kShader, sizeof kShader - 1, "scene", nullptr, nullptr, "psMain", "ps_4_0", 0, 0, &psb, &err))) {
        rel(err);
        rel(vsb);
        rel(swapChain_);
        return false;
    }
    device_->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs_);
    device_->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps_);
    const D3D11_INPUT_ELEMENT_DESC il[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    device_->CreateInputLayout(il, 2, vsb->GetBufferPointer(), vsb->GetBufferSize(), &layout_);
    rel(vsb);
    rel(psb);
    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(FrameCB);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device_->CreateBuffer(&cbd, nullptr, &cb_);

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    rd.MultisampleEnable = TRUE;
    rd.AntialiasedLineEnable = TRUE;
    device_->CreateRasterizerState(&rd, &raster_);
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = TRUE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    device_->CreateDepthStencilState(&dd, &depthOn_);
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    device_->CreateDepthStencilState(&dd, &depthNoWrite_);
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device_->CreateBlendState(&bd, &blend_);
    UINT q = 0;
    if (FAILED(device_->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, 4, &q)) || q == 0) samples_ = 1;
    if (!vs_ || !ps_ || !layout_ || !cb_ || !createTargets(sd.Width, sd.Height)) {
        rel(swapChain_);
        return false;
    }
    return true;
}

bool D3DScene::createTargets(UINT w, UINT h) {
    width_ = std::max(1u, w);
    height_ = std::max(1u, h);
    D3D11_TEXTURE2D_DESC td{};
    td.Width = width_;
    td.Height = height_;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = samples_;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(device_->CreateTexture2D(&td, nullptr, &msaaColor_))) return false;
    if (FAILED(device_->CreateRenderTargetView(msaaColor_, nullptr, &msaaRtv_))) return false;
    td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(device_->CreateTexture2D(&td, nullptr, &depth_))) return false;
    if (FAILED(device_->CreateDepthStencilView(depth_, nullptr, &dsv_))) return false;
    return true;
}

void D3DScene::releaseTargets() {
    if (ctx_) ctx_->OMSetRenderTargets(0, nullptr, nullptr);
    rel(dsv_);
    rel(depth_);
    rel(msaaRtv_);
    rel(msaaColor_);
}

void D3DScene::resize(UINT w, UINT h) {
    if (!swapChain_ || w == 0 || h == 0) return;
    releaseTargets();
    if (ctx_) ctx_->Flush();
    swapChain_->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
    createTargets(w, h);
}

void D3DScene::upload(GpuMesh& m, const std::vector<SceneVertex>& v, const std::vector<std::uint32_t>& idx, bool lines) {
    m.release();
    m.lines_ = lines;
    if (!device_ || v.empty() || idx.empty()) return;
    D3D11_BUFFER_DESC bd{};
    bd.Usage = D3D11_USAGE_IMMUTABLE;
    bd.ByteWidth = static_cast<UINT>(v.size() * sizeof(SceneVertex));
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA sd{v.data(), 0, 0};
    if (FAILED(device_->CreateBuffer(&bd, &sd, &m.vb_))) return;
    bd.ByteWidth = static_cast<UINT>(idx.size() * sizeof(std::uint32_t));
    bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    sd.pSysMem = idx.data();
    if (FAILED(device_->CreateBuffer(&bd, &sd, &m.ib_))) {
        m.release();
        return;
    }
    m.count_ = static_cast<UINT>(idx.size());
}

void D3DScene::begin(const Camera3D& cam, const Box3& bounds, const Color& clear) {
    if (!ready() || !msaaRtv_) return;
    // World -> clip, matching Camera3D::project exactly (screen pixels).
    const Vec3 e = cam.eye(), R = cam.right(), U = cam.up(), F = cam.forward();
    double zmin = 1e300, zmax = -1e300;
    if (!bounds.empty())
        for (int i = 0; i < 8; ++i) {
            const Vec3 c{(i & 1) ? bounds.max.x : bounds.min.x, (i & 2) ? bounds.max.y : bounds.min.y,
                         (i & 4) ? bounds.max.z : bounds.min.z};
            const double z = dot(c - e, F);
            zmin = std::min(zmin, z);
            zmax = std::max(zmax, z);
        }
    if (zmin > zmax) {
        zmin = 1;
        zmax = 1000;
    }
    const double pad = 0.05 * (zmax - zmin) + 1.0;
    double n = zmin - pad, f = zmax + pad;
    const double W = width_, H = height_, cx = cam.centre.x, cy = cam.centre.y;
    double m[4][4] = {};
    auto row = [&](int r, Vec3 a, double b) {  // row r of the clip matrix: a . p + b
        m[r][0] = a.x;
        m[r][1] = a.y;
        m[r][2] = a.z;
        m[r][3] = b;
    };
    const double eR = dot(e, R), eU = dot(e, U), eF = dot(e, F);
    if (!cam.perspective) {
        const double s = cam.scale;
        // x_ndc = (2cx/W - 1) + (2s/W) xcam; y_ndc = (1 - 2cy/H) + (2s/H) ycam; z = (zcam - n)/(f - n)
        row(0, R * (2 * s / W), -(2 * s / W) * eR + (2 * cx / W - 1));
        row(1, U * (2 * s / H), -(2 * s / H) * eU + (1 - 2 * cy / H));
        row(2, F * (1 / (f - n)), (-eF - n) / (f - n));
        row(3, {0, 0, 0}, 1);
    } else {
        n = std::max(n, std::max(0.1, f * 1e-4));
        const double foc = cam.scale * cam.distance;
        const double ax = 2 * cx / W - 1, ay = 1 - 2 * cy / H;
        // clip.w = zcam; clip.x = ax zcam + (2 foc/W) xcam; clip.y = ay zcam + (2 foc/H) ycam
        row(3, F, -eF);
        row(0, F * ax + R * (2 * foc / W), -ax * eF - (2 * foc / W) * eR);
        row(1, F * ay + U * (2 * foc / H), -ay * eF - (2 * foc / H) * eU);
        const double k = f / (f - n);
        row(2, F * k, -k * eF - k * n);
    }
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) viewProj_[r * 4 + c] = static_cast<float>(m[r][c]);
    lightDir_ = normalized(-F * 0.75 + U * 0.55 - R * 0.35);

    const float cc[4] = {clear.r, clear.g, clear.b, 1.f};
    ctx_->ClearRenderTargetView(msaaRtv_, cc);
    ctx_->ClearDepthStencilView(dsv_, D3D11_CLEAR_DEPTH, 1.f, 0);
    ctx_->OMSetRenderTargets(1, &msaaRtv_, dsv_);
    D3D11_VIEWPORT vp{0, 0, static_cast<float>(width_), static_cast<float>(height_), 0, 1};
    ctx_->RSSetViewports(1, &vp);
    ctx_->RSSetState(raster_);
    ctx_->IASetInputLayout(layout_);
    ctx_->VSSetShader(vs_, nullptr, 0);
    ctx_->PSSetShader(ps_, nullptr, 0);
    ctx_->VSSetConstantBuffers(0, 1, &cb_);
    ctx_->PSSetConstantBuffers(0, 1, &cb_);
}

void D3DScene::draw(const GpuMesh& mesh, const Color& c, bool lit, float depthBias, bool translucent) {
    if (!ready() || mesh.empty() || !msaaRtv_) return;
    D3D11_MAPPED_SUBRESOURCE ms;
    if (FAILED(ctx_->Map(cb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return;
    FrameCB cb{};
    std::memcpy(cb.viewProj, viewProj_, sizeof viewProj_);
    cb.colour[0] = c.r;
    cb.colour[1] = c.g;
    cb.colour[2] = c.b;
    cb.colour[3] = c.a;
    cb.light[0] = static_cast<float>(lightDir_.x);
    cb.light[1] = static_cast<float>(lightDir_.y);
    cb.light[2] = static_cast<float>(lightDir_.z);
    cb.light[3] = lit ? 1.f : 0.f;
    cb.bias[0] = depthBias;
    std::memcpy(ms.pData, &cb, sizeof cb);
    ctx_->Unmap(cb_, 0);
    const float bf[4] = {0, 0, 0, 0};
    ctx_->OMSetBlendState(translucent || c.a < 1.f ? blend_ : nullptr, bf, 0xffffffff);
    ctx_->OMSetDepthStencilState(translucent ? depthNoWrite_ : depthOn_, 0);
    const UINT stride = sizeof(SceneVertex), offset = 0;
    ctx_->IASetVertexBuffers(0, 1, &mesh.vb_, &stride, &offset);
    ctx_->IASetIndexBuffer(mesh.ib_, DXGI_FORMAT_R32_UINT, 0);
    ctx_->IASetPrimitiveTopology(mesh.lines_ ? D3D11_PRIMITIVE_TOPOLOGY_LINELIST : D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx_->DrawIndexed(mesh.count_, 0, 0);
}

void D3DScene::end() {
    if (!ready() || !msaaColor_) return;
    ID3D11Texture2D* back = nullptr;
    if (SUCCEEDED(swapChain_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back)))) {
        if (samples_ > 1) ctx_->ResolveSubresource(back, 0, msaaColor_, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
        else ctx_->CopyResource(back, msaaColor_);
        back->Release();
    }
    ctx_->OMSetRenderTargets(0, nullptr, nullptr);
}

void D3DScene::present() {
    if (swapChain_) swapChain_->Present(0, 0);
}

}  // namespace pensketch::win
