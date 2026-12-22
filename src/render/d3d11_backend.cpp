// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/d3d11_backend.cpp
// Purpose:     Native Windows x64 & ARM64 Direct3D 11 4-pass instanced backend
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/render/d3d11_backend.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <cstring>
#include <vector>
#endif

namespace uyawa::render {

#ifdef _WIN32
using Microsoft::WRL::ComPtr;

namespace {

struct FrameConstantsGpu {
    float m_viewport_w{0.0F};
    float m_viewport_h{0.0F};
    float m_pad0{0.0F};
    float m_pad1{0.0F};
};

struct RectInstanceD3d {
    float m_x, m_y, m_w, m_h;
    float m_radius;
    float m_r, m_g, m_b, m_a;
};

struct GlyphInstanceD3d {
    float m_x, m_y, m_w, m_h;
    float m_u0, m_v0, m_u1, m_v1;
    float m_r, m_g, m_b, m_a;
};

constexpr const char *D3D_RECT_HLSL = R"hlsl(
cbuffer FrameConstants : register(b0) { float2 u_viewport; float2 u_pad; };
struct VsIn {
    uint vertex_id : SV_VertexID;
    float4 rect : INSTANCE_RECT;
    float radius : INSTANCE_RADIUS;
    float4 color : INSTANCE_COLOR;
};
struct PsIn {
    float4 pos : SV_Position;
    float2 local_pos : TEXCOORD0;
    float2 size : TEXCOORD1;
    float radius : TEXCOORD2;
    float4 color : COLOR0;
};
PsIn vs_main(VsIn input) {
    float2 corner = float2(float(input.vertex_id & 1U), float((input.vertex_id >> 1U) & 1U));
    float2 px = input.rect.xy + corner * input.rect.zw;
    float2 ndc = (px / u_viewport) * 2.0F - 1.0F;
    PsIn o;
    o.pos = float4(ndc.x, -ndc.y, 0.0F, 1.0F);
    o.local_pos = corner * input.rect.zw;
    o.size = input.rect.zw;
    o.radius = input.radius;
    o.color = input.color;
    return o;
}
float4 ps_main(PsIn input) : SV_Target {
    float alpha = input.color.a;
    if (input.radius > 0.0F) {
        float2 hs = input.size * 0.5F;
        float2 p = abs(input.local_pos - hs) - (hs - float2(input.radius, input.radius));
        float dist = length(max(p, 0.0F)) + min(max(p.x, p.y), 0.0F) - input.radius;
        alpha *= 1.0F - smoothstep(-0.5F, 0.5F, dist);
    }
    return float4(input.color.rgb, alpha);
})hlsl";

constexpr const char *D3D_GLYPH_R8_HLSL = R"hlsl(
cbuffer FrameConstants : register(b0) { float2 u_viewport; float2 u_pad; };
Texture2D<float> u_atlas : register(t0);
SamplerState u_sampler : register(s0);
struct VsIn {
    uint vertex_id : SV_VertexID;
    float4 dst_rect : INSTANCE_RECT;
    float4 src_uv : INSTANCE_UV;
    float4 color : INSTANCE_COLOR;
};
struct PsIn { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 color : COLOR0; };
PsIn vs_main(VsIn input) {
    float2 corner = float2(float(input.vertex_id & 1U), float((input.vertex_id >> 1U) & 1U));
    float2 px = input.dst_rect.xy + corner * input.dst_rect.zw;
    float2 ndc = (px / u_viewport) * 2.0F - 1.0F;
    PsIn o;
    o.pos = float4(ndc.x, -ndc.y, 0.0F, 1.0F);
    o.uv = lerp(input.src_uv.xy, input.src_uv.zw, corner);
    o.color = input.color;
    return o;
}
float4 ps_main(PsIn input) : SV_Target {
    float cov = u_atlas.Sample(u_sampler, input.uv);
    float gamma_cov = pow(cov, 1.0F / 1.8F);
    return float4(input.color.rgb, input.color.a * gamma_cov);
})hlsl";

[[nodiscard]] bool compile_hlsl(const char *src, const char *entry, const char *target,
                                ComPtr<ID3DBlob> &out_blob) noexcept {
    ComPtr<ID3DBlob> errors;
    return SUCCEEDED(D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr, entry, target,
                                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &out_blob, &errors));
}

}  // namespace

struct D3D11Backend::Impl {
    ViewportSize m_viewport{};
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_ctx;
    ComPtr<IDXGISwapChain1> m_swapchain;
    ComPtr<ID3D11RenderTargetView> m_rtv;
    ComPtr<ID3D11BlendState> m_blend_state;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11Buffer> m_cbuffer;
    ComPtr<ID3D11Buffer> m_instance_vb;
    std::size_t m_instance_vb_bytes{0};
    ComPtr<ID3D11VertexShader> m_rect_vs;
    ComPtr<ID3D11PixelShader> m_rect_ps;
    ComPtr<ID3D11InputLayout> m_rect_layout;
    ComPtr<ID3D11VertexShader> m_glyph_vs;
    ComPtr<ID3D11PixelShader> m_glyph_r8_ps;
    ComPtr<ID3D11InputLayout> m_glyph_layout;
    ComPtr<ID3D11Texture2D> m_atlas_r8_tex;
    ComPtr<ID3D11ShaderResourceView> m_atlas_r8_srv;
    std::uint16_t m_r8_dim{0};
    std::uint32_t m_last_draw_calls{0};
    std::vector<RectInstanceD3d> m_rect_scratch;
    std::vector<GlyphInstanceD3d> m_glyph_scratch;

    bool RebuildRtv() noexcept {
        m_rtv.Reset();
        ComPtr<ID3D11Texture2D> backbuffer;
        if (FAILED(m_swapchain->GetBuffer(0, IID_PPV_ARGS(&backbuffer)))) {
            return false;
        }
        return SUCCEEDED(m_device->CreateRenderTargetView(backbuffer.Get(), nullptr, &m_rtv));
    }

    bool UploadInstances(const void *data, std::size_t bytes) noexcept {
        if (bytes > m_instance_vb_bytes) {
            m_instance_vb.Reset();
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = static_cast<UINT>(bytes * 2U);
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(m_device->CreateBuffer(&desc, nullptr, &m_instance_vb))) {
                return false;
            }
            m_instance_vb_bytes = desc.ByteWidth;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(m_ctx->Map(m_instance_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            return false;
        }
        std::memcpy(mapped.pData, data, bytes);
        m_ctx->Unmap(m_instance_vb.Get(), 0);
        return true;
    }
};

D3D11Backend::D3D11Backend() : m_impl(std::make_unique<Impl>()) {}
D3D11Backend::~D3D11Backend() = default;
D3D11Backend::D3D11Backend(D3D11Backend &&) noexcept = default;
D3D11Backend &D3D11Backend::operator=(D3D11Backend &&) noexcept = default;

auto D3D11Backend::CreateForWindow(void *native_hwnd, ViewportSize initial_size)
    -> std::expected<std::unique_ptr<D3D11Backend>, RenderError> {
    if (native_hwnd == nullptr || initial_size.m_width == 0U || initial_size.m_height == 0U) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    auto backend = std::make_unique<D3D11Backend>();
    auto &impl = *backend->m_impl;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL created_level{};
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 2, D3D11_SDK_VERSION,
                                 &impl.m_device, &created_level, &impl.m_ctx))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    ComPtr<IDXGIDevice> dxgi_device;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(impl.m_device.As(&dxgi_device)) || FAILED(dxgi_device->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    DXGI_SWAP_CHAIN_DESC1 sc_desc{};
    sc_desc.Width = initial_size.m_width;
    sc_desc.Height = initial_size.m_height;
    sc_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sc_desc.SampleDesc = {1U, 0U};
    sc_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sc_desc.BufferCount = 2U;
    sc_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    if (FAILED(factory->CreateSwapChainForHwnd(impl.m_device.Get(), static_cast<HWND>(native_hwnd),
                                               &sc_desc, nullptr, nullptr, &impl.m_swapchain))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    impl.m_viewport = initial_size;
    if (!impl.RebuildRtv()) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    // Compile HLSL SM 5.0 shaders
    ComPtr<ID3DBlob> rect_vs_blob, rect_ps_blob, glyph_vs_blob, glyph_ps_blob;
    if (!compile_hlsl(D3D_RECT_HLSL, "vs_main", "vs_5_0", rect_vs_blob) ||
        !compile_hlsl(D3D_RECT_HLSL, "ps_main", "ps_5_0", rect_ps_blob) ||
        !compile_hlsl(D3D_GLYPH_R8_HLSL, "vs_main", "vs_5_0", glyph_vs_blob) ||
        !compile_hlsl(D3D_GLYPH_R8_HLSL, "ps_main", "ps_5_0", glyph_ps_blob)) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    if (FAILED(impl.m_device->CreateVertexShader(rect_vs_blob->GetBufferPointer(),
                                                 rect_vs_blob->GetBufferSize(), nullptr,
                                                 &impl.m_rect_vs)) ||
        FAILED(impl.m_device->CreatePixelShader(rect_ps_blob->GetBufferPointer(),
                                                rect_ps_blob->GetBufferSize(), nullptr,
                                                &impl.m_rect_ps)) ||
        FAILED(impl.m_device->CreateVertexShader(glyph_vs_blob->GetBufferPointer(),
                                                 glyph_vs_blob->GetBufferSize(), nullptr,
                                                 &impl.m_glyph_vs)) ||
        FAILED(impl.m_device->CreatePixelShader(glyph_ps_blob->GetBufferPointer(),
                                                glyph_ps_blob->GetBufferSize(), nullptr,
                                                &impl.m_glyph_r8_ps))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    const D3D11_INPUT_ELEMENT_DESC rect_elems[] = {
        {"INSTANCE_RECT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA,
         1},
        {"INSTANCE_RADIUS", 0, DXGI_FORMAT_R32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"INSTANCE_COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_INSTANCE_DATA,
         1},
    };
    const D3D11_INPUT_ELEMENT_DESC glyph_elems[] = {
        {"INSTANCE_RECT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA,
         1},
        {"INSTANCE_UV", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"INSTANCE_COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_INSTANCE_DATA,
         1},
    };
    if (FAILED(impl.m_device->CreateInputLayout(rect_elems, 3, rect_vs_blob->GetBufferPointer(),
                                                rect_vs_blob->GetBufferSize(),
                                                &impl.m_rect_layout)) ||
        FAILED(impl.m_device->CreateInputLayout(glyph_elems, 3, glyph_vs_blob->GetBufferPointer(),
                                                glyph_vs_blob->GetBufferSize(),
                                                &impl.m_glyph_layout))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    D3D11_BUFFER_DESC cb_desc{};
    cb_desc.ByteWidth = sizeof(FrameConstantsGpu);
    cb_desc.Usage = D3D11_USAGE_DEFAULT;
    cb_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(impl.m_device->CreateBuffer(&cb_desc, nullptr, &impl.m_cbuffer))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(impl.m_device->CreateBlendState(&blend, &impl.m_blend_state))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(impl.m_device->CreateSamplerState(&samp, &impl.m_sampler))) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    return backend;
}

void D3D11Backend::BeginFrame(ViewportSize viewport) {
    auto &impl = *m_impl;
    impl.m_last_draw_calls = 0U;
    if (viewport.m_width != impl.m_viewport.m_width ||
        viewport.m_height != impl.m_viewport.m_height) {
        impl.m_viewport = viewport;
        impl.m_rtv.Reset();
        (void)impl.m_swapchain->ResizeBuffers(0, viewport.m_width, viewport.m_height,
                                              DXGI_FORMAT_UNKNOWN, 0);
        (void)impl.RebuildRtv();
    }
    D3D11_VIEWPORT vp{
        0.0F, 0.0F, static_cast<float>(viewport.m_width), static_cast<float>(viewport.m_height),
        0.0F, 1.0F};
    impl.m_ctx->RSSetViewports(1, &vp);
    ID3D11RenderTargetView *rtv = impl.m_rtv.Get();
    impl.m_ctx->OMSetRenderTargets(1, &rtv, nullptr);
    const float blend_factor[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    impl.m_ctx->OMSetBlendState(impl.m_blend_state.Get(), blend_factor, 0xFFFFFFFFU);
    impl.m_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
}

void D3D11Backend::SyncAtlas(GlyphAtlas &atlas) {
    auto &impl = *m_impl;
    if (!impl.m_atlas_r8_tex || impl.m_r8_dim != atlas.WidthR8()) {
        impl.m_atlas_r8_tex.Reset();
        impl.m_atlas_r8_srv.Reset();
        impl.m_r8_dim = atlas.WidthR8();
        D3D11_TEXTURE2D_DESC td{};
        td.Width = impl.m_r8_dim;
        td.Height = impl.m_r8_dim;
        td.MipLevels = 1U;
        td.ArraySize = 1U;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.SampleDesc = {1U, 0U};
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{atlas.PixelsR8().data(), impl.m_r8_dim, 0U};
        if (SUCCEEDED(impl.m_device->CreateTexture2D(&td, &init, &impl.m_atlas_r8_tex))) {
            (void)impl.m_device->CreateShaderResourceView(impl.m_atlas_r8_tex.Get(), nullptr,
                                                          &impl.m_atlas_r8_srv);
        }
        atlas.ClearDirtyR8();
    } else if (const auto dirty = atlas.DirtyStripR8(); dirty.m_dirty) {
        D3D11_BOX box{0U, dirty.m_y_min, 0U, atlas.WidthR8(), dirty.m_y_max, 1U};
        const auto *src =
            atlas.PixelsR8().data() + (static_cast<std::size_t>(dirty.m_y_min) * atlas.WidthR8());
        impl.m_ctx->UpdateSubresource(impl.m_atlas_r8_tex.Get(), 0U, &box, src, atlas.WidthR8(),
                                      0U);
        atlas.ClearDirtyR8();
    }
}

void D3D11Backend::SubmitCommands(const FrameCommandList &commands, const GlyphAtlas &atlas) {
    auto &impl = *m_impl;
    const float clear_rgba[4] = {
        static_cast<float>(commands.m_clear_color.m_r) / 255.0F,
        static_cast<float>(commands.m_clear_color.m_g) / 255.0F,
        static_cast<float>(commands.m_clear_color.m_b) / 255.0F,
        static_cast<float>(commands.m_clear_color.m_a) / 255.0F,
    };
    impl.m_ctx->ClearRenderTargetView(impl.m_rtv.Get(), clear_rgba);

    FrameConstantsGpu cb{static_cast<float>(impl.m_viewport.m_width),
                         static_cast<float>(impl.m_viewport.m_height), 0.0F, 0.0F};
    impl.m_ctx->UpdateSubresource(impl.m_cbuffer.Get(), 0U, nullptr, &cb, 0U, 0U);
    ID3D11Buffer *cbuf = impl.m_cbuffer.Get();
    impl.m_ctx->VSSetConstantBuffers(0U, 1U, &cbuf);

    if (!commands.m_rects.empty()) {
        impl.m_rect_scratch.clear();
        impl.m_rect_scratch.reserve(commands.m_rects.size());
        for (const auto &r : commands.m_rects) {
            impl.m_rect_scratch.push_back(
                RectInstanceD3d{r.m_x, r.m_y, r.m_width, r.m_height, r.m_corner_radius,
                                static_cast<float>(r.m_color.m_r) / 255.0F,
                                static_cast<float>(r.m_color.m_g) / 255.0F,
                                static_cast<float>(r.m_color.m_b) / 255.0F,
                                static_cast<float>(r.m_color.m_a) / 255.0F});
        }
        if (impl.UploadInstances(impl.m_rect_scratch.data(),
                                 impl.m_rect_scratch.size() * sizeof(RectInstanceD3d))) {
            const UINT stride = sizeof(RectInstanceD3d);
            const UINT offset = 0U;
            ID3D11Buffer *vb = impl.m_instance_vb.Get();
            impl.m_ctx->IASetInputLayout(impl.m_rect_layout.Get());
            impl.m_ctx->IASetVertexBuffers(0U, 1U, &vb, &stride, &offset);
            impl.m_ctx->VSSetShader(impl.m_rect_vs.Get(), nullptr, 0U);
            impl.m_ctx->PSSetShader(impl.m_rect_ps.Get(), nullptr, 0U);
            impl.m_ctx->DrawInstanced(4U, static_cast<UINT>(impl.m_rect_scratch.size()), 0U, 0U);
            ++impl.m_last_draw_calls;
        }
    }

    if (!commands.m_mono_glyphs.empty() && impl.m_atlas_r8_srv) {
        const float inv_dim = 1.0F / static_cast<float>(atlas.WidthR8());
        impl.m_glyph_scratch.clear();
        impl.m_glyph_scratch.reserve(commands.m_mono_glyphs.size());
        for (const auto &g : commands.m_mono_glyphs) {
            impl.m_glyph_scratch.push_back(GlyphInstanceD3d{
                g.m_dst_x, g.m_dst_y, static_cast<float>(g.m_width), static_cast<float>(g.m_height),
                static_cast<float>(g.m_src_x) * inv_dim, static_cast<float>(g.m_src_y) * inv_dim,
                static_cast<float>(g.m_src_x + g.m_width) * inv_dim,
                static_cast<float>(g.m_src_y + g.m_height) * inv_dim,
                static_cast<float>(g.m_color.m_r) / 255.0F,
                static_cast<float>(g.m_color.m_g) / 255.0F,
                static_cast<float>(g.m_color.m_b) / 255.0F,
                static_cast<float>(g.m_color.m_a) / 255.0F});
        }
        if (impl.UploadInstances(impl.m_glyph_scratch.data(),
                                 impl.m_glyph_scratch.size() * sizeof(GlyphInstanceD3d))) {
            const UINT stride = sizeof(GlyphInstanceD3d);
            const UINT offset = 0U;
            ID3D11Buffer *vb = impl.m_instance_vb.Get();
            ID3D11ShaderResourceView *srv = impl.m_atlas_r8_srv.Get();
            ID3D11SamplerState *samp = impl.m_sampler.Get();
            impl.m_ctx->IASetInputLayout(impl.m_glyph_layout.Get());
            impl.m_ctx->IASetVertexBuffers(0U, 1U, &vb, &stride, &offset);
            impl.m_ctx->VSSetShader(impl.m_glyph_vs.Get(), nullptr, 0U);
            impl.m_ctx->PSSetShader(impl.m_glyph_r8_ps.Get(), nullptr, 0U);
            impl.m_ctx->PSSetShaderResources(0U, 1U, &srv);
            impl.m_ctx->PSSetSamplers(0U, 1U, &samp);
            impl.m_ctx->DrawInstanced(4U, static_cast<UINT>(impl.m_glyph_scratch.size()), 0U, 0U);
            ++impl.m_last_draw_calls;
        }
    }
}

void D3D11Backend::EndFrame() {
    (void)m_impl->m_swapchain->Present(1U, 0U);
}

std::uint32_t D3D11Backend::LastFrameDrawCalls() const noexcept {
    return m_impl->m_last_draw_calls;
}
#else
struct D3D11Backend::Impl {};
D3D11Backend::D3D11Backend() : m_impl(std::make_unique<Impl>()) {}
D3D11Backend::~D3D11Backend() = default;
D3D11Backend::D3D11Backend(D3D11Backend &&) noexcept = default;
D3D11Backend &D3D11Backend::operator=(D3D11Backend &&) noexcept = default;
auto D3D11Backend::CreateForWindow(void *, ViewportSize)
    -> std::expected<std::unique_ptr<D3D11Backend>, RenderError> {
    return std::unexpected(RenderError::BACKEND_INIT_FAILED);
}
void D3D11Backend::BeginFrame(ViewportSize) {}
void D3D11Backend::SyncAtlas(GlyphAtlas &) {}
void D3D11Backend::SubmitCommands(const FrameCommandList &, const GlyphAtlas &) {}
void D3D11Backend::EndFrame() {}
std::uint32_t D3D11Backend::LastFrameDrawCalls() const noexcept {
    return 0U;
}
#endif

}  // namespace uyawa::render
