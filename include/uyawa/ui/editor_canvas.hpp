// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/editor_canvas.hpp
// Purpose:     Interactive owner-rendered editor canvas (scroll, multi-cursor, IME)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/bitmap.h>
#include <wx/window.h>

#ifndef _WIN32
#include <wx/glcanvas.h>
#endif

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "uyawa/core/command_bus.hpp"
#include "uyawa/core/display_map.hpp"
#include "uyawa/lsp/i_intelligence_provider.hpp"
#include "uyawa/render/font_manager.hpp"
#include "uyawa/render/glyph_atlas.hpp"
#include "uyawa/render/line_shaper_cache.hpp"
#include "uyawa/render/opengl33_backend.hpp"
#include "uyawa/render/simd_cpu_backend.hpp"
#include "uyawa/services/git_gutter_service.hpp"
#include "uyawa/services/search_engine.hpp"
#include "uyawa/syntax/query_highlighter.hpp"
#include "uyawa/syntax/syntax_worker.hpp"
#include "uyawa/theme/theme_registry.hpp"
#include "uyawa/ui/ime_bridge.hpp"

namespace uyawa::ui {

using CaretChangedCallback =
    std::function<void(std::uint32_t line, std::uint32_t col, std::size_t cursor_count)>;
using BufferChangedCallback = std::function<void(std::uint64_t version)>;

struct EditorCanvasConfig {
    std::uint16_t m_font_size{15};
    std::uint8_t m_tab_width{4};
    bool m_insert_spaces{true};
    bool m_show_line_numbers{true};
    bool m_highlight_active_line{true};
    bool m_enable_ligatures{true};
    bool m_vim_mode{false};
    bool m_show_minimap{true};
    bool m_show_git_blame{true};
    bool m_show_inline_diagnostics{true};
    bool m_font_bold{false};
    bool m_font_italic{false};
    float m_ui_scale{1.0F};
    std::filesystem::path m_font_path{};
};

enum class VimModeState : std::uint8_t { NORMAL, INSERT, VISUAL };

enum class SearchJumpPolicy : std::uint8_t { JUMP_TO_NEAREST, KEEP_VIEW };

/// @brief Custom owner-rendered code editor canvas (zero wxTextCtrl).
///
/// Supports smooth vertical scrolling, sub-glyph mouse hit-testing, drag selection,
/// Alt+Click & Ctrl+D multi-cursor editing, clipboard integration, and IME pre-edit.
class EditorCanvas final : public wxWindow {
   public:
    EditorCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                 uyawa::core::TextBuffer initial_buffer, CaretChangedCallback on_caret_changed,
                 bool force_software = false);
    ~EditorCanvas() override;

    void Refresh(bool eraseBackground = true, const wxRect *rect = nullptr) override;
    void SetFocus() override;
    void OnHostShown();

    void ApplyTheme();
    void ApplyConfig(const EditorCanvasConfig &config);
    void SetLanguage(uyawa::syntax::LanguageId lang);

    // Search & Replace integration (Ctrl+F / Ctrl+H)
    std::size_t SetSearchMatches(std::vector<uyawa::services::SearchMatch> matches,
                                 SearchJumpPolicy jump = SearchJumpPolicy::JUMP_TO_NEAREST);
    void ClearSearchMatches();
    std::optional<std::size_t> FindNextMatch();
    std::optional<std::size_t> FindPreviousMatch();
    bool ReplaceCurrentMatch(std::string_view replacement);
    std::size_t ReplaceAllMatches(std::string_view replacement);
    [[nodiscard]] std::size_t SearchMatchCount() const noexcept { return m_search_matches.size(); }
    [[nodiscard]] std::optional<std::size_t> ActiveMatchIndex() const noexcept {
        return m_active_match_index;
    }

    void SetFilePath(std::filesystem::path path) { m_file_path = std::move(path); }
    [[nodiscard]] const std::optional<std::filesystem::path> &FilePath() const noexcept {
        return m_file_path;
    }
    [[nodiscard]] auto SaveToDisk(const std::filesystem::path &path)
        -> std::expected<void, uyawa::core::IoError>;

    void Undo();
    void Redo();
    void Cut();
    void Copy();
    void Paste();
    void SelectAll();
    void SelectNextOccurrence();
    void DuplicateLine();
    void ToggleLineComment();
    void MoveLineUp();
    void MoveLineDown();
    void GoToLineColumn(std::uint32_t one_based_line, std::uint32_t one_based_col = 1U);
    bool GoToNextDiagnostic();

    // Stage 1.7: Live Git gutter baseline & interactive code folding
    void SetDiffBaseText(std::string_view base_utf8, bool is_git_head = false);
    [[nodiscard]] const std::vector<std::string> &DiffBaseLines() const noexcept {
        return m_diff_base_lines;
    }
    [[nodiscard]] bool IsGitHeadBaseline() const noexcept { return m_diff_base_is_git_head; }
    void ToggleFoldAtCursor();
    void FoldAll();
    void UnfoldAll();

    // Stage 1.8: Live LSP diagnostics squiggles, hover & completion
    void SetBufferChangedCallback(BufferChangedCallback cb) { m_on_buffer_changed = std::move(cb); }
    void SetLspDiagnostics(std::vector<uyawa::lsp::UnifiedDiagnostic> diagnostics);
    [[nodiscard]] const std::vector<uyawa::lsp::UnifiedDiagnostic> &LspDiagnostics()
        const noexcept {
        return m_lsp_diagnostics;
    }
    [[nodiscard]] uyawa::core::Utf16Point PrimaryCaretUtf16Point() const;
    void InsertCompletionText(std::string_view insert_text);

    [[nodiscard]] std::string_view RendererBadge() const noexcept {
        return (m_gpu_active && m_gl_backend != nullptr) ? m_gl_backend->BackendName()
                                                         : m_backend.BackendName();
    }
    [[nodiscard]] std::string_view GpuAdapterName() const noexcept { return m_gpu_renderer_name; }
    [[nodiscard]] bool IsVimModeEnabled() const noexcept { return m_config.m_vim_mode; }
    [[nodiscard]] VimModeState CurrentVimState() const noexcept { return m_vim_state; }
    [[nodiscard]] std::string_view VimModeBadge() const noexcept;
    [[nodiscard]] uyawa::syntax::LanguageId Language() const noexcept { return m_language; }
    [[nodiscard]] std::uint32_t ErrorCount() const noexcept { return m_error_count; }
    [[nodiscard]] std::uint32_t WarningCount() const noexcept { return m_warning_count; }
    [[nodiscard]] std::uint32_t InfoCount() const noexcept { return m_info_count; }
    void SetDiagnosticCounts(std::uint32_t errors, std::uint32_t warnings,
                             std::uint32_t infos = 0U) noexcept {
        m_error_count = errors;
        m_warning_count = warnings;
        m_info_count = infos;
    }
    [[nodiscard]] uyawa::core::CommandBus &Bus() noexcept { return m_bus; }

   private:
    struct ScrollbarGeometry {
        bool m_visible{false};
        wxRect m_track{};
        wxRect m_thumb{};
        float m_max_scroll{0.0F};
    };

    void InitializeFonts();
    void InitializeGpuSurface(bool force_software);
    bool EnsureGpuInitialized();
    void FallbackToCpuBackend();
    void OnGlPaint(wxPaintEvent &evt);
    [[nodiscard]] wxWindow *InputSurface() noexcept;
    void RefreshFoldAndDiffState();
    void TriggerAsyncGitBlame(std::uint32_t zero_based_row);
    bool HandleVimNormalChar(char ch);
    [[nodiscard]] wxRect ComputeMinimapRect(wxSize client) const;
    void ScrollFromMinimapY(int y_px, const wxRect &mm_rect);
    void BuildFrameCommands(uyawa::render::ViewportSize vp);
    void BlitFramebufferToBitmap();
    void NotifyCaret();
    void EnsurePrimaryCaretVisible();
    void CopyToClipboard();
    void PasteFromClipboard();
    void ScrollFromThumbTop(int thumb_top_px, const ScrollbarGeometry &sb);
    void ScrollFromHThumbLeft(int thumb_left_px, const ScrollbarGeometry &hsb);
    void SelectActiveSearchMatch();

    [[nodiscard]] float LineHeightPx() const noexcept;
    [[nodiscard]] float GutterWidthPx() const;
    [[nodiscard]] ScrollbarGeometry ComputeScrollbarGeometry(wxSize client) const;
    [[nodiscard]] ScrollbarGeometry ComputeHScrollbarGeometry(wxSize client) const;
    [[nodiscard]] std::optional<std::pair<uyawa::core::ByteOffset, uyawa::core::ByteOffset>>
    FindMatchingBrackets() const;
    [[nodiscard]] uyawa::core::ByteOffset HitTestPoint(const wxPoint &pt);

    void OnPaint(wxPaintEvent &evt);
    void OnSize(wxSizeEvent &evt);
    void OnMouseWheel(wxMouseEvent &evt);
    void OnLeftDown(wxMouseEvent &evt);
    void OnLeftDClick(wxMouseEvent &evt);
    void OnMouseMove(wxMouseEvent &evt);
    void OnMouseLeave(wxMouseEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);
    void OnChar(wxKeyEvent &evt);
    void OnKeyDown(wxKeyEvent &evt);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    uyawa::core::CommandBus m_bus;
    CaretChangedCallback m_on_caret_changed;
    BufferChangedCallback m_on_buffer_changed;
    std::optional<std::filesystem::path> m_file_path;
    uyawa::render::FontManager m_fonts;
    bool m_has_font{false};
    uyawa::render::LineShaperCache m_shaper;
    uyawa::render::GlyphAtlas m_atlas;
    uyawa::render::FrameCommandList m_commands;
    uyawa::render::SimdCpuBackend m_backend;
#ifndef _WIN32
    wxGLCanvas *m_gl_surface{nullptr};
    std::unique_ptr<wxGLContext> m_gl_context;
#endif
    std::unique_ptr<uyawa::render::OpenGL33Backend> m_gl_backend;
    bool m_gpu_init_attempted{false};
    std::uint8_t m_gpu_init_retries{0};
    bool m_gpu_active{false};
    std::string m_gpu_renderer_name;
    ImeBridge m_ime;
    wxBitmap m_blit_bitmap;
    float m_scroll_y{0.0F};
    float m_scroll_x{0.0F};
    bool m_dragging_selection{false};
    bool m_dragging_scrollbar{false};
    bool m_dragging_hscrollbar{false};
    bool m_dragging_minimap{false};
    bool m_hover_scrollbar{false};
    bool m_hover_hscrollbar{false};
    bool m_hover_minimap{false};
    bool m_hover_gutter{false};
    wxStockCursor m_cursor_kind{wxCURSOR_IBEAM};
    VimModeState m_vim_state{VimModeState::NORMAL};
    char m_vim_pending_op{'\0'};
    std::jthread m_blame_thread;
    std::uint32_t m_blame_row{UINT32_MAX};
    std::string m_blame_text;
    std::string m_blame_full_text;
    struct GhostHoverSpan {
        wxRect m_rect;
        std::string m_tooltip;
        bool m_truncated{false};
    };
    std::vector<GhostHoverSpan> m_ghost_hover_spans;
    std::string m_hover_ghost_echo;
    int m_scrollbar_grab_offset{0};
    int m_hscrollbar_grab_offset{0};
    uyawa::core::ByteOffset m_drag_anchor{0};
    uyawa::syntax::LanguageId m_language{uyawa::syntax::LanguageId::CPP};
    uyawa::syntax::QueryHighlighter m_query_highlighter;
    std::uint64_t m_parsed_version{UINT64_MAX};
    uyawa::core::DisplayMap m_display_map;
    std::vector<std::string> m_diff_base_lines;
    std::vector<uyawa::services::GutterDiffKind> m_gutter_markers;
    bool m_diff_base_is_git_head{false};
    std::uint64_t m_fold_diff_version{UINT64_MAX};
    EditorCanvasConfig m_config;
    std::vector<uyawa::services::SearchMatch> m_search_matches;
    std::optional<std::size_t> m_active_match_index;
    std::vector<uyawa::lsp::UnifiedDiagnostic> m_lsp_diagnostics;
    std::uint32_t m_error_count{0};
    std::uint32_t m_warning_count{0};
    std::uint32_t m_info_count{0};
    std::string m_last_diag_tooltip;
    struct MinimapSample {
        std::uint16_t m_indent{0};
        std::uint16_t m_len{0};
    };
    std::vector<MinimapSample> m_minimap_cache;
    std::uint64_t m_minimap_cache_version{UINT64_MAX};
    std::size_t m_minimap_cache_rows{0};
    std::vector<uyawa::syntax::LineHighlightState> m_line_hl_states;
    std::uint64_t m_line_hl_version{UINT64_MAX};
    uyawa::syntax::LanguageId m_line_hl_language{uyawa::syntax::LanguageId::PLAIN_TEXT};
    std::shared_ptr<std::atomic<bool>> m_alive{std::make_shared<std::atomic<bool>>(true)};
};

}  // namespace uyawa::ui
