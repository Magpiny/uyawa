// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/editor_canvas.cpp
// Purpose:     Interactive owner-rendered editor canvas implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/editor_canvas.hpp"

#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/dcbuffer.h>
#include <wx/rawbmp.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "uyawa/platform/fs_atomic.hpp"
#include "uyawa/render/gpu_probe.hpp"
#include "uyawa/ui/font_catalog.hpp"

#ifndef _WIN32
#include <dlfcn.h>
#include <GL/gl.h>
#if defined(__WXGTK3__) && defined(UYAWA_HAS_GTK3_HEADERS)
#include <cairo.h>
#endif
#endif

namespace uyawa::ui {

namespace {

#ifndef _WIN32
[[nodiscard]] void *resolve_linux_gl_proc(const char *name) {
    using ProcFn = void *(*)(const char *);
    static ProcFn egl_get_proc = reinterpret_cast<ProcFn>(dlsym(RTLD_DEFAULT, "eglGetProcAddress"));
    static ProcFn glx_get_proc =
        reinterpret_cast<ProcFn>(dlsym(RTLD_DEFAULT, "glXGetProcAddressARB"));
    if (egl_get_proc != nullptr) {
        if (void *p = egl_get_proc(name); p != nullptr) {
            return p;
        }
    }
    if (glx_get_proc != nullptr) {
        if (void *p = glx_get_proc(name); p != nullptr) {
            return p;
        }
    }
    return dlsym(RTLD_DEFAULT, name);
}
#endif

[[nodiscard]] std::uint16_t compute_effective_font_px(int base_dip, float ui_scale) noexcept {
    const float scaled = static_cast<float>(base_dip) * std::clamp(ui_scale, 0.80F, 1.55F);
    return static_cast<std::uint16_t>(std::clamp(std::lround(scaled), 10L, 48L));
}

}  // namespace

EditorCanvas::EditorCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                           uyawa::core::TextBuffer initial_buffer,
                           CaretChangedCallback on_caret_changed, bool force_software)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxWANTS_CHARS | wxBORDER_NONE),
      m_registry(&registry),
      m_bus(std::move(initial_buffer)),
      m_on_caret_changed(std::move(on_caret_changed)),
      m_atlas(2048U, 256U) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetCursor(wxCursor(wxCURSOR_IBEAM));
    InitializeFonts();

    Bind(wxEVT_PAINT, &EditorCanvas::OnPaint, this);
    Bind(wxEVT_SIZE, &EditorCanvas::OnSize, this);
    Bind(wxEVT_SHOW, [this](wxShowEvent &evt) {
        if (evt.IsShown()) {
            OnHostShown();
        }
        evt.Skip();
    });
    Bind(wxEVT_MOUSEWHEEL, &EditorCanvas::OnMouseWheel, this);
    Bind(wxEVT_LEFT_DOWN, &EditorCanvas::OnLeftDown, this);
    Bind(wxEVT_LEFT_DCLICK, &EditorCanvas::OnLeftDClick, this);
    Bind(wxEVT_MOTION, &EditorCanvas::OnMouseMove, this);
    Bind(wxEVT_LEAVE_WINDOW, &EditorCanvas::OnMouseLeave, this);
    Bind(wxEVT_LEFT_UP, &EditorCanvas::OnLeftUp, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent &) {
        m_dragging_selection = false;
        m_dragging_scrollbar = false;
        m_dragging_hscrollbar = false;
        m_dragging_minimap = false;
        Refresh(false);
    });
    Bind(wxEVT_CHAR, &EditorCanvas::OnChar, this);
    Bind(wxEVT_KEY_DOWN, &EditorCanvas::OnKeyDown, this);

    InitializeGpuSurface(force_software);
}

EditorCanvas::~EditorCanvas() {
    m_alive->store(false);
    m_query_highlighter.StopAsyncWorker();
    if (m_blame_thread.joinable()) {
        m_blame_thread.request_stop();
        m_blame_thread.join();
    }
#ifndef _WIN32
    if (m_gl_surface != nullptr && m_gl_context != nullptr && m_gl_surface->IsShownOnScreen()) {
        m_gl_context->SetCurrent(*m_gl_surface);
    }
    m_gl_backend.reset();
    m_gl_context.reset();
#endif
}

void EditorCanvas::Refresh(bool eraseBackground, const wxRect *rect) {
#ifndef _WIN32
    if (m_gl_surface != nullptr && m_gl_surface->IsShown()) {
        m_gl_surface->Refresh(false);
        return;
    }
#endif
    wxWindow::Refresh(eraseBackground, rect);
}

wxWindow *EditorCanvas::InputSurface() noexcept {
#ifndef _WIN32
    if (m_gl_surface != nullptr && m_gl_surface->IsShown()) {
        return m_gl_surface;
    }
#endif
    return this;
}

void EditorCanvas::SetFocus() {
#ifndef _WIN32
    if (m_gl_surface != nullptr && m_gl_surface->IsShown()) {
        m_gl_surface->SetFocus();
        return;
    }
#endif
    wxWindow::SetFocus();
}

void EditorCanvas::OnHostShown() {
#ifndef _WIN32
    if (m_gl_surface != nullptr && m_gl_surface->IsShown()) {
        const wxSize sz = GetClientSize();
        if (sz.GetWidth() > 0 && sz.GetHeight() > 0 && m_gl_surface->GetSize() != sz) {
            m_gl_surface->SetSize(sz);
        }
        m_gl_surface->Refresh(false);
    }
#else
    m_backend.MarkAllDirty();
    Refresh(false);
#endif
    auto alive = m_alive;
    CallAfter([this, alive]() {
        if (!alive->load() || !IsShownOnScreen()) {
            return;
        }
#ifndef _WIN32
        if (m_gl_surface != nullptr && m_gl_surface->IsShown()) {
            const wxSize sz = GetClientSize();
            if (sz.GetWidth() > 0 && sz.GetHeight() > 0 && m_gl_surface->GetSize() != sz) {
                m_gl_surface->SetSize(sz);
            }
            m_gl_surface->Refresh(false);
            return;
        }
#endif
        m_backend.MarkAllDirty();
        Refresh(false);
    });
}

void EditorCanvas::InitializeGpuSurface(bool force_software) {
#ifndef _WIN32
    if (force_software) {
        return;
    }
#if defined(__WXGTK3__)
    // On GTK3 Wayland, wxGLCanvas creates a detached wl_subsurface that jumps on tab switches,
    // while GtkGLArea forces a blocking glReadPixels() GPU->CPU readback on every frame and traps
    // child pointer focus. Use our zero-copy Cairo + AVX2/SSE2 SIMD compositor on GTK3 Wayland
    // for instant <1 ms tab switching, zero jumps, and pixel-accurate gamma-corrected ink.
    const char *wl_dpy = std::getenv("WAYLAND_DISPLAY");
    const char *xdg_sess = std::getenv("XDG_SESSION_TYPE");
    const bool is_wayland = (wl_dpy != nullptr && wl_dpy[0] != '\0') ||
                            (xdg_sess != nullptr && std::string_view(xdg_sess) == "wayland");
    if (is_wayland) {
        return;
    }
#endif
    wxGLAttributes disp_attrs;
    disp_attrs.PlatformDefaults().RGBA().DoubleBuffer().EndList();
    if (!wxGLCanvas::IsDisplaySupported(disp_attrs)) {
        return;
    }
    m_gl_surface = new wxGLCanvas(this, disp_attrs, wxID_ANY, wxDefaultPosition, GetClientSize(),
                                  wxWANTS_CHARS | wxBORDER_NONE);
    m_gl_surface->SetBackgroundStyle(wxBG_STYLE_PAINT);
    m_gl_surface->SetCursor(wxCursor(wxCURSOR_IBEAM));

    wxGLContextAttrs ctx_attrs;
    ctx_attrs.PlatformDefaults().CoreProfile().OGLVersion(3, 3).EndList();
    m_gl_context = std::make_unique<wxGLContext>(m_gl_surface, nullptr, &ctx_attrs);
    if (!m_gl_context->IsOK()) {
        FallbackToCpuBackend();
        return;
    }

    m_gl_surface->Bind(wxEVT_PAINT, &EditorCanvas::OnGlPaint, this);
    m_gl_surface->Bind(wxEVT_MOUSEWHEEL, &EditorCanvas::OnMouseWheel, this);
    m_gl_surface->Bind(wxEVT_LEFT_DOWN, &EditorCanvas::OnLeftDown, this);
    m_gl_surface->Bind(wxEVT_LEFT_DCLICK, &EditorCanvas::OnLeftDClick, this);
    m_gl_surface->Bind(wxEVT_MOTION, &EditorCanvas::OnMouseMove, this);
    m_gl_surface->Bind(wxEVT_LEAVE_WINDOW, &EditorCanvas::OnMouseLeave, this);
    m_gl_surface->Bind(wxEVT_LEFT_UP, &EditorCanvas::OnLeftUp, this);
    m_gl_surface->Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent &) {
        m_dragging_selection = false;
        m_dragging_scrollbar = false;
        m_dragging_hscrollbar = false;
        m_dragging_minimap = false;
        Refresh(false);
    });
    m_gl_surface->Bind(wxEVT_CHAR, &EditorCanvas::OnChar, this);
    m_gl_surface->Bind(wxEVT_KEY_DOWN, &EditorCanvas::OnKeyDown, this);
#else
    (void)force_software;
#endif
}

void EditorCanvas::FallbackToCpuBackend() {
    m_gpu_active = false;
    m_gl_backend.reset();
#ifndef _WIN32
    m_gl_context.reset();
    if (m_gl_surface != nullptr) {
        m_gl_surface->Hide();
        m_gl_surface->Destroy();
        m_gl_surface = nullptr;
    }
#endif
    m_backend.MarkAllDirty();
    NotifyCaret();
    wxWindow::Refresh(false);
}

bool EditorCanvas::EnsureGpuInitialized() {
#ifndef _WIN32
    if (m_gpu_active) {
        return true;
    }
    if (m_gpu_init_attempted || m_gl_surface == nullptr || m_gl_context == nullptr) {
        return false;
    }
    if (!m_gl_surface->IsShownOnScreen()) {
        return false;
    }
    if (!m_gl_context->SetCurrent(*m_gl_surface)) {
        // On Wayland/GTK3, rapid tab switches can fire paint before the EGL subsurface finishes
        // mapping. Retry a few frames before permanently falling back to CPU.
        if (m_gpu_init_retries < 6U) {
            ++m_gpu_init_retries;
            return false;
        }
        m_gpu_init_attempted = true;
        FallbackToCpuBackend();
        return false;
    }
    m_gpu_init_attempted = true;

    // Disable blocking EGL VSync inside wxEVT_PAINT: GTK3/Wayland already paces
    // paints via GdkFrameClock, so eglSwapInterval(1) can stall subsurface commits
    // when pointer focus crosses between wxGLCanvas and GTK3 sibling widgets.
    using EglGetCurrentDisplayFn = void *(*)();
    using EglSwapIntervalFn = int (*)(void *, int);
    static auto egl_get_dpy =
        reinterpret_cast<EglGetCurrentDisplayFn>(dlsym(RTLD_DEFAULT, "eglGetCurrentDisplay"));
    static auto egl_swap_interval =
        reinterpret_cast<EglSwapIntervalFn>(dlsym(RTLD_DEFAULT, "eglSwapInterval"));
    if (egl_get_dpy != nullptr && egl_swap_interval != nullptr) {
        if (void *dpy = egl_get_dpy(); dpy != nullptr) {
            (void)egl_swap_interval(dpy, 0);
        }
    }

    const char *raw_renderer = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    const char *raw_vendor = reinterpret_cast<const char *>(glGetString(GL_VENDOR));
    uyawa::render::GpuAdapterDescriptor adapter;
    adapter.m_renderer = raw_renderer != nullptr ? std::string(raw_renderer) : std::string{};
    adapter.m_vendor = raw_vendor != nullptr ? std::string(raw_vendor) : std::string{};
    adapter.m_api_available = !adapter.m_renderer.empty();

    const auto decision =
        uyawa::render::select_render_backend(uyawa::render::RendererPreference::AUTO, adapter,
                                             uyawa::render::SelectedBackendKind::OPENGL33);
    if (decision.m_kind != uyawa::render::SelectedBackendKind::OPENGL33) {
        FallbackToCpuBackend();
        return false;
    }

    auto created = uyawa::render::OpenGL33Backend::Create(&resolve_linux_gl_proc);
    if (!created) {
        FallbackToCpuBackend();
        return false;
    }
    m_gl_backend = std::move(*created);
    m_gpu_renderer_name = adapter.m_renderer;
    m_gpu_active = true;
    NotifyCaret();
    return true;
#else
    return false;
#endif
}

void EditorCanvas::OnGlPaint(wxPaintEvent & /*evt*/) {
#ifndef _WIN32
    if (m_gl_surface == nullptr) {
        return;
    }
    wxPaintDC dc(m_gl_surface);
    wxSize client = m_gl_surface->GetClientSize();
    if (client.GetWidth() <= 0 || client.GetHeight() <= 0) {
        const wxSize parent_sz = GetClientSize();
        if (parent_sz.GetWidth() > 0 && parent_sz.GetHeight() > 0) {
            m_gl_surface->SetSize(parent_sz);
            auto alive = m_alive;
            CallAfter([this, alive]() {
                if (alive->load() && m_gl_surface != nullptr && IsShownOnScreen()) {
                    m_gl_surface->Refresh(false);
                }
            });
        }
        return;
    }
    if (!EnsureGpuInitialized()) {
        if (m_gl_surface != nullptr && !m_gpu_init_attempted && IsShownOnScreen()) {
            auto alive = m_alive;
            CallAfter([this, alive]() {
                if (alive->load() && m_gl_surface != nullptr && IsShownOnScreen()) {
                    m_gl_surface->Refresh(false);
                }
            });
        }
        return;
    }
    if (!m_gl_context->SetCurrent(*m_gl_surface)) {
        // Transient Wayland EGL subsurface remap during fast tab switching: schedule retry.
        auto alive = m_alive;
        CallAfter([this, alive]() {
            if (alive->load() && m_gl_surface != nullptr && IsShownOnScreen()) {
                m_gl_surface->Refresh(false);
            }
        });
        return;
    }

    const uyawa::render::ViewportSize vp{static_cast<std::uint32_t>(client.GetWidth()),
                                         static_cast<std::uint32_t>(client.GetHeight())};
    m_gl_backend->SetContentScale(static_cast<float>(m_gl_surface->GetContentScaleFactor()));
    m_gl_backend->BeginFrame(vp);
    const std::uint64_t atlas_gen_before = m_atlas.Generation();
    BuildFrameCommands(vp);
    if (m_atlas.Generation() != atlas_gen_before) {
        // Atlas wrapped mid-frame: rebuild once so every glyph shares the current atlas generation.
        BuildFrameCommands(vp);
    }
    m_gl_backend->SyncAtlas(m_atlas);
    m_gl_backend->SubmitCommands(m_commands, m_atlas);
    m_gl_backend->EndFrame();
    m_gl_surface->SwapBuffers();
#endif
}

void EditorCanvas::InitializeFonts() {
    auto created = uyawa::render::FontManager::Create();
    if (!created) {
        return;
    }
    m_fonts = std::move(*created);
    m_fonts.SetStyle(m_config.m_font_bold, m_config.m_font_italic);
    const std::filesystem::path primary_path = m_config.m_font_path.empty()
                                                   ? find_default_coding_font().m_file_path
                                                   : m_config.m_font_path;
    const auto px = compute_effective_font_px(FromDIP(static_cast<int>(m_config.m_font_size)),
                                              m_config.m_ui_scale);
    if (!primary_path.empty()) {
        m_has_font = m_fonts.LoadFaceFromFile(primary_path, px).has_value();
    }
    // Append up to 3 installed Nerd Font, Unicode symbol, and emoji fallback faces
    // so tab creation remains instantaneous while covering symbols and ligatures.
    if (m_has_font) {
        std::size_t loaded_fb = 0U;
        for (const auto &fb : discover_symbol_fallback_fonts()) {
            if (fb != primary_path && m_fonts.LoadFaceFromFile(fb, px).has_value()) {
                ++loaded_fb;
                if (loaded_fb >= 3U) {
                    break;
                }
            }
        }
    }
}

float EditorCanvas::LineHeightPx() const noexcept {
    if (!m_has_font) {
        return 20.0F;
    }
    return std::max(16.0F, m_fonts.PrimaryMetrics().m_line_height + 4.0F);
}

float EditorCanvas::GutterWidthPx() const {
    if (!m_config.m_show_line_numbers) {
        return 0.0F;
    }
    const float scale = std::clamp(m_config.m_ui_scale, 0.80F, 1.55F);
    const auto lines = std::max<std::size_t>(1U, m_bus.Buffer().LineCount());
    std::size_t digits = 1U;
    for (std::size_t v = lines; v >= 10U; v /= 10U) {
        ++digits;
    }
    const std::size_t min_digits = std::max<std::size_t>(3U, digits);
    const float cell_w =
        m_has_font ? std::max(7.0F, m_fonts.PrimaryMetrics().m_cell_width) : (9.0F * scale);
    const float git_col_w = static_cast<float>(FromDIP(10)) * scale;
    const float num_col_w =
        (static_cast<float>(min_digits) * cell_w) + static_cast<float>(FromDIP(6));
    const float diag_col_w = static_cast<float>(FromDIP(10)) * scale;
    const float fold_col_w = static_cast<float>(FromDIP(10)) * scale;
    return git_col_w + num_col_w + diag_col_w + fold_col_w;
}

void EditorCanvas::ApplyTheme() {
    m_backend.MarkAllDirty();
    Refresh(false);
}

std::string_view EditorCanvas::VimModeBadge() const noexcept {
    if (!m_config.m_vim_mode) {
        return {};
    }
    switch (m_vim_state) {
        case VimModeState::NORMAL:
            return "VIM: NORMAL";
        case VimModeState::INSERT:
            return "VIM: INSERT";
        case VimModeState::VISUAL:
            return "VIM: VISUAL";
    }
    return "VIM: NORMAL";
}

wxRect EditorCanvas::ComputeMinimapRect(wxSize client) const {
    if (!m_config.m_show_minimap || client.GetWidth() < FromDIP(460) || client.GetHeight() < 80) {
        return {};
    }
    const int sb_w = FromDIP(14);
    const int mm_w = FromDIP(82);
    return wxRect(client.GetWidth() - sb_w - mm_w, 0, mm_w, client.GetHeight());
}

void EditorCanvas::ScrollFromMinimapY(int y_px, const wxRect &mm_rect) {
    if (mm_rect.IsEmpty()) {
        return;
    }
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    if (!sb.m_visible) {
        return;
    }
    const auto total_lines = m_bus.Buffer().LineCount();
    const auto mm_rows =
        std::min<std::size_t>(total_lines, static_cast<std::size_t>(mm_rect.GetHeight() / 3));
    const float content_h = std::max(1.0F, static_cast<float>(mm_rows * 3U));
    const float ratio =
        std::clamp(static_cast<float>(y_px - mm_rect.GetTop()) / content_h, 0.0F, 1.0F);
    m_scroll_y = ratio * sb.m_max_scroll;
}

void EditorCanvas::TriggerAsyncGitBlame(std::uint32_t zero_based_row) {
    if (!m_config.m_show_git_blame || !m_file_path.has_value()) {
        m_blame_text.clear();
        m_blame_full_text.clear();
        m_blame_row = UINT32_MAX;
        return;
    }
    if (zero_based_row == m_blame_row) {
        return;
    }
    m_blame_row = zero_based_row;
    m_blame_text.clear();
    m_blame_full_text.clear();
    const auto path = *m_file_path;
    const std::uint32_t one_based = zero_based_row + 1U;
    if (m_blame_thread.joinable()) {
        m_blame_thread.request_stop();
        m_blame_thread.join();
    }
    m_blame_thread = std::jthread([this, path, zero_based_row, one_based](std::stop_token stop) {
        if (stop.stop_requested()) {
            return;
        }
        const auto info = uyawa::services::read_git_blame_line(path, one_based);
        if (stop.stop_requested() || !info.has_value()) {
            return;
        }
        std::string full_text = info->m_author;
        if (!info->m_relative_time.empty()) {
            full_text += " · " + info->m_relative_time;
        }
        if (!info->m_summary.empty()) {
            full_text += " · " + info->m_summary;
        }
        std::string short_text = info->m_author;
        if (!info->m_relative_time.empty()) {
            short_text += " · " + info->m_relative_time;
        }
        if (!info->m_summary.empty()) {
            short_text += " · " + info->m_summary;
        }
        auto alive = m_alive;
        CallAfter([this, alive, zero_based_row, short_text = std::move(short_text),
                   full_text = std::move(full_text)]() {
            if (!alive->load()) {
                return;
            }
            if (m_blame_row == zero_based_row) {
                m_blame_text = short_text;
                m_blame_full_text = full_text;
                Refresh(false);
            }
        });
    });
}

void EditorCanvas::ApplyConfig(const EditorCanvasConfig &config) {
    const auto old_px = compute_effective_font_px(FromDIP(static_cast<int>(m_config.m_font_size)),
                                                  m_config.m_ui_scale);
    const auto new_px =
        compute_effective_font_px(FromDIP(static_cast<int>(config.m_font_size)), config.m_ui_scale);
    const bool font_path_changed = (config.m_font_path != m_config.m_font_path);
    const bool font_size_changed = (new_px != old_px);
    const bool font_style_changed = (config.m_font_bold != m_config.m_font_bold ||
                                     config.m_font_italic != m_config.m_font_italic);
    const bool lig_changed = (config.m_enable_ligatures != m_config.m_enable_ligatures);
    const bool vim_toggled = (config.m_vim_mode != m_config.m_vim_mode);
    m_config = config;
    if (vim_toggled) {
        m_vim_state = VimModeState::NORMAL;
        m_vim_pending_op = '\0';
        NotifyCaret();
    }
    if (font_path_changed || font_size_changed) {
        m_shaper.Clear();
        m_atlas.Clear();
        InitializeFonts();
    } else if (font_style_changed) {
        m_fonts.SetStyle(m_config.m_font_bold, m_config.m_font_italic);
        m_atlas.Clear();
    } else if (lig_changed) {
        m_shaper.Clear();
    }
    m_backend.MarkAllDirty();
    Refresh(false);
}

void EditorCanvas::SelectActiveSearchMatch() {
    if (!m_active_match_index.has_value() || *m_active_match_index >= m_search_matches.size()) {
        return;
    }
    const auto &m = m_search_matches[*m_active_match_index];
    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(m.m_range.m_start, m.m_range.m_end));
    EnsurePrimaryCaretVisible();
    NotifyCaret();
}

std::size_t EditorCanvas::SetSearchMatches(std::vector<uyawa::services::SearchMatch> matches,
                                           SearchJumpPolicy jump) {
    m_search_matches = std::move(matches);
    if (m_search_matches.empty()) {
        m_active_match_index.reset();
        Refresh(false);
        return 0U;
    }

    const auto caret = m_bus.Selections().Primary().m_head;
    std::size_t nearest = 0U;
    for (std::size_t i = 0U; i < m_search_matches.size(); ++i) {
        if (m_search_matches[i].m_range.m_start >= caret) {
            nearest = i;
            break;
        }
    }
    m_active_match_index = nearest;
    if (jump == SearchJumpPolicy::JUMP_TO_NEAREST) {
        SelectActiveSearchMatch();
    }
    Refresh(false);
    return m_search_matches.size();
}

void EditorCanvas::ClearSearchMatches() {
    if (!m_search_matches.empty() || m_active_match_index.has_value()) {
        m_search_matches.clear();
        m_active_match_index.reset();
        Refresh(false);
    }
}

std::optional<std::size_t> EditorCanvas::FindNextMatch() {
    if (m_search_matches.empty()) {
        m_active_match_index.reset();
        return std::nullopt;
    }
    if (!m_active_match_index.has_value()) {
        m_active_match_index = 0U;
    } else {
        m_active_match_index = (*m_active_match_index + 1U) % m_search_matches.size();
    }
    SelectActiveSearchMatch();
    Refresh(false);
    return m_active_match_index;
}

std::optional<std::size_t> EditorCanvas::FindPreviousMatch() {
    if (m_search_matches.empty()) {
        m_active_match_index.reset();
        return std::nullopt;
    }
    if (!m_active_match_index.has_value()) {
        m_active_match_index = m_search_matches.size() - 1U;
    } else {
        m_active_match_index =
            (*m_active_match_index + m_search_matches.size() - 1U) % m_search_matches.size();
    }
    SelectActiveSearchMatch();
    Refresh(false);
    return m_active_match_index;
}

bool EditorCanvas::ReplaceCurrentMatch(std::string_view replacement) {
    if (!m_active_match_index.has_value() || *m_active_match_index >= m_search_matches.size()) {
        return false;
    }
    const auto range = m_search_matches[*m_active_match_index].m_range;
    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(range.m_start, range.m_end));
    const auto res =
        m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                       uyawa::core::CommandPayload{.m_text = std::string(replacement)});
    if (!res) {
        return false;
    }
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
    return true;
}

std::size_t EditorCanvas::ReplaceAllMatches(std::string_view replacement) {
    if (m_search_matches.empty()) {
        return 0U;
    }
    const std::size_t count = m_search_matches.size();
    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(m_search_matches[0].m_range.m_start,
                                                              m_search_matches[0].m_range.m_end));
    for (std::size_t i = 1U; i < m_search_matches.size(); ++i) {
        m_bus.Selections().Add(uyawa::core::Selection::Span(m_search_matches[i].m_range.m_start,
                                                            m_search_matches[i].m_range.m_end));
    }
    const auto res =
        m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                       uyawa::core::CommandPayload{.m_text = std::string(replacement)});
    if (!res) {
        return 0U;
    }
    m_search_matches.clear();
    m_active_match_index.reset();
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
    return count;
}

void EditorCanvas::SetLanguage(uyawa::syntax::LanguageId lang) {
    m_language = lang;
    (void)m_query_highlighter.LoadLanguage(lang);
    m_parsed_version = UINT64_MAX;
    Refresh(false);
}

auto EditorCanvas::SaveToDisk(const std::filesystem::path &path)
    -> std::expected<void, uyawa::core::IoError> {
    const std::string content = m_bus.Buffer().SerializeForDisk();
    auto res = uyawa::platform::write_file_atomic(path, content);
    if (!res) {
        return std::unexpected(res.error());
    }
    m_file_path = path;
    m_bus.MarkSaved();
    if (!m_diff_base_is_git_head) {
        SetDiffBaseText(content, false);
    }
    return {};
}

void EditorCanvas::SetDiffBaseText(std::string_view base_utf8, bool is_git_head) {
    m_diff_base_lines = uyawa::services::split_lines_utf8(base_utf8);
    m_diff_base_is_git_head = is_git_head;
    m_fold_diff_version = UINT64_MAX;
    Refresh(false);
}

void EditorCanvas::ToggleFoldAtCursor() {
    RefreshFoldAndDiffState();
    const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
    if (!pt) {
        return;
    }
    if (m_display_map.ToggleFoldAt(pt->m_row)) {
        EnsurePrimaryCaretVisible();
        Refresh(false);
    }
}

void EditorCanvas::FoldAll() {
    RefreshFoldAndDiffState();
    m_display_map.FoldAll();
    m_scroll_y = 0.0F;
    Refresh(false);
}

void EditorCanvas::UnfoldAll() {
    RefreshFoldAndDiffState();
    m_display_map.UnfoldAll();
    EnsurePrimaryCaretVisible();
    Refresh(false);
}

void EditorCanvas::SetLspDiagnostics(std::vector<uyawa::lsp::UnifiedDiagnostic> diagnostics) {
    m_lsp_diagnostics = std::move(diagnostics);
    std::uint32_t errs = 0U;
    std::uint32_t warns = 0U;
    std::uint32_t infos = 0U;
    for (const auto &d : m_lsp_diagnostics) {
        if (d.m_severity == uyawa::lsp::DiagnosticSeverity::ERR) {
            ++errs;
        } else if (d.m_severity == uyawa::lsp::DiagnosticSeverity::WARNING) {
            ++warns;
        } else {
            ++infos;
        }
    }
    m_error_count = errs;
    m_warning_count = warns;
    m_info_count = infos;
    NotifyCaret();
    m_backend.MarkAllDirty();
    Refresh(false);
}

uyawa::core::Utf16Point EditorCanvas::PrimaryCaretUtf16Point() const {
    const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
    if (!pt) {
        return {};
    }
    return uyawa::core::Utf16Point{pt->m_row, pt->m_column};
}

void EditorCanvas::InsertCompletionText(std::string_view insert_text) {
    if (insert_text.empty()) {
        return;
    }
    const auto head = m_bus.Selections().Primary().m_head;
    const auto pt = m_bus.Buffer().ByteToPoint(head);
    if (pt) {
        if (const auto lr = m_bus.Buffer().LineByteRange(pt->m_row); lr) {
            const auto line_text = m_bus.Buffer().LineText(pt->m_row).value_or(std::string{});
            const std::size_t col = std::min<std::size_t>(head - lr->m_start, line_text.size());
            std::size_t start_col = col;
            while (start_col > 0U &&
                   (std::isalnum(static_cast<unsigned char>(line_text[start_col - 1U])) != 0 ||
                    line_text[start_col - 1U] == '_')) {
                --start_col;
            }
            m_bus.Selections().SetSingle(
                uyawa::core::Selection::Span(lr->m_start + start_col, head));
        }
    }
    (void)m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                         uyawa::core::CommandPayload{.m_text = std::string(insert_text)});
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::RefreshFoldAndDiffState() {
    const auto ver = m_bus.Buffer().Version();
    if (ver == m_fold_diff_version) {
        return;
    }
    const bool had_prior = (m_fold_diff_version != UINT64_MAX);
    m_fold_diff_version = ver;
    if (had_prior && m_on_buffer_changed) {
        m_on_buffer_changed(ver);
    }
    if (m_bus.Buffer().ByteLength() > (2ULL * 1024ULL * 1024ULL)) {
        m_gutter_markers.clear();
        return;
    }
    m_display_map.SetFoldRegions(uyawa::core::DisplayMap::ComputeBraceFoldRegions(m_bus.Buffer()));
    if (!m_diff_base_lines.empty()) {
        const auto cur_lines = uyawa::services::split_lines_utf8(m_bus.Buffer().FullText());
        const auto hunks = uyawa::services::compute_line_diff(m_diff_base_lines, cur_lines);
        m_gutter_markers = uyawa::services::project_gutter_markers(
            hunks, static_cast<uyawa::core::LineIndex>(cur_lines.size()));
    } else {
        m_gutter_markers.clear();
    }
}

void EditorCanvas::Undo() {
    (void)m_bus.Dispatch(uyawa::core::CommandId::UNDO);
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::Redo() {
    (void)m_bus.Dispatch(uyawa::core::CommandId::REDO);
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::Cut() {
    CopyToClipboard();
    (void)m_bus.Dispatch(uyawa::core::CommandId::ERASE_BACKWARD);
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::Copy() {
    CopyToClipboard();
}

void EditorCanvas::Paste() {
    PasteFromClipboard();
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::SelectAll() {
    (void)m_bus.Dispatch(uyawa::core::CommandId::SELECT_ALL);
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::SelectNextOccurrence() {
    (void)m_bus.Dispatch(uyawa::core::CommandId::SELECT_NEXT_OCCURRENCE);
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::DuplicateLine() {
    (void)m_bus.Dispatch(uyawa::core::CommandId::DUPLICATE_LINE);
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::ToggleLineComment() {
    std::string prefix = "//";
    switch (m_language) {
        case uyawa::syntax::LanguageId::PYTHON:
        case uyawa::syntax::LanguageId::BASH:
        case uyawa::syntax::LanguageId::CMAKE:
        case uyawa::syntax::LanguageId::ELIXIR:
        case uyawa::syntax::LanguageId::R:
            prefix = "#";
            break;
        case uyawa::syntax::LanguageId::SQL:
            prefix = "--";
            break;
        case uyawa::syntax::LanguageId::C:
        case uyawa::syntax::LanguageId::CPP:
        case uyawa::syntax::LanguageId::RUST:
        case uyawa::syntax::LanguageId::JAVASCRIPT:
        case uyawa::syntax::LanguageId::TYPESCRIPT:
        case uyawa::syntax::LanguageId::GO:
        case uyawa::syntax::LanguageId::QML:
        case uyawa::syntax::LanguageId::KOTLIN:
        case uyawa::syntax::LanguageId::JSON:
        case uyawa::syntax::LanguageId::MARKDOWN:
        case uyawa::syntax::LanguageId::HTML:
        case uyawa::syntax::LanguageId::CSS:
        case uyawa::syntax::LanguageId::PLAIN_TEXT:
            prefix = "//";
            break;
    }

    const auto sel_range = m_bus.Selections().Primary().Range();
    const auto start_pt = m_bus.Buffer().ByteToPoint(sel_range.m_start);
    const auto end_pt = m_bus.Buffer().ByteToPoint(sel_range.m_end);
    if (!start_pt || !end_pt) {
        return;
    }
    const auto first_row = start_pt->m_row;
    const auto last_row = end_pt->m_row;
    const auto r_start = m_bus.Buffer().LineByteRange(first_row);
    const auto r_end = m_bus.Buffer().LineByteRange(last_row);
    if (!r_start || !r_end) {
        return;
    }

    bool all_commented = true;
    for (auto row = first_row; row <= last_row; ++row) {
        const auto text = m_bus.Buffer().LineText(row).value_or(std::string{});
        const auto pos = text.find_first_not_of(" \t");
        if (pos == std::string::npos) {
            continue;
        }
        if (text.compare(pos, prefix.size(), prefix) != 0) {
            all_commented = false;
            break;
        }
    }

    std::string rebuilt;
    for (auto row = first_row; row <= last_row; ++row) {
        if (row > first_row) {
            rebuilt.push_back('\n');
        }
        std::string text = m_bus.Buffer().LineText(row).value_or(std::string{});
        const auto pos = text.find_first_not_of(" \t");
        if (pos != std::string::npos) {
            if (all_commented) {
                std::size_t erase_len = prefix.size();
                if (pos + erase_len < text.size() && text[pos + erase_len] == ' ') {
                    ++erase_len;
                }
                text.erase(pos, erase_len);
            } else {
                text.insert(pos, prefix + " ");
            }
        }
        rebuilt += text;
    }

    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(r_start->m_start, r_end->m_end));
    (void)m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                         uyawa::core::CommandPayload{.m_text = std::move(rebuilt)});
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::MoveLineUp() {
    const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
    if (!pt || pt->m_row == 0U) {
        return;
    }
    const auto row = pt->m_row;
    const auto above_r = m_bus.Buffer().LineByteRange(row - 1U);
    const auto cur_r = m_bus.Buffer().LineByteRange(row);
    if (!above_r || !cur_r) {
        return;
    }
    const std::string above_txt = m_bus.Buffer().LineText(row - 1U).value_or(std::string{});
    const std::string cur_txt = m_bus.Buffer().LineText(row).value_or(std::string{});
    const std::string swapped = cur_txt + "\n" + above_txt;
    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(above_r->m_start, cur_r->m_end));
    (void)m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                         uyawa::core::CommandPayload{.m_text = swapped});
    const auto new_col =
        std::min<std::uint32_t>(pt->m_column, static_cast<std::uint32_t>(cur_txt.size()));
    m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(above_r->m_start + new_col));
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::MoveLineDown() {
    const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
    if (!pt || pt->m_row + 1U >= m_bus.Buffer().LineCount()) {
        return;
    }
    const auto row = pt->m_row;
    const auto cur_r = m_bus.Buffer().LineByteRange(row);
    const auto below_r = m_bus.Buffer().LineByteRange(row + 1U);
    if (!cur_r || !below_r) {
        return;
    }
    const std::string cur_txt = m_bus.Buffer().LineText(row).value_or(std::string{});
    const std::string below_txt = m_bus.Buffer().LineText(row + 1U).value_or(std::string{});
    const std::string swapped = below_txt + "\n" + cur_txt;
    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(cur_r->m_start, below_r->m_end));
    (void)m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                         uyawa::core::CommandPayload{.m_text = swapped});
    const auto new_start = cur_r->m_start + below_txt.size() + 1U;
    const auto new_col =
        std::min<std::uint32_t>(pt->m_column, static_cast<std::uint32_t>(cur_txt.size()));
    m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(new_start + new_col));
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::GoToLineColumn(std::uint32_t one_based_line, std::uint32_t one_based_col) {
    const auto total = m_bus.Buffer().LineCount();
    if (total == 0U) {
        return;
    }
    const auto row = std::min<uyawa::core::LineIndex>(
        one_based_line > 0U ? (one_based_line - 1U) : 0U, total - 1U);
    const auto range = m_bus.Buffer().LineByteRange(row);
    if (!range) {
        return;
    }
    const auto col = one_based_col > 0U ? (one_based_col - 1U) : 0U;
    const auto offset = std::min(range->m_end, range->m_start + col);
    m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(offset));

    // Center target row in viewport (accounting for folded visual rows).
    RefreshFoldAndDiffState();
    const auto vrow = m_display_map.BufferLineToVisualRow(row);
    const float view_h = static_cast<float>(GetClientSize().GetHeight());
    const float target_y = static_cast<float>(vrow) * LineHeightPx();
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    m_scroll_y =
        std::clamp(target_y - (view_h * 0.4F), 0.0F, sb.m_visible ? sb.m_max_scroll : 0.0F);
    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

bool EditorCanvas::GoToNextDiagnostic() {
    if (m_lsp_diagnostics.empty()) {
        return false;
    }
    const auto pt = m_bus.Buffer()
                        .ByteToPoint(m_bus.Selections().Primary().m_head)
                        .value_or(uyawa::core::Point{});
    const uyawa::lsp::UnifiedDiagnostic *next_after = nullptr;
    const uyawa::lsp::UnifiedDiagnostic *first_overall = nullptr;
    for (const auto &d : m_lsp_diagnostics) {
        if (first_overall == nullptr || d.m_start.m_row < first_overall->m_start.m_row ||
            (d.m_start.m_row == first_overall->m_start.m_row &&
             d.m_start.m_column < first_overall->m_start.m_column)) {
            first_overall = &d;
        }
        const bool is_after = (d.m_start.m_row > pt.m_row) ||
                              (d.m_start.m_row == pt.m_row && d.m_start.m_column > pt.m_column);
        if (is_after && (next_after == nullptr || d.m_start.m_row < next_after->m_start.m_row ||
                         (d.m_start.m_row == next_after->m_start.m_row &&
                          d.m_start.m_column < next_after->m_start.m_column))) {
            next_after = &d;
        }
    }
    const auto *target = next_after != nullptr ? next_after : first_overall;
    if (target == nullptr) {
        return false;
    }
    GoToLineColumn(static_cast<std::uint32_t>(target->m_start.m_row + 1U),
                   static_cast<std::uint32_t>(target->m_start.m_column + 1U));
    return true;
}

EditorCanvas::ScrollbarGeometry EditorCanvas::ComputeHScrollbarGeometry(wxSize client) const {
    ScrollbarGeometry hsb;
    if (!m_has_font || client.GetWidth() <= 0 || client.GetHeight() <= 0) {
        return hsb;
    }
    const float gutter_w = GutterWidthPx();
    const float pad_left = static_cast<float>(FromDIP(uyawa::theme::space::MD));
    const float view_w =
        static_cast<float>(client.GetWidth()) - gutter_w - static_cast<float>(FromDIP(14));
    if (view_w <= 32.0F) {
        return hsb;
    }
    const float max_line_px = pad_left +
                              (static_cast<float>(m_bus.Buffer().MaxLineBytes()) *
                               m_fonts.PrimaryMetrics().m_cell_width) +
                              static_cast<float>(FromDIP(48));
    if (max_line_px <= view_w) {
        return hsb;
    }
    const int track_h = FromDIP(12);
    const float thumb_w =
        std::max(static_cast<float>(FromDIP(28)), (view_w / max_line_px) * view_w);
    const float max_scroll = std::max(1.0F, max_line_px - view_w);
    const float clamped = std::clamp(m_scroll_x, 0.0F, max_scroll);
    const float thumb_x = gutter_w + ((clamped / max_scroll) * (view_w - thumb_w));

    hsb.m_visible = true;
    hsb.m_max_scroll = max_scroll;
    hsb.m_track = wxRect(static_cast<int>(gutter_w), client.GetHeight() - track_h,
                         static_cast<int>(view_w), track_h);
    hsb.m_thumb = wxRect(static_cast<int>(std::round(thumb_x)), client.GetHeight() - track_h,
                         static_cast<int>(std::round(thumb_w)), track_h);
    return hsb;
}

void EditorCanvas::ScrollFromHThumbLeft(int thumb_left_px, const ScrollbarGeometry &hsb) {
    if (!hsb.m_visible) {
        return;
    }
    const float travel =
        std::max(1.0F, static_cast<float>(hsb.m_track.GetWidth() - hsb.m_thumb.GetWidth()));
    const float rel = static_cast<float>(thumb_left_px - hsb.m_track.GetLeft());
    const float clamped = std::clamp(rel, 0.0F, travel);
    m_scroll_x = (clamped / travel) * hsb.m_max_scroll;
}

std::optional<std::pair<uyawa::core::ByteOffset, uyawa::core::ByteOffset>>
EditorCanvas::FindMatchingBrackets() const {
    const auto total = m_bus.Buffer().ByteLength();
    if (total == 0U) {
        return std::nullopt;
    }
    const auto head = m_bus.Selections().Primary().m_head;
    auto char_at = [&](uyawa::core::ByteOffset off) -> char {
        if (off >= total) {
            return '\0';
        }
        const auto s = m_bus.Buffer().SliceText(uyawa::core::ByteRange{off, off + 1U});
        return (s && !s->empty()) ? (*s)[0] : '\0';
    };

    uyawa::core::ByteOffset probe = head;
    char ch = char_at(head);
    auto is_bracket = [](char c) {
        return c == '(' || c == ')' || c == '[' || c == ']' || c == '{' || c == '}';
    };
    if (!is_bracket(ch) && head > 0U) {
        const char prev = char_at(head - 1U);
        if (is_bracket(prev)) {
            probe = head - 1U;
            ch = prev;
        }
    }
    if (!is_bracket(ch)) {
        return std::nullopt;
    }

    const bool forward = (ch == '(' || ch == '[' || ch == '{');
    const char target = (ch == '(')   ? ')'
                        : (ch == '[') ? ']'
                        : (ch == '{') ? '}'
                        : (ch == ')') ? '('
                        : (ch == ']') ? '['
                                      : '{';

    constexpr std::uint64_t kMaxWindow = 32768ULL;
    if (forward) {
        const auto win_end = std::min(total, probe + kMaxWindow);
        const auto slice = m_bus.Buffer().SliceText(uyawa::core::ByteRange{probe, win_end});
        if (!slice) {
            return std::nullopt;
        }
        int depth = 0;
        for (std::size_t i = 0U; i < slice->size(); ++i) {
            if ((*slice)[i] == ch) {
                ++depth;
            } else if ((*slice)[i] == target) {
                if (--depth == 0) {
                    return std::make_pair(probe, probe + i);
                }
            }
        }
    } else {
        const auto win_start = probe > kMaxWindow ? (probe - kMaxWindow) : 0ULL;
        const auto slice = m_bus.Buffer().SliceText(uyawa::core::ByteRange{win_start, probe + 1U});
        if (!slice) {
            return std::nullopt;
        }
        int depth = 0;
        for (std::size_t i = slice->size(); i-- > 0U;) {
            if ((*slice)[i] == ch) {
                ++depth;
            } else if ((*slice)[i] == target) {
                if (--depth == 0) {
                    return std::make_pair(win_start + i, probe);
                }
            }
        }
    }
    return std::nullopt;
}

EditorCanvas::ScrollbarGeometry EditorCanvas::ComputeScrollbarGeometry(wxSize client) const {
    ScrollbarGeometry sb;
    const float vh = static_cast<float>(client.GetHeight());
    if (client.GetWidth() <= 0 || vh <= 16.0F) {
        return sb;
    }

    const float line_h = LineHeightPx();
    const float pad_top = static_cast<float>(FromDIP(uyawa::theme::space::SM));
    const auto vis_lines = m_display_map.VisualRowCount(m_bus.Buffer().LineCount());
    const float doc_h = pad_top + (static_cast<float>(vis_lines) * line_h) + line_h;
    if (doc_h <= vh) {
        return sb;
    }

    const int track_w = FromDIP(14);
    const float thumb_h = std::max(static_cast<float>(FromDIP(28)), (vh / doc_h) * vh);
    const float max_scroll = std::max(1.0F, doc_h - vh);
    const float clamped_scroll = std::clamp(m_scroll_y, 0.0F, max_scroll);
    const float thumb_y = (clamped_scroll / max_scroll) * (vh - thumb_h);

    sb.m_visible = true;
    sb.m_max_scroll = max_scroll;
    sb.m_track = wxRect(client.GetWidth() - track_w, 0, track_w, client.GetHeight());
    sb.m_thumb = wxRect(client.GetWidth() - track_w, static_cast<int>(std::round(thumb_y)), track_w,
                        static_cast<int>(std::round(thumb_h)));
    return sb;
}

void EditorCanvas::ScrollFromThumbTop(int thumb_top_px, const ScrollbarGeometry &sb) {
    if (!sb.m_visible) {
        return;
    }
    const float travel =
        std::max(1.0F, static_cast<float>(sb.m_track.GetHeight() - sb.m_thumb.GetHeight()));
    const float clamped_top = std::clamp(static_cast<float>(thumb_top_px), 0.0F, travel);
    m_scroll_y = (clamped_top / travel) * sb.m_max_scroll;
}

void EditorCanvas::NotifyCaret() {
    const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
    if (pt) {
        TriggerAsyncGitBlame(pt->m_row);
        if (m_on_caret_changed) {
            m_on_caret_changed(pt->m_row + 1U, pt->m_column + 1U, m_bus.Selections().Count());
        }
    }
}

void EditorCanvas::EnsurePrimaryCaretVisible() {
    const wxSize client = GetClientSize();
    if (client.GetHeight() <= 0) {
        return;
    }
    const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
    if (!pt) {
        return;
    }
    const float line_h = LineHeightPx();
    const float pad_top = static_cast<float>(FromDIP(uyawa::theme::space::SM));
    const auto vrow = m_display_map.BufferLineToVisualRow(pt->m_row);
    const float caret_y = pad_top + (static_cast<float>(vrow) * line_h);
    const float view_h = static_cast<float>(client.GetHeight());
    if (caret_y < m_scroll_y) {
        m_scroll_y = std::max(0.0F, caret_y - pad_top);
    } else if (caret_y + line_h > m_scroll_y + view_h) {
        m_scroll_y = (caret_y + line_h) - view_h + pad_top;
    }

    if (m_has_font) {
        const float gutter_w = GutterWidthPx();
        const float pad_left = static_cast<float>(FromDIP(uyawa::theme::space::MD));
        const float view_w = std::max(1.0F, static_cast<float>(client.GetWidth()) - gutter_w -
                                                static_cast<float>(FromDIP(24)));
        const float caret_x =
            pad_left + (static_cast<float>(pt->m_column) * m_fonts.PrimaryMetrics().m_cell_width);
        if (caret_x < m_scroll_x + pad_left) {
            m_scroll_x = std::max(0.0F, caret_x - pad_left);
        } else if (caret_x > m_scroll_x + view_w) {
            m_scroll_x = caret_x - view_w + (m_fonts.PrimaryMetrics().m_cell_width * 4.0F);
        }
    }
}

void EditorCanvas::CopyToClipboard() {
    const std::string text = m_bus.ExtractSelectedText();
    if (text.empty()) {
        return;
    }
    if (wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(wxString::FromUTF8(text)));
        wxTheClipboard->Close();
    }
}

void EditorCanvas::PasteFromClipboard() {
    if (!wxTheClipboard->Open()) {
        return;
    }
    if (wxTheClipboard->IsSupported(wxDF_UNICODETEXT)) {
        wxTextDataObject data;
        if (wxTheClipboard->GetData(data)) {
            const auto utf8 = data.GetText().utf8_string();
            (void)m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                                 uyawa::core::CommandPayload{.m_text = utf8});
        }
    }
    wxTheClipboard->Close();
}

uyawa::core::ByteOffset EditorCanvas::HitTestPoint(const wxPoint &pt) {
    const float line_h = LineHeightPx();
    const float pad_top = static_cast<float>(FromDIP(uyawa::theme::space::SM));
    const float gutter_w = GutterWidthPx();
    const float pad_left = static_cast<float>(FromDIP(uyawa::theme::space::MD));
    const float doc_y = std::max(0.0F, static_cast<float>(pt.y) + m_scroll_y - pad_top);
    const auto total_lines = m_bus.Buffer().LineCount();
    const auto total_vrows = m_display_map.VisualRowCount(total_lines);
    const auto raw_vrow = static_cast<uyawa::core::LineIndex>(doc_y / line_h);
    const auto max_vrow = total_vrows > 0U ? (total_vrows - 1U) : 0U;
    const auto row = m_display_map.VisualRowToBufferLine(std::min(raw_vrow, max_vrow), total_lines);
    const auto line_range = m_bus.Buffer().LineByteRange(row);
    if (!line_range) {
        return 0U;
    }

    const float target_x = (static_cast<float>(pt.x) + m_scroll_x) - (gutter_w + pad_left);
    if (target_x <= 0.0F || !m_has_font) {
        return line_range->m_start;
    }

    const auto line_text = m_bus.Buffer().LineText(row).value_or(std::string{});
    const auto &shaped = m_shaper.ShapeLine(m_fonts, line_text);
    float pen_x = 0.0F;
    for (const auto &sg : shaped.m_glyphs) {
        const float mid = pen_x + (sg.m_x_advance * 0.5F);
        if (target_x < mid) {
            return line_range->m_start + sg.m_cluster_byte;
        }
        pen_x += sg.m_x_advance;
    }
    return line_range->m_end;
}

void EditorCanvas::BuildFrameCommands(uyawa::render::ViewportSize vp) {
    m_commands.Clear();
    const auto &theme = m_registry->Active();
    m_commands.m_clear_color = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_canvas);

    if (!m_has_font) {
        return;
    }

    const auto metrics = m_fonts.PrimaryMetrics();
    const float line_h = LineHeightPx();
    const float gutter_w = GutterWidthPx();
    const float pad_left = static_cast<float>(FromDIP(uyawa::theme::space::MD));
    const float pad_top = static_cast<float>(FromDIP(uyawa::theme::space::SM));

    // Gutter background & 1px hairline divider (when line numbers enabled).
    if (gutter_w > 0.0F) {
        m_commands.m_rects.push_back(uyawa::render::RectCmd{
            0.0F, 0.0F, gutter_w, static_cast<float>(vp.m_height), 0.0F,
            uyawa::render::ColorRgba::FromRgb24(theme.m_editor.m_gutter_bg)});
        m_commands.m_rects.push_back(
            uyawa::render::RectCmd{gutter_w - 1.0F, 0.0F, 1.0F, static_cast<float>(vp.m_height),
                                   0.0F, uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_border)});
    }

    if (m_query_highlighter.HasGrammarAndQuery() && m_bus.Buffer().Version() != m_parsed_version &&
        m_bus.Buffer().ByteLength() <= (2ULL * 1024ULL * 1024ULL)) {
        const auto ver = m_bus.Buffer().Version();
        m_parsed_version = ver;
        auto alive = m_alive;
        m_query_highlighter.SubmitParseAsync(
            m_bus.Buffer().FullText(), ver,
            [this, alive](std::uint64_t /*parsed_ver*/, std::uint32_t new_err) {
                CallAfter([this, alive, new_err]() {
                    if (!alive->load()) {
                        return;
                    }
                    if (new_err != m_error_count && m_lsp_diagnostics.empty()) {
                        m_error_count = new_err;
                        NotifyCaret();
                    }
                    m_backend.MarkAllDirty();
                    Refresh(false);
                });
            });
    }

    RefreshFoldAndDiffState();
    m_ghost_hover_spans.clear();

    const auto total_lines = m_bus.Buffer().LineCount();
    const auto total_vrows = m_display_map.VisualRowCount(total_lines);
    const auto first_vrow =
        static_cast<uyawa::core::LineIndex>(std::max(0.0F, (m_scroll_y - pad_top) / line_h));
    const auto vis_rows =
        static_cast<uyawa::core::LineIndex>((static_cast<float>(vp.m_height) / line_h) + 3.0F);
    const auto end_vrow = std::min(total_vrows, first_vrow + vis_rows);

    const auto primary_pt = m_bus.Buffer()
                                .ByteToPoint(m_bus.Selections().Primary().m_head)
                                .value_or(uyawa::core::Point{});
    const auto mm_rect =
        ComputeMinimapRect(wxSize(static_cast<int>(vp.m_width), static_cast<int>(vp.m_height)));
    const float code_area_right =
        mm_rect.IsEmpty() ? static_cast<float>(vp.m_width) : static_cast<float>(mm_rect.GetLeft());
    const float text_right_clip =
        mm_rect.IsEmpty() ? (static_cast<float>(vp.m_width) - static_cast<float>(FromDIP(16)))
                          : static_cast<float>(mm_rect.GetLeft() - FromDIP(10));

    // Pass 1a: Active line highlight + selected-word occurrences + search matches +
    // multi-selection.
    const auto sel_color = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_selection_bg, 210U);
    const auto word_occ_color = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent, 48U);
    const auto match_color =
        uyawa::render::ColorRgba::FromRgb24(theme.m_editor.m_search_match_bg, 200U);
    const auto active_match_color = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent, 110U);

    // Extract single-line selected word (2..64 chars) to softly highlight matching occurrences.
    std::string selected_word;
    if (const auto &psel = m_bus.Selections().Primary(); !psel.IsCaret()) {
        const auto pr = psel.Range();
        if (pr.Length() >= 2U && pr.Length() <= 64U) {
            if (const auto s = m_bus.Buffer().SliceText(pr);
                s && s->find('\n') == std::string::npos) {
                bool all_space = true;
                for (char ch : *s) {
                    if (ch != ' ' && ch != '\t') {
                        all_space = false;
                        break;
                    }
                }
                if (!all_space) {
                    selected_word = *s;
                }
            }
        }
    }
    for (uyawa::core::LineIndex vrow = first_vrow; vrow < end_vrow; ++vrow) {
        const auto row = m_display_map.VisualRowToBufferLine(vrow, total_lines);
        const float row_y = (pad_top + (static_cast<float>(vrow) * line_h)) - m_scroll_y;
        if (m_config.m_highlight_active_line && row == primary_pt.m_row) {
            m_commands.m_rects.push_back(uyawa::render::RectCmd{
                gutter_w, row_y, std::max(0.0F, code_area_right - gutter_w), line_h, 0.0F,
                uyawa::render::ColorRgba::FromRgb24(theme.m_editor.m_active_line_bg)});
        }

        const auto line_range = m_bus.Buffer().LineByteRange(row);
        if (!line_range) {
            continue;
        }
        const auto line_text = m_bus.Buffer().LineText(row).value_or(std::string{});
        const auto &shaped = m_shaper.ShapeLine(m_fonts, line_text);

        auto col_to_x = [&](uyawa::core::ByteOffset byte_in_line) -> float {
            float x = (gutter_w + pad_left) - m_scroll_x;
            for (const auto &sg : shaped.m_glyphs) {
                if (sg.m_cluster_byte >= byte_in_line) {
                    return x;
                }
                x += sg.m_x_advance;
            }
            return x;
        };

        // Subtle vertical indent guides at each block indent level (never through continuation
        // alignment spaces past prev_block_indent + tab_w).
        const std::size_t tab_w = std::max<std::size_t>(2U, m_config.m_tab_width);
        std::size_t lead_spaces = 0U;
        while (lead_spaces < line_text.size() && line_text[lead_spaces] == ' ') {
            ++lead_spaces;
        }
        std::size_t guide_limit = lead_spaces;
        if (lead_spaces >= tab_w * 2U && row > 0U) {
            for (uyawa::core::LineIndex back = 1U; back <= 4U && row >= back; ++back) {
                const auto prev = m_bus.Buffer().LineText(row - back).value_or(std::string{});
                std::size_t p_lead = 0U;
                while (p_lead < prev.size() && prev[p_lead] == ' ') {
                    ++p_lead;
                }
                if (p_lead < prev.size()) {
                    guide_limit = std::min(lead_spaces, p_lead + tab_w);
                    break;
                }
            }
        }
        const auto guide_col = uyawa::render::ColorRgba::FromRgb24(theme.m_editor.m_indent_guide);
        for (std::size_t col = tab_w; col <= guide_limit; col += tab_w) {
            const float gx =
                (gutter_w + pad_left + (static_cast<float>(col) * metrics.m_cell_width)) -
                m_scroll_x;
            if (gx >= gutter_w) {
                m_commands.m_rects.push_back(
                    uyawa::render::RectCmd{gx, row_y, 1.0F, line_h, 0.0F, guide_col});
            }
        }

        // Soft occurrence highlights for the currently selected word.
        if (!selected_word.empty()) {
            std::size_t pos = 0U;
            while ((pos = line_text.find(selected_word, pos)) != std::string::npos) {
                const float x0 = col_to_x(pos);
                const float x1 = col_to_x(pos + selected_word.size());
                if (x1 > x0 && x1 > gutter_w) {
                    m_commands.m_rects.push_back(uyawa::render::RectCmd{
                        std::max(gutter_w, x0), row_y + 1.0F, x1 - std::max(gutter_w, x0),
                        line_h - 2.0F, 2.0F, word_occ_color});
                }
                pos += selected_word.size();
            }
        }

        for (std::size_t mi = 0U; mi < m_search_matches.size(); ++mi) {
            const auto r = m_search_matches[mi].m_range;
            if (r.m_end <= line_range->m_start || r.m_start >= line_range->m_end) {
                continue;
            }
            const auto seg_start = std::max(r.m_start, line_range->m_start) - line_range->m_start;
            const auto seg_end = std::min(r.m_end, line_range->m_end) - line_range->m_start;
            const float x0 = col_to_x(seg_start);
            const float x1 = col_to_x(seg_end);
            if (x1 > x0) {
                const bool is_active =
                    m_active_match_index.has_value() && *m_active_match_index == mi;
                m_commands.m_rects.push_back(
                    uyawa::render::RectCmd{x0, row_y, x1 - x0, line_h, 2.0F,
                                           is_active ? active_match_color : match_color});
            }
        }

        for (const auto &sel : m_bus.Selections().Selections()) {
            if (sel.IsCaret()) {
                continue;
            }
            const auto r = sel.Range();
            if (r.m_end <= line_range->m_start || r.m_start > line_range->m_end) {
                continue;
            }
            const auto seg_start = std::max(r.m_start, line_range->m_start) - line_range->m_start;
            const auto seg_end = std::min(r.m_end, line_range->m_end) - line_range->m_start;
            const float x0 = col_to_x(seg_start);
            float x1 = col_to_x(seg_end);
            if (r.m_end > line_range->m_end) {
                x1 += metrics.m_cell_width;  // Visual newline selection cue
            }
            if (x1 > x0) {
                m_commands.m_rects.push_back(
                    uyawa::render::RectCmd{x0, row_y, x1 - x0, line_h, 0.0F, sel_color});
            }
        }
    }

    // Pass 1b: Matching bracket highlight boxes.
    if (const auto brackets = FindMatchingBrackets(); brackets.has_value()) {
        const auto br_col =
            uyawa::render::ColorRgba::FromRgb24(theme.m_editor.m_matching_bracket, 210U);
        for (const auto boff : {brackets->first, brackets->second}) {
            const auto bpt = m_bus.Buffer().ByteToPoint(boff);
            if (!bpt) {
                continue;
            }
            const auto bvrow = m_display_map.BufferLineToVisualRow(bpt->m_row);
            if (bvrow < first_vrow || bvrow >= end_vrow) {
                continue;
            }
            const float by = (pad_top + (static_cast<float>(bvrow) * line_h)) - m_scroll_y;
            const float bx =
                (gutter_w + pad_left + (static_cast<float>(bpt->m_column) * metrics.m_cell_width)) -
                m_scroll_x;
            if (bx >= gutter_w) {
                m_commands.m_rects.push_back(
                    uyawa::render::RectCmd{bx, by, metrics.m_cell_width, line_h, 2.0F, br_col});
            }
        }
    }

    // Pass 1b & 3: Git diff bars (left), line numbers (middle), diagnostic icons & fold chevrons
    // (right).
    const auto text_col = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_text_primary);
    const auto caret_col = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent);
    const float scale = std::clamp(m_config.m_ui_scale, 0.80F, 1.55F);
    const float diag_col_w = static_cast<float>(FromDIP(10)) * scale;
    const float fold_col_w = static_cast<float>(FromDIP(10)) * scale;

    for (uyawa::core::LineIndex vrow = first_vrow; vrow < end_vrow; ++vrow) {
        const auto row = m_display_map.VisualRowToBufferLine(vrow, total_lines);
        const float row_y = (pad_top + (static_cast<float>(vrow) * line_h)) - m_scroll_y;
        const float baseline = row_y + metrics.m_ascender + 2.0F;

        if (gutter_w > 0.0F) {
            // 1. LEFT of line number: Crisp Git signs ('+' added, '~' modified, '-' deleted).
            if (row < m_gutter_markers.size() &&
                m_gutter_markers[row] != uyawa::services::GutterDiffKind::UNCHANGED) {
                const auto kind = m_gutter_markers[row];
                std::string_view sign = "~";
                std::uint32_t sign_rgb = theme.m_editor.m_diff_modified;
                if (kind == uyawa::services::GutterDiffKind::ADDED) {
                    sign = "+";
                    sign_rgb = theme.m_editor.m_diff_added;
                } else if (kind == uyawa::services::GutterDiffKind::DELETED_BELOW) {
                    sign = "-";
                    sign_rgb = theme.m_editor.m_diff_deleted;
                }
                const auto &shaped_sign = m_shaper.ShapeLine(m_fonts, sign);
                float sx = static_cast<float>(FromDIP(2));
                const auto sign_col = uyawa::render::ColorRgba::FromRgb24(sign_rgb);
                for (const auto &sg : shaped_sign.m_glyphs) {
                    const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id,
                                                      m_fonts.PixelSize()};
                    if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                        entry && entry->m_width > 0U && entry->m_height > 0U) {
                        m_commands.m_mono_glyphs.push_back(uyawa::render::GlyphCmd{
                            sx + sg.m_x_offset + static_cast<float>(entry->m_bearing_x),
                            baseline - sg.m_y_offset - static_cast<float>(entry->m_bearing_y),
                            entry->m_x, entry->m_y, entry->m_width, entry->m_height, sign_col});
                    }
                    sx += sg.m_x_advance;
                }
            }

            // 2. MIDDLE: Line number (right-aligned before diagnostic + fold columns).
            const std::string num_str = std::to_string(row + 1U);
            const auto &shaped_num = m_shaper.ShapeLine(m_fonts, num_str);
            float num_x = gutter_w - diag_col_w - fold_col_w - static_cast<float>(FromDIP(2)) -
                          shaped_num.m_total_advance;
            const auto num_color = uyawa::render::ColorRgba::FromRgb24(
                row == primary_pt.m_row ? theme.m_editor.m_gutter_active_text
                                        : theme.m_editor.m_gutter_text);
            for (const auto &sg : shaped_num.m_glyphs) {
                const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id, m_fonts.PixelSize()};
                if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                    entry && entry->m_width > 0U && entry->m_height > 0U) {
                    m_commands.m_mono_glyphs.push_back(uyawa::render::GlyphCmd{
                        num_x + sg.m_x_offset + static_cast<float>(entry->m_bearing_x),
                        baseline - sg.m_y_offset - static_cast<float>(entry->m_bearing_y),
                        entry->m_x, entry->m_y, entry->m_width, entry->m_height, num_color});
                }
                num_x += sg.m_x_advance;
            }

            // 3. RIGHT of line number: Error (red), Warning (amber), or Info (blue) diagnostic
            // marker.
            if (!m_lsp_diagnostics.empty()) {
                std::uint8_t worst = 0U;  // 0=none, 1=error, 2=warning, 3=info
                for (const auto &d : m_lsp_diagnostics) {
                    if (row >= d.m_start.m_row && row <= d.m_end.m_row) {
                        const std::uint8_t s =
                            (d.m_severity == uyawa::lsp::DiagnosticSeverity::ERR)       ? 1U
                            : (d.m_severity == uyawa::lsp::DiagnosticSeverity::WARNING) ? 2U
                                                                                        : 3U;
                        if (worst == 0U || s < worst) {
                            worst = s;
                        }
                    }
                }
                if (worst == 1U || worst == 2U) {
                    const std::uint32_t diag_rgb =
                        (worst == 1U) ? theme.m_status.m_error : theme.m_status.m_warning;
                    const float dot_sz = std::clamp(static_cast<float>(FromDIP(5)), 4.0F, 6.0F);
                    const float dx =
                        gutter_w - diag_col_w - fold_col_w + ((diag_col_w - dot_sz) * 0.5F);
                    const float dy = row_y + ((line_h - dot_sz) * 0.5F);
                    m_commands.m_rects.push_back(
                        uyawa::render::RectCmd{dx, dy, dot_sz, dot_sz, dot_sz * 0.5F,
                                               uyawa::render::ColorRgba::FromRgb24(diag_rgb)});
                }
            }

            // 4. FAR RIGHT of gutter: Fold chevron (always shown when collapsed, hover-only when
            // expanded).
            if (m_display_map.IsFoldHeader(row)) {
                const bool collapsed = m_display_map.IsFoldCollapsed(row);
                if (collapsed || m_hover_gutter) {
                    const std::string_view chevron = collapsed ? ">" : "v";
                    const auto &shaped_ch = m_shaper.ShapeLine(m_fonts, chevron);
                    float ch_x = gutter_w - fold_col_w + static_cast<float>(FromDIP(1));
                    const auto ch_col = uyawa::render::ColorRgba::FromRgb24(
                        collapsed ? theme.m_ui.m_accent : theme.m_editor.m_gutter_text);
                    for (const auto &sg : shaped_ch.m_glyphs) {
                        const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id,
                                                          m_fonts.PixelSize()};
                        if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                            entry && entry->m_width > 0U && entry->m_height > 0U) {
                            m_commands.m_mono_glyphs.push_back(uyawa::render::GlyphCmd{
                                ch_x + sg.m_x_offset + static_cast<float>(entry->m_bearing_x),
                                baseline - sg.m_y_offset - static_cast<float>(entry->m_bearing_y),
                                entry->m_x, entry->m_y, entry->m_width, entry->m_height, ch_col});
                        }
                        ch_x += sg.m_x_advance;
                    }
                }
            }
        }

        // Lazily maintain per-line multi-line comment/docstring entry states for fast highlighting.
        const std::uint64_t buf_ver = m_bus.Buffer().Version();
        if (!m_query_highlighter.IsActive() &&
            (m_line_hl_version != buf_ver || m_line_hl_language != m_language)) {
            m_line_hl_version = buf_ver;
            m_line_hl_language = m_language;
            const std::size_t scan_limit = std::min<std::size_t>(total_lines, 50000U);
            m_line_hl_states.resize(scan_limit, uyawa::syntax::LineHighlightState::NORMAL);
            auto st = uyawa::syntax::LineHighlightState::NORMAL;
            for (std::size_t lr = 0U; lr < scan_limit; ++lr) {
                m_line_hl_states[lr] = st;
                const auto lt =
                    m_bus.Buffer().LineText(static_cast<std::uint32_t>(lr)).value_or(std::string{});
                st = uyawa::syntax::advance_line_highlight_state(lt, m_language, st);
            }
        }
        const auto entry_hl_state = (row < m_line_hl_states.size())
                                        ? m_line_hl_states[row]
                                        : uyawa::syntax::LineHighlightState::NORMAL;

        const auto line_range = m_bus.Buffer().LineByteRange(row);
        const auto line_text = m_bus.Buffer().LineText(row).value_or(std::string{});
        const auto spans =
            (m_query_highlighter.IsActive() && line_range)
                ? m_query_highlighter.HighlightLineRange(
                      static_cast<std::uint32_t>(line_range->m_start),
                      static_cast<std::uint32_t>(line_range->m_end))
                : uyawa::syntax::highlight_line_fast(line_text, m_language, entry_hl_state);
        const auto lig_mode = m_config.m_enable_ligatures ? uyawa::render::LigatureMode::ENABLED
                                                          : uyawa::render::LigatureMode::DISABLED;
        const auto &shaped = m_shaper.ShapeLine(m_fonts, line_text, lig_mode);
        float pen_x = (gutter_w + pad_left) - m_scroll_x;

        std::size_t span_idx = 0U;
        for (const auto &sg : shaped.m_glyphs) {
            while (span_idx < spans.size() && spans[span_idx].m_end_byte <= sg.m_cluster_byte) {
                ++span_idx;
            }
            if (pen_x + sg.m_x_advance < gutter_w || pen_x >= text_right_clip) {
                pen_x += sg.m_x_advance;
                continue;
            }
            uyawa::render::ColorRgba glyph_col = text_col;
            if (span_idx < spans.size() && sg.m_cluster_byte >= spans[span_idx].m_start_byte &&
                sg.m_cluster_byte < spans[span_idx].m_end_byte) {
                glyph_col = uyawa::render::ColorRgba::FromRgb24(
                    uyawa::syntax::resolve_token_rgb(spans[span_idx].m_kind, theme));
            }
            const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id, m_fonts.PixelSize()};
            if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                entry && entry->m_width > 0U && entry->m_height > 0U) {
                const float draw_x = pen_x + sg.m_x_offset + static_cast<float>(entry->m_bearing_x);
                if (draw_x >= gutter_w &&
                    draw_x + static_cast<float>(entry->m_width) <= text_right_clip) {
                    const uyawa::render::GlyphCmd cmd{
                        draw_x,
                        baseline - sg.m_y_offset - static_cast<float>(entry->m_bearing_y),
                        entry->m_x,
                        entry->m_y,
                        entry->m_width,
                        entry->m_height,
                        glyph_col};
                    if (entry->m_format == uyawa::render::GlyphFormat::COLOR_RGBA8) {
                        m_commands.m_color_glyphs.push_back(cmd);
                    } else {
                        m_commands.m_mono_glyphs.push_back(cmd);
                    }
                }
            }
            pen_x += sg.m_x_advance;
        }

        // Draw a subtle MDL collapsed-fold pill ("...") at the end of collapsed header lines.
        if (m_display_map.IsFoldCollapsed(row)) {
            const auto &shaped_dots = m_shaper.ShapeLine(m_fonts, "...");
            const float pill_x = pen_x + static_cast<float>(FromDIP(6));
            const float pill_w = shaped_dots.m_total_advance + static_cast<float>(FromDIP(10));
            if (pill_x >= gutter_w && pill_x < static_cast<float>(vp.m_width)) {
                m_commands.m_rects.push_back(uyawa::render::RectCmd{
                    pill_x, row_y + 2.0F, pill_w, line_h - 4.0F,
                    static_cast<float>(FromDIP(uyawa::theme::radius::XS)),
                    uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_surface_elev)});
                float dx = pill_x + static_cast<float>(FromDIP(5));
                const auto dot_col = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent);
                for (const auto &sg : shaped_dots.m_glyphs) {
                    const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id,
                                                      m_fonts.PixelSize()};
                    if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                        entry && entry->m_width > 0U && entry->m_height > 0U) {
                        m_commands.m_mono_glyphs.push_back(uyawa::render::GlyphCmd{
                            dx + sg.m_x_offset + static_cast<float>(entry->m_bearing_x),
                            baseline - sg.m_y_offset - static_cast<float>(entry->m_bearing_y),
                            entry->m_x, entry->m_y, entry->m_width, entry->m_height, dot_col});
                    }
                    dx += sg.m_x_advance;
                }
            }
        }

        // Draw live LSP diagnostic squiggles (red error / amber warning only; keep info quiet).
        if (!m_lsp_diagnostics.empty()) {
            const float squiggle_y = row_y + line_h - 3.0F;
            for (const auto &d : m_lsp_diagnostics) {
                if (d.m_severity != uyawa::lsp::DiagnosticSeverity::ERR &&
                    d.m_severity != uyawa::lsp::DiagnosticSeverity::WARNING) {
                    continue;
                }
                if (row < d.m_start.m_row || row > d.m_end.m_row) {
                    continue;
                }
                const auto c0 = (row == d.m_start.m_row) ? d.m_start.m_column : 0U;
                const auto c1 = (row == d.m_end.m_row)
                                    ? std::max(d.m_end.m_column, c0 + 1U)
                                    : static_cast<uyawa::core::ColumnOffset>(line_text.size() + 1U);
                const float x0 = std::max(
                    gutter_w,
                    (gutter_w + pad_left + (static_cast<float>(c0) * metrics.m_cell_width)) -
                        m_scroll_x);
                const float x1 = std::min(
                    text_right_clip,
                    (gutter_w + pad_left + (static_cast<float>(c1) * metrics.m_cell_width)) -
                        m_scroll_x);
                if (x1 <= x0) {
                    continue;
                }
                const std::uint32_t rgb =
                    (d.m_severity == uyawa::lsp::DiagnosticSeverity::ERR) ? theme.m_status.m_error
                    : (d.m_severity == uyawa::lsp::DiagnosticSeverity::WARNING)
                        ? theme.m_status.m_warning
                        : theme.m_status.m_info;
                const auto sq_col = uyawa::render::ColorRgba::FromRgb24(rgb);
                bool up = false;
                for (float sx = x0; sx < x1; sx += 3.0F) {
                    const float seg_w = std::min(3.0F, x1 - sx);
                    m_commands.m_rects.push_back(uyawa::render::RectCmd{
                        sx, up ? (squiggle_y - 1.0F) : squiggle_y, seg_w, 1.5F, 0.0F, sq_col});
                    up = !up;
                }
            }
        }

        // Inline Ghost LSP Diagnostic virtual text (Neovim / Zed style).
        // Distinct neutral muted slate-grey for inline ghost annotations (linter messages & Git
        // blame) so editor metadata is never confused for syntax-colored source code, while
        // keeping WCAG >= 4.5:1 legibility in both dark and light themes.
        const std::uint32_t ghost_grey_rgb =
            (theme.m_polarity == uyawa::theme::Polarity::DARK) ? 0x8A919CU : 0x6E7681U;
        const auto ghost_sep_col =
            uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_border_strong, 145U);

        auto ellipsize_ghost = [&](const std::string &src, float max_w) -> std::string {
            const auto &full_shaped = m_shaper.ShapeLine(m_fonts, src);
            if (full_shaped.m_total_advance <= max_w) {
                return src;
            }
            const float ell_w = m_shaper.ShapeLine(m_fonts, "…").m_total_advance;
            const float budget = std::max(0.0F, max_w - ell_w);
            float acc = 0.0F;
            std::size_t cut_byte = 0U;
            for (const auto &sg : full_shaped.m_glyphs) {
                if (acc + sg.m_x_advance > budget) {
                    break;
                }
                acc += sg.m_x_advance;
                cut_byte = std::min<std::size_t>(src.size(),
                                                 static_cast<std::size_t>(sg.m_cluster_byte) + 1U);
            }
            while (cut_byte > 0U && cut_byte < src.size() &&
                   (static_cast<unsigned char>(src[cut_byte]) & 0xC0U) == 0x80U) {
                --cut_byte;
            }
            if (cut_byte > 6U && cut_byte < src.size() && src[cut_byte] != ' ') {
                const std::size_t sp = src.rfind(' ', cut_byte);
                if (sp != std::string::npos && sp + 12U >= cut_byte && sp >= 6U) {
                    cut_byte = sp;
                }
            }
            while (cut_byte > 0U && (src[cut_byte - 1U] == ' ' || src[cut_byte - 1U] == '-')) {
                --cut_byte;
            }
            if (cut_byte >= 2U && static_cast<unsigned char>(src[cut_byte - 2U]) == 0xC2U &&
                static_cast<unsigned char>(src[cut_byte - 1U]) == 0xB7U) {
                cut_byte -= 2U;
                while (cut_byte > 0U && src[cut_byte - 1U] == ' ') {
                    --cut_byte;
                }
            }
            return (cut_byte > 0U) ? (src.substr(0U, cut_byte) + "…") : std::string("…");
        };

        auto emit_shaped_ghost = [&](float &cursor_x, float x_limit, const std::string &str,
                                     uyawa::render::ColorRgba col) {
            const auto &shaped_part = m_shaper.ShapeLine(m_fonts, str);
            for (const auto &sg : shaped_part.m_glyphs) {
                if (cursor_x + sg.m_x_advance > x_limit) {
                    break;
                }
                const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id, m_fonts.PixelSize()};
                if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                    entry && entry->m_width > 0U && entry->m_height > 0U) {
                    const float draw_x =
                        cursor_x + sg.m_x_offset + static_cast<float>(entry->m_bearing_x);
                    if (draw_x >= gutter_w &&
                        draw_x + static_cast<float>(entry->m_width) <= x_limit) {
                        m_commands.m_mono_glyphs.push_back(uyawa::render::GlyphCmd{
                            draw_x,
                            baseline - sg.m_y_offset - static_cast<float>(entry->m_bearing_y),
                            entry->m_x, entry->m_y, entry->m_width, entry->m_height, col});
                    }
                }
                cursor_x += sg.m_x_advance;
            }
        };

        bool drew_inline_diag = false;
        if (m_config.m_show_inline_diagnostics && !m_lsp_diagnostics.empty()) {
            const uyawa::lsp::UnifiedDiagnostic *best_diag = nullptr;
            std::uint8_t best_rank = 99U;
            std::size_t row_diag_count = 0U;
            for (const auto &d : m_lsp_diagnostics) {
                if (row >= d.m_start.m_row && row <= d.m_end.m_row) {
                    ++row_diag_count;
                    const std::uint8_t rank =
                        (d.m_severity == uyawa::lsp::DiagnosticSeverity::ERR)       ? 1U
                        : (d.m_severity == uyawa::lsp::DiagnosticSeverity::WARNING) ? 2U
                                                                                    : 3U;
                    if (rank < best_rank) {
                        best_rank = rank;
                        best_diag = &d;
                    }
                }
            }
            if (best_diag != nullptr && !best_diag->m_message.empty()) {
                std::string full_msg;
                full_msg.reserve(best_diag->m_message.size() + 16U);
                bool prev_space = false;
                for (char ch : best_diag->m_message) {
                    if (ch == '\r' || ch == '\n' || ch == '\t') {
                        if (!prev_space) {
                            full_msg.push_back(' ');
                            prev_space = true;
                        }
                    } else {
                        full_msg.push_back(ch);
                        prev_space = (ch == ' ');
                    }
                }
                if (row_diag_count > 1U) {
                    full_msg += " (+" + std::to_string(row_diag_count - 1U) + " more)";
                }

                const float sep_x =
                    std::max(pen_x + static_cast<float>(FromDIP(18)), gutter_w + pad_left);
                const float gx_start = sep_x + static_cast<float>(FromDIP(10));
                const float avail_w = text_right_clip - gx_start;
                if (avail_w > static_cast<float>(FromDIP(32))) {
                    // Subtle 1.5px hairline divider separating code from linter annotation.
                    m_commands.m_rects.push_back(uyawa::render::RectCmd{
                        sep_x, row_y + 3.0F, 1.5F, std::max(4.0F, line_h - 6.0F), 0.75F,
                        ghost_sep_col});

                    const std::string badge =
                        (best_rank == 1U) ? "● " : (best_rank == 2U ? "▲ " : "◆ ");
                    const std::uint32_t badge_rgb = (best_rank == 1U)   ? theme.m_status.m_error
                                                    : (best_rank == 2U) ? theme.m_status.m_warning
                                                                        : theme.m_status.m_info;
                    const float badge_w = m_shaper.ShapeLine(m_fonts, badge).m_total_advance;
                    const std::string render_msg =
                        ellipsize_ghost(full_msg, std::max(0.0F, avail_w - badge_w));

                    float gx = gx_start;
                    emit_shaped_ghost(gx, text_right_clip, badge,
                                      uyawa::render::ColorRgba::FromRgb24(badge_rgb, 225U));
                    emit_shaped_ghost(gx, text_right_clip, render_msg,
                                      uyawa::render::ColorRgba::FromRgb24(ghost_grey_rgb, 225U));
                    if (gx > gx_start) {
                        const bool is_truncated = (render_msg != full_msg);
                        const std::string sev_lbl = (best_rank == 1U)   ? "Error: "
                                                    : (best_rank == 2U) ? "Warning: "
                                                                        : "Info: ";
                        m_ghost_hover_spans.push_back(
                            GhostHoverSpan{wxRect(static_cast<int>(sep_x), static_cast<int>(row_y),
                                                  static_cast<int>(gx - sep_x) + FromDIP(6),
                                                  static_cast<int>(line_h)),
                                           sev_lbl + full_msg, is_truncated});
                    }
                    drew_inline_diag = true;
                }
            }
        }

        // Inline Git Blame ghost annotation behind active line (Zed / VS Code style).
        if (!drew_inline_diag && m_config.m_show_git_blame && row == primary_pt.m_row &&
            row == m_blame_row && !m_blame_text.empty()) {
            const float sep_x =
                std::max(pen_x + static_cast<float>(FromDIP(20)), gutter_w + pad_left);
            const float bx_start = sep_x + static_cast<float>(FromDIP(10));
            const float avail_w = text_right_clip - bx_start;
            if (avail_w > static_cast<float>(FromDIP(36))) {
                m_commands.m_rects.push_back(uyawa::render::RectCmd{sep_x, row_y + 3.0F, 1.5F,
                                                                    std::max(4.0F, line_h - 6.0F),
                                                                    0.75F, ghost_sep_col});

                const std::string render_blame = ellipsize_ghost(m_blame_text, avail_w);
                float bx = bx_start;
                emit_shaped_ghost(bx, text_right_clip, render_blame,
                                  uyawa::render::ColorRgba::FromRgb24(ghost_grey_rgb, 220U));
                if (bx > bx_start) {
                    const bool is_truncated = (render_blame != m_blame_text);
                    m_ghost_hover_spans.push_back(GhostHoverSpan{
                        wxRect(static_cast<int>(sep_x), static_cast<int>(row_y),
                               static_cast<int>(bx - sep_x) + FromDIP(6), static_cast<int>(line_h)),
                        m_blame_full_text, is_truncated});
                }
            }
        }

        // Draw every caret landing on this row.
        if (line_range) {
            for (const auto &sel : m_bus.Selections().Selections()) {
                if (sel.m_head < line_range->m_start || sel.m_head > line_range->m_end) {
                    continue;
                }
                const auto local_col = sel.m_head - line_range->m_start;
                float cx = (gutter_w + pad_left) - m_scroll_x;
                for (const auto &sg : shaped.m_glyphs) {
                    if (sg.m_cluster_byte >= local_col) {
                        break;
                    }
                    cx += sg.m_x_advance;
                }
                if (cx >= gutter_w) {
                    const bool vim_block =
                        m_config.m_vim_mode && m_vim_state == VimModeState::NORMAL;
                    const float cw = vim_block ? std::max(6.0F, metrics.m_cell_width) : 2.0F;
                    const auto ccol =
                        vim_block ? uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent, 140U)
                                  : caret_col;
                    m_commands.m_rects.push_back(
                        uyawa::render::RectCmd{cx, row_y + 2.0F, cw, line_h - 4.0F, 0.0F, ccol});
                    if (sel == m_bus.Selections().Primary()) {
                        m_ime.UpdateCaretRect(
                            this, wxRect(static_cast<int>(cx), static_cast<int>(row_y), 2,
                                         static_cast<int>(line_h)));
                    }
                }
            }
        }
    }

    // Right-hand interactive Code Minimap (toggleable via View -> Show Minimap).
    if (!mm_rect.IsEmpty()) {
        m_commands.m_rects.push_back(uyawa::render::RectCmd{
            static_cast<float>(mm_rect.GetLeft()), 0.0F, static_cast<float>(mm_rect.GetWidth()),
            static_cast<float>(mm_rect.GetHeight()), 0.0F,
            uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_canvas, 255U)});
        m_commands.m_rects.push_back(
            uyawa::render::RectCmd{static_cast<float>(mm_rect.GetLeft()), 0.0F, 1.0F,
                                   static_cast<float>(mm_rect.GetHeight()), 0.0F,
                                   uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_border, 130U)});

        const auto mm_rows =
            std::min<std::size_t>(total_lines, static_cast<std::size_t>(mm_rect.GetHeight() / 3));
        const std::uint64_t cur_ver = m_bus.Buffer().Version();
        if (m_minimap_cache_version != cur_ver || m_minimap_cache_rows != mm_rows) {
            m_minimap_cache_version = cur_ver;
            m_minimap_cache_rows = mm_rows;
            m_minimap_cache.resize(mm_rows);
            const double step =
                (mm_rows > 0U && total_lines > mm_rows)
                    ? (static_cast<double>(total_lines) / static_cast<double>(mm_rows))
                    : 1.0;
            for (std::size_t i = 0U; i < mm_rows; ++i) {
                const auto line_idx = std::min<uyawa::core::LineIndex>(
                    total_lines > 0U ? total_lines - 1U : 0U,
                    static_cast<uyawa::core::LineIndex>(static_cast<double>(i) * step));
                const auto ltxt = m_bus.Buffer().LineText(line_idx).value_or(std::string{});
                std::size_t lead = 0U;
                while (lead < ltxt.size() && (ltxt[lead] == ' ' || ltxt[lead] == '\t')) {
                    ++lead;
                }
                m_minimap_cache[i] = MinimapSample{
                    static_cast<std::uint16_t>(std::min<std::size_t>(lead, 200U)),
                    static_cast<std::uint16_t>(std::min<std::size_t>(ltxt.size() - lead, 200U)),
                };
            }
        }
        const auto bar_col = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_text_muted, 175U);
        const float mm_inner_w = static_cast<float>(mm_rect.GetWidth() - FromDIP(12));
        for (std::size_t i = 0U; i < m_minimap_cache.size(); ++i) {
            const auto sample = m_minimap_cache[i];
            if (sample.m_len > 0U) {
                const float bx =
                    static_cast<float>(mm_rect.GetLeft() + FromDIP(6)) +
                    std::min(mm_inner_w * 0.5F, static_cast<float>(sample.m_indent) * 0.7F);
                const float bw =
                    std::clamp(static_cast<float>(sample.m_len) * 0.85F, 4.0F,
                               static_cast<float>(mm_rect.GetRight() - FromDIP(6)) - bx);
                if (bw > 1.0F) {
                    m_commands.m_rects.push_back(uyawa::render::RectCmd{
                        bx, static_cast<float>(i * 3U) + 2.0F, bw, 1.8F, 0.0F, bar_col});
                }
            }
        }

        // Translucent neutral viewport slider aligned 1:1 with rendered minimap content.
        const auto sb_mm = ComputeScrollbarGeometry(
            wxSize(static_cast<int>(vp.m_width), static_cast<int>(vp.m_height)));
        const float mm_content_h = std::max(16.0F, static_cast<float>(mm_rows * 3U));
        const float doc_h = pad_top + (static_cast<float>(total_vrows) * line_h) + line_h;
        const float vis_frac =
            std::clamp(static_cast<float>(vp.m_height) / std::max(1.0F, doc_h), 0.05F, 1.0F);
        const float scroll_frac = (sb_mm.m_visible && sb_mm.m_max_scroll > 0.0F)
                                      ? std::clamp(m_scroll_y / sb_mm.m_max_scroll, 0.0F, 1.0F)
                                      : 0.0F;
        const float slider_h = std::clamp(mm_content_h * vis_frac, 14.0F, mm_content_h);
        const float slider_y = scroll_frac * std::max(0.0F, mm_content_h - slider_h);
        m_commands.m_rects.push_back(uyawa::render::RectCmd{
            static_cast<float>(mm_rect.GetLeft()) + 1.0F, slider_y,
            static_cast<float>(mm_rect.GetWidth()) - 1.0F, slider_h, 0.0F,
            uyawa::render::ColorRgba::FromRgb24(
                theme.m_ui.m_text_muted, (m_hover_minimap || m_dragging_minimap) ? 56U : 28U)});
    }

    // Sleek, low-glare MDL Vertical Scrollbar (faint when idle, sharp on hover/drag).
    const auto sb = ComputeScrollbarGeometry(
        wxSize(static_cast<int>(vp.m_width), static_cast<int>(vp.m_height)));
    if (sb.m_visible) {
        const bool active = m_hover_scrollbar || m_dragging_scrollbar;
        const float sb_w = static_cast<float>(FromDIP(active ? 7 : 5));
        const float sb_x = static_cast<float>(vp.m_width) - sb_w - 2.0F;
        const auto thumb_col =
            m_dragging_scrollbar
                ? uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent, 200U)
                : uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_text_muted, active ? 140U : 48U);
        m_commands.m_rects.push_back(uyawa::render::RectCmd{
            sb_x, static_cast<float>(sb.m_thumb.GetTop()), sb_w,
            static_cast<float>(sb.m_thumb.GetHeight()), sb_w * 0.5F, thumb_col});
    }

    // Quiet bottom-margin ghost echo ONLY when hovering an ellipsized/truncated annotation
    // (never blocks code with a floating OS tooltip popup).
    if (!m_hover_ghost_echo.empty() && vp.m_height > static_cast<std::uint32_t>(line_h * 2.5F)) {
        const float echo_h = line_h + 2.0F;
        const float echo_y =
            static_cast<float>(vp.m_height) - echo_h - static_cast<float>(FromDIP(10));
        const float echo_x0 = gutter_w + pad_left;
        const float echo_limit = text_right_clip;
        if (echo_limit > echo_x0 + static_cast<float>(FromDIP(48))) {
            const std::uint32_t echo_grey_rgb =
                (theme.m_polarity == uyawa::theme::Polarity::DARK) ? 0x8A919CU : 0x6E7681U;
            // Subtle canvas-matched fade strip so scrolled text beneath stays clean.
            m_commands.m_rects.push_back(uyawa::render::RectCmd{
                gutter_w, echo_y - 2.0F, std::max(0.0F, code_area_right - gutter_w), echo_h + 4.0F,
                0.0F, uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_canvas, 235U)});
            m_commands.m_rects.push_back(uyawa::render::RectCmd{
                echo_x0 - static_cast<float>(FromDIP(6)), echo_y + 3.0F, 1.5F,
                std::max(4.0F, line_h - 6.0F), 0.75F,
                uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_border_strong, 150U)});
            const auto &shaped_echo = m_shaper.ShapeLine(m_fonts, m_hover_ghost_echo);
            const auto echo_col = uyawa::render::ColorRgba::FromRgb24(echo_grey_rgb, 230U);
            float ex = echo_x0;
            const float echo_baseline = echo_y + metrics.m_ascender + 2.0F;
            for (const auto &sg : shaped_echo.m_glyphs) {
                if (ex + sg.m_x_advance > echo_limit) {
                    break;
                }
                const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id, m_fonts.PixelSize()};
                if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                    entry && entry->m_width > 0U && entry->m_height > 0U) {
                    const float draw_x =
                        ex + sg.m_x_offset + static_cast<float>(entry->m_bearing_x);
                    if (draw_x >= gutter_w &&
                        draw_x + static_cast<float>(entry->m_width) <= echo_limit) {
                        m_commands.m_mono_glyphs.push_back(uyawa::render::GlyphCmd{
                            draw_x,
                            echo_baseline - sg.m_y_offset - static_cast<float>(entry->m_bearing_y),
                            entry->m_x, entry->m_y, entry->m_width, entry->m_height, echo_col});
                    }
                }
                ex += sg.m_x_advance;
            }
        }
    }

    // Sleek, low-glare MDL Horizontal Scrollbar when lines exceed viewport width.
    const auto hsb = ComputeHScrollbarGeometry(
        wxSize(static_cast<int>(vp.m_width), static_cast<int>(vp.m_height)));
    if (hsb.m_visible) {
        const bool active = m_hover_hscrollbar || m_dragging_hscrollbar;
        const float h_px = static_cast<float>(FromDIP(active ? 6 : 4));
        const float hy = static_cast<float>(vp.m_height) - h_px - 2.0F;
        const auto hcol =
            m_dragging_hscrollbar
                ? uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent, 200U)
                : uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_text_muted, active ? 140U : 48U);
        m_commands.m_rects.push_back(uyawa::render::RectCmd{
            static_cast<float>(hsb.m_thumb.GetLeft()), hy,
            static_cast<float>(hsb.m_thumb.GetWidth()), h_px, h_px * 0.5F, hcol});
    }
}

void EditorCanvas::BlitFramebufferToBitmap() {
    const auto sz = m_backend.Size();
    if (sz.m_width == 0U || sz.m_height == 0U) {
        return;
    }
    if (!m_blit_bitmap.IsOk() ||
        static_cast<std::uint32_t>(m_blit_bitmap.GetWidth()) != sz.m_width ||
        static_cast<std::uint32_t>(m_blit_bitmap.GetHeight()) != sz.m_height) {
        m_blit_bitmap.Create(static_cast<int>(sz.m_width), static_cast<int>(sz.m_height), 24);
    }

    wxNativePixelData data(m_blit_bitmap);
    if (!data) {
        return;
    }

    const auto fb = m_backend.FramebufferBgra();
    wxNativePixelData::Iterator p(data);
    for (std::uint32_t y = 0U; y < sz.m_height; ++y) {
        wxNativePixelData::Iterator row_start = p;
        const auto *src = fb.data() + (static_cast<std::size_t>(y) * sz.m_width);
        for (std::uint32_t x = 0U; x < sz.m_width; ++x) {
            const std::uint32_t bgra = src[x];
            p.Red() = static_cast<unsigned char>((bgra >> 16U) & 0xFFU);
            p.Green() = static_cast<unsigned char>((bgra >> 8U) & 0xFFU);
            p.Blue() = static_cast<unsigned char>(bgra & 0xFFU);
            ++p;
        }
        p = row_start;
        p.OffsetY(data, 1);
    }
}

void EditorCanvas::OnPaint(wxPaintEvent & /*evt*/) {
#ifndef _WIN32
    if (m_gl_surface != nullptr && m_gl_surface->IsShown()) {
        // GPU surface owns rendering; never run CPU fallback or mutate atlas dirty strips here.
        wxPaintDC dc(this);
        return;
    }
#endif
    wxAutoBufferedPaintDC dc(this);
    const wxSize client = GetClientSize();
    if (client.GetWidth() <= 0 || client.GetHeight() <= 0) {
        return;
    }

    const uyawa::render::ViewportSize vp{static_cast<std::uint32_t>(client.GetWidth()),
                                         static_cast<std::uint32_t>(client.GetHeight())};
    m_backend.MarkAllDirty();
    m_backend.BeginFrame(vp);
    const std::uint64_t atlas_gen_before = m_atlas.Generation();
    BuildFrameCommands(vp);
    if (m_atlas.Generation() != atlas_gen_before) {
        BuildFrameCommands(vp);
    }
    m_backend.SyncAtlas(m_atlas);
    m_backend.SubmitCommands(m_commands, m_atlas);
    m_backend.EndFrame();

#if defined(__WXGTK3__) && defined(UYAWA_HAS_GTK3_HEADERS)
    // Zero-copy blit from SimdCpuBackend's 0xFFRRGGBB buffer directly into GTK3's Cairo context.
    cairo_t *cr = nullptr;
    if (dc.GetImpl() != nullptr) {
        cr = static_cast<cairo_t *>(dc.GetImpl()->GetCairoContext());
    }
    if (cr == nullptr) {
        cr = GTKPaintContext();
    }
    if (cr != nullptr) {
        const auto fb = m_backend.FramebufferBgra();
        const auto sz = m_backend.Size();
        if (sz.m_width > 0U && sz.m_height > 0U &&
            fb.size() >= static_cast<std::size_t>(sz.m_width) * sz.m_height) {
            auto *bytes =
                const_cast<unsigned char *>(reinterpret_cast<const unsigned char *>(fb.data()));
            cairo_surface_t *surf = cairo_image_surface_create_for_data(
                bytes, CAIRO_FORMAT_RGB24, static_cast<int>(sz.m_width),
                static_cast<int>(sz.m_height), static_cast<int>(sz.m_width * 4U));
            if (surf != nullptr && cairo_surface_status(surf) == CAIRO_STATUS_SUCCESS) {
                cairo_save(cr);
                cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
                cairo_set_source_surface(cr, surf, 0.0, 0.0);
                cairo_paint(cr);
                cairo_restore(cr);
                cairo_surface_destroy(surf);
                return;
            }
            if (surf != nullptr) {
                cairo_surface_destroy(surf);
            }
        }
    }
#endif

    BlitFramebufferToBitmap();
    if (m_blit_bitmap.IsOk()) {
        dc.DrawBitmap(m_blit_bitmap, 0, 0, false);
    }
}

void EditorCanvas::OnSize(wxSizeEvent &evt) {
#ifndef _WIN32
    const wxSize sz = GetClientSize();
    if (m_gl_surface != nullptr && m_gl_surface->GetSize() != sz) {
        m_gl_surface->SetSize(sz);
    }
#endif
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    m_scroll_y = sb.m_visible ? std::clamp(m_scroll_y, 0.0F, sb.m_max_scroll) : 0.0F;
    m_backend.MarkAllDirty();
    Refresh(false);
    evt.Skip();
}

void EditorCanvas::OnMouseWheel(wxMouseEvent &evt) {
    if (evt.ShiftDown() || evt.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL) {
        const float delta =
            (static_cast<float>(evt.GetWheelRotation()) / static_cast<float>(evt.GetWheelDelta())) *
            (m_has_font ? m_fonts.PrimaryMetrics().m_cell_width * 6.0F : 48.0F);
        const auto hsb = ComputeHScrollbarGeometry(GetClientSize());
        const float max_h = hsb.m_visible ? hsb.m_max_scroll : 0.0F;
        m_scroll_x = std::clamp(m_scroll_x - delta, 0.0F, max_h);
        Refresh(false);
        return;
    }
    const float delta =
        (static_cast<float>(evt.GetWheelRotation()) / static_cast<float>(evt.GetWheelDelta())) *
        LineHeightPx() * 3.0F;
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    const float max_scroll = sb.m_visible ? sb.m_max_scroll : 0.0F;
    m_scroll_y = std::clamp(m_scroll_y - delta, 0.0F, max_scroll);
    Refresh(false);
}

void EditorCanvas::OnLeftDown(wxMouseEvent &evt) {
    SetFocus();
    const wxPoint pt = evt.GetPosition();
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    if (sb.m_visible && sb.m_track.Contains(pt)) {
        m_dragging_scrollbar = true;
        m_hover_scrollbar = true;
        if (sb.m_thumb.Contains(pt)) {
            m_scrollbar_grab_offset = pt.y - sb.m_thumb.GetTop();
        } else {
            m_scrollbar_grab_offset = sb.m_thumb.GetHeight() / 2;
            ScrollFromThumbTop(pt.y - m_scrollbar_grab_offset, sb);
        }
        InputSurface()->CaptureMouse();
        Refresh(false);
        return;
    }

    const auto mm_rect = ComputeMinimapRect(GetClientSize());
    if (!mm_rect.IsEmpty() && mm_rect.Contains(pt)) {
        m_dragging_minimap = true;
        m_hover_minimap = true;
        ScrollFromMinimapY(pt.y, mm_rect);
        InputSurface()->CaptureMouse();
        Refresh(false);
        return;
    }

    const auto hsb = ComputeHScrollbarGeometry(GetClientSize());
    if (hsb.m_visible && hsb.m_track.Contains(pt)) {
        m_dragging_hscrollbar = true;
        m_hover_hscrollbar = true;
        if (hsb.m_thumb.Contains(pt)) {
            m_hscrollbar_grab_offset = pt.x - hsb.m_thumb.GetLeft();
        } else {
            m_hscrollbar_grab_offset = hsb.m_thumb.GetWidth() / 2;
            ScrollFromHThumbLeft(pt.x - m_hscrollbar_grab_offset, hsb);
        }
        InputSurface()->CaptureMouse();
        Refresh(false);
        return;
    }

    // Interactive fold-chevron hit-test inside the gutter.
    const float gutter_w = GutterWidthPx();
    if (gutter_w > 0.0F &&
        static_cast<float>(pt.x) >= (gutter_w - static_cast<float>(FromDIP(24))) &&
        static_cast<float>(pt.x) < gutter_w) {
        RefreshFoldAndDiffState();
        const float pad_top = static_cast<float>(FromDIP(uyawa::theme::space::SM));
        const float doc_y = std::max(0.0F, static_cast<float>(pt.y) + m_scroll_y - pad_top);
        const auto total_lines = m_bus.Buffer().LineCount();
        const auto total_vrows = m_display_map.VisualRowCount(total_lines);
        const auto vrow = static_cast<uyawa::core::LineIndex>(doc_y / LineHeightPx());
        if (vrow < total_vrows) {
            const auto row = m_display_map.VisualRowToBufferLine(vrow, total_lines);
            if (m_display_map.IsFoldHeader(row) && m_display_map.ToggleFoldAt(row)) {
                Refresh(false);
                return;
            }
        }
    }

    const auto offset = HitTestPoint(pt);
    if (evt.AltDown()) {
        // Alt+Click adds a simultaneous cursor.
        m_bus.Selections().Add(uyawa::core::Selection::Caret(offset));
    } else if (evt.ShiftDown()) {
        const auto anchor = m_bus.Selections().Primary().m_anchor;
        m_bus.Selections().SetSingle(uyawa::core::Selection::Span(anchor, offset));
    } else {
        m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(offset));
        m_dragging_selection = true;
        m_drag_anchor = offset;
        InputSurface()->CaptureMouse();
    }
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::OnLeftDClick(wxMouseEvent &evt) {
    const wxPoint pt = evt.GetPosition();
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    if (sb.m_visible && sb.m_track.Contains(pt)) {
        return;
    }
    // Interactive fold-chevron hit-test inside the gutter.
    const float gutter_w = GutterWidthPx();
    if (gutter_w > 0.0F &&
        static_cast<float>(pt.x) >= (gutter_w - static_cast<float>(FromDIP(24))) &&
        static_cast<float>(pt.x) < gutter_w) {
        RefreshFoldAndDiffState();
        const float pad_top = static_cast<float>(FromDIP(uyawa::theme::space::SM));
        const float doc_y = std::max(0.0F, static_cast<float>(pt.y) + m_scroll_y - pad_top);
        const auto total_lines = m_bus.Buffer().LineCount();
        const auto total_vrows = m_display_map.VisualRowCount(total_lines);
        const auto vrow = static_cast<uyawa::core::LineIndex>(doc_y / LineHeightPx());
        if (vrow < total_vrows) {
            const auto row = m_display_map.VisualRowToBufferLine(vrow, total_lines);
            if (m_display_map.IsFoldHeader(row) && m_display_map.ToggleFoldAt(row)) {
                Refresh(false);
                return;
            }
        }
    }

    const auto offset = HitTestPoint(pt);
    const auto word = m_bus.WordRangeAt(offset);
    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(word.m_start, word.m_end));
    NotifyCaret();
    Refresh(false);
}

void EditorCanvas::OnMouseMove(wxMouseEvent &evt) {
    const wxPoint pt = evt.GetPosition();
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    const auto hsb = ComputeHScrollbarGeometry(GetClientSize());

    if (m_dragging_scrollbar) {
        if (!evt.Dragging() || !evt.LeftIsDown()) {
            m_dragging_scrollbar = false;
            if (InputSurface()->HasCapture()) {
                InputSurface()->ReleaseMouse();
            }
            Refresh(false);
            return;
        }
        ScrollFromThumbTop(pt.y - m_scrollbar_grab_offset, sb);
        Refresh(false);
        return;
    }

    if (m_dragging_hscrollbar) {
        if (!evt.Dragging() || !evt.LeftIsDown()) {
            m_dragging_hscrollbar = false;
            if (InputSurface()->HasCapture()) {
                InputSurface()->ReleaseMouse();
            }
            Refresh(false);
            return;
        }
        ScrollFromHThumbLeft(pt.x - m_hscrollbar_grab_offset, hsb);
        Refresh(false);
        return;
    }

    if (m_dragging_selection) {
        if (!evt.Dragging() || !evt.LeftIsDown()) {
            m_dragging_selection = false;
            if (InputSurface()->HasCapture()) {
                InputSurface()->ReleaseMouse();
            }
            return;
        }
        const auto head = HitTestPoint(pt);
        m_bus.Selections().SetSingle(uyawa::core::Selection::Span(m_drag_anchor, head));
        NotifyCaret();
        Refresh(false);
        return;
    }

    if (m_dragging_minimap) {
        if (!evt.Dragging() || !evt.LeftIsDown()) {
            m_dragging_minimap = false;
            if (InputSurface()->HasCapture()) {
                InputSurface()->ReleaseMouse();
            }
            Refresh(false);
            return;
        }
        ScrollFromMinimapY(pt.y, ComputeMinimapRect(GetClientSize()));
        Refresh(false);
        return;
    }

    const bool over_sb = sb.m_visible && sb.m_track.Contains(pt);
    const bool over_hsb = hsb.m_visible && hsb.m_track.Contains(pt);
    const auto mm_rect = ComputeMinimapRect(GetClientSize());
    const bool over_mm = !mm_rect.IsEmpty() && mm_rect.Contains(pt);
    const bool over_gutter = GutterWidthPx() > 0.0F && static_cast<float>(pt.x) < GutterWidthPx();
    const wxStockCursor desired_cursor =
        (over_sb || over_hsb || over_mm || over_gutter) ? wxCURSOR_HAND : wxCURSOR_IBEAM;
    if (desired_cursor != m_cursor_kind) {
        m_cursor_kind = desired_cursor;
        InputSurface()->SetCursor(wxCursor(desired_cursor));
    }
    if (over_sb != m_hover_scrollbar || over_hsb != m_hover_hscrollbar ||
        over_mm != m_hover_minimap || over_gutter != m_hover_gutter) {
        m_hover_scrollbar = over_sb;
        m_hover_hscrollbar = over_hsb;
        m_hover_minimap = over_mm;
        m_hover_gutter = over_gutter;
        Refresh(false);
    }

    // Never pop up blocking OS tooltips over code; show full text only as a quiet bottom-edge
    // ghost echo when hovering an ellipsized annotation.
    std::string next_echo;
    for (const auto &span : m_ghost_hover_spans) {
        if (span.m_truncated && span.m_rect.Contains(pt) && !span.m_tooltip.empty()) {
            next_echo = span.m_tooltip;
            break;
        }
    }
    if (next_echo != m_hover_ghost_echo) {
        m_hover_ghost_echo = std::move(next_echo);
        Refresh(false);
    }
    if (!m_last_diag_tooltip.empty()) {
        m_last_diag_tooltip.clear();
        InputSurface()->UnsetToolTip();
    }
}

void EditorCanvas::OnMouseLeave(wxMouseEvent & /*evt*/) {
    bool needs_refresh = false;
    if (!m_hover_ghost_echo.empty()) {
        m_hover_ghost_echo.clear();
        needs_refresh = true;
    }
    if (!m_last_diag_tooltip.empty()) {
        m_last_diag_tooltip.clear();
        InputSurface()->UnsetToolTip();
    }
    if ((m_hover_scrollbar || m_hover_hscrollbar || m_hover_gutter) && !m_dragging_scrollbar &&
        !m_dragging_hscrollbar) {
        m_hover_scrollbar = false;
        m_hover_hscrollbar = false;
        m_hover_gutter = false;
        if (m_cursor_kind != wxCURSOR_IBEAM) {
            m_cursor_kind = wxCURSOR_IBEAM;
            InputSurface()->SetCursor(wxCursor(wxCURSOR_IBEAM));
        }
        needs_refresh = true;
    }
    if (needs_refresh) {
        Refresh(false);
    }
}

void EditorCanvas::OnLeftUp(wxMouseEvent & /*evt*/) {
    bool needs_refresh = false;
    if (m_dragging_scrollbar) {
        m_dragging_scrollbar = false;
        needs_refresh = true;
    }
    if (m_dragging_hscrollbar) {
        m_dragging_hscrollbar = false;
        needs_refresh = true;
    }
    if (m_dragging_minimap) {
        m_dragging_minimap = false;
        needs_refresh = true;
    }
    if (m_dragging_selection) {
        m_dragging_selection = false;
    }
    if (InputSurface()->HasCapture()) {
        InputSurface()->ReleaseMouse();
    }
    if (needs_refresh) {
        Refresh(false);
    }
}

void EditorCanvas::OnKeyDown(wxKeyEvent &evt) {
    using uyawa::core::CommandId;
    using uyawa::core::CommandPayload;
    using uyawa::core::SelectionMoveMode;

    if (!m_hover_ghost_echo.empty()) {
        m_hover_ghost_echo.clear();
    }

    const int key = evt.GetKeyCode();
    const auto move_mode = evt.ShiftDown() ? SelectionMoveMode::EXTEND : SelectionMoveMode::MOVE;

    if (m_config.m_vim_mode && key == WXK_ESCAPE) {
        m_vim_state = VimModeState::NORMAL;
        m_vim_pending_op = '\0';
        const auto head = m_bus.Selections().Primary().m_head;
        m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(head));
        NotifyCaret();
        Refresh(false);
        return;
    }

    if (evt.ControlDown()) {
        if (m_config.m_vim_mode && m_vim_state == VimModeState::NORMAL && key == 'R') {
            (void)m_bus.Dispatch(CommandId::REDO);
            EnsurePrimaryCaretVisible();
            NotifyCaret();
            Refresh(false);
            return;
        }
        if (key == 'A') {
            (void)m_bus.Dispatch(CommandId::SELECT_ALL);
        } else if (key == 'D') {
            (void)m_bus.Dispatch(CommandId::SELECT_NEXT_OCCURRENCE);
        } else if (key == 'C') {
            CopyToClipboard();
            return;
        } else if (key == 'X') {
            CopyToClipboard();
            (void)m_bus.Dispatch(CommandId::ERASE_BACKWARD);
        } else if (key == 'V') {
            PasteFromClipboard();
        } else if (key == 'Z') {
            (void)m_bus.Dispatch(evt.ShiftDown() ? CommandId::REDO : CommandId::UNDO);
        } else if (key == 'Y') {
            (void)m_bus.Dispatch(CommandId::REDO);
        } else if (key == '/') {
            ToggleLineComment();
            return;
        } else {
            evt.Skip();
            return;
        }
        EnsurePrimaryCaretVisible();
        NotifyCaret();
        Refresh(false);
        return;
    }

    if (evt.AltDown() && !evt.ControlDown()) {
        if (key == WXK_UP) {
            MoveLineUp();
            return;
        }
        if (key == WXK_DOWN) {
            MoveLineDown();
            return;
        }
    }

    // QoL: Ctrl+/ toggles line comments across the active line or selection.
    if (evt.ControlDown() && !evt.AltDown() && (key == '/' || key == WXK_NUMPAD_DIVIDE)) {
        std::string prefix = "// ";
        if (m_language == uyawa::syntax::LanguageId::PYTHON ||
            m_language == uyawa::syntax::LanguageId::ELIXIR ||
            m_language == uyawa::syntax::LanguageId::R) {
            prefix = "# ";
        } else if (m_language == uyawa::syntax::LanguageId::SQL) {
            prefix = "-- ";
        }
        const auto sel = m_bus.Selections().Primary();
        const auto p0 = m_bus.Buffer().ByteToPoint(sel.Start());
        const auto p1 = m_bus.Buffer().ByteToPoint(sel.End());
        if (p0 && p1) {
            const std::uint32_t start_row = p0->m_row;
            const std::uint32_t end_row = p1->m_row;
            const auto first_r = m_bus.Buffer().LineByteRange(start_row);
            const auto last_r = m_bus.Buffer().LineByteRange(end_row);
            if (first_r && last_r) {
                bool all_commented = true;
                std::vector<std::string> lines;
                lines.reserve(end_row - start_row + 1U);
                const std::string_view bare_prefix =
                    prefix.ends_with(' ') ? std::string_view(prefix).substr(0U, prefix.size() - 1U)
                                          : std::string_view(prefix);
                for (std::uint32_t r = start_row; r <= end_row; ++r) {
                    std::string lt = m_bus.Buffer().LineText(r).value_or(std::string{});
                    std::size_t ws = 0U;
                    while (ws < lt.size() && (lt[ws] == ' ' || lt[ws] == '\t')) {
                        ++ws;
                    }
                    if (ws < lt.size() &&
                        !std::string_view(lt).substr(ws).starts_with(bare_prefix)) {
                        all_commented = false;
                    }
                    lines.push_back(std::move(lt));
                }
                std::string rebuilt;
                for (std::size_t i = 0U; i < lines.size(); ++i) {
                    std::string &lt = lines[i];
                    std::size_t ws = 0U;
                    while (ws < lt.size() && (lt[ws] == ' ' || lt[ws] == '\t')) {
                        ++ws;
                    }
                    if (all_commented) {
                        if (std::string_view(lt).substr(ws).starts_with(prefix)) {
                            lt.erase(ws, prefix.size());
                        } else if (std::string_view(lt).substr(ws).starts_with(bare_prefix)) {
                            lt.erase(ws, bare_prefix.size());
                        }
                    } else if (ws < lt.size() || lines.size() == 1U) {
                        lt.insert(ws, prefix);
                    }
                    if (i > 0U) {
                        rebuilt.push_back('\n');
                    }
                    rebuilt.append(lt);
                }
                m_bus.Selections().SetSingle(
                    uyawa::core::Selection::Span(first_r->m_start, last_r->m_end));
                (void)m_bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = rebuilt});
                NotifyCaret();
                Refresh(false);
            }
        }
        return;
    }

    // QoL: Alt+Shift+Down duplicates the active line below; Alt+Up / Alt+Down moves it.
    if (evt.AltDown() && !evt.ControlDown() && (key == WXK_UP || key == WXK_DOWN)) {
        const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
        const std::size_t total_lines = m_bus.Buffer().LineCount();
        if (pt && total_lines > 0U) {
            const std::uint32_t row = pt->m_row;
            if (evt.ShiftDown() && key == WXK_DOWN) {
                if (const auto lr = m_bus.Buffer().LineByteRange(row); lr) {
                    const std::string line = m_bus.Buffer().LineText(row).value_or(std::string{});
                    m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(lr->m_end));
                    (void)m_bus.Dispatch(CommandId::INSERT_TEXT,
                                         CommandPayload{.m_text = "\n" + line});
                    NotifyCaret();
                    Refresh(false);
                }
                return;
            }
            if (!evt.ShiftDown()) {
                const bool move_up = (key == WXK_UP && row > 0U);
                const bool move_down =
                    (key == WXK_DOWN && static_cast<std::size_t>(row + 1U) < total_lines);
                if (move_up || move_down) {
                    const std::uint32_t r0 = move_up ? (row - 1U) : row;
                    const std::uint32_t r1 = r0 + 1U;
                    const auto lr0 = m_bus.Buffer().LineByteRange(r0);
                    const auto lr1 = m_bus.Buffer().LineByteRange(r1);
                    if (lr0 && lr1) {
                        const std::string s0 = m_bus.Buffer().LineText(r0).value_or(std::string{});
                        const std::string s1 = m_bus.Buffer().LineText(r1).value_or(std::string{});
                        m_bus.Selections().SetSingle(
                            uyawa::core::Selection::Span(lr0->m_start, lr1->m_end));
                        (void)m_bus.Dispatch(CommandId::INSERT_TEXT,
                                             CommandPayload{.m_text = s1 + "\n" + s0});
                        const std::uint32_t target_row = move_up ? r0 : r1;
                        if (const auto new_lr = m_bus.Buffer().LineByteRange(target_row); new_lr) {
                            const auto new_col = std::min<std::size_t>(
                                pt->m_column, new_lr->m_end - new_lr->m_start);
                            m_bus.Selections().SetSingle(
                                uyawa::core::Selection::Caret(new_lr->m_start + new_col));
                        }
                        EnsurePrimaryCaretVisible();
                        NotifyCaret();
                        Refresh(false);
                    }
                }
                return;
            }
        }
    }

    switch (key) {
        case WXK_BACK: {
            // Smart empty-pair backspace: deleting inside (), [], {}, "", '' removes both chars.
            const auto &sels = m_bus.Selections();
            const auto primary = sels.Primary();
            if (sels.Count() == 1U && primary.IsCaret() && primary.m_head > 0U &&
                primary.m_head < m_bus.Buffer().ByteLength()) {
                if (const auto pair = m_bus.Buffer().SliceText(
                        uyawa::core::ByteRange{primary.m_head - 1U, primary.m_head + 1U});
                    pair && (*pair == "()" || *pair == "[]" || *pair == "{}" || *pair == "\"\"" ||
                             *pair == "''")) {
                    m_bus.Selections().SetSingle(
                        uyawa::core::Selection::Span(primary.m_head - 1U, primary.m_head + 1U));
                }
            }
            (void)m_bus.Dispatch(CommandId::ERASE_BACKWARD);
            break;
        }
        case WXK_DELETE:
            (void)m_bus.Dispatch(CommandId::ERASE_FORWARD);
            break;
        case WXK_LEFT:
            (void)m_bus.Dispatch(CommandId::MOVE_LEFT, CommandPayload{.m_move_mode = move_mode});
            break;
        case WXK_RIGHT:
            (void)m_bus.Dispatch(CommandId::MOVE_RIGHT, CommandPayload{.m_move_mode = move_mode});
            break;
        case WXK_UP:
            (void)m_bus.Dispatch(CommandId::MOVE_UP, CommandPayload{.m_move_mode = move_mode});
            break;
        case WXK_DOWN:
            (void)m_bus.Dispatch(CommandId::MOVE_DOWN, CommandPayload{.m_move_mode = move_mode});
            break;
        case WXK_HOME:
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_START,
                                 CommandPayload{.m_move_mode = move_mode});
            break;
        case WXK_END:
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_END,
                                 CommandPayload{.m_move_mode = move_mode});
            break;
        case WXK_TAB: {
            const std::string indent =
                m_config.m_insert_spaces ? std::string(m_config.m_tab_width, ' ') : "\t";
            const auto primary = m_bus.Selections().Primary();
            const auto range = primary.Range();
            const auto p0 = m_bus.Buffer().ByteToPoint(range.m_start);
            const auto p1 = m_bus.Buffer().ByteToPoint(range.m_end);
            const bool multi_line = !primary.IsCaret() && p0 && p1 && p1->m_row > p0->m_row;
            if (evt.ShiftDown() || multi_line) {
                if (p0 && p1) {
                    const auto r0 = p0->m_row;
                    auto r1 = p1->m_row;
                    if (multi_line && p1->m_column == 0U && r1 > r0) {
                        --r1;
                    }
                    const auto lr0 = m_bus.Buffer().LineByteRange(r0);
                    const auto lr1 = m_bus.Buffer().LineByteRange(r1);
                    if (lr0 && lr1) {
                        std::string block;
                        for (auto r = r0; r <= r1; ++r) {
                            std::string line = m_bus.Buffer().LineText(r).value_or(std::string{});
                            if (evt.ShiftDown()) {
                                if (!line.empty() && line[0] == '\t') {
                                    line.erase(0U, 1U);
                                } else {
                                    std::size_t rem = 0U;
                                    while (rem < line.size() && rem < m_config.m_tab_width &&
                                           line[rem] == ' ') {
                                        ++rem;
                                    }
                                    line.erase(0U, rem);
                                }
                            } else if (!line.empty() || r0 == r1) {
                                line.insert(0U, indent);
                            }
                            if (r > r0) {
                                block.push_back('\n');
                            }
                            block += line;
                        }
                        m_bus.Selections().SetSingle(
                            uyawa::core::Selection::Span(lr0->m_start, lr1->m_end));
                        (void)m_bus.Dispatch(CommandId::INSERT_TEXT,
                                             CommandPayload{.m_text = block});
                        if (multi_line) {
                            m_bus.Selections().SetSingle(uyawa::core::Selection::Span(
                                lr0->m_start, lr0->m_start + block.size()));
                        }
                    }
                }
            } else {
                (void)m_bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = indent});
            }
            break;
        }
        case WXK_RETURN:
        case WXK_NUMPAD_ENTER: {
            std::string insert_str = "\n";
            const auto primary_head = m_bus.Selections().Primary().m_head;
            if (const auto pt = m_bus.Buffer().ByteToPoint(primary_head); pt) {
                const std::string line = m_bus.Buffer().LineText(pt->m_row).value_or(std::string{});
                std::size_t ws = 0U;
                while (ws < line.size() && (line[ws] == ' ' || line[ws] == '\t')) {
                    ++ws;
                }
                std::string leading = line.substr(0U, ws);
                const std::size_t upto = std::min<std::size_t>(line.size(), pt->m_column);
                std::string_view before_caret = std::string_view(line).substr(0U, upto);
                std::string_view after_caret = std::string_view(line).substr(upto);
                while (!before_caret.empty() &&
                       (before_caret.back() == ' ' || before_caret.back() == '\t')) {
                    before_caret.remove_suffix(1U);
                }
                while (!after_caret.empty() &&
                       (after_caret.front() == ' ' || after_caret.front() == '\t')) {
                    after_caret.remove_prefix(1U);
                }

                // Smart bracket expansion: Enter inside {|} / [|] / (|) opens an indented body
                // line and aligns the closing delimiter below.
                const bool between_delims =
                    m_bus.Selections().Count() == 1U && m_bus.Selections().Primary().IsCaret() &&
                    !before_caret.empty() && !after_caret.empty() &&
                    ((before_caret.back() == '{' && after_caret.front() == '}') ||
                     (before_caret.back() == '[' && after_caret.front() == ']') ||
                     (before_caret.back() == '(' && after_caret.front() == ')'));
                if (between_delims) {
                    const std::string one_indent =
                        m_config.m_insert_spaces ? std::string(m_config.m_tab_width, ' ') : "\t";
                    insert_str = "\n" + leading + one_indent + "\n" + leading;
                    const auto mid_caret = primary_head + 1U + leading.size() + one_indent.size();
                    (void)m_bus.Dispatch(CommandId::INSERT_TEXT,
                                         CommandPayload{.m_text = insert_str});
                    m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(mid_caret));
                    break;
                }

                bool increase_indent = false;
                if (!before_caret.empty()) {
                    const char last = before_caret.back();
                    if (last == '{' || last == '[' ||
                        (m_language == uyawa::syntax::LanguageId::PYTHON && last == ':')) {
                        increase_indent = true;
                    } else if ((m_language == uyawa::syntax::LanguageId::HTML ||
                                m_language == uyawa::syntax::LanguageId::MARKDOWN) &&
                               last == '>' && !before_caret.ends_with("/>")) {
                        // Indent only for an unclosed non-void opening HTML tag (siblings stay
                        // aligned).
                        const auto lt = before_caret.rfind('<');
                        if (lt != std::string_view::npos && lt + 1U < before_caret.size() &&
                            before_caret[lt + 1U] != '/' && before_caret[lt + 1U] != '!') {
                            std::size_t te = lt + 1U;
                            while (
                                te < before_caret.size() &&
                                (std::isalnum(static_cast<unsigned char>(before_caret[te])) != 0 ||
                                 before_caret[te] == '-' || before_caret[te] == ':')) {
                                ++te;
                            }
                            std::string tag(before_caret.substr(lt + 1U, te - (lt + 1U)));
                            for (char &tc : tag) {
                                tc =
                                    static_cast<char>(std::tolower(static_cast<unsigned char>(tc)));
                            }
                            constexpr std::array<std::string_view, 14> kVoidTags{{
                                "area",
                                "base",
                                "br",
                                "col",
                                "embed",
                                "hr",
                                "img",
                                "input",
                                "link",
                                "meta",
                                "param",
                                "source",
                                "track",
                                "wbr",
                            }};
                            const bool is_void = std::find(kVoidTags.begin(), kVoidTags.end(),
                                                           tag) != kVoidTags.end();
                            const std::string close_tag = "</" + tag + ">";
                            const bool closed_inline =
                                before_caret.find(close_tag, lt) != std::string_view::npos;
                            if (!tag.empty() && !is_void && !closed_inline) {
                                increase_indent = true;
                            }
                        }
                    }
                }
                insert_str += leading;
                if (increase_indent) {
                    insert_str +=
                        m_config.m_insert_spaces ? std::string(m_config.m_tab_width, ' ') : "\t";
                }
            }
            (void)m_bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = insert_str});
            break;
        }
        default:
            evt.Skip();
            return;
    }

    EnsurePrimaryCaretVisible();
    NotifyCaret();
    Refresh(false);
}

bool EditorCanvas::HandleVimNormalChar(char ch) {
    using uyawa::core::CommandId;
    using uyawa::core::CommandPayload;
    using uyawa::core::SelectionMoveMode;

    const auto mode =
        (m_vim_state == VimModeState::VISUAL) ? SelectionMoveMode::EXTEND : SelectionMoveMode::MOVE;

    if (m_vim_pending_op == 'g') {
        m_vim_pending_op = '\0';
        if (ch == 'g') {
            GoToLineColumn(1U, 1U);
            return true;
        }
        return true;
    }
    if (m_vim_pending_op == 'd') {
        m_vim_pending_op = '\0';
        if (ch == 'd') {
            const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
            if (pt) {
                if (const auto r = m_bus.Buffer().LineByteRange(pt->m_row); r) {
                    const auto end = std::min(m_bus.Buffer().ByteLength(), r->m_end + 1U);
                    m_bus.Selections().SetSingle(uyawa::core::Selection::Span(r->m_start, end));
                    CopyToClipboard();
                    (void)m_bus.Dispatch(CommandId::ERASE_BACKWARD);
                }
            }
        }
        return true;
    }
    if (m_vim_pending_op == 'y') {
        m_vim_pending_op = '\0';
        if (ch == 'y') {
            const auto pt = m_bus.Buffer().ByteToPoint(m_bus.Selections().Primary().m_head);
            if (pt) {
                if (const auto r = m_bus.Buffer().LineByteRange(pt->m_row); r) {
                    const auto old_head = m_bus.Selections().Primary().m_head;
                    m_bus.Selections().SetSingle(
                        uyawa::core::Selection::Span(r->m_start, r->m_end));
                    CopyToClipboard();
                    m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(old_head));
                }
            }
        }
        return true;
    }

    switch (ch) {
        case 'h':
            (void)m_bus.Dispatch(CommandId::MOVE_LEFT, CommandPayload{.m_move_mode = mode});
            return true;
        case 'j':
            (void)m_bus.Dispatch(CommandId::MOVE_DOWN, CommandPayload{.m_move_mode = mode});
            return true;
        case 'k':
            (void)m_bus.Dispatch(CommandId::MOVE_UP, CommandPayload{.m_move_mode = mode});
            return true;
        case 'l':
            (void)m_bus.Dispatch(CommandId::MOVE_RIGHT, CommandPayload{.m_move_mode = mode});
            return true;
        case 'w': {
            const auto &buf = m_bus.Buffer();
            const auto len = buf.ByteLength();
            const auto primary = m_bus.Selections().Primary();
            auto pos = primary.m_head;
            if (const auto full = buf.SliceText(uyawa::core::ByteRange{0U, len}); full) {
                const auto is_word = [](char c) {
                    const auto uc = static_cast<unsigned char>(c);
                    return std::isalnum(uc) != 0 || c == '_';
                };
                if (pos < len) {
                    const bool started_word = is_word((*full)[pos]);
                    while (pos < len && is_word((*full)[pos]) == started_word &&
                           std::isspace(static_cast<unsigned char>((*full)[pos])) == 0) {
                        ++pos;
                    }
                    while (pos < len &&
                           std::isspace(static_cast<unsigned char>((*full)[pos])) != 0) {
                        ++pos;
                    }
                }
            }
            if (mode == SelectionMoveMode::EXTEND) {
                m_bus.Selections().SetSingle(uyawa::core::Selection::Span(primary.m_anchor, pos));
            } else {
                m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(pos));
            }
            return true;
        }
        case 'b': {
            const auto &buf = m_bus.Buffer();
            const auto len = buf.ByteLength();
            const auto primary = m_bus.Selections().Primary();
            auto pos = primary.m_head;
            if (const auto full = buf.SliceText(uyawa::core::ByteRange{0U, len}); full) {
                const auto is_word = [](char c) {
                    const auto uc = static_cast<unsigned char>(c);
                    return std::isalnum(uc) != 0 || c == '_';
                };
                if (pos > 0U) {
                    --pos;
                    while (pos > 0U &&
                           std::isspace(static_cast<unsigned char>((*full)[pos])) != 0) {
                        --pos;
                    }
                    const bool in_word = is_word((*full)[pos]);
                    while (pos > 0U && is_word((*full)[pos - 1U]) == in_word &&
                           std::isspace(static_cast<unsigned char>((*full)[pos - 1U])) == 0) {
                        --pos;
                    }
                }
            }
            if (mode == SelectionMoveMode::EXTEND) {
                m_bus.Selections().SetSingle(uyawa::core::Selection::Span(primary.m_anchor, pos));
            } else {
                m_bus.Selections().SetSingle(uyawa::core::Selection::Caret(pos));
            }
            return true;
        }
        case '0':
        case '^':
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_START, CommandPayload{.m_move_mode = mode});
            return true;
        case '$':
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_END, CommandPayload{.m_move_mode = mode});
            return true;
        case 'G':
            GoToLineColumn(static_cast<std::uint32_t>(m_bus.Buffer().LineCount()), 1U);
            return true;
        case 'g':
        case 'd':
        case 'y':
            m_vim_pending_op = ch;
            return true;
        case 'i':
            m_vim_state = VimModeState::INSERT;
            return true;
        case 'a':
            (void)m_bus.Dispatch(CommandId::MOVE_RIGHT,
                                 CommandPayload{.m_move_mode = SelectionMoveMode::MOVE});
            m_vim_state = VimModeState::INSERT;
            return true;
        case 'I':
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_START,
                                 CommandPayload{.m_move_mode = SelectionMoveMode::MOVE});
            m_vim_state = VimModeState::INSERT;
            return true;
        case 'A':
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_END,
                                 CommandPayload{.m_move_mode = SelectionMoveMode::MOVE});
            m_vim_state = VimModeState::INSERT;
            return true;
        case 'o':
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_END,
                                 CommandPayload{.m_move_mode = SelectionMoveMode::MOVE});
            (void)m_bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = "\n"});
            m_vim_state = VimModeState::INSERT;
            return true;
        case 'O':
            (void)m_bus.Dispatch(CommandId::MOVE_LINE_START,
                                 CommandPayload{.m_move_mode = SelectionMoveMode::MOVE});
            (void)m_bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = "\n"});
            (void)m_bus.Dispatch(CommandId::MOVE_UP,
                                 CommandPayload{.m_move_mode = SelectionMoveMode::MOVE});
            m_vim_state = VimModeState::INSERT;
            return true;
        case 'v':
            m_vim_state =
                (m_vim_state == VimModeState::VISUAL) ? VimModeState::NORMAL : VimModeState::VISUAL;
            return true;
        case 'x':
            (void)m_bus.Dispatch(CommandId::ERASE_FORWARD);
            return true;
        case 'p':
            PasteFromClipboard();
            return true;
        case 'u':
            (void)m_bus.Dispatch(CommandId::UNDO);
            return true;
        default:
            return true;
    }
}

void EditorCanvas::OnChar(wxKeyEvent &evt) {
    const wxChar ch = evt.GetUnicodeKey();
    if (ch == WXK_NONE || evt.ControlDown() || evt.AltDown()) {
        evt.Skip();
        return;
    }
    if (m_config.m_vim_mode && m_vim_state != VimModeState::INSERT) {
        if (ch >= 0x20 && ch < 0x7F && HandleVimNormalChar(static_cast<char>(ch))) {
            EnsurePrimaryCaretVisible();
            NotifyCaret();
            Refresh(false);
        }
        return;
    }
    if (ch == '\r' || ch == '\n') {
        (void)m_bus.Dispatch(uyawa::core::CommandId::INSERT_TEXT,
                             uyawa::core::CommandPayload{.m_text = "\n"});
        EnsurePrimaryCaretVisible();
        NotifyCaret();
        Refresh(false);
        return;
    }
    if (ch >= 0x20) {
        const wxString str(ch);
        const auto utf8 = str.utf8_string();
        (void)m_bus.Dispatch(uyawa::core::CommandId::INSERT_AUTO_PAIR,
                             uyawa::core::CommandPayload{.m_text = utf8});
        EnsurePrimaryCaretVisible();
        NotifyCaret();
        Refresh(false);
    }
}

}  // namespace uyawa::ui
