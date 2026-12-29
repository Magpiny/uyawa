// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/opengl33_backend.cpp
// Purpose:     OpenGL 3.3 Core 4-pass instanced renderer implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/render/opengl33_backend.hpp"

#ifndef _WIN32
#define GL_GLEXT_PROTOTYPES 0
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#include <cstring>
#include <vector>

namespace uyawa::render {

#ifndef _WIN32
namespace {

struct RectInstanceGpu {
    float m_x, m_y, m_w, m_h;
    float m_radius;
    float m_r, m_g, m_b, m_a;
};

struct SquiggleInstanceGpu {
    float m_x, m_y, m_w, m_amp;
    float m_wave;
    float m_r, m_g, m_b, m_a;
};

struct GlyphInstanceGpu {
    float m_x, m_y, m_w, m_h;
    float m_u0, m_v0, m_u1, m_v1;
    float m_r, m_g, m_b, m_a;
};

constexpr const char *RECT_VERT_SRC = R"glsl(#version 330 core
layout(location = 0) in vec4 a_rect;
layout(location = 1) in float a_radius;
layout(location = 2) in vec4 a_color;
uniform vec2 u_viewport;
out vec2 v_local_pos;
out vec2 v_size;
out float v_radius;
out vec4 v_color;
void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vec2 px     = a_rect.xy + corner * a_rect.zw;
    vec2 ndc    = (px / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_local_pos = corner * a_rect.zw;
    v_size      = a_rect.zw;
    v_radius    = a_radius;
    v_color     = a_color;
})glsl";

constexpr const char *RECT_FRAG_SRC = R"glsl(#version 330 core
in vec2 v_local_pos;
in vec2 v_size;
in float v_radius;
in vec4 v_color;
out vec4 o_frag_color;
void main() {
    float alpha = v_color.a;
    if (v_radius > 0.0) {
        vec2 half_size = v_size * 0.5;
        vec2 p         = abs(v_local_pos - half_size) - (half_size - vec2(v_radius));
        float dist     = length(max(p, 0.0)) + min(max(p.x, p.y), 0.0) - v_radius;
        alpha *= 1.0 - smoothstep(-0.5, 0.5, dist);
    }
    o_frag_color = vec4(v_color.rgb, alpha);
})glsl";

constexpr const char *SQUIGGLE_VERT_SRC = R"glsl(#version 330 core
layout(location = 0) in vec4 a_params;
layout(location = 1) in float a_wave;
layout(location = 2) in vec4 a_color;
uniform vec2 u_viewport;
out vec2 v_local;
out float v_amp;
out float v_wave;
out vec4 v_color;
void main() {
    float band_h = a_params.w * 2.0 + 3.0;
    vec2 corner  = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vec2 origin  = vec2(a_params.x, a_params.y - band_h * 0.5);
    vec2 px      = origin + corner * vec2(a_params.z, band_h);
    vec2 ndc     = (px / u_viewport) * 2.0 - 1.0;
    gl_Position  = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_local      = vec2(corner.x * a_params.z, (corner.y - 0.5) * band_h);
    v_amp        = a_params.w;
    v_wave       = a_wave;
    v_color      = a_color;
})glsl";

constexpr const char *SQUIGGLE_FRAG_SRC = R"glsl(#version 330 core
in vec2 v_local;
in float v_amp;
in float v_wave;
in vec4 v_color;
out vec4 o_frag_color;
void main() {
    float wave_y = sin(v_local.x * (6.2831853 / max(v_wave, 1.0))) * v_amp;
    float dist   = abs(v_local.y - wave_y);
    float alpha  = 1.0 - smoothstep(0.45, 1.15, dist);
    o_frag_color = vec4(v_color.rgb, v_color.a * alpha);
})glsl";

constexpr const char *GLYPH_VERT_SRC = R"glsl(#version 330 core
layout(location = 0) in vec4 a_dst_rect;
layout(location = 1) in vec4 a_src_uv;
layout(location = 2) in vec4 a_color;
uniform vec2 u_viewport;
out vec2 v_uv;
out vec4 v_color;
void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vec2 px     = a_dst_rect.xy + corner * a_dst_rect.zw;
    vec2 ndc    = (px / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_uv        = mix(a_src_uv.xy, a_src_uv.zw, corner);
    v_color     = a_color;
})glsl";

constexpr const char *GLYPH_R8_FRAG_SRC = R"glsl(#version 330 core
uniform sampler2D u_atlas;
in vec2 v_uv;
in vec4 v_color;
out vec4 o_frag_color;
void main() {
    float cov    = texture(u_atlas, v_uv).r;
    o_frag_color = vec4(v_color.rgb, v_color.a * cov);
})glsl";

constexpr const char *GLYPH_RGBA_FRAG_SRC = R"glsl(#version 330 core
uniform sampler2D u_atlas;
in vec2 v_uv;
in vec4 v_color;
out vec4 o_frag_color;
void main() {
    o_frag_color = texture(u_atlas, v_uv);
})glsl";

struct GlFunctions {
    PFNGLCREATESHADERPROC CreateShader{nullptr};
    PFNGLSHADERSOURCEPROC ShaderSource{nullptr};
    PFNGLCOMPILESHADERPROC CompileShader{nullptr};
    PFNGLGETSHADERIVPROC GetShaderiv{nullptr};
    PFNGLDELETESHADERPROC DeleteShader{nullptr};
    PFNGLCREATEPROGRAMPROC CreateProgram{nullptr};
    PFNGLATTACHSHADERPROC AttachShader{nullptr};
    PFNGLLINKPROGRAMPROC LinkProgram{nullptr};
    PFNGLGETPROGRAMIVPROC GetProgramiv{nullptr};
    PFNGLDELETEPROGRAMPROC DeleteProgram{nullptr};
    PFNGLUSEPROGRAMPROC UseProgram{nullptr};
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation{nullptr};
    PFNGLUNIFORM2FPROC Uniform2f{nullptr};
    PFNGLUNIFORM1IPROC Uniform1i{nullptr};
    PFNGLGENVERTEXARRAYSPROC GenVertexArrays{nullptr};
    PFNGLBINDVERTEXARRAYPROC BindVertexArray{nullptr};
    PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays{nullptr};
    PFNGLGENBUFFERSPROC GenBuffers{nullptr};
    PFNGLBINDBUFFERPROC BindBuffer{nullptr};
    PFNGLBUFFERDATAPROC BufferData{nullptr};
    PFNGLDELETEBUFFERSPROC DeleteBuffers{nullptr};
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray{nullptr};
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer{nullptr};
    PFNGLVERTEXATTRIBDIVISORPROC VertexAttribDivisor{nullptr};
    PFNGLDRAWARRAYSINSTANCEDPROC DrawArraysInstanced{nullptr};
    PFNGLACTIVETEXTUREPROC ActiveTexture{nullptr};

    template<typename Fn>
    [[nodiscard]] static bool LoadOne(GlProcAddressFn loader, const char *name, Fn &out) noexcept {
        void *raw = loader(name);
        if (raw == nullptr) {
            return false;
        }
        std::memcpy(&out, &raw, sizeof(Fn));
        return true;
    }

    [[nodiscard]] bool LoadAll(GlProcAddressFn loader) noexcept {
        return LoadOne(loader, "glCreateShader", CreateShader) &&
               LoadOne(loader, "glShaderSource", ShaderSource) &&
               LoadOne(loader, "glCompileShader", CompileShader) &&
               LoadOne(loader, "glGetShaderiv", GetShaderiv) &&
               LoadOne(loader, "glDeleteShader", DeleteShader) &&
               LoadOne(loader, "glCreateProgram", CreateProgram) &&
               LoadOne(loader, "glAttachShader", AttachShader) &&
               LoadOne(loader, "glLinkProgram", LinkProgram) &&
               LoadOne(loader, "glGetProgramiv", GetProgramiv) &&
               LoadOne(loader, "glDeleteProgram", DeleteProgram) &&
               LoadOne(loader, "glUseProgram", UseProgram) &&
               LoadOne(loader, "glGetUniformLocation", GetUniformLocation) &&
               LoadOne(loader, "glUniform2f", Uniform2f) &&
               LoadOne(loader, "glUniform1i", Uniform1i) &&
               LoadOne(loader, "glGenVertexArrays", GenVertexArrays) &&
               LoadOne(loader, "glBindVertexArray", BindVertexArray) &&
               LoadOne(loader, "glDeleteVertexArrays", DeleteVertexArrays) &&
               LoadOne(loader, "glGenBuffers", GenBuffers) &&
               LoadOne(loader, "glBindBuffer", BindBuffer) &&
               LoadOne(loader, "glBufferData", BufferData) &&
               LoadOne(loader, "glDeleteBuffers", DeleteBuffers) &&
               LoadOne(loader, "glEnableVertexAttribArray", EnableVertexAttribArray) &&
               LoadOne(loader, "glVertexAttribPointer", VertexAttribPointer) &&
               LoadOne(loader, "glVertexAttribDivisor", VertexAttribDivisor) &&
               LoadOne(loader, "glDrawArraysInstanced", DrawArraysInstanced) &&
               LoadOne(loader, "glActiveTexture", ActiveTexture);
    }
};

[[nodiscard]] GLuint compile_program(const GlFunctions &gl, const char *vert_src,
                                     const char *frag_src) noexcept {
    auto compile_stage = [&](GLenum type, const char *src) -> GLuint {
        const GLuint sh = gl.CreateShader(type);
        gl.ShaderSource(sh, 1, &src, nullptr);
        gl.CompileShader(sh);
        GLint ok = 0;
        gl.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (ok == 0) {
            gl.DeleteShader(sh);
            return 0U;
        }
        return sh;
    };

    const GLuint vs = compile_stage(GL_VERTEX_SHADER, vert_src);
    const GLuint fs = compile_stage(GL_FRAGMENT_SHADER, frag_src);
    if (vs == 0U || fs == 0U) {
        if (vs != 0U) {
            gl.DeleteShader(vs);
        }
        if (fs != 0U) {
            gl.DeleteShader(fs);
        }
        return 0U;
    }

    const GLuint prog = gl.CreateProgram();
    gl.AttachShader(prog, vs);
    gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);

    GLint linked = 0;
    gl.GetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (linked == 0) {
        gl.DeleteProgram(prog);
        return 0U;
    }
    return prog;
}

}  // namespace

struct OpenGL33Backend::Impl {
    GlFunctions m_gl;
    ViewportSize m_viewport{};
    GLuint m_rect_prog{0};
    GLuint m_squiggle_prog{0};
    GLuint m_glyph_r8_prog{0};
    GLuint m_glyph_rgba_prog{0};
    GLint m_rect_u_viewport{-1};
    GLint m_squiggle_u_viewport{-1};
    GLint m_glyph_r8_u_viewport{-1};
    GLint m_glyph_r8_u_atlas{-1};
    GLint m_glyph_rgba_u_viewport{-1};
    GLint m_glyph_rgba_u_atlas{-1};
    GLuint m_rect_vao{0};
    GLuint m_squiggle_vao{0};
    GLuint m_glyph_vao{0};
    GLuint m_instance_vbo{0};
    GLuint m_atlas_r8_tex{0};
    GLuint m_atlas_rgba_tex{0};
    std::uint16_t m_r8_tex_dim{0};
    std::uint16_t m_rgba_tex_dim{0};
    std::uint64_t m_r8_generation{UINT64_MAX};
    std::uint64_t m_rgba_generation{UINT64_MAX};
    std::uint64_t m_r8_synced_revision{0};
    std::uint64_t m_rgba_synced_revision{0};
    std::uint32_t m_last_draw_calls{0};
    float m_content_scale{1.0F};

    std::vector<RectInstanceGpu> m_rect_scratch;
    std::vector<SquiggleInstanceGpu> m_squiggle_scratch;
    std::vector<GlyphInstanceGpu> m_glyph_scratch;

    ~Impl() {
        if (m_gl.DeleteProgram != nullptr) {
            if (m_rect_prog != 0U) {
                m_gl.DeleteProgram(m_rect_prog);
            }
            if (m_squiggle_prog != 0U) {
                m_gl.DeleteProgram(m_squiggle_prog);
            }
            if (m_glyph_r8_prog != 0U) {
                m_gl.DeleteProgram(m_glyph_r8_prog);
            }
            if (m_glyph_rgba_prog != 0U) {
                m_gl.DeleteProgram(m_glyph_rgba_prog);
            }
        }
        if (m_gl.DeleteVertexArrays != nullptr) {
            const GLuint vaos[3] = {m_rect_vao, m_squiggle_vao, m_glyph_vao};
            m_gl.DeleteVertexArrays(3, vaos);
        }
        if (m_gl.DeleteBuffers != nullptr && m_instance_vbo != 0U) {
            m_gl.DeleteBuffers(1, &m_instance_vbo);
        }
        if (m_atlas_r8_tex != 0U) {
            glDeleteTextures(1, &m_atlas_r8_tex);
        }
        if (m_atlas_rgba_tex != 0U) {
            glDeleteTextures(1, &m_atlas_rgba_tex);
        }
    }
};

OpenGL33Backend::OpenGL33Backend() : m_impl(std::make_unique<Impl>()) {}
OpenGL33Backend::~OpenGL33Backend() = default;
OpenGL33Backend::OpenGL33Backend(OpenGL33Backend &&) noexcept = default;
OpenGL33Backend &OpenGL33Backend::operator=(OpenGL33Backend &&) noexcept = default;

auto OpenGL33Backend::Create(GlProcAddressFn proc_loader)
    -> std::expected<std::unique_ptr<OpenGL33Backend>, RenderError> {
    if (proc_loader == nullptr) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    auto backend = std::make_unique<OpenGL33Backend>();
    auto &impl = *backend->m_impl;
    if (!impl.m_gl.LoadAll(proc_loader)) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    impl.m_rect_prog = compile_program(impl.m_gl, RECT_VERT_SRC, RECT_FRAG_SRC);
    impl.m_squiggle_prog = compile_program(impl.m_gl, SQUIGGLE_VERT_SRC, SQUIGGLE_FRAG_SRC);
    impl.m_glyph_r8_prog = compile_program(impl.m_gl, GLYPH_VERT_SRC, GLYPH_R8_FRAG_SRC);
    impl.m_glyph_rgba_prog = compile_program(impl.m_gl, GLYPH_VERT_SRC, GLYPH_RGBA_FRAG_SRC);

    if (impl.m_rect_prog == 0U || impl.m_squiggle_prog == 0U || impl.m_glyph_r8_prog == 0U ||
        impl.m_glyph_rgba_prog == 0U) {
        return std::unexpected(RenderError::BACKEND_INIT_FAILED);
    }

    impl.m_rect_u_viewport = impl.m_gl.GetUniformLocation(impl.m_rect_prog, "u_viewport");
    impl.m_squiggle_u_viewport = impl.m_gl.GetUniformLocation(impl.m_squiggle_prog, "u_viewport");
    impl.m_glyph_r8_u_viewport = impl.m_gl.GetUniformLocation(impl.m_glyph_r8_prog, "u_viewport");
    impl.m_glyph_r8_u_atlas = impl.m_gl.GetUniformLocation(impl.m_glyph_r8_prog, "u_atlas");
    impl.m_glyph_rgba_u_viewport =
        impl.m_gl.GetUniformLocation(impl.m_glyph_rgba_prog, "u_viewport");
    impl.m_glyph_rgba_u_atlas = impl.m_gl.GetUniformLocation(impl.m_glyph_rgba_prog, "u_atlas");

    impl.m_gl.GenBuffers(1, &impl.m_instance_vbo);

    // VAO 1: Rect instances
    impl.m_gl.GenVertexArrays(1, &impl.m_rect_vao);
    impl.m_gl.BindVertexArray(impl.m_rect_vao);
    impl.m_gl.BindBuffer(GL_ARRAY_BUFFER, impl.m_instance_vbo);
    impl.m_gl.EnableVertexAttribArray(0);
    impl.m_gl.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(RectInstanceGpu),
                                  reinterpret_cast<const void *>(0));
    impl.m_gl.VertexAttribDivisor(0, 1);
    impl.m_gl.EnableVertexAttribArray(1);
    impl.m_gl.VertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(RectInstanceGpu),
                                  reinterpret_cast<const void *>(4 * sizeof(float)));
    impl.m_gl.VertexAttribDivisor(1, 1);
    impl.m_gl.EnableVertexAttribArray(2);
    impl.m_gl.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(RectInstanceGpu),
                                  reinterpret_cast<const void *>(5 * sizeof(float)));
    impl.m_gl.VertexAttribDivisor(2, 1);

    // VAO 2: Squiggle instances
    impl.m_gl.GenVertexArrays(1, &impl.m_squiggle_vao);
    impl.m_gl.BindVertexArray(impl.m_squiggle_vao);
    impl.m_gl.BindBuffer(GL_ARRAY_BUFFER, impl.m_instance_vbo);
    impl.m_gl.EnableVertexAttribArray(0);
    impl.m_gl.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(SquiggleInstanceGpu),
                                  reinterpret_cast<const void *>(0));
    impl.m_gl.VertexAttribDivisor(0, 1);
    impl.m_gl.EnableVertexAttribArray(1);
    impl.m_gl.VertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(SquiggleInstanceGpu),
                                  reinterpret_cast<const void *>(4 * sizeof(float)));
    impl.m_gl.VertexAttribDivisor(1, 1);
    impl.m_gl.EnableVertexAttribArray(2);
    impl.m_gl.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(SquiggleInstanceGpu),
                                  reinterpret_cast<const void *>(5 * sizeof(float)));
    impl.m_gl.VertexAttribDivisor(2, 1);

    // VAO 3: Glyph instances (R8 & RGBA8)
    impl.m_gl.GenVertexArrays(1, &impl.m_glyph_vao);
    impl.m_gl.BindVertexArray(impl.m_glyph_vao);
    impl.m_gl.BindBuffer(GL_ARRAY_BUFFER, impl.m_instance_vbo);
    impl.m_gl.EnableVertexAttribArray(0);
    impl.m_gl.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(GlyphInstanceGpu),
                                  reinterpret_cast<const void *>(0));
    impl.m_gl.VertexAttribDivisor(0, 1);
    impl.m_gl.EnableVertexAttribArray(1);
    impl.m_gl.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GlyphInstanceGpu),
                                  reinterpret_cast<const void *>(4 * sizeof(float)));
    impl.m_gl.VertexAttribDivisor(1, 1);
    impl.m_gl.EnableVertexAttribArray(2);
    impl.m_gl.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GlyphInstanceGpu),
                                  reinterpret_cast<const void *>(8 * sizeof(float)));
    impl.m_gl.VertexAttribDivisor(2, 1);

    impl.m_gl.BindVertexArray(0);
    return backend;
}

void OpenGL33Backend::BeginFrame(ViewportSize viewport) {
    m_impl->m_viewport = viewport;
    m_impl->m_last_draw_calls = 0U;
    const auto phys_w =
        static_cast<GLsizei>(static_cast<float>(viewport.m_width) * m_impl->m_content_scale);
    const auto phys_h =
        static_cast<GLsizei>(static_cast<float>(viewport.m_height) * m_impl->m_content_scale);
    glViewport(0, 0, phys_w, phys_h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void OpenGL33Backend::SetContentScale(float scale) noexcept {
    m_impl->m_content_scale = (scale > 0.25F && scale <= 4.0F) ? scale : 1.0F;
}

void OpenGL33Backend::SyncAtlas(GlyphAtlas &atlas) {
    const auto &gl = m_impl->m_gl;
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);

    const std::uint64_t gen = atlas.Generation();
    const std::uint64_t r8_rev = atlas.RevisionR8();
    if (m_impl->m_atlas_r8_tex == 0U || m_impl->m_r8_tex_dim != atlas.WidthR8() ||
        m_impl->m_r8_generation != gen) {
        if (m_impl->m_atlas_r8_tex == 0U) {
            glGenTextures(1, &m_impl->m_atlas_r8_tex);
        }
        m_impl->m_r8_tex_dim = atlas.WidthR8();
        m_impl->m_r8_generation = gen;
        m_impl->m_r8_synced_revision = r8_rev;
        glBindTexture(GL_TEXTURE_2D, m_impl->m_atlas_r8_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, m_impl->m_r8_tex_dim, m_impl->m_r8_tex_dim, 0, GL_RED,
                     GL_UNSIGNED_BYTE, atlas.PixelsR8().data());
        atlas.ClearDirtyR8();
    } else if (const auto dirty = atlas.DirtyStripR8();
               dirty.m_dirty && dirty.m_y_max > dirty.m_y_min) {
        m_impl->m_r8_synced_revision = r8_rev;
        glBindTexture(GL_TEXTURE_2D, m_impl->m_atlas_r8_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        const GLsizei h = static_cast<GLsizei>(dirty.m_y_max - dirty.m_y_min);
        const auto *offset =
            atlas.PixelsR8().data() + (static_cast<std::size_t>(dirty.m_y_min) * atlas.WidthR8());
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, dirty.m_y_min, atlas.WidthR8(), h, GL_RED,
                        GL_UNSIGNED_BYTE, offset);
        atlas.ClearDirtyR8();
    } else if (m_impl->m_r8_synced_revision != r8_rev) {
        // Safety net: if dirty strip was cleared elsewhere, re-upload full atlas cleanly.
        m_impl->m_r8_synced_revision = r8_rev;
        glBindTexture(GL_TEXTURE_2D, m_impl->m_atlas_r8_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, m_impl->m_r8_tex_dim, m_impl->m_r8_tex_dim, 0, GL_RED,
                     GL_UNSIGNED_BYTE, atlas.PixelsR8().data());
        atlas.ClearDirtyR8();
    }

    if (atlas.HasColorAtlas()) {
        const std::uint64_t rgba_rev = atlas.RevisionRgba();
        if (m_impl->m_atlas_rgba_tex == 0U || m_impl->m_rgba_tex_dim != atlas.WidthRgba() ||
            m_impl->m_rgba_generation != gen) {
            if (m_impl->m_atlas_rgba_tex == 0U) {
                glGenTextures(1, &m_impl->m_atlas_rgba_tex);
            }
            m_impl->m_rgba_tex_dim = atlas.WidthRgba();
            m_impl->m_rgba_generation = gen;
            m_impl->m_rgba_synced_revision = rgba_rev;
            glBindTexture(GL_TEXTURE_2D, m_impl->m_atlas_rgba_tex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_impl->m_rgba_tex_dim, m_impl->m_rgba_tex_dim,
                         0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.PixelsRgba().data());
            atlas.ClearDirtyRgba();
        } else if (const auto dirty = atlas.DirtyStripRgba();
                   dirty.m_dirty && dirty.m_y_max > dirty.m_y_min) {
            m_impl->m_rgba_synced_revision = rgba_rev;
            glBindTexture(GL_TEXTURE_2D, m_impl->m_atlas_rgba_tex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            const GLsizei h = static_cast<GLsizei>(dirty.m_y_max - dirty.m_y_min);
            const auto *offset = atlas.PixelsRgba().data() +
                                 (static_cast<std::size_t>(dirty.m_y_min) * atlas.WidthRgba() * 4U);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, dirty.m_y_min, atlas.WidthRgba(), h, GL_RGBA,
                            GL_UNSIGNED_BYTE, offset);
            atlas.ClearDirtyRgba();
        } else if (m_impl->m_rgba_synced_revision != rgba_rev) {
            m_impl->m_rgba_synced_revision = rgba_rev;
            glBindTexture(GL_TEXTURE_2D, m_impl->m_atlas_rgba_tex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_impl->m_rgba_tex_dim, m_impl->m_rgba_tex_dim,
                         0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.PixelsRgba().data());
            atlas.ClearDirtyRgba();
        }
    }
}

void OpenGL33Backend::SubmitCommands(const FrameCommandList &commands, const GlyphAtlas &atlas) {
    auto &impl = *m_impl;
    const auto &gl = impl.m_gl;
    const float vw = static_cast<float>(impl.m_viewport.m_width);
    const float vh = static_cast<float>(impl.m_viewport.m_height);

    glClearColor(static_cast<float>(commands.m_clear_color.m_r) / 255.0F,
                 static_cast<float>(commands.m_clear_color.m_g) / 255.0F,
                 static_cast<float>(commands.m_clear_color.m_b) / 255.0F,
                 static_cast<float>(commands.m_clear_color.m_a) / 255.0F);
    glClear(GL_COLOR_BUFFER_BIT);

    // Pass 1: Solid & SDF Rounded Rectangles
    if (!commands.m_rects.empty()) {
        impl.m_rect_scratch.clear();
        impl.m_rect_scratch.reserve(commands.m_rects.size());
        for (const auto &r : commands.m_rects) {
            impl.m_rect_scratch.push_back(
                RectInstanceGpu{r.m_x, r.m_y, r.m_width, r.m_height, r.m_corner_radius,
                                static_cast<float>(r.m_color.m_r) / 255.0F,
                                static_cast<float>(r.m_color.m_g) / 255.0F,
                                static_cast<float>(r.m_color.m_b) / 255.0F,
                                static_cast<float>(r.m_color.m_a) / 255.0F});
        }
        gl.UseProgram(impl.m_rect_prog);
        gl.Uniform2f(impl.m_rect_u_viewport, vw, vh);
        gl.BindVertexArray(impl.m_rect_vao);
        gl.BindBuffer(GL_ARRAY_BUFFER, impl.m_instance_vbo);
        gl.BufferData(GL_ARRAY_BUFFER,
                      static_cast<GLsizeiptr>(impl.m_rect_scratch.size() * sizeof(RectInstanceGpu)),
                      impl.m_rect_scratch.data(), GL_STREAM_DRAW);
        gl.DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                               static_cast<GLsizei>(impl.m_rect_scratch.size()));
        ++impl.m_last_draw_calls;
    }

    // Pass 2: Analytical Sine-Wave Diagnostic Squiggles
    if (!commands.m_squiggles.empty()) {
        impl.m_squiggle_scratch.clear();
        impl.m_squiggle_scratch.reserve(commands.m_squiggles.size());
        for (const auto &s : commands.m_squiggles) {
            impl.m_squiggle_scratch.push_back(
                SquiggleInstanceGpu{s.m_x, s.m_y, s.m_width, s.m_amplitude, s.m_wavelength,
                                    static_cast<float>(s.m_color.m_r) / 255.0F,
                                    static_cast<float>(s.m_color.m_g) / 255.0F,
                                    static_cast<float>(s.m_color.m_b) / 255.0F,
                                    static_cast<float>(s.m_color.m_a) / 255.0F});
        }
        gl.UseProgram(impl.m_squiggle_prog);
        gl.Uniform2f(impl.m_squiggle_u_viewport, vw, vh);
        gl.BindVertexArray(impl.m_squiggle_vao);
        gl.BindBuffer(GL_ARRAY_BUFFER, impl.m_instance_vbo);
        gl.BufferData(
            GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(impl.m_squiggle_scratch.size() * sizeof(SquiggleInstanceGpu)),
            impl.m_squiggle_scratch.data(), GL_STREAM_DRAW);
        gl.DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                               static_cast<GLsizei>(impl.m_squiggle_scratch.size()));
        ++impl.m_last_draw_calls;
    }

    // Pass 3: R8 Linear-Gamma Monochrome Text
    if (!commands.m_mono_glyphs.empty() && impl.m_atlas_r8_tex != 0U) {
        const float inv_dim = 1.0F / static_cast<float>(atlas.WidthR8());
        impl.m_glyph_scratch.clear();
        impl.m_glyph_scratch.reserve(commands.m_mono_glyphs.size());
        for (const auto &g : commands.m_mono_glyphs) {
            impl.m_glyph_scratch.push_back(GlyphInstanceGpu{
                g.m_dst_x, g.m_dst_y, static_cast<float>(g.m_width), static_cast<float>(g.m_height),
                static_cast<float>(g.m_src_x) * inv_dim, static_cast<float>(g.m_src_y) * inv_dim,
                static_cast<float>(g.m_src_x + g.m_width) * inv_dim,
                static_cast<float>(g.m_src_y + g.m_height) * inv_dim,
                static_cast<float>(g.m_color.m_r) / 255.0F,
                static_cast<float>(g.m_color.m_g) / 255.0F,
                static_cast<float>(g.m_color.m_b) / 255.0F,
                static_cast<float>(g.m_color.m_a) / 255.0F});
        }
        gl.UseProgram(impl.m_glyph_r8_prog);
        gl.Uniform2f(impl.m_glyph_r8_u_viewport, vw, vh);
        gl.Uniform1i(impl.m_glyph_r8_u_atlas, 0);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, impl.m_atlas_r8_tex);
        gl.BindVertexArray(impl.m_glyph_vao);
        gl.BindBuffer(GL_ARRAY_BUFFER, impl.m_instance_vbo);
        gl.BufferData(
            GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(impl.m_glyph_scratch.size() * sizeof(GlyphInstanceGpu)),
            impl.m_glyph_scratch.data(), GL_STREAM_DRAW);
        gl.DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                               static_cast<GLsizei>(impl.m_glyph_scratch.size()));
        ++impl.m_last_draw_calls;
    }

    // Pass 4 (Conditional): RGBA8 Color Emojis
    if (!commands.m_color_glyphs.empty() && impl.m_atlas_rgba_tex != 0U) {
        const float inv_dim = 1.0F / static_cast<float>(atlas.WidthRgba());
        impl.m_glyph_scratch.clear();
        impl.m_glyph_scratch.reserve(commands.m_color_glyphs.size());
        for (const auto &g : commands.m_color_glyphs) {
            impl.m_glyph_scratch.push_back(GlyphInstanceGpu{
                g.m_dst_x, g.m_dst_y, static_cast<float>(g.m_width), static_cast<float>(g.m_height),
                static_cast<float>(g.m_src_x) * inv_dim, static_cast<float>(g.m_src_y) * inv_dim,
                static_cast<float>(g.m_src_x + g.m_width) * inv_dim,
                static_cast<float>(g.m_src_y + g.m_height) * inv_dim, 1.0F, 1.0F, 1.0F, 1.0F});
        }
        gl.UseProgram(impl.m_glyph_rgba_prog);
        gl.Uniform2f(impl.m_glyph_rgba_u_viewport, vw, vh);
        gl.Uniform1i(impl.m_glyph_rgba_u_atlas, 0);
        gl.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, impl.m_atlas_rgba_tex);
        gl.BindVertexArray(impl.m_glyph_vao);
        gl.BindBuffer(GL_ARRAY_BUFFER, impl.m_instance_vbo);
        gl.BufferData(
            GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(impl.m_glyph_scratch.size() * sizeof(GlyphInstanceGpu)),
            impl.m_glyph_scratch.data(), GL_STREAM_DRAW);
        gl.DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                               static_cast<GLsizei>(impl.m_glyph_scratch.size()));
        ++impl.m_last_draw_calls;
    }
}

void OpenGL33Backend::EndFrame() {
    m_impl->m_gl.BindVertexArray(0);
}

std::uint32_t OpenGL33Backend::LastFrameDrawCalls() const noexcept {
    return m_impl->m_last_draw_calls;
}
#else
struct OpenGL33Backend::Impl {};
OpenGL33Backend::OpenGL33Backend() : m_impl(std::make_unique<Impl>()) {}
OpenGL33Backend::~OpenGL33Backend() = default;
OpenGL33Backend::OpenGL33Backend(OpenGL33Backend &&) noexcept = default;
OpenGL33Backend &OpenGL33Backend::operator=(OpenGL33Backend &&) noexcept = default;
auto OpenGL33Backend::Create(GlProcAddressFn)
    -> std::expected<std::unique_ptr<OpenGL33Backend>, RenderError> {
    return std::unexpected(RenderError::BACKEND_INIT_FAILED);
}
void OpenGL33Backend::BeginFrame(ViewportSize) {}
void OpenGL33Backend::SetContentScale(float) noexcept {}
void OpenGL33Backend::SyncAtlas(GlyphAtlas &) {}
void OpenGL33Backend::SubmitCommands(const FrameCommandList &, const GlyphAtlas &) {}
void OpenGL33Backend::EndFrame() {}
std::uint32_t OpenGL33Backend::LastFrameDrawCalls() const noexcept {
    return 0U;
}
#endif

}  // namespace uyawa::render
