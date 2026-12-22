// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/split_diff_canvas.cpp
// Purpose:     Native MDL v2.0 GitHub-style Split Diff viewer (wrapped & scrollable)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/split_diff_canvas.hpp"

#include <wx/dcbuffer.h>

#include <algorithm>
#include <cmath>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] wxColour blend_tint(std::uint32_t bg_rgb, std::uint32_t tint_rgb,
                                  float alpha) noexcept {
    const auto br = static_cast<float>((bg_rgb >> 16U) & 0xFFU);
    const auto bg = static_cast<float>((bg_rgb >> 8U) & 0xFFU);
    const auto bb = static_cast<float>(bg_rgb & 0xFFU);
    const auto tr = static_cast<float>((tint_rgb >> 16U) & 0xFFU);
    const auto tg = static_cast<float>((tint_rgb >> 8U) & 0xFFU);
    const auto tb = static_cast<float>(tint_rgb & 0xFFU);
    const auto r =
        static_cast<unsigned char>(std::clamp(br * (1.0F - alpha) + tr * alpha, 0.0F, 255.0F));
    const auto g =
        static_cast<unsigned char>(std::clamp(bg * (1.0F - alpha) + tg * alpha, 0.0F, 255.0F));
    const auto b =
        static_cast<unsigned char>(std::clamp(bb * (1.0F - alpha) + tb * alpha, 0.0F, 255.0F));
    return {r, g, b};
}

[[nodiscard]] std::string expand_tabs(std::string_view src) {
    std::string out;
    out.reserve(src.size() + 16U);
    std::size_t col = 0U;
    for (char ch : src) {
        if (ch == '\t') {
            const std::size_t spaces = 4U - (col % 4U);
            out.append(spaces, ' ');
            col += spaces;
        } else {
            out.push_back(ch);
            ++col;
        }
    }
    return out;
}

[[nodiscard]] std::vector<std::string> wrap_code_line(std::string_view raw, std::size_t max_cols) {
    const std::string text = expand_tabs(raw);
    std::vector<std::string> out;
    if (text.empty()) {
        out.emplace_back("");
        return out;
    }
    const std::size_t limit = std::max<std::size_t>(12U, max_cols);
    std::size_t pos = 0U;
    while (pos < text.size()) {
        if (text.size() - pos <= limit) {
            out.push_back(text.substr(pos));
            break;
        }
        std::size_t cut = pos + limit;
        // Avoid splitting mid-UTF-8 multibyte sequence.
        while (cut > pos && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) {
            --cut;
        }
        if (cut == pos) {
            cut = std::min(text.size(), pos + limit);
        }
        // Prefer breaking at a nearby space when available.
        std::size_t space_cut = cut;
        const std::size_t min_word_cut = pos + (limit / 2U);
        while (space_cut > min_word_cut && text[space_cut - 1U] != ' ') {
            --space_cut;
        }
        if (space_cut > min_word_cut && text[space_cut - 1U] == ' ') {
            cut = space_cut;
        }
        out.push_back(text.substr(pos, cut - pos));
        pos = cut;
    }
    return out;
}

}  // namespace

SplitDiffCanvas::SplitDiffCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                                 std::string left_title, std::string right_title,
                                 std::vector<uyawa::services::SplitDiffRow> rows)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxWANTS_CHARS | wxBORDER_NONE),
      m_registry(&registry),
      m_left_title(std::move(left_title)),
      m_right_title(std::move(right_title)),
      m_rows(std::move(rows)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    RecomputeStats();

    Bind(wxEVT_PAINT, &SplitDiffCanvas::OnPaint, this);
    Bind(wxEVT_SIZE, &SplitDiffCanvas::OnSize, this);
    Bind(wxEVT_MOUSEWHEEL, &SplitDiffCanvas::OnMouseWheel, this);
    Bind(wxEVT_LEFT_DOWN, &SplitDiffCanvas::OnLeftDown, this);
    Bind(wxEVT_LEFT_UP, &SplitDiffCanvas::OnLeftUp, this);
    Bind(wxEVT_MOTION, &SplitDiffCanvas::OnMouseMove, this);
    Bind(wxEVT_LEAVE_WINDOW, &SplitDiffCanvas::OnMouseLeave, this);
    Bind(wxEVT_KEY_DOWN, &SplitDiffCanvas::OnKeyDown, this);
}

void SplitDiffCanvas::ApplyTheme() {
    Refresh(false);
}

void SplitDiffCanvas::SetUiScale(float scale) {
    m_ui_scale = std::clamp(scale, 0.80F, 1.55F);
    m_cached_wrap_width = 0;
    RebuildWrappedLayout();
    m_scroll_y = std::clamp(m_scroll_y, 0, MaxScrollY());
    Refresh(false);
}

void SplitDiffCanvas::SetDiffData(std::string left_title, std::string right_title,
                                  std::vector<uyawa::services::SplitDiffRow> rows) {
    m_left_title = std::move(left_title);
    m_right_title = std::move(right_title);
    m_rows = std::move(rows);
    m_scroll_y = 0;
    m_cached_wrap_width = 0;
    RecomputeStats();
    RebuildWrappedLayout();
    Refresh(false);
}

void SplitDiffCanvas::RecomputeStats() noexcept {
    m_added_count = 0U;
    m_modified_count = 0U;
    m_deleted_count = 0U;
    for (const auto &r : m_rows) {
        if (r.m_kind == uyawa::services::GutterDiffKind::ADDED) {
            ++m_added_count;
        } else if (r.m_kind == uyawa::services::GutterDiffKind::MODIFIED) {
            ++m_modified_count;
        } else if (r.m_kind == uyawa::services::GutterDiffKind::DELETED_BELOW) {
            ++m_deleted_count;
        }
    }
}

int SplitDiffCanvas::HeaderHeightPx() const {
    return std::max(26,
                    static_cast<int>(std::lround(static_cast<float>(FromDIP(32)) * m_ui_scale)));
}

int SplitDiffCanvas::RowHeightPx() const {
    return std::max(18,
                    static_cast<int>(std::lround(static_cast<float>(FromDIP(21)) * m_ui_scale)));
}

int SplitDiffCanvas::GutterWidthPx() const {
    return static_cast<int>(std::lround(static_cast<float>(FromDIP(58)) * m_ui_scale));
}

int SplitDiffCanvas::ScrollbarWidthPx() const {
    return FromDIP(14);
}

void SplitDiffCanvas::RebuildWrappedLayout() {
    const wxSize client = GetClientSize();
    const int avail_w = std::max(200, client.GetWidth() - ScrollbarWidthPx());
    if (avail_w == m_cached_wrap_width && m_wrapped.size() == m_rows.size()) {
        return;
    }
    m_cached_wrap_width = avail_w;

    const int mid_x = avail_w / 2;
    const int gutter_w = GutterWidthPx();
    const int pad = FromDIP(8);
    const int pane_code_w = std::max(60, mid_x - gutter_w - (pad * 2));

    const int code_pt = std::clamp(static_cast<int>(std::lround(10.0F * m_ui_scale)), 8, 16);
    wxClientDC dc(this);
    dc.SetFont(wxFont(wxFontInfo(code_pt).Family(wxFONTFAMILY_TELETYPE)));
    const int char_w = std::max(6, dc.GetTextExtent("M").GetWidth());
    const std::size_t max_cols = static_cast<std::size_t>(std::max(12, pane_code_w / char_w));

    const int row_h = RowHeightPx();
    m_wrapped.clear();
    m_wrapped.reserve(m_rows.size());

    int cur_y = 0;
    for (std::size_t i = 0U; i < m_rows.size(); ++i) {
        WrappedRow wr;
        wr.m_source_index = i;
        wr.m_y_top = cur_y;
        wr.m_left_lines = m_rows[i].m_left_line_no.has_value()
                              ? wrap_code_line(m_rows[i].m_left_text, max_cols)
                              : std::vector<std::string>{};
        wr.m_right_lines = m_rows[i].m_right_line_no.has_value()
                               ? wrap_code_line(m_rows[i].m_right_text, max_cols)
                               : std::vector<std::string>{};
        const std::size_t sub_rows =
            std::max<std::size_t>({1U, wr.m_left_lines.size(), wr.m_right_lines.size()});
        wr.m_height = static_cast<int>(sub_rows) * row_h;
        cur_y += wr.m_height;
        m_wrapped.push_back(std::move(wr));
    }
    m_total_content_h = cur_y + FromDIP(16);
}

int SplitDiffCanvas::MaxScrollY() const {
    const int view_h = std::max(0, GetClientSize().GetHeight() - HeaderHeightPx());
    return std::max(0, m_total_content_h - view_h);
}

SplitDiffCanvas::ScrollbarGeometry SplitDiffCanvas::ComputeScrollbarGeometry(wxSize client) const {
    ScrollbarGeometry sb;
    const int header_h = HeaderHeightPx();
    const int view_h = client.GetHeight() - header_h;
    if (view_h <= 20 || m_total_content_h <= view_h) {
        return sb;
    }
    const int sb_w = ScrollbarWidthPx();
    const int max_scroll = std::max(1, m_total_content_h - view_h);
    const int thumb_h =
        std::max(FromDIP(28), static_cast<int>((static_cast<double>(view_h) * view_h) /
                                               static_cast<double>(m_total_content_h)));
    const int travel = std::max(1, view_h - thumb_h);
    const int clamped = std::clamp(m_scroll_y, 0, max_scroll);
    const int thumb_y = header_h + static_cast<int>((static_cast<double>(clamped) * travel) /
                                                    static_cast<double>(max_scroll));

    sb.m_visible = true;
    sb.m_max_scroll = max_scroll;
    sb.m_track = wxRect(client.GetWidth() - sb_w, header_h, sb_w, view_h);
    sb.m_thumb = wxRect(client.GetWidth() - sb_w, thumb_y, sb_w, thumb_h);
    return sb;
}

void SplitDiffCanvas::ScrollFromThumbTop(int thumb_top_px, const ScrollbarGeometry &sb) {
    if (!sb.m_visible) {
        return;
    }
    const int travel = std::max(1, sb.m_track.GetHeight() - sb.m_thumb.GetHeight());
    const int rel = std::clamp(thumb_top_px - sb.m_track.GetTop(), 0, travel);
    m_scroll_y = static_cast<int>((static_cast<double>(rel) * sb.m_max_scroll) /
                                  static_cast<double>(travel));
}

void SplitDiffCanvas::OnSize(wxSizeEvent &evt) {
    RebuildWrappedLayout();
    m_scroll_y = std::clamp(m_scroll_y, 0, MaxScrollY());
    Refresh(false);
    evt.Skip();
}

void SplitDiffCanvas::OnMouseWheel(wxMouseEvent &evt) {
    RebuildWrappedLayout();
    const int wheel_delta = std::max(1, evt.GetWheelDelta());
    const int ticks = evt.GetWheelRotation() / wheel_delta;
    const int step = RowHeightPx() * 3;
    const int delta =
        (ticks != 0) ? (-ticks * step) : ((evt.GetWheelRotation() > 0) ? -step : step);
    m_scroll_y = std::clamp(m_scroll_y + delta, 0, MaxScrollY());
    Refresh(false);
}

void SplitDiffCanvas::OnLeftDown(wxMouseEvent &evt) {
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
        CaptureMouse();
        Refresh(false);
        return;
    }
    evt.Skip();
}

void SplitDiffCanvas::OnLeftUp(wxMouseEvent &evt) {
    if (m_dragging_scrollbar) {
        m_dragging_scrollbar = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
        Refresh(false);
        return;
    }
    evt.Skip();
}

void SplitDiffCanvas::OnMouseMove(wxMouseEvent &evt) {
    const wxPoint pt = evt.GetPosition();
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    if (m_dragging_scrollbar) {
        if (!evt.Dragging()) {
            m_dragging_scrollbar = false;
            if (HasCapture()) {
                ReleaseMouse();
            }
            Refresh(false);
            return;
        }
        ScrollFromThumbTop(pt.y - m_scrollbar_grab_offset, sb);
        Refresh(false);
        return;
    }
    const bool over_sb = sb.m_visible && sb.m_track.Contains(pt);
    SetCursor(wxCursor(over_sb ? wxCURSOR_HAND : wxCURSOR_ARROW));
    if (over_sb != m_hover_scrollbar) {
        m_hover_scrollbar = over_sb;
        Refresh(false);
    }
}

void SplitDiffCanvas::OnMouseLeave(wxMouseEvent & /*evt*/) {
    if (m_hover_scrollbar && !m_dragging_scrollbar) {
        m_hover_scrollbar = false;
        SetCursor(wxCursor(wxCURSOR_ARROW));
        Refresh(false);
    }
}

void SplitDiffCanvas::OnKeyDown(wxKeyEvent &evt) {
    const int page =
        std::max(RowHeightPx() * 4, GetClientSize().GetHeight() - HeaderHeightPx() - RowHeightPx());
    switch (evt.GetKeyCode()) {
        case WXK_DOWN:
            m_scroll_y = std::clamp(m_scroll_y + RowHeightPx() * 2, 0, MaxScrollY());
            Refresh(false);
            return;
        case WXK_UP:
            m_scroll_y = std::clamp(m_scroll_y - RowHeightPx() * 2, 0, MaxScrollY());
            Refresh(false);
            return;
        case WXK_PAGEDOWN:
            m_scroll_y = std::clamp(m_scroll_y + page, 0, MaxScrollY());
            Refresh(false);
            return;
        case WXK_PAGEUP:
            m_scroll_y = std::clamp(m_scroll_y - page, 0, MaxScrollY());
            Refresh(false);
            return;
        case WXK_HOME:
            m_scroll_y = 0;
            Refresh(false);
            return;
        case WXK_END:
            m_scroll_y = MaxScrollY();
            Refresh(false);
            return;
        default:
            evt.Skip();
            return;
    }
}

void SplitDiffCanvas::OnPaint(wxPaintEvent & /*evt*/) {
    wxAutoBufferedPaintDC dc(this);
    const wxSize client = GetClientSize();
    if (client.GetWidth() <= 0 || client.GetHeight() <= 0) {
        return;
    }

    RebuildWrappedLayout();

    const auto &theme = m_registry->Active();
    const wxColour canvas_bg = to_wx_colour(theme.m_ui.m_canvas);
    const wxColour surface_bg = to_wx_colour(theme.m_ui.m_surface);
    const wxColour sunken_bg = to_wx_colour(theme.m_ui.m_sunken);
    const wxColour gutter_bg = to_wx_colour(theme.m_editor.m_gutter_bg);
    const wxColour border_col = to_wx_colour(theme.m_ui.m_border);
    const wxColour text_col = to_wx_colour(theme.m_ui.m_text_primary);
    const wxColour muted_col = to_wx_colour(theme.m_ui.m_text_muted);

    const bool is_dark = (theme.m_polarity == uyawa::theme::Polarity::DARK);
    const float row_alpha = is_dark ? 0.24F : 0.18F;
    const float gutter_alpha = is_dark ? 0.34F : 0.28F;
    const float inline_alpha = is_dark ? 0.45F : 0.36F;

    const wxColour add_bg = blend_tint(theme.m_ui.m_canvas, theme.m_editor.m_diff_added, row_alpha);
    const wxColour del_bg =
        blend_tint(theme.m_ui.m_canvas, theme.m_editor.m_diff_deleted, row_alpha);
    const wxColour add_gutter_bg =
        blend_tint(theme.m_editor.m_gutter_bg, theme.m_editor.m_diff_added, gutter_alpha);
    const wxColour del_gutter_bg =
        blend_tint(theme.m_editor.m_gutter_bg, theme.m_editor.m_diff_deleted, gutter_alpha);
    const wxColour add_inline_bg =
        blend_tint(theme.m_ui.m_canvas, theme.m_editor.m_diff_added, inline_alpha);
    const wxColour del_inline_bg =
        blend_tint(theme.m_ui.m_canvas, theme.m_editor.m_diff_deleted, inline_alpha);
    const wxColour add_fg = to_wx_colour(theme.m_editor.m_diff_added);
    const wxColour del_fg = to_wx_colour(theme.m_editor.m_diff_deleted);

    dc.SetBrush(wxBrush(canvas_bg));
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.DrawRectangle(0, 0, client.GetWidth(), client.GetHeight());

    const int header_h = HeaderHeightPx();
    const int row_h = RowHeightPx();
    const int sb_w = ScrollbarWidthPx();
    const int content_w = std::max(200, client.GetWidth() - sb_w);
    const int mid_x = content_w / 2;
    const int gutter_w = GutterWidthPx();
    const int pad = FromDIP(8);

    // Header bar (Left title | Right title + diff summary counts).
    dc.SetBrush(wxBrush(surface_bg));
    dc.DrawRectangle(0, 0, client.GetWidth(), header_h);

    const int ui_pt = std::clamp(static_cast<int>(std::lround(9.5F * m_ui_scale)), 8, 15);
    wxFont ui_font(wxFontInfo(ui_pt).Family(wxFONTFAMILY_SWISS).Bold());
    dc.SetFont(ui_font);
    dc.SetTextForeground(text_col);

    const int hdr_text_y = std::max(2, (header_h - dc.GetCharHeight()) / 2);
    dc.SetClippingRegion(0, 0, std::max(0, mid_x - pad), header_h);
    dc.DrawText(wxString::FromUTF8(m_left_title), pad, hdr_text_y);
    dc.DestroyClippingRegion();

    const wxString add_s = wxString::Format("+%u", m_added_count);
    const wxString mod_s = wxString::Format("~%u", m_modified_count);
    const wxString del_s = wxString::Format("-%u", m_deleted_count);
    const int gap = FromDIP(10);
    int rx = client.GetWidth() - pad;

    const auto draw_stat = [&](const wxString &txt, std::uint32_t rgb) {
        const wxSize ext = dc.GetTextExtent(txt);
        rx -= ext.GetWidth();
        dc.SetTextForeground(to_wx_colour(rgb));
        dc.DrawText(txt, rx, hdr_text_y);
        rx -= gap;
    };
    draw_stat(del_s, theme.m_editor.m_diff_deleted);
    draw_stat(mod_s, theme.m_editor.m_diff_modified);
    draw_stat(add_s, theme.m_editor.m_diff_added);

    if (m_added_count == 0U && m_modified_count == 0U && m_deleted_count == 0U) {
        wxFont hint_font(wxFontInfo(std::max(8, ui_pt - 1)).Family(wxFONTFAMILY_SWISS));
        dc.SetFont(hint_font);
        const wxString clean_txt = "Identical (no changes)";
        const wxSize cext = dc.GetTextExtent(clean_txt);
        rx -= cext.GetWidth();
        dc.SetTextForeground(muted_col);
        dc.DrawText(clean_txt, rx, std::max(2, (header_h - cext.GetHeight()) / 2));
        rx -= gap;
        dc.SetFont(ui_font);
    }

    dc.SetTextForeground(text_col);
    dc.SetClippingRegion(mid_x + pad, 0, std::max(0, rx - (mid_x + pad)), header_h);
    dc.DrawText(wxString::FromUTF8(m_right_title), mid_x + pad, hdr_text_y);
    dc.DestroyClippingRegion();

    dc.SetPen(wxPen(border_col, 1));
    dc.DrawLine(0, header_h - 1, client.GetWidth(), header_h - 1);

    const int code_pt = std::clamp(static_cast<int>(std::lround(10.0F * m_ui_scale)), 8, 16);
    wxFont code_font(wxFontInfo(code_pt).Family(wxFONTFAMILY_TELETYPE));
    dc.SetFont(code_font);
    const int text_vpad = std::max(1, (row_h - dc.GetCharHeight()) / 2);

    const int left_code_x = gutter_w;
    const int left_code_w = std::max(0, mid_x - left_code_x);
    const int right_gutter_x = mid_x + 1;
    const int right_code_x = right_gutter_x + gutter_w;
    const int right_code_w = std::max(0, content_w - right_code_x);
    const int sign_x_offset = FromDIP(6);

    const int vis_top = m_scroll_y;
    const int vis_bottom = m_scroll_y + (client.GetHeight() - header_h);

    for (const auto &wr : m_wrapped) {
        if (wr.m_y_top + wr.m_height < vis_top) {
            continue;
        }
        if (wr.m_y_top > vis_bottom) {
            break;
        }

        const auto &row = m_rows[wr.m_source_index];
        const int y = header_h + wr.m_y_top - m_scroll_y;

        const bool is_add = (row.m_kind == uyawa::services::GutterDiffKind::ADDED);
        const bool is_del = (row.m_kind == uyawa::services::GutterDiffKind::DELETED_BELOW);
        const bool is_mod = (row.m_kind == uyawa::services::GutterDiffKind::MODIFIED);

        const wxColour left_g_bg = (is_del || is_mod) ? del_gutter_bg : gutter_bg;
        const wxColour right_g_bg = (is_add || is_mod) ? add_gutter_bg : gutter_bg;
        const wxColour left_bg = is_add ? sunken_bg : ((is_del || is_mod) ? del_bg : canvas_bg);
        const wxColour right_bg = is_del ? sunken_bg : ((is_add || is_mod) ? add_bg : canvas_bg);

        dc.SetClippingRegion(0, header_h, content_w, client.GetHeight() - header_h);
        dc.SetPen(*wxTRANSPARENT_PEN);

        // Left pane background + gutter
        dc.SetBrush(wxBrush(left_g_bg));
        dc.DrawRectangle(0, y, gutter_w, wr.m_height);
        dc.SetBrush(wxBrush(left_bg));
        dc.DrawRectangle(left_code_x, y, left_code_w, wr.m_height);
        if (is_del || is_mod) {
            dc.SetBrush(wxBrush(del_fg));
            dc.DrawRectangle(0, y, FromDIP(3), wr.m_height);
        }

        // Right pane background + gutter
        dc.SetBrush(wxBrush(right_g_bg));
        dc.DrawRectangle(right_gutter_x, y, gutter_w, wr.m_height);
        dc.SetBrush(wxBrush(right_bg));
        dc.DrawRectangle(right_code_x, y, right_code_w, wr.m_height);
        if (is_add || is_mod) {
            dc.SetBrush(wxBrush(add_fg));
            dc.DrawRectangle(right_gutter_x, y, FromDIP(3), wr.m_height);
        }

        // Inline word/char highlight on single-line modified rows.
        std::size_t prefix_len = 0U;
        std::size_t left_diff_end = row.m_left_text.size();
        std::size_t right_diff_end = row.m_right_text.size();
        const bool inline_diff = is_mod && wr.m_left_lines.size() == 1U &&
                                 wr.m_right_lines.size() == 1U && row.m_left_line_no.has_value() &&
                                 row.m_right_line_no.has_value();
        if (inline_diff) {
            const std::string &lt = wr.m_left_lines[0];
            const std::string &rt = wr.m_right_lines[0];
            left_diff_end = lt.size();
            right_diff_end = rt.size();
            const std::size_t min_len = std::min(lt.size(), rt.size());
            while (prefix_len < min_len && lt[prefix_len] == rt[prefix_len]) {
                ++prefix_len;
            }
            while (left_diff_end > prefix_len && right_diff_end > prefix_len &&
                   lt[left_diff_end - 1U] == rt[right_diff_end - 1U]) {
                --left_diff_end;
                --right_diff_end;
            }
        }
        dc.DestroyClippingRegion();

        // Left pane gutter & wrapped text.
        if (row.m_left_line_no.has_value()) {
            dc.SetClippingRegion(0, header_h, gutter_w, client.GetHeight() - header_h);
            if (is_del || is_mod) {
                dc.SetTextForeground(del_fg);
                dc.DrawText("-", sign_x_offset, y + text_vpad);
            }
            const wxString lnum = wxString::Format("%u", *row.m_left_line_no);
            const wxSize ext = dc.GetTextExtent(lnum);
            dc.SetTextForeground(muted_col);
            dc.DrawText(lnum, gutter_w - ext.GetWidth() - FromDIP(6), y + text_vpad);
            dc.DestroyClippingRegion();

            dc.SetClippingRegion(left_code_x, header_h, std::max(0, left_code_w - FromDIP(4)),
                                 client.GetHeight() - header_h);
            if (inline_diff && left_diff_end > prefix_len) {
                const wxString pre = wxString::FromUTF8(wr.m_left_lines[0].substr(0U, prefix_len));
                const wxString mid = wxString::FromUTF8(
                    wr.m_left_lines[0].substr(prefix_len, left_diff_end - prefix_len));
                const int hx = left_code_x + pad + dc.GetTextExtent(pre).GetWidth();
                const int hw = std::max(FromDIP(4), dc.GetTextExtent(mid).GetWidth());
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(del_inline_bg));
                dc.DrawRoundedRectangle(hx, y + 1, hw, std::max(2, row_h - 2), 2.0);
            }
            dc.SetTextForeground(text_col);
            for (std::size_t li = 0U; li < wr.m_left_lines.size(); ++li) {
                dc.DrawText(wxString::FromUTF8(wr.m_left_lines[li]), left_code_x + pad,
                            y + (static_cast<int>(li) * row_h) + text_vpad);
            }
            dc.DestroyClippingRegion();
        }

        // Right pane gutter & wrapped text.
        if (row.m_right_line_no.has_value()) {
            dc.SetClippingRegion(right_gutter_x, header_h, gutter_w, client.GetHeight() - header_h);
            if (is_add || is_mod) {
                dc.SetTextForeground(add_fg);
                dc.DrawText("+", right_gutter_x + sign_x_offset, y + text_vpad);
            }
            const wxString rnum = wxString::Format("%u", *row.m_right_line_no);
            const wxSize ext = dc.GetTextExtent(rnum);
            dc.SetTextForeground(muted_col);
            dc.DrawText(rnum, right_gutter_x + gutter_w - ext.GetWidth() - FromDIP(6),
                        y + text_vpad);
            dc.DestroyClippingRegion();

            dc.SetClippingRegion(right_code_x, header_h, std::max(0, right_code_w - FromDIP(4)),
                                 client.GetHeight() - header_h);
            if (inline_diff && right_diff_end > prefix_len) {
                const wxString pre = wxString::FromUTF8(wr.m_right_lines[0].substr(0U, prefix_len));
                const wxString mid = wxString::FromUTF8(
                    wr.m_right_lines[0].substr(prefix_len, right_diff_end - prefix_len));
                const int hx = right_code_x + pad + dc.GetTextExtent(pre).GetWidth();
                const int hw = std::max(FromDIP(4), dc.GetTextExtent(mid).GetWidth());
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(add_inline_bg));
                dc.DrawRoundedRectangle(hx, y + 1, hw, std::max(2, row_h - 2), 2.0);
            }
            dc.SetTextForeground(text_col);
            for (std::size_t ri = 0U; ri < wr.m_right_lines.size(); ++ri) {
                dc.DrawText(wxString::FromUTF8(wr.m_right_lines[ri]), right_code_x + pad,
                            y + (static_cast<int>(ri) * row_h) + text_vpad);
            }
            dc.DestroyClippingRegion();
        }
    }

    // Center 1px vertical divider between Left and Right panes.
    dc.SetPen(wxPen(border_col, 1));
    dc.DrawLine(mid_x, header_h, mid_x, client.GetHeight());

    // Draggable MDL Vertical Scrollbar on right edge.
    const auto sb = ComputeScrollbarGeometry(client);
    if (sb.m_visible) {
        const bool active = m_hover_scrollbar || m_dragging_scrollbar;
        if (active) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(sunken_bg));
            dc.DrawRectangle(sb.m_track);
        }
        const int thumb_w = FromDIP(active ? 10 : 8);
        const int thumb_x = client.GetWidth() - thumb_w - FromDIP(2);
        const auto thumb_col =
            m_dragging_scrollbar ? theme.m_ui.m_accent : theme.m_ui.m_border_strong;
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(to_wx_colour(thumb_col)));
        dc.DrawRoundedRectangle(thumb_x, sb.m_thumb.GetTop(), thumb_w, sb.m_thumb.GetHeight(),
                                static_cast<double>(FromDIP(4)));
    }
}

}  // namespace uyawa::ui
