// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/main_frame.hpp
// Purpose:     Uyawa MainFrame owning Menu Bar, Settings, Find/Replace & wxAUI
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/aui/auibook.h>
#include <wx/aui/framemanager.h>
#include <wx/frame.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>

#include "uyawa/lsp/lsp_session_manager.hpp"
#include "uyawa/plugin/plugin_host.hpp"
#include "uyawa/render/gpu_probe.hpp"
#include "uyawa/services/git_gutter_service.hpp"
#include "uyawa/services/session_service.hpp"
#include "uyawa/services/settings_service.hpp"
#include "uyawa/services/workspace_indexer.hpp"
#include "uyawa/theme/theme_registry.hpp"
#include "uyawa/ui/breadcrumbs_bar.hpp"
#include "uyawa/ui/collapsible_sidebar.hpp"
#include "uyawa/ui/debug_panel.hpp"
#include "uyawa/ui/editor_canvas.hpp"
#include "uyawa/ui/find_replace_bar.hpp"
#include "uyawa/ui/mdl_aui_dock_art.hpp"
#include "uyawa/ui/settings_dialog.hpp"
#include "uyawa/ui/status_bar.hpp"
#include "uyawa/ui/tagbar_panel.hpp"
#include "uyawa/ui/terminal_panel.hpp"
#include "uyawa/ui/welcome_canvas.hpp"
#include "uyawa/ui/workspace_search_panel.hpp"

namespace uyawa::ui {

/// @brief Main application frame managing top menu bar & GIMP/Inkscape-style wxAUI docking.
///
/// Automatically detects Wayland sessions to disable unsupported external tear-off floats
/// while keeping full in-window split/tab docking; enables tear-off floats on Win32 & X11.
class MainFrame final : public wxFrame {
   public:
    explicit MainFrame(const wxString &title, bool force_software = false, bool safe_mode = false);
    ~MainFrame() override;

    void OpenNewEditorTab(const std::string &caption, uyawa::core::TextBuffer buffer,
                          std::optional<std::filesystem::path> file_path = std::nullopt);
    void OpenWorkspaceFolder(const std::filesystem::path &folder_path);
    void OpenFileFromDisk(const std::filesystem::path &path);
    void OpenFileAtLocation(const std::filesystem::path &path, std::uint32_t one_based_line,
                            std::uint32_t one_based_col = 1U);
    void OpenDiffFiles(const std::filesystem::path &left_path,
                       const std::filesystem::path &right_path);
    void RestoreLastSession();
    void SaveCurrentSession();
    void CycleSidebarState();
    void CycleThemeLive();

    [[nodiscard]] static bool IsWaylandSession() noexcept;

   private:
    void BuildMenuBar();
    void ApplyWindowIcon();
    void UpdateResponsiveLayout();
    void HandleSidebarAction(SidebarAction action);
    void ApplyThemeToWorkspace();
    void ApplySettingsToWorkspace(const uyawa::services::EditorSettings &settings,
                                  const UiEditorPreferences &ui_prefs, bool persist);
    void LoadInitialSettings();

    void DoOpenFileDialog();
    void DoOpenFolderDialog();
    void DoNewProjectDialog();
    void DoQuickOpenDialog();
    void DoSaveActiveTab();
    void DoSaveAsActiveTab();
    void DoCloseActiveTab();
    void DoOpenFindBar(FindBarMode mode);
    void DoCloseFindBar();
    void DoToggleWorkspaceSearch();
    void DoGoToLineDialog();
    void DoCommandPaletteDialog();
    void DoRunFindQuery(const FindQuery &query);
    void DoFindNext();
    void DoFindPrevious();
    void DoReplaceOne(const std::string &replacement);
    void DoReplaceAll(const std::string &replacement);
    void DoOpenSettingsDialog();
    void DoToggleThemePicker();
    void PositionThemePicker();
    void DoOpenExtensionsDialog();
    void DoLanguageServersDialog(std::string_view initial_server_key = {});
    void DoReloadLanguageServers();
    void CheckMissingLspForFile(const std::filesystem::path &path);
    void DoSelectSystemFont();
    void DoAdjustFontSize(int delta_px);
    void DoToggleTerminal();
    void DoRestartTerminal();
    void DoToggleTagbar();
    void DoToggleDebugPanel();
    void RefreshTagbarForCanvas(EditorCanvas *canvas);
    void DoRunTaskPicker();
    void DoPreviewMarkdown();
    void SyncLiveMarkdownPreviews(EditorCanvas *source);
    void DoToggleFullscreen();
    void DoToggleMaximize();
    void DoToggleTitleBar();
    void DoOpenSplitDiff();
    void DoLspGoToDefinition();
    void DoLspHoverInfo();
    void DoLspCompletion();
    void HandleLspDiagnosticsPublished(const std::string &uri);
    void DoShowAbout();
    void DoShowLicense();
    void DoShowShortcuts();
    void ShowToast(std::string message);
    void ShowTabContextMenu(std::size_t tab_index);
    void SyncEmptyState();
    void RecordRecentFolder(const std::filesystem::path &dir);
    void RecordRecentFile(const std::filesystem::path &file);
    void SyncRecentItemsToWelcome();

    [[nodiscard]] EditorCanvasConfig BuildCanvasConfig() const noexcept;
    [[nodiscard]] wxWindow *PageContent(std::size_t page_index) const;
    [[nodiscard]] int FindPageForContent(const wxWindow *content) const;
    [[nodiscard]] BreadcrumbsBar *ActiveBreadcrumbs() const;
    [[nodiscard]] EditorCanvas *ActiveCanvas() const;
    [[nodiscard]] std::string DisplayLanguageForCanvas(const EditorCanvas *canvas) const;
    [[nodiscard]] bool ConfirmCloseTab(std::size_t page_index);
    void SyncTabCaption(EditorCanvas *canvas);
    void HandleExplorerPathRenamed(const std::filesystem::path &old_path,
                                   const std::filesystem::path &new_path);
    void HandleExplorerPathDeleted(const std::filesystem::path &deleted_path);
    void RefreshGitBranch();
    void UpdateStatusForCanvas(EditorCanvas *canvas);

    uyawa::theme::ThemeRegistry m_theme_registry;
    uyawa::services::SettingsService m_settings_service;
    uyawa::plugin::PluginHost m_plugin_host;
    UiEditorPreferences m_ui_prefs;
    std::filesystem::path m_settings_file;
    std::filesystem::path m_session_file;
    std::filesystem::path m_plugins_dir;
    std::filesystem::path m_bundled_plugins_dir;
    std::vector<std::filesystem::path> m_recent_folders;
    std::vector<std::filesystem::path> m_recent_files;
    bool m_has_workspace{false};
    bool m_vim_mode{false};
    bool m_show_minimap{true};
    bool m_show_git_blame{true};
    bool m_show_inline_diagnostics{true};
    bool m_font_bold{false};
    bool m_font_italic{false};
    bool m_titlebar_visible{true};
    uyawa::render::GpuAdapterDescriptor m_gpu_adapter;
    uyawa::render::GpuProbeDecision m_gpu_decision;
    bool m_force_software{false};
    bool m_safe_mode{false};
    std::string m_git_branch;
    uyawa::services::GitRepoStatus m_git_status;
    std::string m_font_family;
    std::filesystem::path m_font_path;
    float m_ui_scale{1.0F};
    uyawa::services::WorkspaceIndexer m_workspace_indexer;
    uyawa::lsp::LspSessionManager m_lsp_manager;
    std::unordered_set<std::string> m_warned_missing_lsps;
    wxAuiManager m_aui_manager;
    MdlAuiDockArt *m_dock_art{nullptr};
    CollapsibleSidebar *m_sidebar{nullptr};
    BreadcrumbsBar *m_breadcrumbs{nullptr};
    FindReplaceBar *m_find_bar{nullptr};
    wxAuiNotebook *m_notebook{nullptr};
    WelcomeCanvas *m_welcome_empty{nullptr};
    TerminalPanel *m_terminal{nullptr};
    WorkspaceSearchPanel *m_search_panel{nullptr};
    TagbarPanel *m_tagbar{nullptr};
    DebugPanel *m_debug_panel{nullptr};
    StatusBar *m_status_bar{nullptr};
    wxPanel *m_theme_picker{nullptr};
    wxString m_default_perspective;
    std::uint32_t m_untitled_counter{1};
    std::shared_ptr<std::atomic<bool>> m_alive{std::make_shared<std::atomic<bool>>(true)};
};

}  // namespace uyawa::ui
