// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage03_gpu_probe_and_backends.cpp
// Purpose:     Tests for Smart GPU Probe, shim rejection, and GPU backend APIs
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>

#include "uyawa/render/d3d11_backend.hpp"
#include "uyawa/render/gpu_probe.hpp"
#include "uyawa/render/opengl33_backend.hpp"

using uyawa::render::GpuAdapterDescriptor;
using uyawa::render::RendererPreference;
using uyawa::render::SelectedBackendKind;

TEST_CASE("Smart GPU startup probe rejects slow software 3D shims in AUTO mode",
          "[render][gpu_probe]") {
    // Linux Mesa llvmpipe software shim -> reject in favor of SimdCpuBackend.
    {
        GpuAdapterDescriptor llvmpipe;
        llvmpipe.m_renderer = "llvmpipe (LLVM 19.1.0, 256 bits)";
        llvmpipe.m_api_available = true;

        const auto decision = uyawa::render::select_render_backend(
            RendererPreference::AUTO, llvmpipe, SelectedBackendKind::OPENGL33);
        CHECK(decision.m_kind == SelectedBackendKind::SIMD_CPU);
        CHECK(decision.m_rejected_software_shim);
    }

    // Windows Microsoft Basic Render Driver (PCI 0x1414:0x008C) -> reject.
    {
        GpuAdapterDescriptor warp;
        warp.m_renderer = "Microsoft Basic Render Driver";
        warp.m_vendor_id = 0x1414U;
        warp.m_device_id = 0x008CU;
        warp.m_api_available = true;

        const auto decision = uyawa::render::select_render_backend(RendererPreference::AUTO, warp,
                                                                   SelectedBackendKind::D3D11);
        CHECK(decision.m_kind == SelectedBackendKind::SIMD_CPU);
        CHECK(decision.m_rejected_software_shim);
    }

    // Real Snapdragon Windows ARM64 Adreno GPU -> native D3D11 selected.
    {
        GpuAdapterDescriptor adreno;
        adreno.m_renderer = "Qualcomm(R) Adreno(TM) X1-85 GPU";
        adreno.m_vendor_id = 0x5143U;
        adreno.m_api_available = true;

        const auto decision = uyawa::render::select_render_backend(RendererPreference::AUTO, adreno,
                                                                   SelectedBackendKind::D3D11);
        CHECK(decision.m_kind == SelectedBackendKind::D3D11);
        CHECK_FALSE(decision.m_rejected_software_shim);
    }

    // --software flag forces SIMD_CPU even on hardware GPUs.
    {
        GpuAdapterDescriptor radeon;
        radeon.m_renderer = "AMD Radeon 780M Graphics";
        radeon.m_api_available = true;

        const auto decision = uyawa::render::select_render_backend(
            RendererPreference::FORCE_SOFTWARE, radeon, SelectedBackendKind::OPENGL33);
        CHECK(decision.m_kind == SelectedBackendKind::SIMD_CPU);
        CHECK_FALSE(decision.m_rejected_software_shim);
    }
}

TEST_CASE("OpenGL33Backend and D3D11Backend reject null loader/window cleanly",
          "[render][backends]") {
    const auto bad_gl = uyawa::render::OpenGL33Backend::Create(nullptr);
    REQUIRE_FALSE(bad_gl.has_value());
    CHECK(bad_gl.error() == uyawa::render::RenderError::BACKEND_INIT_FAILED);

    const auto bad_d3d =
        uyawa::render::D3D11Backend::CreateForWindow(nullptr, uyawa::render::ViewportSize{0U, 0U});
    REQUIRE_FALSE(bad_d3d.has_value());
    CHECK(bad_d3d.error() == uyawa::render::RenderError::BACKEND_INIT_FAILED);
}
