// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/opengl33_backend.hpp
// Purpose:     Linux Wayland/EGL & X11/GLX OpenGL 3.3 Core 4-pass instanced backend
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

/// @brief Platform proc-address loader (e.g. eglGetProcAddress or glXGetProcAddress).
using GlProcAddressFn = void *(*)(const char *);

/// @brief 4-pass instanced OpenGL 3.3 Core renderer for Linux (Wayland EGL / X11 GLX).
///
/// Renders solid/rounded rects, analytical diagnostic squiggles, R8 linear-gamma text,
/// and conditional RGBA8 color emojis in <= 4 draw calls per frame with partial
/// glTexSubImage2D dirty-strip atlas uploads.
class OpenGL33Backend final : public IRenderBackend {
   public:
    OpenGL33Backend();
    ~OpenGL33Backend() override;

    OpenGL33Backend(const OpenGL33Backend &) = delete;
    OpenGL33Backend &operator=(const OpenGL33Backend &) = delete;
    OpenGL33Backend(OpenGL33Backend &&) noexcept;
    OpenGL33Backend &operator=(OpenGL33Backend &&) noexcept;

    /// @brief Initializes OpenGL 3.3 shaders, VAOs, and textures on the current GL context.
    [[nodiscard]] static auto Create(GlProcAddressFn proc_loader)
        -> std::expected<std::unique_ptr<OpenGL33Backend>, RenderError>;

    void BeginFrame(ViewportSize viewport) override;
    void SetContentScale(float scale) noexcept;
    void SyncAtlas(GlyphAtlas &atlas) override;
    void SubmitCommands(const FrameCommandList &commands, const GlyphAtlas &atlas) override;
    void EndFrame() override;

    [[nodiscard]] std::string_view BackendName() const noexcept override {
        return "GPU: OpenGL 3.3";
    }
    [[nodiscard]] bool IsHardwareAccelerated() const noexcept override { return true; }

    /// @brief Telemetry counter verifying the <= 4 instanced draw-call budget per frame.
    [[nodiscard]] std::uint32_t LastFrameDrawCalls() const noexcept;

   private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace uyawa::render
