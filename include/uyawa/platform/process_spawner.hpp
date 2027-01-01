// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/platform/process_spawner.hpp
// Purpose:     Cross-platform stdio child process spawner for LSP servers & CLI
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace uyawa::platform {

enum class ProcessError : std::uint8_t {
    SPAWN_FAILED,
    PIPE_FAILED,
    WRITE_FAILED,
    READ_EOF,
    READ_FAILED
};

struct ProcessConfig {
    std::string m_executable;
    std::vector<std::string> m_args;
    std::filesystem::path m_working_dir;
    bool m_suppress_stderr{false};
    bool m_capture_stderr{false};
};

/// @brief Owns a running child process with redirected stdin/stdout pipes (zero console flash).
class ChildProcess {
   public:
    ChildProcess();
    ~ChildProcess();

    ChildProcess(const ChildProcess &) = delete;
    ChildProcess &operator=(const ChildProcess &) = delete;
    ChildProcess(ChildProcess &&) noexcept;
    ChildProcess &operator=(ChildProcess &&) noexcept;

    [[nodiscard]] static auto Spawn(const ProcessConfig &config)
        -> std::expected<ChildProcess, ProcessError>;

    [[nodiscard]] auto WriteStdin(std::string_view bytes) -> std::expected<void, ProcessError>;
    [[nodiscard]] auto ReadStdout(std::span<char> buffer)
        -> std::expected<std::size_t, ProcessError>;
    [[nodiscard]] auto ReadStderr(std::span<char> buffer)
        -> std::expected<std::size_t, ProcessError>;

    void CloseStdin() noexcept;
    void Terminate() noexcept;
    [[nodiscard]] bool IsRunning() const noexcept;
    [[nodiscard]] std::uint64_t ProcessId() const noexcept;

   private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace uyawa::platform
