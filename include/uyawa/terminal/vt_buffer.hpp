// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/terminal/vt_buffer.hpp
// Purpose:     C++23 VT100/ANSI/256color/TrueColor parser & scrollback screen
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/theme/tulivu_theme.hpp"

namespace uyawa::terminal {

enum class TermColorKind : std::uint8_t { DEFAULT_FG, DEFAULT_BG, INDEXED_256, TRUECOLOR_RGB };

struct TermColor {
    TermColorKind m_kind{TermColorKind::DEFAULT_FG};
    std::uint32_t m_value{0};  // Palette index (0-255) or 0xRRGGBB

    [[nodiscard]] static constexpr TermColor DefaultFg() noexcept {
        return {TermColorKind::DEFAULT_FG, 0U};
    }
    [[nodiscard]] static constexpr TermColor DefaultBg() noexcept {
        return {TermColorKind::DEFAULT_BG, 0U};
    }
    [[nodiscard]] static constexpr TermColor Indexed(std::uint8_t idx) noexcept {
        return {TermColorKind::INDEXED_256, idx};
    }
    [[nodiscard]] static constexpr TermColor Rgb(std::uint8_t r, std::uint8_t g,
                                                 std::uint8_t b) noexcept {
        return {TermColorKind::TRUECOLOR_RGB, (static_cast<std::uint32_t>(r) << 16U) |
                                                  (static_cast<std::uint32_t>(g) << 8U) |
                                                  static_cast<std::uint32_t>(b)};
    }
};

namespace cell_flag {
inline constexpr std::uint8_t BOLD = 1U << 0U;
inline constexpr std::uint8_t DIM = 1U << 1U;
inline constexpr std::uint8_t ITALIC = 1U << 2U;
inline constexpr std::uint8_t UNDERLINE = 1U << 3U;
inline constexpr std::uint8_t INVERSE = 1U << 4U;
}  // namespace cell_flag

struct TerminalCell {
    char32_t m_codepoint{U' '};
    TermColor m_fg{TermColor::DefaultFg()};
    TermColor m_bg{TermColor::DefaultBg()};
    std::uint8_t m_flags{0};
};

/// @brief Resolves a TerminalCell color against the active Tulivu theme & 256-color cube.
[[nodiscard]] std::uint32_t resolve_term_color_rgb(
    TermColor color, const uyawa::theme::ThemeVariant &theme) noexcept;

struct TerminalRenderSnapshot {
    std::uint16_t m_cols{80};
    std::uint16_t m_rows{24};
    std::uint16_t m_cursor_col{0};
    std::uint16_t m_cursor_row{0};
    bool m_cursor_visible{true};
    bool m_in_alt_screen{false};
    bool m_bracketed_paste{false};
    std::size_t m_scrollback_lines{0};
    std::string m_title;
    std::string m_cwd;
    std::vector<std::vector<TerminalCell>> m_visible_rows;
};

using TerminalReplyCallback = std::function<void(std::string_view)>;

/// @brief Thread-safe VT100/ANSI/xterm-256color/TrueColor terminal screen & scrollback buffer.
class TerminalScreen {
   public:
    TerminalScreen(std::uint16_t cols = 80U, std::uint16_t rows = 24U,
                   std::size_t max_scrollback = 5000U);
    ~TerminalScreen() = default;

    TerminalScreen(const TerminalScreen &) = delete;
    TerminalScreen &operator=(const TerminalScreen &) = delete;
    TerminalScreen(TerminalScreen &&) = delete;
    TerminalScreen &operator=(TerminalScreen &&) = delete;

    /// @brief Sets a callback invoked to send VT query replies (DA1/DA2/DSR/CPR) back to PTY.
    void SetReplyCallback(TerminalReplyCallback on_reply);

    /// @brief Feeds raw PTY output bytes through the UTF-8 + VT/CSI/OSC parser (thread-safe).
    void Feed(std::string_view bytes);

    /// @brief Resizes the active screen grid, preserving content cleanly.
    void Resize(std::uint16_t cols, std::uint16_t rows);

    /// @brief Clears both the active screen and scrollback history.
    void ClearAll();

    /// @brief Captures a thread-safe snapshot of `m_rows` visible lines at `scrollback_offset`.
    [[nodiscard]] TerminalRenderSnapshot Snapshot(std::size_t scrollback_offset = 0U) const;

    [[nodiscard]] bool BracketedPasteEnabled() const noexcept;
    [[nodiscard]] std::size_t ScrollbackCount() const noexcept;

   private:
    enum class ParserState : std::uint8_t { GROUND, ESCAPE, CSI, OSC, OSC_ESC };

    void ProcessByte(unsigned char ch);
    void EmitCodepoint(char32_t cp);
    void EmitReply(std::string_view reply);
    void HandleCsi(char final_ch);
    void HandleSgr(const std::vector<int> &params);
    void HandleOsc();
    void NewLine();
    void ReverseIndex();
    void ScrollUpRegion(std::uint16_t top, std::uint16_t bottom, std::uint16_t count);
    void ScrollDownRegion(std::uint16_t top, std::uint16_t bottom, std::uint16_t count);
    void ClearRow(std::vector<TerminalCell> &row) const;
    void EnterAltScreen();
    void LeaveAltScreen();
    [[nodiscard]] TerminalCell MakeBlankCell() const noexcept;

    mutable std::mutex m_mutex;
    std::uint16_t m_cols{80};
    std::uint16_t m_rows{24};
    std::size_t m_max_scrollback{5000};

    std::vector<std::vector<TerminalCell>> m_grid;
    std::deque<std::vector<TerminalCell>> m_scrollback;
    std::vector<std::vector<TerminalCell>> m_saved_main_grid;

    std::uint16_t m_cursor_col{0};
    std::uint16_t m_cursor_row{0};
    std::uint16_t m_saved_col{0};
    std::uint16_t m_saved_row{0};
    std::uint16_t m_alt_saved_col{0};
    std::uint16_t m_alt_saved_row{0};
    std::uint16_t m_scroll_top{0};
    std::uint16_t m_scroll_bottom{23};

    TermColor m_cur_fg{TermColor::DefaultFg()};
    TermColor m_cur_bg{TermColor::DefaultBg()};
    std::uint8_t m_cur_flags{0};

    bool m_cursor_visible{true};
    bool m_wrap_pending{false};
    bool m_in_alt_screen{false};
    bool m_bracketed_paste{false};

    ParserState m_state{ParserState::GROUND};
    std::string m_csi_buf;
    std::string m_osc_buf;

    // Streaming UTF-8 decoder state
    char32_t m_utf8_cp{0};
    std::uint8_t m_utf8_remaining{0};

    std::string m_title;
    std::string m_cwd;
    TerminalReplyCallback m_on_reply;
};

}  // namespace uyawa::terminal
