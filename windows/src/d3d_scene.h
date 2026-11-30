// Direct3D 11 drawing of the 3D scene with a depth buffer: shaded solids,
// their edges, translucent planes and highlights. Direct2D then draws the
// overlay (sketches, ink, ribbon, tree) on the same swap chain (D2DCanvas::
// attachSwapChain). 4x multisampling, resolved into the back buffer.
// Nothing here knows about features or sketches: it draws what it is given.
#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>

#include <cstdint>
#include <vector>

#include "pensketch/camera3d.h"
#include "pensketch/math3d.h"
#include "pensketch/stroke.h"

namespace pensketch::win {

struct SceneVertex {
    float px, py, pz;
    float nx, ny, nz;
};

// A vertex and index buffer on the GPU.
class GpuMesh {
public:
    GpuMesh() = default;
    GpuMesh(const GpuMesh&) = delete;
    GpuMesh& operator=(const GpuMesh&) = delete;
    ~GpuMesh() { release(); }
    void release();
    bool empty() const { return count_ == 0; }

private:
    friend class D3DScene;
    ID3D11Buffer* vb_ = nullptr;
    ID3D11Buffer* ib_ = nullptr;
    UINT count_ = 0;
    bool lines_ = false;
};

class D3DScene {
public:
    D3DScene() = default;
    D3DScene(const D3DScene&) = delete;
    D3DScene& operator=(const D3DScene&) = delete;
    ~D3DScene();

    // False if Direct3D 11 isn't there (the app then draws with Direct2D alone).
    bool init(HWND hwnd);
    bool ready() const { return swapChain_ != nullptr; }
    IDXGIDevice* dxgiDevice() const { return dxgiDevice_; }
    IDXGISwapChain1* swapChain() const { return swapChain_; }
    // After the window changes size (Direct2D must have let go of the back buffer first).
    void resize(UINT width, UINT height);

    // Uploads triangles (or lines: pairs of indices) to a GpuMesh.
    void upload(GpuMesh& m, const std::vector<SceneVertex>& v, const std::vector<std::uint32_t>& idx, bool lines);

    // One frame: begin, draw, end (resolves into the back buffer), then
    // Direct2D draws, then present.
    void begin(const Camera3D& cam, const Box3& sceneBounds, const Color& clear);
    // Lit: shaded by its normals; else flat colour. depthBias pulls it towards
    // the eye (in depth units; edges and highlights over their faces).
    // translucent: blended, no depth writes (draw after the solid things).
    void draw(const GpuMesh& m, const Color& c, bool lit, float depthBias = 0.f, bool translucent = false);
    void end();
    void present();

private:
    bool createTargets(UINT w, UINT h);
    void releaseTargets();

    HWND hwnd_ = nullptr;
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* ctx_ = nullptr;
    IDXGIDevice* dxgiDevice_ = nullptr;
    IDXGISwapChain1* swapChain_ = nullptr;
    ID3D11Texture2D* msaaColor_ = nullptr;
    ID3D11RenderTargetView* msaaRtv_ = nullptr;
    ID3D11Texture2D* depth_ = nullptr;
    ID3D11DepthStencilView* dsv_ = nullptr;
    ID3D11VertexShader* vs_ = nullptr;
    ID3D11PixelShader* ps_ = nullptr;
    ID3D11InputLayout* layout_ = nullptr;
    ID3D11Buffer* cb_ = nullptr;
    ID3D11RasterizerState* raster_ = nullptr;
    ID3D11DepthStencilState* depthOn_ = nullptr;
    ID3D11DepthStencilState* depthNoWrite_ = nullptr;
    ID3D11BlendState* blend_ = nullptr;
    UINT width_ = 0, height_ = 0, samples_ = 4;
    float viewProj_[16] = {};
    Vec3 lightDir_{0, 0, 1};
};

}  // namespace pensketch::win
