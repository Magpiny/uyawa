// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/d3d11_backend.hpp
// Purpose:     Native Windows x64 & ARM64 Direct3D 11 4-pass instanced backend
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include "uyawa/render/font_manager.hpp"
#include "uyawa/render/i_render_backend.hpp"

namespace uyawa::render {

/// @brief Native Windows x64 & Snapdragon ARM64 Direct3D 11 renderer.
///
/// Uses DXGI_SWAP_EFFECT_FLIP_DISCARD and HLSL SM 5.0 instancing with zero GLon12
/// translation overhead. Gracefully returns BACKEND_INIT_FAILED on non-Windows hosts.
class D3D11Backend final : public IRenderBackend {
   public:
    D3D11Backend();
    ~D3D11Backend() override;

    D3D11Backend(const D3D11Backend &) = delete;
    D3D11Backend &operator=(const D3D11Backend &) = delete;
    D3D11Backend(D3D11Backend &&) noexcept;
    D3D11Backend &operator=(D3D11Backend &&) noexcept;

    /// @brief Creates a D3D11 hardware device & flip-model swapchain bound to `native_hwnd`.
    [[nodiscard]] static auto CreateForWindow(void *native_hwnd, ViewportSize initial_size)
        -> std::expected<std::unique_ptr<D3D11Backend>, RenderError>;

    void BeginFrame(ViewportSize viewport) override;
    void SyncAtlas(GlyphAtlas &atlas) override;
    void SubmitCommands(const FrameCommandList &commands, const GlyphAtlas &atlas) override;
    void EndFrame() override;

    [[nodiscard]] std::string_view BackendName() const noexcept override { return "GPU: D3D11"; }
    [[nodiscard]] bool IsHardwareAccelerated() const noexcept override { return true; }

    [[nodiscard]] std::uint32_t LastFrameDrawCalls() const noexcept;

   private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace uyawa::render
