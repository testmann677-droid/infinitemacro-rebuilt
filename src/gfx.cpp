// Direct3D 11 renderer rebuilt on the original Infinity.exepipeline:
//  - background shader into the content RT (fx, R11G11B10_FLOAT)
//  - quarter-res 8-pass blur chain of the previous frame (soft / sharp, blur.hlsl)
//  - glass panels (glass_a.hlsl shadows + additive light, glass_b.hlsl lens) over the ImGui pass
//  - liquid geometry widgets (ui_geometry.hlsl blobs) over the ImGui pass
//  - composition swap chain (DComp) with an hwnd fallback, PNG capture.
#include "app.h"
#include "ui_render.h"
#include "shaders_embed.h"
#include "shaders_extra.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <dcomp.h>
#include <wincodec.h>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

namespace {
struct BgCB {
    float centre[2];
    float scale, time;
    float mouse[2];
    float level, pixel;
    float accent[4];
    float ripple[4];
};

struct GlassCB {
    float size[2];
    float radius, height;
    float screen[2], light[2];
    float tint[4];
    float accent[4];
    float frost, lift, glow, dim, hasBack, pad0, pad1, pad2;
};

struct BlobCB {
    float at[2], size[2];
    float press, fill, round, ink;
    float from[2];
    float age, power;
    float tone[3];
    float cut;
};

struct BlobBatchCB {
    float area[4];
    float style, effect, unit, opacity;
    float flow, glow, count, hullRound;
    float base[4], hull[4];
    BlobCB blob[64];
};

struct QuadCmd {
    int kind = 0;        // 0 = glass, 1 = blobs
    int index = 0;
    float rect[4] = {};  // x0,y0,x1,y1 in screen px (the quad to draw)
    float clip[4] = {};  // scissor rect
    float alpha = 1.0f;
};

struct QuadVert { float p[4]; float c[4]; float u[2]; };

const char* kBgVS =
    "struct O { float4 pos : SV_Position; };\n"
    "O main(uint id : SV_VertexID) { float2 uv = float2((id << 1) & 2, id & 2); O o; o.pos = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1); return o; }\n";
const char* kQuadVS =
    "struct I { float4 p : POSITION; float4 c : COLOR0; float2 t : TEXCOORD0; };\n"
    "struct O { float4 p : SV_Position; float4 c : COLOR0; float2 t : TEXCOORD0; };\n"
    "O main(I i) { O o; o.p = i.p; o.c = i.c; o.t = i.t; return o; }\n";

inline float colr(ImU32 c) { return (float)(c & 255) / 255.0f; }
inline float colg(ImU32 c) { return (float)((c >> 8) & 255) / 255.0f; }
inline float colb(ImU32 c) { return (float)((c >> 16) & 255) / 255.0f; }
inline float cola(ImU32 c) { return (float)((c >> 24) & 255) / 255.0f; }
}

struct Gfx {
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    IDXGISwapChain1* sc = nullptr;
    IDCompositionDevice* dcomp = nullptr;
    IDCompositionTarget* target = nullptr;
    IDCompositionVisual* visual = nullptr;
    bool composed = false;
    bool offscreen = false;
    bool platform = false;
    int w = 0, h = 0;
    int fxW = 0, fxH = 0, blurW = 0, blurH = 0;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11Texture2D* offTex = nullptr;
    ID3D11Texture2D* staging = nullptr;

    // background
    ID3D11VertexShader* bgVS = nullptr;
    ID3D11PixelShader* bgPS[16] = {};
    ID3D11Buffer* bgCB = nullptr;

    // fx content RT
    ID3D11Texture2D* fxTex = nullptr;
    ID3D11RenderTargetView* fxRTV = nullptr;
    ID3D11ShaderResourceView* fxSRV = nullptr;
    ID3D11Texture2D* fxTexHDR = nullptr;

    // blur chain
    ID3D11Texture2D* prevTex = nullptr;
    ID3D11ShaderResourceView* prevSRV = nullptr;
    ID3D11Texture2D* blurTex[2] = {};
    ID3D11RenderTargetView* blurRTV[2] = {};
    ID3D11ShaderResourceView* blurSRV[2] = {};
    ID3D11VertexShader* blurVS = nullptr;
    ID3D11PixelShader* blurPS = nullptr;
    ID3D11Buffer* blurCB = nullptr;

    // glass / blobs
    ID3D11VertexShader* quadVS = nullptr;
    ID3D11InputLayout* quadIL = nullptr;
    ID3D11PixelShader* glassAPS = nullptr;
    ID3D11PixelShader* glassBPS = nullptr;
    ID3D11PixelShader* blobPS = nullptr;
    ID3D11Buffer* glassCB = nullptr;
    ID3D11Buffer* blobCB = nullptr;
    ID3D11Buffer* quadVB = nullptr;
    ID3D11SamplerState* samp = nullptr;
    ID3D11RasterizerState* rasterSci = nullptr;
    ID3D11RasterizerState* rasterNoSci = nullptr;
    ID3D11BlendState* blendAlpha = nullptr;
    ID3D11BlendState* blendOpaque = nullptr;
    ID3D11RasterizerState* raster = nullptr;
    ID3D11DepthStencilState* dss = nullptr;

    bool extraOk = false;
    bool backdropReady = false;
    int frameNo = 0;
    float backdrop[4] = { 0, 0, 0, 0 };   // card rect for the fx scissor (x0,y0,x1,y1); zero = whole window

    std::vector<GlassCB> glassQ;
    std::vector<BlobBatchCB> blobQ;
    std::deque<QuadCmd> cmdQ;

    double lastT = 0;
    float bgTime = 0;
    float uiScale = 1.0f;
    UINT lastErr = 0;
};

UINT gfx_last_error() { return 0; }
volatile int g_uiFrameSeq = 0;
volatile int g_uiDrawnPage = -1;

static Gfx* g_active = nullptr;

void gfx_set_backdrop_rect(Gfx* g, float x0, float y0, float x1, float y1) {
    if (!g) return;
    g->backdrop[0] = x0; g->backdrop[1] = y0; g->backdrop[2] = x1; g->backdrop[3] = y1;
}

static ID3DBlob* compile(const char* src, const char* entry, const char* profile, const D3D_SHADER_MACRO* macros = nullptr) {
    ID3DBlob* blob = nullptr; ID3DBlob* err = nullptr;
    HRESULT hr = D3DCompile(src, strlen(src), "shader", macros, nullptr, entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err);
    if (err) err->Release();
    if (FAILED(hr)) { if (blob) { blob->Release(); blob = nullptr; } }
    return blob;
}

static bool make_device(Gfx* g, bool warp) {
    D3D_FEATURE_LEVEL fl{};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   nullptr, 0, D3D11_SDK_VERSION, &g->dev, &fl, &g->ctx);
    g->lastErr = (UINT)hr;
    return SUCCEEDED(hr) && g->dev && g->ctx;
}

static void make_states(Gfx* g) {
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = FALSE;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    g->dev->CreateBlendState(&bd, &g->blendOpaque);

    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    g->dev->CreateBlendState(&bd, &g->blendAlpha);

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = FALSE; rd.ScissorEnable = FALSE;
    g->dev->CreateRasterizerState(&rd, &g->raster);
    rd.ScissorEnable = TRUE;
    g->dev->CreateRasterizerState(&rd, &g->rasterSci);
    rd.ScissorEnable = FALSE;
    g->dev->CreateRasterizerState(&rd, &g->rasterNoSci);

    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = FALSE; ds.StencilEnable = FALSE;
    g->dev->CreateDepthStencilState(&ds, &g->dss);

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    g->dev->CreateSamplerState(&sd, &g->samp);
}

static void release_targets(Gfx* g) {
    if (g->fxRTV) { g->fxRTV->Release(); g->fxRTV = nullptr; }
    if (g->fxSRV) { g->fxSRV->Release(); g->fxSRV = nullptr; }
    if (g->fxTex) { g->fxTex->Release(); g->fxTex = nullptr; }
    if (g->fxTexHDR) { g->fxTexHDR->Release(); g->fxTexHDR = nullptr; }
    if (g->prevSRV) { g->prevSRV->Release(); g->prevSRV = nullptr; }
    if (g->prevTex) { g->prevTex->Release(); g->prevTex = nullptr; }
    for (int i = 0; i < 2; ++i) {
        if (g->blurRTV[i]) { g->blurRTV[i]->Release(); g->blurRTV[i] = nullptr; }
        if (g->blurSRV[i]) { g->blurSRV[i]->Release(); g->blurSRV[i] = nullptr; }
        if (g->blurTex[i]) { g->blurTex[i]->Release(); g->blurTex[i] = nullptr; }
    }
    g->fxW = g->fxH = g->blurW = g->blurH = 0;
    g->backdropReady = false;
}

static bool make_targets(Gfx* g, int w, int h) {
    if (w <= 0 || h <= 0) return false;
    release_targets(g);
    auto createTex = [&](int tw, int th, DXGI_FORMAT fmt, ID3D11Texture2D** tex, ID3D11RenderTargetView** rtv, ID3D11ShaderResourceView** srv) -> bool {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = tw; td.Height = th; td.MipLevels = 1; td.ArraySize = 1; td.Format = fmt; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(g->dev->CreateTexture2D(&td, nullptr, tex))) return false;
        if (rtv && FAILED(g->dev->CreateRenderTargetView(*tex, nullptr, rtv))) return false;
        if (srv && FAILED(g->dev->CreateShaderResourceView(*tex, nullptr, srv))) return false;
        return true;
    };
    bool fxOk = createTex(w, h, DXGI_FORMAT_R11G11B10_FLOAT, &g->fxTex, &g->fxRTV, &g->fxSRV);
    if (!fxOk) fxOk = createTex(w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, &g->fxTex, &g->fxRTV, &g->fxSRV);
    if (!fxOk) return false;
    D3D11_TEXTURE2D_DESC pd{};
    pd.Width = w; pd.Height = h; pd.MipLevels = 1; pd.ArraySize = 1; pd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; pd.SampleDesc.Count = 1;
    pd.Usage = D3D11_USAGE_DEFAULT; pd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(g->dev->CreateTexture2D(&pd, nullptr, &g->prevTex))) return false;
    if (FAILED(g->dev->CreateShaderResourceView(g->prevTex, nullptr, &g->prevSRV))) return false;
    int bw = w / 4 > 1 ? w / 4 : 1, bh = h / 4 > 1 ? h / 4 : 1;
    for (int i = 0; i < 2; ++i) {
        if (!createTex(bw, bh, DXGI_FORMAT_B8G8R8A8_UNORM, &g->blurTex[i], &g->blurRTV[i], &g->blurSRV[i])) return false;
    }
    g->fxW = w; g->fxH = h; g->blurW = bw; g->blurH = bh;
    g->frameNo = 0;
    {
        ID3D11RenderTargetView* prv = nullptr;
        if (SUCCEEDED(g->dev->CreateRenderTargetView(g->prevTex, nullptr, &prv)) && prv) {
            float dark[4] = { 0.05f, 0.045f, 0.09f, 1.0f };
            g->ctx->ClearRenderTargetView(prv, dark);
            prv->Release();
        }
        for (int i = 0; i < 2; ++i) if (g->blurRTV[i]) { float z[4] = { 0, 0, 0, 1 }; g->ctx->ClearRenderTargetView(g->blurRTV[i], z); }
    }
    g->backdropReady = true;
    return true;
}

static void make_bg_objects(Gfx* g) {
    if (!g->bgVS) {
        ID3DBlob* blob = compile(kBgVS, "main", "vs_5_0");
        if (blob) { g->dev->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &g->bgVS); blob->Release(); }
    }
    if (!g->bgCB) {
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = sizeof(BgCB); cb.Usage = D3D11_USAGE_DYNAMIC; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        g->dev->CreateBuffer(&cb, nullptr, &g->bgCB);
    }
}

static void make_extra_objects(Gfx* g) {
    if (g->extraOk) return;
    make_bg_objects(g);
    g->extraOk = true;
    {
        ID3DBlob* blob = compile(kQuadVS, "main", "vs_5_0");
        if (blob) {
            g->dev->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &g->quadVS);
            D3D11_INPUT_ELEMENT_DESC il[] = {
                { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            };
            g->dev->CreateInputLayout(il, 3, blob->GetBufferPointer(), blob->GetBufferSize(), &g->quadIL);
            blob->Release();
        }
    }
    if (ID3DBlob* b = compile(kShader_blur, "vs", "vs_5_0")) { g->dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &g->blurVS); b->Release(); }
    if (ID3DBlob* b = compile(kShader_blur, "ps", "ps_5_0")) { g->dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &g->blurPS); b->Release(); }
    if (ID3DBlob* b = compile(kShader_glass_a, "main", "ps_5_0")) { g->dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &g->glassAPS); b->Release(); }
    if (ID3DBlob* b = compile(kShader_glass_b, "main", "ps_5_0")) { g->dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &g->glassBPS); b->Release(); }
    if (ID3DBlob* b = compile(kShader_ui_geometry, "main", "ps_5_0")) { g->dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &g->blobPS); b->Release(); }
    auto mkCB = [&](UINT bytes) -> ID3D11Buffer* {
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = bytes; cb.Usage = D3D11_USAGE_DYNAMIC; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER; cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        ID3D11Buffer* buf = nullptr;
        g->dev->CreateBuffer(&cb, nullptr, &buf);
        return buf;
    };
    g->glassCB = mkCB(sizeof(GlassCB));
    g->blobCB = mkCB(sizeof(BlobBatchCB));
    g->blurCB = mkCB(16);
    {
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth = sizeof(QuadVert) * 6; vb.Usage = D3D11_USAGE_DYNAMIC; vb.BindFlags = D3D11_BIND_VERTEX_BUFFER; vb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        g->dev->CreateBuffer(&vb, nullptr, &g->quadVB);
    }
}

static ID3D11PixelShader* bg_ps(Gfx* g, int effect) {
    if (effect < 0 || effect > 15) effect = 8;
    if (g->bgPS[effect]) return g->bgPS[effect];
    if (!g->bgVS) return nullptr;
    char fx[8]; snprintf(fx, sizeof(fx), "%d", effect);
    D3D_SHADER_MACRO macros[2] = { { "FX", fx }, { nullptr, nullptr } };
    ID3DBlob* blob = compile(kShader_background, "main", "ps_5_0", macros);
    if (!blob) return nullptr;
    ID3D11PixelShader* ps = nullptr;
    g->dev->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &ps);
    blob->Release();
    g->bgPS[effect] = ps;
    return ps;
}

static bool make_rtv(Gfx* g) {
    ID3D11Texture2D* back = nullptr;
    HRESULT hr = g->sc->GetBuffer(0, IID_PPV_ARGS(&back));
    if (FAILED(hr) || !back) { g->lastErr = (UINT)hr; return false; }
    hr = g->dev->CreateRenderTargetView(back, nullptr, &g->rtv);
    back->Release();
    g->lastErr = (UINT)hr;
    return SUCCEEDED(hr);
}

void gfx_draw_background(Gfx* g, const float accent[3], int effect, float time, float level, float speed, int w, int h, float mouseX, float mouseY) {
    (void)speed; (void)accent; (void)effect; (void)time; (void)level; (void)w; (void)h; (void)mouseX; (void)mouseY; (void)g;
}

// Draw the background effect into the content texture (fx), scissored to the backdrop rect.
static void render_fx(Gfx* g, App& app, float bgLevel) {
    make_bg_objects(g);
    ID3D11PixelShader* ps = bg_ps(g, app.cfg.effect);
    if (!ps || !g->fxRTV) return;
    ID3D11RenderTargetView* rt = g->fxRTV;
    g->ctx->OMSetRenderTargets(1, &rt, nullptr);
    float clear[4] = { 0, 0, 0, 1 };
    g->ctx->ClearRenderTargetView(g->fxRTV, clear);
    D3D11_VIEWPORT vp{ 0, 0, (float)g->w, (float)g->h, 0, 1 };
    g->ctx->RSSetViewports(1, &vp);
    float rx0 = g->backdrop[0], ry0 = g->backdrop[1], rx1 = g->backdrop[2], ry1 = g->backdrop[3];
    if (rx1 <= rx0 || ry1 <= ry0) { rx0 = 0; ry0 = 0; rx1 = (float)g->w; ry1 = (float)g->h; }
    D3D11_RECT sc{ (LONG)(rx0 - 2), (LONG)(ry0 - 2), (LONG)(rx1 + 2), (LONG)(ry1 + 2) };
    g->ctx->RSSetScissorRects(1, &sc);
    g->ctx->RSSetState(g->rasterSci);
    g->ctx->OMSetDepthStencilState(g->dss, 0);
    float blend[4] = { 0, 0, 0, 0 };
    g->ctx->OMSetBlendState(g->blendOpaque, blend, 0xFFFFFFFF);
    g->ctx->IASetInputLayout(nullptr);
    g->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g->ctx->VSSetShader(g->bgVS, nullptr, 0);
    g->ctx->PSSetShader(ps, nullptr, 0);

    ImGuiIO& io = ImGui::GetIO();
    float mx = io.MousePos.x, my = io.MousePos.y;
    if (mx <= -1e6f || mx > 1e6f) { mx = 0; my = -10000; }
    float cardW = rx1 - rx0, cardH = ry1 - ry0;
    float scale = (cardW > cardH ? cardW : cardH) * 1.20f;
    if (scale < 100.0f) scale = 100.0f;
    BgCB cb{};
    cb.centre[0] = (rx0 + rx1) * 0.5f; cb.centre[1] = (ry0 + ry1) * 0.5f;
    cb.scale = scale;
    cb.time = g->bgTime;
    cb.mouse[0] = mx; cb.mouse[1] = my;
    cb.level = bgLevel * (0.35f + 0.65f * app.cfg.effectLevel / 100.0f) * 1.55f;
    cb.pixel = 1.35f / scale;
    cb.accent[0] = app.cfg.accent[0]; cb.accent[1] = app.cfg.accent[1]; cb.accent[2] = app.cfg.accent[2]; cb.accent[3] = 1.0f;
    cb.ripple[0] = 0; cb.ripple[1] = 0; cb.ripple[2] = 1e6f; cb.ripple[3] = 0;
    D3D11_MAPPED_SUBRESOURCE map{};
    if (SUCCEEDED(g->ctx->Map(g->bgCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        memcpy(map.pData, &cb, sizeof(cb));
        g->ctx->Unmap(g->bgCB, 0);
    }
    ID3D11Buffer* cbs[1] = { g->bgCB };
    g->ctx->VSSetConstantBuffers(0, 1, cbs);
    g->ctx->PSSetConstantBuffers(0, 1, cbs);
    g->ctx->Draw(3, 0);
}

// Quarter-res blur chain of the previous presented frame: blurredPrevious -> soft / sharp.
static void render_blur(Gfx* g) {
    if (!g->blurVS || !g->blurPS || !g->blurCB || !g->prevSRV || !g->samp) return;
    D3D11_VIEWPORT vp{ 0, 0, (float)g->blurW, (float)g->blurH, 0, 1 };
    g->ctx->RSSetViewports(1, &vp);
    g->ctx->RSSetState(g->rasterNoSci);
    g->ctx->OMSetDepthStencilState(g->dss, 0);
    float blend[4] = { 0, 0, 0, 0 };
    g->ctx->OMSetBlendState(g->blendOpaque, blend, 0xFFFFFFFF);
    g->ctx->IASetInputLayout(nullptr);
    g->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    g->ctx->VSSetShader(g->blurVS, nullptr, 0);
    g->ctx->PSSetShader(g->blurPS, nullptr, 0);
    ID3D11Buffer* cbs[1] = { g->blurCB };
    g->ctx->PSSetConstantBuffers(0, 1, cbs);
    ID3D11SamplerState* samplers[1] = { g->samp };
    g->ctx->PSSetSamplers(0, 1, samplers);

    auto pass = [&](int srcIdx, int dstIdx, bool downsample, float sx, float sy) {
        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(g->ctx->Map(g->blurCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            float st[4] = { sx, sy, 0, 0 };
            memcpy(map.pData, st, 16);
            g->ctx->Unmap(g->blurCB, 0);
        }
        ID3D11RenderTargetView* rt = g->blurRTV[dstIdx];
        g->ctx->OMSetRenderTargets(1, &rt, nullptr);
        ID3D11ShaderResourceView* srv = downsample ? g->prevSRV : g->blurSRV[srcIdx];
        g->ctx->PSSetShaderResources(0, 1, &srv);
        g->ctx->Draw(4, 0);
        ID3D11ShaderResourceView* nullSrv = nullptr;
        g->ctx->PSSetShaderResources(0, 1, &nullSrv);
    };
    pass(-1, 0, true, 0.0f, 0.0f);                         // downsample previous frame into A
    // 8 separable gaussian passes: H/V alternating, ping-pong A<->B; last pass ends in A.
    float hx = 1.0f / (float)g->blurW, hy = 1.0f / (float)g->blurH;
    int src = 0;
    for (int i = 0; i < 8; ++i) {
        int dst = 1 - src;
        if ((i & 1) == 0) pass(src, dst, false, hx * 1.4f, 0.0f);
        else pass(src, dst, false, 0.0f, hy * 1.4f);
        src = dst;
    }
    // now soft = A (final), sharp = B (second to last). src == 0 after 8 passes.
    if (src != 0) {
        // keep the contract: soft in slot 0, sharp in slot 1
        ID3D11Texture2D* tt = g->blurTex[0]; g->blurTex[0] = g->blurTex[1]; g->blurTex[1] = tt;
        ID3D11RenderTargetView* tr = g->blurRTV[0]; g->blurRTV[0] = g->blurRTV[1]; g->blurRTV[1] = tr;
        ID3D11ShaderResourceView* ts = g->blurSRV[0]; g->blurSRV[0] = g->blurSRV[1]; g->blurSRV[1] = ts;
    }
}

static void draw_quad(Gfx* g, float x0, float y0, float x1, float y1, float alpha) {
    float W = (float)g->w, H = (float)g->h;
    float cx0 = x0 / W * 2.0f - 1.0f, cx1 = x1 / W * 2.0f - 1.0f;
    float cy0 = 1.0f - y0 / H * 2.0f, cy1 = 1.0f - y1 / H * 2.0f;
    QuadVert v[6] = {
        { { cx0, cy0, 0, 1 }, { 1, 1, 1, alpha }, { 0, 0 } },
        { { cx1, cy0, 0, 1 }, { 1, 1, 1, alpha }, { 1, 0 } },
        { { cx1, cy1, 0, 1 }, { 1, 1, 1, alpha }, { 1, 1 } },
        { { cx0, cy0, 0, 1 }, { 1, 1, 1, alpha }, { 0, 0 } },
        { { cx1, cy1, 0, 1 }, { 1, 1, 1, alpha }, { 1, 1 } },
        { { cx0, cy1, 0, 1 }, { 1, 1, 1, alpha }, { 0, 1 } },
    };
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(g->ctx->Map(g->quadVB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) return;
    memcpy(map.pData, v, sizeof(v));
    g->ctx->Unmap(g->quadVB, 0);
    UINT stride = sizeof(QuadVert), offset = 0;
    ID3D11Buffer* vb = g->quadVB;
    g->ctx->IASetInputLayout(g->quadIL);
    g->ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    g->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g->ctx->VSSetShader(g->quadVS, nullptr, 0);
    g->ctx->Draw(6, 0);
}

static void run_quad_cmd(const ImDrawList*, const ImDrawCmd* c) {
    Gfx* g = g_active;
    if (!g) return;
    QuadCmd* q = (QuadCmd*)c->UserCallbackData;
    if (!q) return;
    D3D11_VIEWPORT vp{ 0, 0, (float)g->w, (float)g->h, 0, 1 };
    g->ctx->RSSetViewports(1, &vp);
    D3D11_RECT sc{ (LONG)q->clip[0], (LONG)q->clip[1], (LONG)q->clip[2], (LONG)q->clip[3] };
    g->ctx->RSSetScissorRects(1, &sc);
    g->ctx->RSSetState(g->rasterSci);
    g->ctx->OMSetDepthStencilState(g->dss, 0);
    float blend[4] = { 0, 0, 0, 0 };
    g->ctx->OMSetBlendState(g->blendAlpha, blend, 0xFFFFFFFF);
    ID3D11SamplerState* samplers[1] = { g->samp };
    g->ctx->PSSetSamplers(1, 1, samplers);
    g->ctx->PSSetSamplers(0, 1, samplers);

    if (q->kind == 0 && q->index >= 0 && q->index < (int)g->glassQ.size()) {
        GlassCB* gc = &g->glassQ[q->index];
        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(g->ctx->Map(g->glassCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            memcpy(map.pData, gc, sizeof(GlassCB));
            g->ctx->Unmap(g->glassCB, 0);
        }
        ID3D11Buffer* cbs[1] = { g->glassCB };
        g->ctx->PSSetConstantBuffers(0, 1, cbs);
        g->ctx->PSSetShader(gc->height > 0.5f ? g->glassBPS : g->glassAPS, nullptr, 0);
        ID3D11ShaderResourceView* srvs[3] = { g->blurSRV[0], g->blurSRV[1], g->fxSRV };
        g->ctx->PSSetShaderResources(1, 3, srvs);
        draw_quad(g, q->rect[0], q->rect[1], q->rect[2], q->rect[3], 1.0f);
        ID3D11ShaderResourceView* nulls[3] = { nullptr, nullptr, nullptr };
        g->ctx->PSSetShaderResources(1, 3, nulls);
    } else if (q->kind == 1 && q->index >= 0 && q->index < (int)g->blobQ.size()) {
        BlobBatchCB* bc = &g->blobQ[q->index];
        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(g->ctx->Map(g->blobCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            memcpy(map.pData, bc, sizeof(BlobBatchCB));
            g->ctx->Unmap(g->blobCB, 0);
        }
        ID3D11Buffer* cbs[1] = { g->blobCB };
        g->ctx->PSSetConstantBuffers(0, 1, cbs);
        g->ctx->PSSetShader(g->blobPS, nullptr, 0);
        draw_quad(g, q->rect[0], q->rect[1], q->rect[2], q->rect[3], 1.0f);
    }
    // The draw list places the backend's ResetRenderState marker right after this callback,
    // so the ImGui pipeline (shaders, buffers, blend, scissor) is restored before its next triangle.
}

// ---------------------------------------------------------------- UI draw-list API
void ui_glass(ImDrawList* dl, float x0, float y0, float x1, float y1, const UiGlassCfg& c) {
    Gfx* g = g_active;
    if (!g || !g->extraOk || !dl) return;
    float clip[4] = { 0, 0, (float)g->w, (float)g->h };
    if (dl->GetClipRectMin().x > -1e6f) {
        clip[0] = dl->GetClipRectMin().x; clip[1] = dl->GetClipRectMin().y;
        clip[2] = dl->GetClipRectMax().x; clip[3] = dl->GetClipRectMax().y;
    }
    auto push = [&](const GlassCB& gc, float rx0, float ry0, float rx1, float ry1, float alpha, const float cl[4]) {
        int idx = (int)g->glassQ.size();
        g->glassQ.push_back(gc);
        QuadCmd q; q.kind = 0; q.index = idx;
        q.rect[0] = rx0; q.rect[1] = ry0; q.rect[2] = rx1; q.rect[3] = ry1;
        q.clip[0] = cl[0]; q.clip[1] = cl[1]; q.clip[2] = cl[2]; q.clip[3] = cl[3];
        q.alpha = alpha;
        g->cmdQ.push_back(q);
        dl->AddCallback(run_quad_cmd, &g->cmdQ.back());
        dl->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
    };
    float w = x1 - x0, h = y1 - y0;
    if (c.shadows > 0) {
        float m = 30.0f;
        GlassCB sc{};
        sc.size[0] = w + m * 2; sc.size[1] = h + m * 2;
        sc.radius = c.radius + m * 0.55f;
        sc.height = c.shadowY;
        sc.screen[0] = (float)g->w; sc.screen[1] = (float)g->h;
        sc.light[0] = -1e5f; sc.light[1] = -1e5f;
        sc.accent[0] = colr(c.accent); sc.accent[1] = colg(c.accent); sc.accent[2] = colb(c.accent); sc.accent[3] = 1.0f;
        sc.frost = c.shadowFrost;
        sc.lift = c.shadowLift;
        sc.glow = c.shadowGlow;
        sc.pad0 = 2.0f;
        push(sc, x0 - m, y0 - m, x1 + m, y1 + m, c.shadowAlpha, clip);
    }
    if (c.alpha > 0.001f) {
        GlassCB gc{};
        gc.size[0] = w; gc.size[1] = h;
        gc.radius = c.radius;
        gc.height = c.height;
        gc.screen[0] = (float)g->w; gc.screen[1] = (float)g->h;
        ImGuiIO& io = ImGui::GetIO();
        gc.light[0] = io.MousePos.x; gc.light[1] = io.MousePos.y;
        gc.tint[0] = colr(c.tint); gc.tint[1] = colg(c.tint); gc.tint[2] = colb(c.tint); gc.tint[3] = cola(c.tint);
        gc.accent[0] = colr(c.accent); gc.accent[1] = colg(c.accent); gc.accent[2] = colb(c.accent); gc.accent[3] = 1.0f;
        gc.frost = c.frost; gc.lift = c.lift; gc.glow = c.glow; gc.dim = c.dim;
        gc.hasBack = (c.hasBack && g->backdropReady) ? 1.0f : 0.0f;
        if (gc.height <= 0.5f) { gc.lift = c.lightLevel; gc.hasBack = 1.0f; }
        push(gc, x0, y0, x1, y1, c.alpha, clip);
    }
}

namespace {
struct PendingBlobs {
    BlobBatchCB cb{};
    bool active = false;
    ImVec2 min{ 0, 0 }, max{ 0, 0 };
};
PendingBlobs g_pending;
}

void ui_blobs_style(ImDrawList* dl, int style, int effect, ImU32 base, float flow, float glow, float opacity, float hullRound) {
    if (g_pending.active && dl) ui_blobs_flush(dl);
    memset(&g_pending.cb, 0, sizeof(BlobBatchCB));
    g_pending.cb.style = (float)style;
    g_pending.cb.effect = (float)effect;
    g_pending.cb.unit = 1.0f;
    g_pending.cb.opacity = opacity;
    g_pending.cb.flow = flow;
    g_pending.cb.glow = glow;
    g_pending.cb.hullRound = hullRound;
    g_pending.cb.base[0] = colr(base); g_pending.cb.base[1] = colg(base); g_pending.cb.base[2] = colb(base); g_pending.cb.base[3] = 1.0f;
    g_pending.active = true;
}

void ui_blob(const UiBlobDef& b) {
    if (!g_pending.active) return;
    if (g_pending.cb.count >= 64.0f) return;
    BlobCB& o = g_pending.cb.blob[(int)g_pending.cb.count++];
    o.at[0] = b.at.x; o.at[1] = b.at.y;
    o.size[0] = b.size.x; o.size[1] = b.size.y;
    o.press = b.press; o.fill = b.fill; o.round = b.round; o.ink = b.ink;
    o.from[0] = b.from.x; o.from[1] = b.from.y;
    o.age = b.age; o.power = b.power;
    o.tone[0] = colr(b.tone); o.tone[1] = colg(b.tone); o.tone[2] = colb(b.tone);
    o.cut = b.cut;
}

void ui_blobs_flush(ImDrawList* dl) {
    Gfx* g = g_active;
    if (!g || !dl || !g_pending.active) return;
    g_pending.active = false;
    if (g_pending.cb.count < 1.0f) return;
    float pad = 4.0f + g_pending.cb.glow * 34.0f + g_pending.cb.flow;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < (int)g_pending.cb.count; ++i) {
        const BlobCB& b = g_pending.cb.blob[i];
        float e = pad + (b.ink > 0.5f ? 8.0f : 0.0f) + b.press * 3.0f;
        if (b.at[0] - b.size[0] - e < x0) x0 = b.at[0] - b.size[0] - e;
        if (b.at[1] - b.size[1] - e < y0) y0 = b.at[1] - b.size[1] - e;
        if (b.at[0] + b.size[0] + e > x1) x1 = b.at[0] + b.size[0] + e;
        if (b.at[1] + b.size[1] + e > y1) y1 = b.at[1] + b.size[1] + e;
    }
    g_pending.cb.area[0] = x0; g_pending.cb.area[1] = y0; g_pending.cb.area[2] = x1 - x0; g_pending.cb.area[3] = y1 - y0;
    QuadCmd q; q.kind = 1; q.index = (int)g->blobQ.size();
    q.rect[0] = x0; q.rect[1] = y0; q.rect[2] = x1; q.rect[3] = y1;
    q.clip[0] = 0; q.clip[1] = 0; q.clip[2] = (float)g->w; q.clip[3] = (float)g->h;
    if (dl->GetClipRectMin().x > -1e6f) {
        q.clip[0] = dl->GetClipRectMin().x; q.clip[1] = dl->GetClipRectMin().y;
        q.clip[2] = dl->GetClipRectMax().x; q.clip[3] = dl->GetClipRectMax().y;
    }
    g->blobQ.push_back(g_pending.cb);
    g->cmdQ.push_back(q);
    dl->AddCallback(run_quad_cmd, &g->cmdQ.back());
    dl->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
}

// ---------------------------------------------------------------- lifecycle
bool gfx_init(Gfx*& out, HWND hwnd, int w, int h, bool headless, std::string* err) {
    out = nullptr;
    Gfx* g = new Gfx();
    g->w = w; g->h = h; g->offscreen = headless;
    if (!make_device(g, false) && !make_device(g, true)) {
        if (err) *err = "Could not start Direct3D 11.";
        delete g; return false;
    }
    make_states(g);
    make_extra_objects(g);

    if (headless) {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(g->dev->CreateTexture2D(&td, nullptr, &g->offTex))) { if (err) *err = "Could not create the offscreen target."; delete g; return false; }
        g->dev->CreateRenderTargetView(g->offTex, nullptr, &g->rtv);
        D3D11_TEXTURE2D_DESC sd = td; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        g->dev->CreateTexture2D(&sd, nullptr, &g->staging);
        make_targets(g, w, h);
        ImGui::CreateContext();
        ImGui_ImplDX11_Init(g->dev, g->ctx);
        g->platform = false;
        g_active = g;
        out = g;
        return true;
    }

    IDXGIDevice* dxgiDev = nullptr;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory2* factory = nullptr;
    if (SUCCEEDED(g->dev->QueryInterface(IID_PPV_ARGS(&dxgiDev)))) {
        if (SUCCEEDED(dxgiDev->GetAdapter(&adapter))) adapter->GetParent(IID_PPV_ARGS(&factory));
    }
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = w; sd.Height = h; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.Scaling = DXGI_SCALING_STRETCH;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

    if (factory && SUCCEEDED(factory->CreateSwapChainForComposition(g->dev, &sd, nullptr, &g->sc))) {
        if (dxgiDev && SUCCEEDED(DCompositionCreateDevice(dxgiDev, IID_PPV_ARGS(&g->dcomp)))) {
            if (SUCCEEDED(g->dcomp->CreateTargetForHwnd(hwnd, TRUE, &g->target)) &&
                SUCCEEDED(g->dcomp->CreateVisual(&g->visual)) &&
                SUCCEEDED(g->visual->SetContent(g->sc)) &&
                SUCCEEDED(g->target->SetRoot(g->visual)) &&
                SUCCEEDED(g->dcomp->Commit())) {
                g->composed = true;
            }
        }
        if (!g->composed && g->sc) { g->sc->Release(); g->sc = nullptr; }
    }
    if (!g->sc && factory) {
        DXGI_SWAP_CHAIN_DESC1 hd = sd;
        hd.AlphaMode = DXGI_ALPHA_MODE_IGNORE; hd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        factory->CreateSwapChainForHwnd(g->dev, hwnd, &hd, nullptr, nullptr, &g->sc);
    }
    if (factory) factory->Release();
    if (adapter) adapter->Release();
    if (dxgiDev) dxgiDev->Release();
    if (!g->sc) { if (err) *err = "Could not create the swap chain."; delete g; return false; }
    if (!make_rtv(g)) { if (err) *err = "Could not create the render target."; delete g; return false; }
    make_targets(g, w, h);

    ImGui::CreateContext();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g->dev, g->ctx);
    g->platform = true;
    g_active = g;
    out = g;
    return true;
}

Gfx* gfx_create_offscreen(int w, int h) {
    Gfx* g = nullptr;
    std::string err;
    if (!gfx_init(g, nullptr, w, h, true, &err)) return nullptr;
    return g;
}

void gfx_destroy_offscreen(Gfx* g) { gfx_shutdown(g); }

void gfx_shutdown(Gfx* g) {
    if (!g) return;
    if (g_active == g) g_active = nullptr;
    release_targets(g);
    if (ImGui::GetCurrentContext()) {
        ImGui_ImplDX11_Shutdown();
        if (g->platform) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
    rel(g->rtv); rel(g->offTex); rel(g->staging); rel(g->sc); rel(g->visual); rel(g->target); rel(g->dcomp);
    rel(g->bgVS); for (auto*& p : g->bgPS) rel(p); rel(g->bgCB);
    rel(g->blurVS); rel(g->blurPS); rel(g->blurCB);
    rel(g->quadVS); rel(g->quadIL); rel(g->glassAPS); rel(g->glassBPS); rel(g->blobPS);
    rel(g->glassCB); rel(g->blobCB); rel(g->quadVB); rel(g->samp);
    rel(g->rasterSci); rel(g->rasterNoSci); rel(g->blendAlpha); rel(g->blendOpaque); rel(g->raster); rel(g->dss);
    if (g->ctx) g->ctx->Release();
    if (g->dev) g->dev->Release();
    delete g;
}

void gfx_resize(Gfx* g, int w, int h) {
    if (!g || w <= 0 || h <= 0) return;
    if (g->w == w && g->h == h) return;
    g->w = w; g->h = h;
    if (g->offscreen) { make_targets(g, w, h); return; }
    if (g->rtv) { g->rtv->Release(); g->rtv = nullptr; }
    if (g->sc) {
        g->sc->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
        make_rtv(g);
    }
    make_targets(g, w, h);
}

bool gfx_composed(Gfx* g) { return g && g->composed; }
void gfx_set_ui_scale(Gfx* g, float s) { if (g) g->uiScale = s; }

void gfx_ui_frame_begin(Gfx* g, int w, int h) {
    if (!g) return;
    if (g->platform) ImGui_ImplWin32_NewFrame();
    else {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2((float)w, (float)h);
        io.DeltaTime = 1.0f / 60.0f;
        io.MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
    }
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
}

void gfx_frame(Gfx* g, App& app, bool drawBackground, float bgLevel) {
    if (!g || !g->ctx || !g->rtv) return;
    if (g->w != g->fxW || g->h != g->fxH) make_targets(g, g->w, g->h);

    g->frameNo++;

    double now = engine_now_ms();
    float dt = g->lastT > 0 ? (float)((now - g->lastT) / 1000.0) : 0.016f;
    g->lastT = now;
    if (dt > 0.1f) dt = 0.1f;
    float speed = app.cfg.reducedMotion ? 0.0f : app.cfg.effectSpeed / 100.0f;
    g->bgTime += dt * speed * 0.9f;

    if (drawBackground) render_fx(g, app, bgLevel);
    render_blur(g);

    // main pass into the swap chain / offscreen target
    ID3D11RenderTargetView* rt = g->rtv;
    g->ctx->OMSetRenderTargets(1, &rt, nullptr);
    float clear[4];
    if (g->offscreen) { clear[0] = 0.070f; clear[1] = 0.062f; clear[2] = 0.115f; clear[3] = 1.0f; }
    else { clear[0] = 0.0f; clear[1] = 0.0f; clear[2] = 0.0f; clear[3] = 0.0f; }
    g->ctx->ClearRenderTargetView(g->rtv, clear);
    D3D11_VIEWPORT vp{ 0, 0, (float)g->w, (float)g->h, 0, 1 };
    g->ctx->RSSetViewports(1, &vp);

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    // The glass / blob callbacks of this frame ran during RenderDrawData; the queues can be reused next frame.
    g->glassQ.clear(); g->blobQ.clear(); g->cmdQ.clear();
    g_pending.active = false;
    ++g_uiFrameSeq;

    // Keep this frame as the blur source for the next frame (soft / sharp backdrop of the glass).
    if (g->prevTex && g->frameNo > 1) {
        if (g->offscreen) g->ctx->CopyResource(g->prevTex, g->offTex);
        else if (g->sc) {
            ID3D11Texture2D* back = nullptr;
            if (SUCCEEDED(g->sc->GetBuffer(0, IID_PPV_ARGS(&back))) && back) {
                g->ctx->CopyResource(g->prevTex, back);
                back->Release();
            }
        }
    }
}

void gfx_present(Gfx* g) {
    if (!g || !g->sc) return;
    g->sc->Present(1, 0);
}

bool gfx_capture(Gfx* g, const std::wstring& pngPath) {
    if (!g || !g->offscreen || !g->staging || !g->offTex) return false;
    g->ctx->CopyResource(g->staging, g->offTex);
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(g->ctx->Map(g->staging, 0, D3D11_MAP_READ, 0, &map))) return false;
    int w = g->w, h = g->h;
    bool ok = false;
    IWICImagingFactory* fac = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac)))) {
        IWICStream* stream = nullptr;
        IWICBitmapEncoder* enc = nullptr;
        IWICBitmapFrameEncode* frame = nullptr;
        if (SUCCEEDED(fac->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromFilename(pngPath.c_str(), GENERIC_WRITE)) &&
            SUCCEEDED(fac->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
            SUCCEEDED(enc->Initialize(stream, WICBitmapEncoderNoCache)) &&
            SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) &&
            SUCCEEDED(frame->Initialize(nullptr)) &&
            SUCCEEDED(frame->SetSize((UINT)w, (UINT)h))) {
            WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
            frame->SetPixelFormat(&pf);
            if (SUCCEEDED(frame->WritePixels((UINT)h, map.RowPitch, map.RowPitch * (UINT)h, (BYTE*)map.pData)) &&
                SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit())) ok = true;
        }
        if (frame) frame->Release();
        if (enc) enc->Release();
        if (stream) stream->Release();
        fac->Release();
    }
    g->ctx->Unmap(g->staging, 0);
    return ok;
}
