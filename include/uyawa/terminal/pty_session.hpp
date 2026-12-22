// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/terminal/pty_session.hpp
// Purpose:     Cross-platform OS Pseudo-Terminal (POSIX openpty / Win32 ConPTY)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace uyawa::terminal {

enum class PtyError : std::uint8_t {
    OPEN_PTY_FAILED,
    SPAWN_FAILED,
    WRITE_FAILED,
    RESIZE_FAILED,
    NOT_RUNNING
};

struct PtySpawnOptions {
    std::string m_shell_path;  // Empty -> auto-detect $SHELL / powershell.exe
    std::vector<std::string> m_args;
    std::filesystem::path m_working_dir;
    std::uint16_t m_cols{80};
    std::uint16_t m_rows{24};
};

using PtyOutputCallback = std::function<void(std::string_view)>;
using PtyExitCallback = std::function<void(int exit_code)>;

/// @brief Non-blocking cross-platform pseudo-terminal owning a background std::jthread reader.
///
/// Linux/POSIX: Uses openpty() + fork() + setsid() + TIOCSCTTY + poll() reader loop.
/// Windows:     Uses native ConPTY (CreatePseudoConsole) + pipe reader loop.
class PtySession {
   public:
    PtySession() = default;
    ~PtySession();

    PtySession(const PtySession &) = delete;
    PtySession &operator=(const PtySession &) = delete;
    PtySession(PtySession &&) = delete;
    PtySession &operator=(PtySession &&) = delete;

    [[nodiscard]] auto Start(const PtySpawnOptions &options, PtyOutputCallback on_output,
                             PtyExitCallback on_exit = {}) -> std::expected<void, PtyError>;

    void Stop();

    [[nodiscard]] auto Write(std::string_view bytes) -> std::expected<void, PtyError>;
    [[nodiscard]] auto Resize(std::uint16_t cols, std::uint16_t rows)
        -> std::expected<void, PtyError>;

    [[nodiscard]] bool IsAlive() const noexcept { return m_alive.load(); }
    [[nodiscard]] std::string ShellDisplayName() const { return m_shell_name; }

    [[nodiscard]] static std::string DetectDefaultShell();

   private:
    void ReaderLoop(std::stop_token stop);

    PtyOutputCallback m_on_output;
    PtyExitCallback m_on_exit;
    std::string m_shell_name;
    std::atomic<bool> m_alive{false};
    std::jthread m_reader_thread;

#ifdef _WIN32
    void *m_hpc{nullptr};         // HPCON
    void *m_pipe_in_w{nullptr};   // HANDLE
    void *m_pipe_out_r{nullptr};  // HANDLE
    void *m_process{nullptr};     // HANDLE
    void *m_thread{nullptr};      // HANDLE
#else
    int m_master_fd{-1};
    int m_child_pid{-1};
#endif
};

}  // namespace uyawa::terminal
