// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/gpu_probe.cpp
// Purpose:     Smart GPU startup probe rejecting slow software 3D shims
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/render/gpu_probe.hpp"

#include <algorithm>
#include <array>
#include <cctype>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <dxgi1_2.h>
#include <wrl/client.h>
#endif

namespace uyawa::render {

namespace {

[[nodiscard]] std::string to_lower_ascii(std::string_view input) {
    std::string out(input);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return out;
}

}  // namespace

bool is_software_3d_shim(std::string_view renderer, std::uint32_t vendor_id,
                         std::uint32_t device_id) noexcept {
    // Microsoft Basic Render Driver (WARP) PCI IDs on Windows x64/ARM64.
    if (vendor_id == 0x1414U && device_id == 0x008CU) {
        return true;
    }

    const std::string lower = to_lower_ascii(renderer);
    if (lower.empty()) {
        return false;
    }

    constexpr std::array<std::string_view, 7> SHIM_SIGNATURES{{
        "llvmpipe",
        "softpipe",
        "swrast",
        "gdi generic",
        "microsoft basic render",
        "swiftshader",
        "lavapipe",
    }};

    for (const auto sig : SHIM_SIGNATURES) {
        if (lower.find(sig) != std::string::npos) {
            return true;
        }
    }
    return false;
}

GpuProbeDecision select_render_backend(RendererPreference preference,
                                       const GpuAdapterDescriptor &adapter,
                                       SelectedBackendKind platform_gpu_kind) {
    if (preference == RendererPreference::FORCE_SOFTWARE) {
        return GpuProbeDecision{SelectedBackendKind::SIMD_CPU, false,
                                "Forced software compositor (--software / config)"};
    }

    if (!adapter.m_api_available) {
        return GpuProbeDecision{SelectedBackendKind::SIMD_CPU, false,
                                "Hardware GPU API unavailable; using SIMD CPU compositor"};
    }

    const bool is_shim =
        is_software_3d_shim(adapter.m_renderer, adapter.m_vendor_id, adapter.m_device_id);
    if (is_shim && preference != RendererPreference::FORCE_GPU) {
        return GpuProbeDecision{SelectedBackendKind::SIMD_CPU, true,
                                "Rejected software 3D shim (" + adapter.m_renderer +
                                    ") in favor of SIMD CPU compositor"};
    }

    return GpuProbeDecision{platform_gpu_kind, false,
                            "Hardware GPU verified: " + adapter.m_renderer};
}

GpuAdapterDescriptor probe_host_gpu_adapter() {
    GpuAdapterDescriptor desc;
#ifdef _WIN32
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        return desc;
    }
    ComPtr<IDXGIAdapter1> adapter;
    if (FAILED(factory->EnumAdapters1(0, &adapter))) {
        return desc;
    }
    DXGI_ADAPTER_DESC1 raw_desc{};
    if (FAILED(adapter->GetDesc1(&raw_desc))) {
        return desc;
    }
    desc.m_vendor_id = raw_desc.VendorId;
    desc.m_device_id = raw_desc.DeviceId;
    desc.m_api_available = (raw_desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0U;

    // Convert UTF-16 adapter description cleanly to UTF-8.
    const int needed =
        WideCharToMultiByte(CP_UTF8, 0, raw_desc.Description, -1, nullptr, 0, nullptr, nullptr);
    if (needed > 1) {
        desc.m_renderer.resize(static_cast<std::size_t>(needed - 1));
        WideCharToMultiByte(CP_UTF8, 0, raw_desc.Description, -1, desc.m_renderer.data(), needed,
                            nullptr, nullptr);
    }
    if ((raw_desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0U) {
        desc.m_api_available = true;  // Let select_render_backend record shim rejection cleanly.
    }
#endif
    return desc;
}

}  // namespace uyawa::render
