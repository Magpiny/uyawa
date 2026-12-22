// /////////////////////////////////////////////////////////////////////////////
// Name:        src/terminal/vt_buffer.cpp
// Purpose:     C++23 VT100/ANSI/256color/TrueColor parser & scrollback screen
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/terminal/vt_buffer.hpp"

#include <algorithm>
#include <array>
#include <format>

namespace uyawa::terminal {

namespace {

[[nodiscard]] std::uint32_t xterm256_to_rgb(std::uint8_t idx,
                                            const uyawa::theme::ThemeVariant &theme) noexcept {
    if (idx < 16U) {
        return theme.m_ansi.m_colors[idx];
    }
    if (idx < 232U) {
        const std::uint8_t n = static_cast<std::uint8_t>(idx - 16U);
        constexpr std::array<std::uint8_t, 6> kLevels{{0U, 95U, 135U, 175U, 215U, 255U}};
        const std::uint8_t r = kLevels[n / 36U];
        const std::uint8_t g = kLevels[(n / 6U) % 6U];
        const std::uint8_t b = kLevels[n % 6U];
        return (static_cast<std::uint32_t>(r) << 16U) | (static_cast<std::uint32_t>(g) << 8U) |
               static_cast<std::uint32_t>(b);
    }
    const std::uint8_t gray = static_cast<std::uint8_t>(8U + ((idx - 232U) * 10U));
    return (static_cast<std::uint32_t>(gray) << 16U) | (static_cast<std::uint32_t>(gray) << 8U) |
           static_cast<std::uint32_t>(gray);
}

[[nodiscard]] std::vector<int> parse_csi_params(std::string_view text) {
    std::vector<int> out;
    int current = 0;
    bool has_digit = false;
    for (const char ch : text) {
        if (ch >= '0' && ch <= '9') {
            current = (current * 10) + (ch - '0');
            has_digit = true;
        } else if (ch == ';' || ch == ':') {
            out.push_back(has_digit ? current : 0);
            current = 0;
            has_digit = false;
        }
    }
    if (has_digit || !out.empty()) {
        out.push_back(has_digit ? current : 0);
    }
    return out;
}

}  // namespace

std::uint32_t resolve_term_color_rgb(TermColor color,
                                     const uyawa::theme::ThemeVariant &theme) noexcept {
    switch (color.m_kind) {
        case TermColorKind::DEFAULT_FG:
            return theme.m_ui.m_text_primary;
        case TermColorKind::DEFAULT_BG:
            return theme.m_ui.m_canvas;
        case TermColorKind::INDEXED_256:
            return xterm256_to_rgb(static_cast<std::uint8_t>(color.m_value & 0xFFU), theme);
        case TermColorKind::TRUECOLOR_RGB:
            return color.m_value & 0xFFFFFFU;
    }
    return theme.m_ui.m_text_primary;
}

TerminalScreen::TerminalScreen(std::uint16_t cols, std::uint16_t rows, std::size_t max_scrollback)
    : m_cols(std::max<std::uint16_t>(1U, cols)),
      m_rows(std::max<std::uint16_t>(1U, rows)),
      m_max_scrollback(max_scrollback),
      m_scroll_bottom(static_cast<std::uint16_t>(m_rows - 1U)) {
    m_grid.assign(m_rows, std::vector<TerminalCell>(m_cols, MakeBlankCell()));
}

TerminalCell TerminalScreen::MakeBlankCell() const noexcept {
    return TerminalCell{
        .m_codepoint = U' ',
        .m_fg = m_cur_fg,
        .m_bg = m_cur_bg,
        .m_flags = 0U,
    };
}

void TerminalScreen::ClearRow(std::vector<TerminalCell> &row) const {
    const TerminalCell blank = MakeBlankCell();
    std::fill(row.begin(), row.end(), blank);
}

void TerminalScreen::SetReplyCallback(TerminalReplyCallback on_reply) {
    std::scoped_lock lock(m_mutex);
    m_on_reply = std::move(on_reply);
}

void TerminalScreen::EmitReply(std::string_view reply) {
    if (m_on_reply && !reply.empty()) {
        m_on_reply(reply);
    }
}

void TerminalScreen::Feed(std::string_view bytes) {
    std::scoped_lock lock(m_mutex);
    for (const char raw : bytes) {
        ProcessByte(static_cast<unsigned char>(raw));
    }
}

void TerminalScreen::Resize(std::uint16_t cols, std::uint16_t rows) {
    std::scoped_lock lock(m_mutex);
    const auto new_cols = std::max<std::uint16_t>(1U, cols);
    const auto new_rows = std::max<std::uint16_t>(1U, rows);
    if (new_cols == m_cols && new_rows == m_rows) {
        return;
    }

    const TerminalCell blank{U' ', TermColor::DefaultFg(), TermColor::DefaultBg(), 0U};
    std::vector<std::vector<TerminalCell>> next_grid(new_rows,
                                                     std::vector<TerminalCell>(new_cols, blank));

    const std::uint16_t copy_rows = std::min(m_rows, new_rows);
    const std::uint16_t copy_cols = std::min(m_cols, new_cols);
    for (std::uint16_t r = 0U; r < copy_rows; ++r) {
        std::copy_n(m_grid[r].begin(), copy_cols, next_grid[r].begin());
    }

    m_grid = std::move(next_grid);
    m_cols = new_cols;
    m_rows = new_rows;
    m_scroll_top = 0U;
    m_scroll_bottom = static_cast<std::uint16_t>(m_rows - 1U);
    m_cursor_col = std::min<std::uint16_t>(m_cursor_col, static_cast<std::uint16_t>(m_cols - 1U));
    m_cursor_row = std::min<std::uint16_t>(m_cursor_row, static_cast<std::uint16_t>(m_rows - 1U));
    m_wrap_pending = false;
}

void TerminalScreen::ClearAll() {
    std::scoped_lock lock(m_mutex);
    m_scrollback.clear();
    for (auto &row : m_grid) {
        ClearRow(row);
    }
    m_cursor_col = 0U;
    m_cursor_row = 0U;
    m_wrap_pending = false;
}

bool TerminalScreen::BracketedPasteEnabled() const noexcept {
    std::scoped_lock lock(m_mutex);
    return m_bracketed_paste;
}

std::size_t TerminalScreen::ScrollbackCount() const noexcept {
    std::scoped_lock lock(m_mutex);
    return m_in_alt_screen ? 0U : m_scrollback.size();
}

TerminalRenderSnapshot TerminalScreen::Snapshot(std::size_t scrollback_offset) const {
    std::scoped_lock lock(m_mutex);
    TerminalRenderSnapshot snap;
    snap.m_cols = m_cols;
    snap.m_rows = m_rows;
    snap.m_cursor_col = m_cursor_col;
    snap.m_cursor_row = m_cursor_row;
    snap.m_cursor_visible = m_cursor_visible && (scrollback_offset == 0U);
    snap.m_in_alt_screen = m_in_alt_screen;
    snap.m_bracketed_paste = m_bracketed_paste;
    snap.m_scrollback_lines = m_in_alt_screen ? 0U : m_scrollback.size();
    snap.m_title = m_title;
    snap.m_cwd = m_cwd;
    snap.m_visible_rows.reserve(m_rows);

    const std::size_t sb_size = m_in_alt_screen ? 0U : m_scrollback.size();
    const std::size_t clamped_off = std::min(scrollback_offset, sb_size);
    const std::size_t total_lines = sb_size + m_rows;
    const std::size_t start_line = total_lines - m_rows - clamped_off;

    for (std::size_t i = 0U; i < m_rows; ++i) {
        const std::size_t line_idx = start_line + i;
        if (line_idx < sb_size) {
            snap.m_visible_rows.push_back(m_scrollback[line_idx]);
        } else {
            const std::size_t grid_row = line_idx - sb_size;
            if (grid_row < m_grid.size()) {
                snap.m_visible_rows.push_back(m_grid[grid_row]);
            }
        }
    }
    return snap;
}

void TerminalScreen::ProcessByte(unsigned char ch) {
    // Handle OSC string termination first so printable bytes inside OSC aren't echoed.
    if (m_state == ParserState::OSC) {
        if (ch == 0x07U) {  // BEL terminates OSC
            HandleOsc();
            m_osc_buf.clear();
            m_state = ParserState::GROUND;
            return;
        }
        if (ch == 0x1BU) {  // ESC might start ST (ESC \)
            m_state = ParserState::OSC_ESC;
            return;
        }
        if (m_osc_buf.size() < 4096U) {
            m_osc_buf.push_back(static_cast<char>(ch));
        }
        return;
    }

    if (m_state == ParserState::OSC_ESC) {
        if (ch == '\\') {
            HandleOsc();
        }
        m_osc_buf.clear();
        m_state = ParserState::GROUND;
        return;
    }

    if (m_state == ParserState::ESCAPE) {
        if (ch == '[') {
            m_csi_buf.clear();
            m_state = ParserState::CSI;
            return;
        }
        if (ch == ']') {
            m_osc_buf.clear();
            m_state = ParserState::OSC;
            return;
        }
        if (ch == '7') {
            m_saved_col = m_cursor_col;
            m_saved_row = m_cursor_row;
        } else if (ch == '8') {
            m_cursor_col =
                std::min<std::uint16_t>(m_saved_col, static_cast<std::uint16_t>(m_cols - 1U));
            m_cursor_row =
                std::min<std::uint16_t>(m_saved_row, static_cast<std::uint16_t>(m_rows - 1U));
            m_wrap_pending = false;
        } else if (ch == 'D') {
            NewLine();
        } else if (ch == 'M') {
            ReverseIndex();
        } else if (ch == 'c') {
            m_cur_fg = TermColor::DefaultFg();
            m_cur_bg = TermColor::DefaultBg();
            m_cur_flags = 0U;
            for (auto &row : m_grid) {
                ClearRow(row);
            }
            m_cursor_col = 0U;
            m_cursor_row = 0U;
            m_wrap_pending = false;
        }
        m_state = ParserState::GROUND;
        return;
    }

    if (m_state == ParserState::CSI) {
        if (ch >= 0x40U && ch <= 0x7EU) {
            HandleCsi(static_cast<char>(ch));
            m_csi_buf.clear();
            m_state = ParserState::GROUND;
            return;
        }
        if (m_csi_buf.size() < 128U) {
            m_csi_buf.push_back(static_cast<char>(ch));
        }
        return;
    }

    // GROUND state: C0 control characters
    if (ch == 0x1BU) {
        m_utf8_remaining = 0U;
        m_state = ParserState::ESCAPE;
        return;
    }
    if (ch == '\r') {
        m_cursor_col = 0U;
        m_wrap_pending = false;
        return;
    }
    if (ch == '\n' || ch == '\v' || ch == '\f') {
        NewLine();
        return;
    }
    if (ch == '\b') {
        m_wrap_pending = false;
        if (m_cursor_col > 0U) {
            --m_cursor_col;
        }
        return;
    }
    if (ch == '\t') {
        m_wrap_pending = false;
        const std::uint16_t next_tab = static_cast<std::uint16_t>(((m_cursor_col / 8U) + 1U) * 8U);
        m_cursor_col = std::min<std::uint16_t>(next_tab, static_cast<std::uint16_t>(m_cols - 1U));
        return;
    }
    if (ch < 0x20U || ch == 0x7FU) {
        return;
    }

    // Streaming UTF-8 decoder
    if (m_utf8_remaining > 0U) {
        if ((ch & 0xC0U) == 0x80U) {
            m_utf8_cp = (m_utf8_cp << 6U) | static_cast<char32_t>(ch & 0x3FU);
            --m_utf8_remaining;
            if (m_utf8_remaining == 0U) {
                EmitCodepoint(m_utf8_cp);
            }
            return;
        }
        m_utf8_remaining = 0U;
    }

    if (ch < 0x80U) {
        EmitCodepoint(static_cast<char32_t>(ch));
    } else if ((ch & 0xE0U) == 0xC0U) {
        m_utf8_cp = static_cast<char32_t>(ch & 0x1FU);
        m_utf8_remaining = 1U;
    } else if ((ch & 0xF0U) == 0xE0U) {
        m_utf8_cp = static_cast<char32_t>(ch & 0x0FU);
        m_utf8_remaining = 2U;
    } else if ((ch & 0xF8U) == 0xF0U) {
        m_utf8_cp = static_cast<char32_t>(ch & 0x07U);
        m_utf8_remaining = 3U;
    }
}

void TerminalScreen::EmitCodepoint(char32_t cp) {
    if (m_wrap_pending) {
        m_cursor_col = 0U;
        NewLine();
        m_wrap_pending = false;
    }

    if (m_cursor_row < m_rows && m_cursor_col < m_cols) {
        m_grid[m_cursor_row][m_cursor_col] = TerminalCell{
            .m_codepoint = cp,
            .m_fg = m_cur_fg,
            .m_bg = m_cur_bg,
            .m_flags = m_cur_flags,
        };
    }

    if (m_cursor_col + 1U < m_cols) {
        ++m_cursor_col;
    } else {
        m_wrap_pending = true;
    }
}

void TerminalScreen::NewLine() {
    m_wrap_pending = false;
    if (m_cursor_row == m_scroll_bottom) {
        ScrollUpRegion(m_scroll_top, m_scroll_bottom, 1U);
    } else if (m_cursor_row + 1U < m_rows) {
        ++m_cursor_row;
    }
}

void TerminalScreen::ReverseIndex() {
    m_wrap_pending = false;
    if (m_cursor_row == m_scroll_top) {
        ScrollDownRegion(m_scroll_top, m_scroll_bottom, 1U);
    } else if (m_cursor_row > 0U) {
        --m_cursor_row;
    }
}

void TerminalScreen::ScrollUpRegion(std::uint16_t top, std::uint16_t bottom, std::uint16_t count) {
    if (top > bottom || bottom >= m_rows || count == 0U) {
        return;
    }
    const std::uint16_t region_h = static_cast<std::uint16_t>(bottom - top + 1U);
    const std::uint16_t shift = std::min(count, region_h);

    if (!m_in_alt_screen && top == 0U && bottom == static_cast<std::uint16_t>(m_rows - 1U)) {
        for (std::uint16_t i = 0U; i < shift; ++i) {
            m_scrollback.push_back(m_grid[i]);
            if (m_scrollback.size() > m_max_scrollback) {
                m_scrollback.pop_front();
            }
        }
    }

    for (std::uint16_t r = top; r + shift <= bottom; ++r) {
        m_grid[r] = std::move(m_grid[r + shift]);
    }
    for (std::uint16_t r = static_cast<std::uint16_t>(bottom - shift + 1U); r <= bottom; ++r) {
        m_grid[r].assign(m_cols, MakeBlankCell());
    }
}

void TerminalScreen::ScrollDownRegion(std::uint16_t top, std::uint16_t bottom,
                                      std::uint16_t count) {
    if (top > bottom || bottom >= m_rows || count == 0U) {
        return;
    }
    const std::uint16_t region_h = static_cast<std::uint16_t>(bottom - top + 1U);
    const std::uint16_t shift = std::min(count, region_h);

    for (int r = static_cast<int>(bottom); r >= static_cast<int>(top + shift); --r) {
        m_grid[static_cast<std::size_t>(r)] =
            std::move(m_grid[static_cast<std::size_t>(r - shift)]);
    }
    for (std::uint16_t r = top; r < top + shift; ++r) {
        m_grid[r].assign(m_cols, MakeBlankCell());
    }
}

void TerminalScreen::EnterAltScreen() {
    if (m_in_alt_screen) {
        return;
    }
    m_saved_main_grid = m_grid;
    m_alt_saved_col = m_cursor_col;
    m_alt_saved_row = m_cursor_row;
    m_in_alt_screen = true;
    for (auto &row : m_grid) {
        ClearRow(row);
    }
    m_cursor_col = 0U;
    m_cursor_row = 0U;
    m_wrap_pending = false;
}

void TerminalScreen::LeaveAltScreen() {
    if (!m_in_alt_screen) {
        return;
    }
    m_in_alt_screen = false;
    if (!m_saved_main_grid.empty()) {
        m_grid = std::move(m_saved_main_grid);
        if (m_grid.size() != m_rows) {
            m_grid.resize(m_rows, std::vector<TerminalCell>(m_cols, MakeBlankCell()));
        }
        for (auto &row : m_grid) {
            if (row.size() != m_cols) {
                row.resize(m_cols, MakeBlankCell());
            }
        }
    }
    m_cursor_col =
        std::min<std::uint16_t>(m_alt_saved_col, static_cast<std::uint16_t>(m_cols - 1U));
    m_cursor_row =
        std::min<std::uint16_t>(m_alt_saved_row, static_cast<std::uint16_t>(m_rows - 1U));
    m_wrap_pending = false;
}

void TerminalScreen::HandleCsi(char final_ch) {
    const bool is_private = !m_csi_buf.empty() && m_csi_buf[0] == '?';
    const bool is_secondary = !m_csi_buf.empty() && m_csi_buf[0] == '>';
    const std::string_view param_str = (is_private || is_secondary)
                                           ? std::string_view(m_csi_buf).substr(1U)
                                           : std::string_view(m_csi_buf);
    const auto params = parse_csi_params(param_str);
    auto param_or = [&](std::size_t idx, int fallback) -> int {
        if (idx < params.size() && params[idx] > 0) {
            return params[idx];
        }
        return fallback;
    };

    if (is_secondary) {
        if (final_ch == 'c') {
            // Secondary Device Attributes (DA2): VT220-compatible xterm response.
            EmitReply("\x1b[>0;10;1c");
        } else if (final_ch == 'q') {
            // XTVERSION response.
            EmitReply("\x1bP>|Uyawa 1.1.0\x1b\\");
        }
        return;
    }

    if (is_private) {
        if (final_ch == 'h' || final_ch == 'l') {
            const bool enable = (final_ch == 'h');
            for (const int p : params) {
                if (p == 25) {
                    m_cursor_visible = enable;
                } else if (p == 1049 || p == 1047 || p == 47) {
                    if (enable) {
                        EnterAltScreen();
                    } else {
                        LeaveAltScreen();
                    }
                } else if (p == 2004) {
                    m_bracketed_paste = enable;
                }
            }
        }
        return;
    }

    switch (final_ch) {
        case 'A': {  // CUU
            const auto n = static_cast<std::uint16_t>(param_or(0U, 1));
            m_cursor_row = m_cursor_row > n ? static_cast<std::uint16_t>(m_cursor_row - n) : 0U;
            m_wrap_pending = false;
            break;
        }
        case 'B': {  // CUD
            const auto n = static_cast<std::uint16_t>(param_or(0U, 1));
            m_cursor_row = std::min<std::uint16_t>(static_cast<std::uint16_t>(m_cursor_row + n),
                                                   static_cast<std::uint16_t>(m_rows - 1U));
            m_wrap_pending = false;
            break;
        }
        case 'C': {  // CUF
            const auto n = static_cast<std::uint16_t>(param_or(0U, 1));
            m_cursor_col = std::min<std::uint16_t>(static_cast<std::uint16_t>(m_cursor_col + n),
                                                   static_cast<std::uint16_t>(m_cols - 1U));
            m_wrap_pending = false;
            break;
        }
        case 'D': {  // CUB
            const auto n = static_cast<std::uint16_t>(param_or(0U, 1));
            m_cursor_col = m_cursor_col > n ? static_cast<std::uint16_t>(m_cursor_col - n) : 0U;
            m_wrap_pending = false;
            break;
        }
        case 'G': {  // CHA
            const auto col = static_cast<std::uint16_t>(std::max(1, param_or(0U, 1)) - 1);
            m_cursor_col = std::min<std::uint16_t>(col, static_cast<std::uint16_t>(m_cols - 1U));
            m_wrap_pending = false;
            break;
        }
        case 'd': {  // VPA
            const auto row = static_cast<std::uint16_t>(std::max(1, param_or(0U, 1)) - 1);
            m_cursor_row = std::min<std::uint16_t>(row, static_cast<std::uint16_t>(m_rows - 1U));
            m_wrap_pending = false;
            break;
        }
        case 'H':
        case 'f': {  // CUP
            const auto row = static_cast<std::uint16_t>(std::max(1, param_or(0U, 1)) - 1);
            const auto col = static_cast<std::uint16_t>(std::max(1, param_or(1U, 1)) - 1);
            m_cursor_row = std::min<std::uint16_t>(row, static_cast<std::uint16_t>(m_rows - 1U));
            m_cursor_col = std::min<std::uint16_t>(col, static_cast<std::uint16_t>(m_cols - 1U));
            m_wrap_pending = false;
            break;
        }
        case 'J': {  // ED
            const int mode = params.empty() ? 0 : params[0];
            const TerminalCell blank = MakeBlankCell();
            if (mode == 0) {
                for (std::uint16_t c = m_cursor_col; c < m_cols; ++c) {
                    m_grid[m_cursor_row][c] = blank;
                }
                for (std::uint16_t r = static_cast<std::uint16_t>(m_cursor_row + 1U); r < m_rows;
                     ++r) {
                    ClearRow(m_grid[r]);
                }
            } else if (mode == 1) {
                for (std::uint16_t r = 0U; r < m_cursor_row; ++r) {
                    ClearRow(m_grid[r]);
                }
                for (std::uint16_t c = 0U; c <= m_cursor_col && c < m_cols; ++c) {
                    m_grid[m_cursor_row][c] = blank;
                }
            } else if (mode == 2 || mode == 3) {
                for (auto &row : m_grid) {
                    ClearRow(row);
                }
                if (mode == 3) {
                    m_scrollback.clear();
                }
            }
            break;
        }
        case 'K': {  // EL
            const int mode = params.empty() ? 0 : params[0];
            const TerminalCell blank = MakeBlankCell();
            if (mode == 0) {
                for (std::uint16_t c = m_cursor_col; c < m_cols; ++c) {
                    m_grid[m_cursor_row][c] = blank;
                }
            } else if (mode == 1) {
                for (std::uint16_t c = 0U; c <= m_cursor_col && c < m_cols; ++c) {
                    m_grid[m_cursor_row][c] = blank;
                }
            } else if (mode == 2) {
                ClearRow(m_grid[m_cursor_row]);
            }
            break;
        }
        case 'L': {  // IL
            ScrollDownRegion(m_cursor_row, m_scroll_bottom,
                             static_cast<std::uint16_t>(param_or(0U, 1)));
            break;
        }
        case 'M': {  // DL
            ScrollUpRegion(m_cursor_row, m_scroll_bottom,
                           static_cast<std::uint16_t>(param_or(0U, 1)));
            break;
        }
        case 'P': {  // DCH
            const auto n = static_cast<std::uint16_t>(param_or(0U, 1));
            auto &row = m_grid[m_cursor_row];
            const TerminalCell blank = MakeBlankCell();
            for (std::uint16_t c = m_cursor_col; c < m_cols; ++c) {
                row[c] = (c + n < m_cols) ? row[c + n] : blank;
            }
            break;
        }
        case '@': {  // ICH
            const auto n = static_cast<std::uint16_t>(param_or(0U, 1));
            auto &row = m_grid[m_cursor_row];
            const TerminalCell blank = MakeBlankCell();
            for (int c = static_cast<int>(m_cols) - 1; c >= static_cast<int>(m_cursor_col); --c) {
                row[static_cast<std::size_t>(c)] = (c >= static_cast<int>(m_cursor_col + n))
                                                       ? row[static_cast<std::size_t>(c - n)]
                                                       : blank;
            }
            break;
        }
        case 'X': {  // ECH
            const auto n = static_cast<std::uint16_t>(param_or(0U, 1));
            const TerminalCell blank = MakeBlankCell();
            for (std::uint16_t c = m_cursor_col; c < m_cols && c < m_cursor_col + n; ++c) {
                m_grid[m_cursor_row][c] = blank;
            }
            break;
        }
        case 'S': {  // SU
            ScrollUpRegion(m_scroll_top, m_scroll_bottom,
                           static_cast<std::uint16_t>(param_or(0U, 1)));
            break;
        }
        case 'T': {  // SD
            ScrollDownRegion(m_scroll_top, m_scroll_bottom,
                             static_cast<std::uint16_t>(param_or(0U, 1)));
            break;
        }
        case 'r': {  // DECSTBM
            const auto top = static_cast<std::uint16_t>(std::max(1, param_or(0U, 1)) - 1);
            const auto bot = static_cast<std::uint16_t>(
                std::min<int>(m_rows, param_or(1U, static_cast<int>(m_rows))) - 1);
            if (top < bot) {
                m_scroll_top = top;
                m_scroll_bottom = bot;
            }
            m_cursor_col = 0U;
            m_cursor_row = 0U;
            m_wrap_pending = false;
            break;
        }
        case 'c': {  // Primary Device Attributes (DA1) — required by fish/zsh/vim on startup!
            if (params.empty() || params[0] == 0) {
                EmitReply("\x1b[?62;4c");
            }
            break;
        }
        case 'n': {  // Device Status Report (DSR) & Cursor Position Report (CPR)
            const int mode = params.empty() ? 0 : params[0];
            if (mode == 5) {
                EmitReply("\x1b[0n");
            } else if (mode == 6) {
                EmitReply(std::format("\x1b[{};{}R", m_cursor_row + 1U, m_cursor_col + 1U));
            }
            break;
        }
        case 'm':
            HandleSgr(params);
            break;
        case 's':
            m_saved_col = m_cursor_col;
            m_saved_row = m_cursor_row;
            break;
        case 'u':
            m_cursor_col =
                std::min<std::uint16_t>(m_saved_col, static_cast<std::uint16_t>(m_cols - 1U));
            m_cursor_row =
                std::min<std::uint16_t>(m_saved_row, static_cast<std::uint16_t>(m_rows - 1U));
            m_wrap_pending = false;
            break;
        default:
            break;
    }
}

void TerminalScreen::HandleSgr(const std::vector<int> &params) {
    if (params.empty()) {
        m_cur_fg = TermColor::DefaultFg();
        m_cur_bg = TermColor::DefaultBg();
        m_cur_flags = 0U;
        return;
    }

    for (std::size_t i = 0U; i < params.size(); ++i) {
        const int p = params[i];
        if (p == 0) {
            m_cur_fg = TermColor::DefaultFg();
            m_cur_bg = TermColor::DefaultBg();
            m_cur_flags = 0U;
        } else if (p == 1) {
            m_cur_flags |= cell_flag::BOLD;
        } else if (p == 2) {
            m_cur_flags |= cell_flag::DIM;
        } else if (p == 3) {
            m_cur_flags |= cell_flag::ITALIC;
        } else if (p == 4) {
            m_cur_flags |= cell_flag::UNDERLINE;
        } else if (p == 7) {
            m_cur_flags |= cell_flag::INVERSE;
        } else if (p == 22) {
            m_cur_flags &= static_cast<std::uint8_t>(~(cell_flag::BOLD | cell_flag::DIM));
        } else if (p == 23) {
            m_cur_flags &= static_cast<std::uint8_t>(~cell_flag::ITALIC);
        } else if (p == 24) {
            m_cur_flags &= static_cast<std::uint8_t>(~cell_flag::UNDERLINE);
        } else if (p == 27) {
            m_cur_flags &= static_cast<std::uint8_t>(~cell_flag::INVERSE);
        } else if (p >= 30 && p <= 37) {
            m_cur_fg = TermColor::Indexed(static_cast<std::uint8_t>(p - 30));
        } else if (p == 39) {
            m_cur_fg = TermColor::DefaultFg();
        } else if (p >= 40 && p <= 47) {
            m_cur_bg = TermColor::Indexed(static_cast<std::uint8_t>(p - 40));
        } else if (p == 49) {
            m_cur_bg = TermColor::DefaultBg();
        } else if (p >= 90 && p <= 97) {
            m_cur_fg = TermColor::Indexed(static_cast<std::uint8_t>(p - 90 + 8));
        } else if (p >= 100 && p <= 107) {
            m_cur_bg = TermColor::Indexed(static_cast<std::uint8_t>(p - 100 + 8));
        } else if ((p == 38 || p == 48) && i + 1U < params.size()) {
            const bool is_fg = (p == 38);
            const int mode = params[i + 1U];
            if (mode == 5 && i + 2U < params.size()) {
                const auto idx = static_cast<std::uint8_t>(std::clamp(params[i + 2U], 0, 255));
                if (is_fg) {
                    m_cur_fg = TermColor::Indexed(idx);
                } else {
                    m_cur_bg = TermColor::Indexed(idx);
                }
                i += 2U;
            } else if (mode == 2 && i + 4U < params.size()) {
                const auto r = static_cast<std::uint8_t>(std::clamp(params[i + 2U], 0, 255));
                const auto g = static_cast<std::uint8_t>(std::clamp(params[i + 3U], 0, 255));
                const auto b = static_cast<std::uint8_t>(std::clamp(params[i + 4U], 0, 255));
                if (is_fg) {
                    m_cur_fg = TermColor::Rgb(r, g, b);
                } else {
                    m_cur_bg = TermColor::Rgb(r, g, b);
                }
                i += 4U;
            }
        }
    }
}

void TerminalScreen::HandleOsc() {
    const auto sep = m_osc_buf.find(';');
    if (sep == std::string::npos) {
        return;
    }
    const std::string_view code(m_osc_buf.data(), sep);
    const std::string_view payload(m_osc_buf.data() + sep + 1U, m_osc_buf.size() - sep - 1U);
    if (code == "0" || code == "2") {
        m_title = std::string(payload);
    } else if (code == "7") {
        // Parse OSC 7 "file://hostname/path"
        constexpr std::string_view kPrefix = "file://";
        if (payload.starts_with(kPrefix)) {
            const auto slash = payload.find('/', kPrefix.size());
            if (slash != std::string_view::npos) {
                m_cwd = std::string(payload.substr(slash));
            }
        }
    }
}

}  // namespace uyawa::terminal
