// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/split_diff_canvas.hpp
// Purpose:     Native MDL v2.0 side-by-side Split Diff viewer tab
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

#include <cstdint>
#include <string>
#include <vector>

#include "uyawa/services/git_gutter_service.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Owner-drawn GitHub-style side-by-side Split Diff viewer with soft-wrap & scrollbar.
class SplitDiffCanvas final : public wxWindow {
   public:
    SplitDiffCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                    std::string left_title, std::string right_title,
                    std::vector<uyawa::services::SplitDiffRow> rows);
    ~SplitDiffCanvas() override = default;

    void ApplyTheme();
    void SetUiScale(float scale);
    void SetDiffData(std::string left_title, std::string right_title,
                     std::vector<uyawa::services::SplitDiffRow> rows);

   private:
    struct WrappedRow {
        std::size_t m_source_index{0};
        int m_y_top{0};
        int m_height{0};
        std::vector<std::string> m_left_lines;
        std::vector<std::string> m_right_lines;
    };

    struct ScrollbarGeometry {
        bool m_visible{false};
        wxRect m_track{};
        wxRect m_thumb{};
        int m_max_scroll{0};
    };

    [[nodiscard]] int HeaderHeightPx() const;
    [[nodiscard]] int RowHeightPx() const;
    [[nodiscard]] int GutterWidthPx() const;
    [[nodiscard]] int ScrollbarWidthPx() const;
    [[nodiscard]] int MaxScrollY() const;
    [[nodiscard]] ScrollbarGeometry ComputeScrollbarGeometry(wxSize client) const;
    void ScrollFromThumbTop(int thumb_top_px, const ScrollbarGeometry &sb);
    void RebuildWrappedLayout();
    void RecomputeStats() noexcept;

    void OnPaint(wxPaintEvent &evt);
    void OnSize(wxSizeEvent &evt);
    void OnMouseWheel(wxMouseEvent &evt);
    void OnLeftDown(wxMouseEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);
    void OnMouseMove(wxMouseEvent &evt);
    void OnMouseLeave(wxMouseEvent &evt);
    void OnKeyDown(wxKeyEvent &evt);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::string m_left_title;
    std::string m_right_title;
    std::vector<uyawa::services::SplitDiffRow> m_rows;
    std::vector<WrappedRow> m_wrapped;
    int m_total_content_h{0};
    int m_cached_wrap_width{0};
    std::uint32_t m_added_count{0};
    std::uint32_t m_modified_count{0};
    std::uint32_t m_deleted_count{0};
    float m_ui_scale{1.0F};
    int m_scroll_y{0};
    bool m_hover_scrollbar{false};
    bool m_dragging_scrollbar{false};
    int m_scrollbar_grab_offset{0};
};

}  // namespace uyawa::ui
