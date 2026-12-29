// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/terminal_panel.cpp
// Purpose:     Dockable MDL TerminalPanel & SIMD-rendered TerminalCanvas
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/terminal_panel.hpp"

#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/dcbuffer.h>
#include <wx/rawbmp.h>
#include <wx/sizer.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "uyawa/ui/font_catalog.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

TerminalCanvas::TerminalCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                               TerminalCloseCallback on_shell_exit)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxWANTS_CHARS | wxBORDER_NONE),
      m_registry(&registry),
      m_on_shell_exit(std::move(on_shell_exit)),
      m_screen(80U, 24U, 5000U),
      m_atlas(1024U, 256U) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetCursor(wxCursor(wxCURSOR_IBEAM));
    m_font_px = static_cast<std::uint16_t>(std::max(10, FromDIP(12)));
    m_screen.SetReplyCallback([this](std::string_view reply) { (void)m_pty.Write(reply); });
    InitializeFonts();

    Bind(wxEVT_PAINT, &TerminalCanvas::OnPaint, this);
    Bind(wxEVT_SIZE, &TerminalCanvas::OnSize, this);
    Bind(wxEVT_MOUSEWHEEL, &TerminalCanvas::OnMouseWheel, this);
    Bind(wxEVT_LEFT_DOWN, &TerminalCanvas::OnLeftDown, this);
    Bind(wxEVT_LEFT_UP, &TerminalCanvas::OnLeftUp, this);
    Bind(wxEVT_MOTION, &TerminalCanvas::OnMotion, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, &TerminalCanvas::OnMouseCaptureLost, this);
    Bind(wxEVT_KEY_DOWN, &TerminalCanvas::OnKeyDown, this);
    Bind(wxEVT_CHAR, &TerminalCanvas::OnChar, this);
}

TerminalCanvas::~TerminalCanvas() {
    m_alive->store(false);
    StopShell();
}

void TerminalCanvas::InitializeFonts() {
    auto created = uyawa::render::FontManager::Create();
    if (!created) {
        return;
    }
    m_fonts = std::move(*created);
    const std::filesystem::path primary =
        m_font_path.empty() ? find_default_coding_font().m_file_path : m_font_path;
    if (!primary.empty()) {
        m_has_font = m_fonts.LoadFaceFromFile(primary, m_font_px).has_value();
    }
    if (m_has_font) {
        // Keep terminal startup sub-millisecond: attach up to 2 lightweight symbol fallbacks.
        std::size_t loaded_fb = 0U;
        for (const auto &fb : discover_symbol_fallback_fonts()) {
            const std::string fname = fb.filename().string();
            if (fb == primary || fname.find("Emoji") != std::string::npos) {
                continue;
            }
            if (m_fonts.LoadFaceFromFile(fb, m_font_px).has_value()) {
                if (++loaded_fb >= 2U) {
                    break;
                }
            }
        }
    }
}

void TerminalCanvas::StartShell(const std::filesystem::path &working_dir) {
    StopShell();
    RecalculateGridSize();
    m_screen.ClearAll();
    m_scrollback_offset = 0U;

    uyawa::terminal::PtySpawnOptions opts;
    opts.m_working_dir = working_dir;
    opts.m_cols = m_cols;
    opts.m_rows = m_rows;

    auto started = m_pty.Start(
        opts,
        [this](std::string_view bytes) {
            m_screen.Feed(bytes);
            ScheduleRepaintFromWorker();
        },
        [this, alive = m_alive](int /*exit_code*/) {
            CallAfter([this, alive]() {
                if (!alive->load()) {
                    return;
                }
                if (m_on_shell_exit) {
                    m_on_shell_exit();
                }
            });
        });
    if (!started) {
        m_screen.Feed("Failed to start integrated PTY shell.\r\n");
    }
    Refresh(false);
}

void TerminalCanvas::StopShell() {
    m_pty.Stop();
}

void TerminalCanvas::SendInput(std::string_view bytes) {
    if (m_pty.IsAlive() && !bytes.empty()) {
        m_scrollback_offset = 0U;
        (void)m_pty.Write(bytes);
    }
}

void TerminalCanvas::ClearScreen() {
    m_screen.ClearAll();
    m_scrollback_offset = 0U;
    if (m_pty.IsAlive()) {
        (void)m_pty.Write("\x0c");  // Ctrl+L to redraw prompt
    }
    Refresh(false);
}

void TerminalCanvas::ApplyTheme() {
    m_backend.MarkAllDirty();
    Refresh(false);
}

void TerminalCanvas::ApplyFontConfig(const std::filesystem::path &font_path,
                                     std::uint16_t font_px) {
    const std::uint16_t clamped_px = std::clamp<std::uint16_t>(font_px, 10U, 40U);
    if (font_path == m_font_path && clamped_px == m_font_px) {
        return;
    }
    m_font_path = font_path;
    m_font_px = clamped_px;
    m_atlas.Clear();
    InitializeFonts();
    RecalculateGridSize();
    m_backend.MarkAllDirty();
    Refresh(false);
}

void TerminalCanvas::ScheduleRepaintFromWorker() {
    bool expected = false;
    if (m_repaint_pending.compare_exchange_strong(expected, true)) {
        auto alive = m_alive;
        CallAfter([this, alive]() {
            if (!alive->load()) {
                return;
            }
            m_repaint_pending.store(false);
            Refresh(false);
        });
    }
}

void TerminalCanvas::RecalculateGridSize() {
    const wxSize client = GetClientSize();
    if (client.GetWidth() <= 0 || client.GetHeight() <= 0 || !m_has_font) {
        return;
    }
    const auto metrics = m_fonts.PrimaryMetrics();
    const float cell_w = std::max(6.0F, metrics.m_cell_width);
    const float line_h = std::max(14.0F, metrics.m_line_height + 2.0F);
    const float pad = static_cast<float>(FromDIP(uyawa::theme::space::SM));
    const float sb_reserve = static_cast<float>(FromDIP(12));

    const auto cols = static_cast<std::uint16_t>(std::clamp(
        static_cast<int>((static_cast<float>(client.GetWidth()) - (pad * 2.0F) - sb_reserve) /
                         cell_w),
        20, 400));
    const auto rows = static_cast<std::uint16_t>(std::clamp(
        static_cast<int>((static_cast<float>(client.GetHeight()) - (pad * 2.0F)) / line_h), 4,
        150));

    if (cols != m_cols || rows != m_rows) {
        m_cols = cols;
        m_rows = rows;
        m_screen.Resize(m_cols, m_rows);
        if (m_pty.IsAlive()) {
            (void)m_pty.Resize(m_cols, m_rows);
        }
    }
}

void TerminalCanvas::BuildFrameCommands(uyawa::render::ViewportSize vp) {
    m_commands.Clear();
    const auto &theme = m_registry->Active();
    m_commands.m_clear_color = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_sunken);

    if (!m_has_font) {
        return;
    }

    const auto snap = m_screen.Snapshot(m_scrollback_offset);
    const auto metrics = m_fonts.PrimaryMetrics();
    const float cell_w = std::max(6.0F, metrics.m_cell_width);
    const float line_h = std::max(14.0F, metrics.m_line_height + 2.0F);
    const float pad_x = static_cast<float>(FromDIP(uyawa::theme::space::SM));
    const float pad_y = static_cast<float>(FromDIP(uyawa::theme::space::XS));

    for (std::size_t r = 0U; r < snap.m_visible_rows.size(); ++r) {
        const float row_y = pad_y + (static_cast<float>(r) * line_h);
        const float baseline = row_y + metrics.m_ascender + 1.0F;
        const auto &row = snap.m_visible_rows[r];

        for (std::size_t c = 0U; c < row.size(); ++c) {
            const auto &cell = row[c];
            const float x = pad_x + (static_cast<float>(c) * cell_w);

            const bool inv = (cell.m_flags & uyawa::terminal::cell_flag::INVERSE) != 0U;
            std::uint32_t fg_rgb = uyawa::terminal::resolve_term_color_rgb(cell.m_fg, theme);
            std::uint32_t bg_rgb = cell.m_bg.m_kind == uyawa::terminal::TermColorKind::DEFAULT_BG
                                       ? theme.m_ui.m_sunken
                                       : uyawa::terminal::resolve_term_color_rgb(cell.m_bg, theme);
            if (inv) {
                std::swap(fg_rgb, bg_rgb);
            }

            if (bg_rgb != theme.m_ui.m_sunken) {
                m_commands.m_rects.push_back(
                    uyawa::render::RectCmd{x, row_y, cell_w + 0.5F, line_h, 0.0F,
                                           uyawa::render::ColorRgba::FromRgb24(bg_rgb)});
            }

            if (cell.m_codepoint > U' ') {
                const auto cp = static_cast<std::uint32_t>(cell.m_codepoint);
                const auto face_id = m_fonts.ResolveFaceForCodepoint(cp);
                const auto gid = m_fonts.ResolveGlyphId(face_id, cp);
                if (gid != 0U) {
                    const uyawa::render::GlyphKey key{face_id, gid, m_fonts.PixelSize()};
                    if (const auto entry = m_atlas.GetOrRasterize(m_fonts, key);
                        entry && entry->m_width > 0U && entry->m_height > 0U) {
                        const std::uint8_t alpha =
                            (cell.m_flags & uyawa::terminal::cell_flag::DIM) != 0U ? 165U : 255U;
                        const uyawa::render::GlyphCmd cmd{
                            x + static_cast<float>(entry->m_bearing_x),
                            baseline - static_cast<float>(entry->m_bearing_y),
                            entry->m_x,
                            entry->m_y,
                            entry->m_width,
                            entry->m_height,
                            uyawa::render::ColorRgba::FromRgb24(fg_rgb, alpha)};
                        if (entry->m_format == uyawa::render::GlyphFormat::COLOR_RGBA8) {
                            m_commands.m_color_glyphs.push_back(cmd);
                        } else {
                            m_commands.m_mono_glyphs.push_back(cmd);
                        }
                    }
                }
            }

            if ((cell.m_flags & uyawa::terminal::cell_flag::UNDERLINE) != 0U) {
                m_commands.m_rects.push_back(
                    uyawa::render::RectCmd{x, baseline + 2.0F, cell_w, 1.0F, 0.0F,
                                           uyawa::render::ColorRgba::FromRgb24(fg_rgb)});
            }
        }
    }

    // Active terminal cursor
    if (snap.m_cursor_visible && snap.m_cursor_row < snap.m_rows &&
        snap.m_cursor_col < snap.m_cols) {
        const float cx = pad_x + (static_cast<float>(snap.m_cursor_col) * cell_w);
        const float cy = pad_y + (static_cast<float>(snap.m_cursor_row) * line_h);
        m_commands.m_rects.push_back(uyawa::render::RectCmd{
            cx, cy + 1.0F, HasFocus() ? cell_w : 2.0F, line_h - 2.0F, 1.0F,
            uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_accent, HasFocus() ? 140U : 220U)});
    }

    // Interactive scrollbar track & thumb whenever scrollback history exists
    if (snap.m_scrollback_lines > 0U) {
        const float vh = static_cast<float>(vp.m_height);
        const float vw = static_cast<float>(vp.m_width);
        const float sb_w = static_cast<float>(FromDIP(8));
        const float sb_x = vw - sb_w - 2.0F;
        m_commands.m_rects.push_back(
            uyawa::render::RectCmd{sb_x - 1.0F, 0.0F, sb_w + 3.0F, vh, 0.0F,
                                   uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_surface, 90U)});
        const float total = static_cast<float>(snap.m_scrollback_lines + snap.m_rows);
        const float thumb_h = std::max(24.0F, (static_cast<float>(snap.m_rows) / total) * vh);
        const float ratio = 1.0F - (static_cast<float>(m_scrollback_offset) /
                                    static_cast<float>(snap.m_scrollback_lines));
        const float thumb_y = std::clamp(ratio, 0.0F, 1.0F) * (vh - thumb_h);
        const std::uint32_t thumb_rgb = (m_dragging_scrollbar || m_hovering_scrollbar)
                                            ? theme.m_ui.m_accent
                                            : theme.m_ui.m_border_strong;
        const std::uint8_t thumb_alpha =
            (m_dragging_scrollbar || m_hovering_scrollbar) ? 235U : 195U;
        m_commands.m_rects.push_back(
            uyawa::render::RectCmd{sb_x, thumb_y, sb_w, thumb_h, 3.0F,
                                   uyawa::render::ColorRgba::FromRgb24(thumb_rgb, thumb_alpha)});
    }
}

void TerminalCanvas::BlitFramebufferToBitmap() {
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

void TerminalCanvas::OnPaint(wxPaintEvent & /*evt*/) {
    wxAutoBufferedPaintDC dc(this);
    const wxSize client = GetClientSize();
    if (client.GetWidth() <= 0 || client.GetHeight() <= 0) {
        return;
    }

    const uyawa::render::ViewportSize vp{static_cast<std::uint32_t>(client.GetWidth()),
                                         static_cast<std::uint32_t>(client.GetHeight())};
    m_backend.MarkAllDirty();
    m_backend.BeginFrame(vp);
    BuildFrameCommands(vp);
    m_backend.SyncAtlas(m_atlas);
    m_backend.SubmitCommands(m_commands, m_atlas);
    m_backend.EndFrame();

    BlitFramebufferToBitmap();
    if (m_blit_bitmap.IsOk()) {
        dc.DrawBitmap(m_blit_bitmap, 0, 0, false);
    }
}

void TerminalCanvas::OnSize(wxSizeEvent &evt) {
    RecalculateGridSize();
    m_backend.MarkAllDirty();
    Refresh(false);
    evt.Skip();
}

bool TerminalCanvas::IsPointOnScrollbar(wxPoint pos) const {
    if (m_screen.ScrollbackCount() == 0U) {
        return false;
    }
    const int w = GetClientSize().GetWidth();
    const int hit_w = FromDIP(14);
    return w > hit_w && pos.x >= (w - hit_w);
}

void TerminalCanvas::UpdateScrollbackFromY(int y) {
    const std::size_t max_sb = m_screen.ScrollbackCount();
    if (max_sb == 0U) {
        m_scrollback_offset = 0U;
        return;
    }
    const float vh = static_cast<float>(std::max(1, GetClientSize().GetHeight()));
    const float total = static_cast<float>(max_sb + m_rows);
    const float thumb_h = std::max(24.0F, (static_cast<float>(m_rows) / total) * vh);
    const float track_span = std::max(1.0F, vh - thumb_h);
    const float top_ratio =
        std::clamp((static_cast<float>(y) - (thumb_h * 0.5F)) / track_span, 0.0F, 1.0F);
    const float sb_ratio = 1.0F - top_ratio;
    m_scrollback_offset =
        static_cast<std::size_t>(std::lround(sb_ratio * static_cast<float>(max_sb)));
    m_scrollback_offset = std::min(m_scrollback_offset, max_sb);
    Refresh(false);
}

void TerminalCanvas::OnMouseWheel(wxMouseEvent &evt) {
    const std::size_t max_sb = m_screen.ScrollbackCount();
    if (max_sb == 0U) {
        m_wheel_accum = 0;
        return;
    }
    const int wheel_delta = std::max(1, evt.GetWheelDelta());
    m_wheel_accum += evt.GetWheelRotation();
    int lines = (m_wheel_accum * 3) / wheel_delta;
    if (lines != 0) {
        m_wheel_accum -= (lines * wheel_delta) / 3;
    } else if (evt.GetWheelRotation() != 0) {
        // Ensure high-resolution Windows/Wayland trackpad deltas still scroll smoothly.
        lines = (evt.GetWheelRotation() > 0) ? 1 : -1;
        m_wheel_accum = 0;
    }
    const std::ptrdiff_t next =
        static_cast<std::ptrdiff_t>(m_scrollback_offset) + static_cast<std::ptrdiff_t>(lines);
    m_scrollback_offset = static_cast<std::size_t>(
        std::clamp<std::ptrdiff_t>(next, 0, static_cast<std::ptrdiff_t>(max_sb)));
    Refresh(false);
}

void TerminalCanvas::OnLeftDown(wxMouseEvent &evt) {
    SetFocus();
    if (IsPointOnScrollbar(evt.GetPosition())) {
        m_dragging_scrollbar = true;
        if (!HasCapture()) {
            CaptureMouse();
        }
        UpdateScrollbackFromY(evt.GetPosition().y);
        return;
    }
    Refresh(false);
}

void TerminalCanvas::OnLeftUp(wxMouseEvent & /*evt*/) {
    if (m_dragging_scrollbar) {
        m_dragging_scrollbar = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
        Refresh(false);
    }
}

void TerminalCanvas::OnMotion(wxMouseEvent &evt) {
    if (m_dragging_scrollbar) {
        UpdateScrollbackFromY(evt.GetPosition().y);
        return;
    }
    const bool over_sb = IsPointOnScrollbar(evt.GetPosition());
    if (over_sb != m_hovering_scrollbar) {
        m_hovering_scrollbar = over_sb;
        SetCursor(wxCursor(over_sb ? wxCURSOR_HAND : wxCURSOR_IBEAM));
        Refresh(false);
    }
}

void TerminalCanvas::OnMouseCaptureLost(wxMouseCaptureLostEvent & /*evt*/) {
    m_dragging_scrollbar = false;
    Refresh(false);
}

void TerminalCanvas::PasteFromClipboard() {
    if (!wxTheClipboard->Open()) {
        return;
    }
    if (wxTheClipboard->IsSupported(wxDF_UNICODETEXT)) {
        wxTextDataObject data;
        if (wxTheClipboard->GetData(data)) {
            const std::string utf8 = data.GetText().utf8_string();
            if (m_screen.BracketedPasteEnabled()) {
                (void)m_pty.Write("\x1b[200~" + utf8 + "\x1b[201~");
            } else {
                (void)m_pty.Write(utf8);
            }
        }
    }
    wxTheClipboard->Close();
}

void TerminalCanvas::OnKeyDown(wxKeyEvent &evt) {
    if (!m_pty.IsAlive()) {
        evt.Skip();
        return;
    }

    const int key = evt.GetKeyCode();

    // Keyboard scrollback navigation (Shift+PageUp / Shift+PageDown / Shift+Home / Shift+End)
    if (evt.ShiftDown() && !evt.ControlDown() && !evt.AltDown()) {
        const std::size_t max_sb = m_screen.ScrollbackCount();
        const std::size_t page = std::max<std::size_t>(1U, m_rows > 2U ? m_rows - 2U : m_rows);
        if (key == WXK_PAGEUP) {
            m_scrollback_offset = std::min(max_sb, m_scrollback_offset + page);
            Refresh(false);
            return;
        }
        if (key == WXK_PAGEDOWN) {
            m_scrollback_offset = (m_scrollback_offset > page) ? (m_scrollback_offset - page) : 0U;
            Refresh(false);
            return;
        }
        if (key == WXK_HOME) {
            m_scrollback_offset = max_sb;
            Refresh(false);
            return;
        }
        if (key == WXK_END) {
            m_scrollback_offset = 0U;
            Refresh(false);
            return;
        }
    }

    m_scrollback_offset = 0U;

    if (evt.ControlDown() && evt.ShiftDown() && key == 'V') {
        PasteFromClipboard();
        return;
    }

    if (evt.ControlDown() && evt.ShiftDown() && key == 'W') {
        if (m_on_shell_exit) {
            m_on_shell_exit();
        }
        return;
    }

    if (evt.ControlDown() && !evt.AltDown()) {
        if (key >= 'A' && key <= 'Z') {
            const char ctrl = static_cast<char>(key - 'A' + 1);
            (void)m_pty.Write(std::string_view(&ctrl, 1U));
            return;
        }
    }

    switch (key) {
        case WXK_RETURN:
        case WXK_NUMPAD_ENTER:
            (void)m_pty.Write("\r");
            return;
        case WXK_BACK:
            (void)m_pty.Write("\x7f");
            return;
        case WXK_TAB:
            (void)m_pty.Write("\t");
            return;
        case WXK_ESCAPE:
            (void)m_pty.Write("\x1b");
            return;
        case WXK_UP:
            (void)m_pty.Write("\x1b[A");
            return;
        case WXK_DOWN:
            (void)m_pty.Write("\x1b[B");
            return;
        case WXK_RIGHT:
            (void)m_pty.Write("\x1b[C");
            return;
        case WXK_LEFT:
            (void)m_pty.Write("\x1b[D");
            return;
        case WXK_HOME:
            (void)m_pty.Write("\x1b[H");
            return;
        case WXK_END:
            (void)m_pty.Write("\x1b[F");
            return;
        case WXK_DELETE:
            (void)m_pty.Write("\x1b[3~");
            return;
        case WXK_PAGEUP:
            (void)m_pty.Write("\x1b[5~");
            return;
        case WXK_PAGEDOWN:
            (void)m_pty.Write("\x1b[6~");
            return;
        default:
            evt.Skip();
            return;
    }
}

void TerminalCanvas::OnChar(wxKeyEvent &evt) {
    if (!m_pty.IsAlive()) {
        evt.Skip();
        return;
    }
    const wxChar ch = evt.GetUnicodeKey();
    if (ch == WXK_NONE || evt.ControlDown()) {
        evt.Skip();
        return;
    }
    if (ch >= 0x20) {
        m_scrollback_offset = 0U;
        const wxString str(ch);
        (void)m_pty.Write(str.utf8_string());
    }
}

TerminalPanel::TerminalPanel(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                             TerminalCloseCallback on_close)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_on_close(std::move(on_close)) {
    auto *root = new wxBoxSizer(wxVERTICAL);

    m_header = new wxPanel(this, wxID_ANY);
    auto *hdr_sizer = new wxBoxSizer(wxHORIZONTAL);

    m_title_label = new wxStaticText(m_header, wxID_ANY, "Terminal");
    wxFont title_font = m_title_label->GetFont();
    title_font.SetWeight(wxFONTWEIGHT_BOLD);
    title_font.SetFractionalPointSize(8.5);
    m_title_label->SetFont(title_font);
    hdr_sizer->Add(m_title_label, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(10));

    auto make_action_link = [&](const char *label, std::function<void()> on_click) {
        auto *lbl = new wxStaticText(m_header, wxID_ANY, label);
        wxFont lf = m_title_label->GetFont();
        lf.SetWeight(wxFONTWEIGHT_NORMAL);
        lf.SetFractionalPointSize(8.5);
        lbl->SetFont(lf);
        lbl->SetCursor(wxCursor(wxCURSOR_HAND));
        lbl->Bind(wxEVT_ENTER_WINDOW, [this, lbl](wxMouseEvent &evt) {
            lbl->SetForegroundColour(to_wx_colour(m_registry->Active().m_ui.m_accent));
            lbl->Refresh(false);
            evt.Skip();
        });
        lbl->Bind(wxEVT_LEAVE_WINDOW, [this, lbl](wxMouseEvent &evt) {
            lbl->SetForegroundColour(to_wx_colour(m_registry->Active().m_ui.m_text_muted));
            lbl->Refresh(false);
            evt.Skip();
        });
        lbl->Bind(wxEVT_LEFT_DOWN, [cb = std::move(on_click)](wxMouseEvent &) {
            if (cb) {
                cb();
            }
        });
        return lbl;
    };

    m_split_link = make_action_link("Split", [this]() { ToggleSplit(); });
    m_restart_link = make_action_link("Restart", [this]() { RestartShell(m_last_cwd); });
    m_clear_link = make_action_link("Clear", [this]() { ClearTerminal(); });
    m_close_link = make_action_link("Close", [this]() { CloseActivePane(); });

    hdr_sizer->Add(m_split_link, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(14));
    hdr_sizer->Add(m_restart_link, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(14));
    hdr_sizer->Add(m_clear_link, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(14));
    hdr_sizer->Add(m_close_link, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));

    m_header->SetSizer(hdr_sizer);
    m_header->SetMinSize(wxSize(-1, FromDIP(28)));
    root->Add(m_header, 0, wxEXPAND);

    m_body = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    auto *body_sizer = new wxBoxSizer(wxHORIZONTAL);
    m_canvas = new TerminalCanvas(m_body, registry, [this]() { ClosePane(m_canvas); });
    body_sizer->Add(m_canvas, 1, wxEXPAND);
    m_body->SetSizer(body_sizer);
    root->Add(m_body, 1, wxEXPAND);

    SetSizer(root);
    ApplyTheme();
}

void TerminalPanel::ToggleSplit() {
    auto *body_sizer = m_body->GetSizer();
    if (body_sizer == nullptr) {
        return;
    }
    if (m_split_canvas != nullptr) {
        m_split_canvas->StopShell();
        body_sizer->Detach(m_split_canvas);
        m_split_canvas->Destroy();
        m_split_canvas = nullptr;
        if (m_split_divider != nullptr) {
            body_sizer->Detach(m_split_divider);
            m_split_divider->Destroy();
            m_split_divider = nullptr;
        }
        m_split_link->SetLabel("Split");
        m_header->Layout();
        m_body->Layout();
        m_canvas->SetFocus();
        return;
    }

    m_split_divider = new wxPanel(m_body, wxID_ANY, wxDefaultPosition, wxSize(1, -1));
    m_split_divider->SetBackgroundColour(to_wx_colour(m_registry->Active().m_ui.m_border));
    m_split_canvas =
        new TerminalCanvas(m_body, *m_registry, [this]() { ClosePane(m_split_canvas); });
    if (!m_font_path.empty()) {
        m_split_canvas->ApplyFontConfig(m_font_path, m_font_px);
    }
    body_sizer->Add(m_split_divider, 0, wxEXPAND);
    body_sizer->Add(m_split_canvas, 1, wxEXPAND);
    m_split_link->SetLabel("Unsplit");
    m_header->Layout();
    m_body->Layout();
    m_split_canvas->StartShell(m_last_cwd);
    m_split_canvas->SetFocus();
}

void TerminalPanel::CloseActivePane() {
    if (m_split_canvas != nullptr) {
        TerminalCanvas *target = (m_split_canvas->HasFocus()) ? m_split_canvas : m_canvas;
        ClosePane(target);
        return;
    }
    if (m_on_close) {
        m_on_close();
    }
}

void TerminalPanel::ClosePane(TerminalCanvas *pane) {
    if (pane == nullptr) {
        return;
    }
    if (m_split_canvas == nullptr) {
        if (m_on_close) {
            m_on_close();
        }
        return;
    }
    auto *body_sizer = m_body->GetSizer();
    if (body_sizer == nullptr) {
        return;
    }
    if (pane == m_split_canvas) {
        ToggleSplit();
        return;
    }
    if (pane == m_canvas) {
        // Promote the surviving right split pane to primary so the user's session stays alive.
        m_canvas->StopShell();
        body_sizer->Detach(m_canvas);
        m_canvas->Destroy();
        if (m_split_divider != nullptr) {
            body_sizer->Detach(m_split_divider);
            m_split_divider->Destroy();
            m_split_divider = nullptr;
        }
        m_canvas = m_split_canvas;
        m_split_canvas = nullptr;
        m_canvas->SetShellExitCallback([this]() { ClosePane(m_canvas); });
        m_split_link->SetLabel("Split");
        m_header->Layout();
        m_body->Layout();
        m_canvas->SetFocus();
    }
}

void TerminalPanel::EnsureStarted(const std::filesystem::path &working_dir) {
    const std::filesystem::path target = working_dir.empty() ? m_last_cwd : working_dir;
    if (!m_canvas->IsRunning() || (!target.empty() && target != m_last_cwd && !IsShownOnScreen())) {
        RestartShell(target);
    } else if (!target.empty()) {
        m_last_cwd = target;
    }
}

void TerminalPanel::SyncWorkspaceDir(const std::filesystem::path &working_dir) {
    if (working_dir.empty() || working_dir == m_last_cwd) {
        return;
    }
    m_last_cwd = working_dir;
    // If the terminal is hidden (pre-warmed idle shell) or not running, restart it in the
    // newly opened workspace folder so opening Ctrl+` lands directly inside the project.
    if (!IsShownOnScreen() || !m_canvas->IsRunning()) {
        RestartShell(working_dir);
    }
}

void TerminalPanel::RestartShell(const std::filesystem::path &working_dir) {
    m_last_cwd = working_dir;
    m_canvas->StartShell(working_dir);
    const std::string shell = m_canvas->ShellName();
    m_title_label->SetLabel(wxString::FromUTF8("Terminal · " + (shell.empty() ? "shell" : shell)));
    if (IsShownOnScreen()) {
        m_canvas->SetFocus();
    }
}

void TerminalPanel::RunCommand(std::string_view command, const std::filesystem::path &working_dir) {
    EnsureStarted(working_dir);
    std::string line(command);
    line.push_back('\r');
    m_canvas->SendInput(line);
    m_canvas->SetFocus();
}

void TerminalPanel::ClearTerminal() {
    m_canvas->ClearScreen();
    if (m_split_canvas != nullptr) {
        m_split_canvas->ClearScreen();
    }
    m_canvas->SetFocus();
}

void TerminalPanel::FocusTerminal() {
    m_canvas->SetFocus();
}

void TerminalPanel::ApplyTheme() {
    const auto &ui = m_registry->Active().m_ui;
    SetBackgroundColour(to_wx_colour(ui.m_sunken));
    m_body->SetBackgroundColour(to_wx_colour(ui.m_sunken));
    m_header->SetBackgroundColour(to_wx_colour(ui.m_surface));
    m_title_label->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    for (auto *lbl : {m_split_link, m_restart_link, m_clear_link, m_close_link}) {
        if (lbl != nullptr) {
            lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));
        }
    }
    if (m_split_divider != nullptr) {
        m_split_divider->SetBackgroundColour(to_wx_colour(ui.m_border));
    }
    m_canvas->ApplyTheme();
    if (m_split_canvas != nullptr) {
        m_split_canvas->ApplyTheme();
    }
    Refresh(false);
}

void TerminalPanel::ApplyFontConfig(const std::filesystem::path &font_path, std::uint16_t font_px) {
    m_font_path = font_path;
    m_font_px = font_px;
    m_canvas->ApplyFontConfig(font_path, font_px);
    if (m_split_canvas != nullptr) {
        m_split_canvas->ApplyFontConfig(font_path, font_px);
    }
}

}  // namespace uyawa::ui
