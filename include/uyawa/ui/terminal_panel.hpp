// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/terminal_panel.hpp
// Purpose:     Dockable MDL TerminalPanel & SIMD-rendered TerminalCanvas
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/bitmap.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/window.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "uyawa/render/font_manager.hpp"
#include "uyawa/render/glyph_atlas.hpp"
#include "uyawa/render/simd_cpu_backend.hpp"
#include "uyawa/terminal/pty_session.hpp"
#include "uyawa/terminal/vt_buffer.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

using TerminalCloseCallback = std::function<void()>;

/// @brief Owner-rendered terminal emulator canvas sharing Uyawa's FreeType/SIMD pipeline.
class TerminalCanvas final : public wxWindow {
   public:
    TerminalCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                   TerminalCloseCallback on_shell_exit = {});
    ~TerminalCanvas() override;

    void StartShell(const std::filesystem::path &working_dir);
    void StopShell();
    void SendInput(std::string_view bytes);
    void ClearScreen();
    void ApplyTheme();
    void ApplyFontConfig(const std::filesystem::path &font_path, std::uint16_t font_px);
    void SetShellExitCallback(TerminalCloseCallback cb) { m_on_shell_exit = std::move(cb); }

    [[nodiscard]] bool IsRunning() const noexcept { return m_pty.IsAlive(); }
    [[nodiscard]] std::string ShellName() const { return m_pty.ShellDisplayName(); }

   private:
    void InitializeFonts();
    void RecalculateGridSize();
    void BuildFrameCommands(uyawa::render::ViewportSize vp);
    void BlitFramebufferToBitmap();
    void ScheduleRepaintFromWorker();
    void PasteFromClipboard();

    void OnPaint(wxPaintEvent &evt);
    void OnSize(wxSizeEvent &evt);
    void OnMouseWheel(wxMouseEvent &evt);
    void OnLeftDown(wxMouseEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);
    void OnMotion(wxMouseEvent &evt);
    void OnMouseCaptureLost(wxMouseCaptureLostEvent &evt);
    void OnKeyDown(wxKeyEvent &evt);
    void OnChar(wxKeyEvent &evt);

    [[nodiscard]] bool IsPointOnScrollbar(wxPoint pos) const;
    void UpdateScrollbackFromY(int y);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    TerminalCloseCallback m_on_shell_exit;
    uyawa::terminal::TerminalScreen m_screen;
    uyawa::terminal::PtySession m_pty;

    uyawa::render::FontManager m_fonts;
    bool m_has_font{false};
    std::filesystem::path m_font_path;
    std::uint16_t m_font_px{14};
    uyawa::render::GlyphAtlas m_atlas;
    uyawa::render::FrameCommandList m_commands;
    uyawa::render::SimdCpuBackend m_backend;
    wxBitmap m_blit_bitmap;

    std::uint16_t m_cols{80};
    std::uint16_t m_rows{24};
    std::size_t m_scrollback_offset{0};
    int m_wheel_accum{0};
    bool m_dragging_scrollbar{false};
    bool m_hovering_scrollbar{false};
    std::atomic<bool> m_repaint_pending{false};
    std::shared_ptr<std::atomic<bool>> m_alive{std::make_shared<std::atomic<bool>>(true)};
};

/// @brief Dockable wxAUI Terminal panel with compact MDL header (New/Clear/Close) + TerminalCanvas.
class TerminalPanel final : public wxPanel {
   public:
    TerminalPanel(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                  TerminalCloseCallback on_close);
    ~TerminalPanel() override = default;

    void EnsureStarted(const std::filesystem::path &working_dir);
    void SyncWorkspaceDir(const std::filesystem::path &working_dir);
    void RestartShell(const std::filesystem::path &working_dir);
    void RunCommand(std::string_view command, const std::filesystem::path &working_dir);
    void ClearTerminal();
    void ToggleSplit();
    void CloseActivePane();
    void ClosePane(TerminalCanvas *pane);
    [[nodiscard]] bool IsSplit() const noexcept { return m_split_canvas != nullptr; }
    void FocusTerminal();
    void ApplyTheme();
    void ApplyFontConfig(const std::filesystem::path &font_path, std::uint16_t font_px);

   private:
    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    TerminalCloseCallback m_on_close;
    wxPanel *m_header{nullptr};
    wxStaticText *m_title_label{nullptr};
    wxStaticText *m_split_link{nullptr};
    wxStaticText *m_restart_link{nullptr};
    wxStaticText *m_clear_link{nullptr};
    wxStaticText *m_close_link{nullptr};
    wxPanel *m_body{nullptr};
    TerminalCanvas *m_canvas{nullptr};
    wxPanel *m_split_divider{nullptr};
    TerminalCanvas *m_split_canvas{nullptr};
    std::filesystem::path m_last_cwd;
    std::filesystem::path m_font_path;
    std::uint16_t m_font_px{14};
};

}  // namespace uyawa::ui
