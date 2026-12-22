// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/markdown_preview_canvas.hpp
// Purpose:     Native wxWebView GFM Markdown, HTML & LaTeX Preview canvas
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/panel.h>
#include <wx/webview.h>

#include <filesystem>
#include <string>
#include <string_view>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Native wxWebView Markdown preview supporting GFM, raw HTML, images, links & LaTeX.
class MarkdownPreviewCanvas final : public wxPanel {
   public:
    MarkdownPreviewCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                          std::string_view markdown_utf8, std::filesystem::path base_dir = {});
    ~MarkdownPreviewCanvas() override = default;

    void SetMarkdown(std::string_view markdown_utf8, std::filesystem::path base_dir = {});
    void SetSourceKey(const void *source_key) noexcept { m_source_key = source_key; }
    [[nodiscard]] const void *SourceKey() const noexcept { return m_source_key; }
    void ApplyTheme();

   private:
    void RenderDocument();

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    wxWebView *m_webview{nullptr};
    const void *m_source_key{nullptr};
    std::string m_markdown;
    std::filesystem::path m_base_dir;
    bool m_page_loaded{false};
};

}  // namespace uyawa::ui
