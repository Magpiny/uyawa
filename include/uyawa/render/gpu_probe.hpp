// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/gpu_probe.hpp
// Purpose:     Smart GPU startup probe rejecting slow software 3D shims
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <string>
#include <string_view>

namespace uyawa::render {

enum class RendererPreference : std::uint8_t { AUTO, FORCE_GPU, FORCE_SOFTWARE };

enum class SelectedBackendKind : std::uint8_t { D3D11, OPENGL33, SIMD_CPU };

/// @brief Hardware adapter descriptor inspected during startup GPU probing.
struct GpuAdapterDescriptor {
    std::string m_vendor;
    std::string m_renderer;
    std::uint32_t m_vendor_id{0};
    std::uint32_t m_device_id{0};
    bool m_api_available{false};
};

struct GpuProbeDecision {
    SelectedBackendKind m_kind{SelectedBackendKind::SIMD_CPU};
    bool m_rejected_software_shim{false};
    std::string m_reason;
};

/// @brief Returns true if `renderer` identifies a slow software 3D rasterizer shim
/// (e.g. Mesa llvmpipe/softpipe/swrast, GDI Generic, Microsoft Basic Render Driver).
[[nodiscard]] bool is_software_3d_shim(std::string_view renderer, std::uint32_t vendor_id = 0U,
                                       std::uint32_t device_id = 0U) noexcept;

/// @brief Pure decision function choosing between D3D11, OpenGL 3.3, and SimdCpuBackend.
[[nodiscard]] GpuProbeDecision select_render_backend(RendererPreference preference,
                                                     const GpuAdapterDescriptor &adapter,
                                                     SelectedBackendKind platform_gpu_kind);

/// @brief Probes the host platform's primary GPU adapter (DXGI on Windows, EGL/GL on Linux).
[[nodiscard]] GpuAdapterDescriptor probe_host_gpu_adapter();

/// @brief Human-readable backend kind label.
[[nodiscard]] constexpr std::string_view backend_kind_name(SelectedBackendKind kind) noexcept {
    switch (kind) {
        case SelectedBackendKind::D3D11:
            return "GPU: D3D11";
        case SelectedBackendKind::OPENGL33:
            return "GPU: OpenGL 3.3";
        case SelectedBackendKind::SIMD_CPU:
            return "CPU: SIMD";
    }
    return "CPU: SIMD";
}

}  // namespace uyawa::render
