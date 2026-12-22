// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/simd_cpu_backend.hpp
// Purpose:     Universal SIMD software compositor with dirty-row & scroll shift
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "uyawa/platform/cpu_features.hpp"
#include "uyawa/render/i_render_backend.hpp"

namespace uyawa::render {

/// @brief Precomputed sRGB <-> linear gamma LUT (gamma = 1.8) for halo-free text blending.
struct GammaLut {
    std::array<std::uint16_t, 256> m_srgb_to_linear{};  // 0..255 -> 0..4095
    std::array<std::uint8_t, 4096> m_linear_to_srgb{};  // 0..4095 -> 0..255

    [[nodiscard]] static GammaLut Build(float gamma = 1.8F) noexcept;
};

namespace simd {

void fill_span_scalar(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept;
void blend_r8_span_scalar(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                          ColorRgba fg, const GammaLut &lut) noexcept;

#if defined(__x86_64__) || defined(_M_X64)
void fill_span_sse2(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept;
void blend_r8_span_sse2(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                        ColorRgba fg, const GammaLut &lut) noexcept;

void fill_span_avx2(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept;
void blend_r8_span_avx2(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                        ColorRgba fg, const GammaLut &lut) noexcept;
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
void fill_span_neon(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept;
void blend_r8_span_neon(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                        ColorRgba fg, const GammaLut &lut) noexcept;
#endif

}  // namespace simd

/// @brief Software compositor targeting 60-120 FPS on legacy GPU-less hardware.
///
/// Uses runtime-dispatched AVX2/SSE2/NEON span kernels, dirty scanline clamping, and
/// fast vertical memmove scroll shifting while reading GlyphAtlas directly from RAM.
class SimdCpuBackend final : public IRenderBackend {
   public:
    explicit SimdCpuBackend(
        uyawa::platform::SimdTier tier = uyawa::platform::detect_cpu_features().m_best_tier);
    ~SimdCpuBackend() override = default;

    SimdCpuBackend(const SimdCpuBackend &) = delete;
    SimdCpuBackend &operator=(const SimdCpuBackend &) = delete;
    SimdCpuBackend(SimdCpuBackend &&) noexcept = default;
    SimdCpuBackend &operator=(SimdCpuBackend &&) noexcept = default;

    void BeginFrame(ViewportSize viewport) override;
    void SyncAtlas(GlyphAtlas &atlas) override;
    void SubmitCommands(const FrameCommandList &commands, const GlyphAtlas &atlas) override;
    void EndFrame() override;

    [[nodiscard]] std::string_view BackendName() const noexcept override { return m_backend_name; }
    [[nodiscard]] bool IsHardwareAccelerated() const noexcept override { return false; }

    /// @brief Restricts compositing on the next frame to scanlines [y_min, y_max).
    void SetDirtyBand(std::uint32_t y_min, std::uint32_t y_max) noexcept;
    void MarkAllDirty() noexcept;

    /// @brief Shifts framebuffer rows vertically in-place via memmove and marks exposed edge dirty.
    void ScrollPixelsVertical(std::int32_t delta_y) noexcept;

    [[nodiscard]] uyawa::platform::SimdTier ActiveTier() const noexcept { return m_tier; }
    [[nodiscard]] ViewportSize Size() const noexcept { return m_viewport; }
    [[nodiscard]] std::span<const std::uint32_t> FramebufferBgra() const noexcept {
        return m_framebuffer;
    }

   private:
    using FillSpanFn = void (*)(std::uint32_t *, std::size_t, std::uint32_t) noexcept;
    using BlendR8SpanFn = void (*)(std::uint32_t *, const std::uint8_t *, std::size_t, ColorRgba,
                                   const GammaLut &) noexcept;

    void DrawRect(const RectCmd &cmd) noexcept;
    void DrawSquiggle(const SquiggleCmd &cmd) noexcept;
    void DrawMonoGlyph(const GlyphCmd &cmd, const GlyphAtlas &atlas) noexcept;
    void DrawColorGlyph(const GlyphCmd &cmd, const GlyphAtlas &atlas) noexcept;

    uyawa::platform::SimdTier m_tier{uyawa::platform::SimdTier::SCALAR};
    std::string m_backend_name;
    FillSpanFn m_fill_span{&simd::fill_span_scalar};
    BlendR8SpanFn m_blend_r8_span{&simd::blend_r8_span_scalar};
    GammaLut m_gamma_lut;
    ViewportSize m_viewport{};
    std::vector<std::uint32_t> m_framebuffer;  // 0xAARRGGBB (little-endian BGRA8 bytes)
    std::uint32_t m_dirty_y_min{0};
    std::uint32_t m_dirty_y_max{0};
    bool m_full_dirty{true};
};

}  // namespace uyawa::render
