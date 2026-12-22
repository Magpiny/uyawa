// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/i_render_backend.hpp
// Purpose:     Pure abstract 4-pass renderer contract for D3D11, GL 3.3, and SIMD CPU
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <string_view>

#include "uyawa/render/frame_command_list.hpp"
#include "uyawa/render/glyph_atlas.hpp"

namespace uyawa::render {

/// @brief Minimal 4-pass rendering backend implemented by D3D11, OpenGL 3.3, and SimdCpuBackend.
class IRenderBackend {
   public:
    virtual ~IRenderBackend() = default;

    virtual void BeginFrame(ViewportSize viewport) = 0;
    virtual void SyncAtlas(GlyphAtlas &atlas) = 0;
    virtual void SubmitCommands(const FrameCommandList &commands, const GlyphAtlas &atlas) = 0;
    virtual void EndFrame() = 0;

    [[nodiscard]] virtual std::string_view BackendName() const noexcept = 0;
    [[nodiscard]] virtual bool IsHardwareAccelerated() const noexcept = 0;
};

}  // namespace uyawa::render
