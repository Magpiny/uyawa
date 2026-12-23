// /////////////////////////////////////////////////////////////////////////////
// Name:        src/terminal/pty_session.cpp
// Purpose:     Cross-platform OS Pseudo-Terminal (POSIX openpty / Win32 ConPTY)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/terminal/pty_session.hpp"

#include <array>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace uyawa::terminal {

PtySession::~PtySession() {
    Stop();
}

std::string PtySession::DetectDefaultShell() {
#ifdef _WIN32
    return "powershell.exe";
#else
    if (const char *env_shell = std::getenv("SHELL");
        env_shell != nullptr && env_shell[0] != '\0') {
        return std::string(env_shell);
    }
    return "/bin/bash";
#endif
}

auto PtySession::Start(const PtySpawnOptions &options, PtyOutputCallback on_output,
                       PtyExitCallback on_exit) -> std::expected<void, PtyError> {
    Stop();

    m_on_output = std::move(on_output);
    m_on_exit = std::move(on_exit);

    const std::string shell =
        options.m_shell_path.empty() ? DetectDefaultShell() : options.m_shell_path;
    m_shell_name = std::filesystem::path(shell).filename().string();

#ifdef _WIN32
    HANDLE in_r = INVALID_HANDLE_VALUE;
    HANDLE in_w = INVALID_HANDLE_VALUE;
    HANDLE out_r = INVALID_HANDLE_VALUE;
    HANDLE out_w = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&in_r, &in_w, nullptr, 0) || !CreatePipe(&out_r, &out_w, nullptr, 0)) {
        return std::unexpected(PtyError::OPEN_PTY_FAILED);
    }

    COORD size{};
    size.X = static_cast<SHORT>(options.m_cols > 0U ? options.m_cols : 80U);
    size.Y = static_cast<SHORT>(options.m_rows > 0U ? options.m_rows : 24U);

    HPCON hpc = nullptr;
    if (FAILED(CreatePseudoConsole(size, in_r, out_w, 0, &hpc))) {
        CloseHandle(in_r);
        CloseHandle(in_w);
        CloseHandle(out_r);
        CloseHandle(out_w);
        return std::unexpected(PtyError::OPEN_PTY_FAILED);
    }

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(STARTUPINFOEXW);
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<std::uint8_t> attr_buf(attr_size);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
    if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &attr_size) ||
        !UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, hpc,
                                   sizeof(hpc), nullptr, nullptr)) {
        ClosePseudoConsole(hpc);
        CloseHandle(in_r);
        CloseHandle(in_w);
        CloseHandle(out_r);
        CloseHandle(out_w);
        return std::unexpected(PtyError::SPAWN_FAILED);
    }

    std::wstring cmd(shell.begin(), shell.end());
    for (const auto &arg : options.m_args) {
        cmd.push_back(L' ');
        cmd.append(arg.begin(), arg.end());
    }
    std::vector<wchar_t> cmd_mut(cmd.begin(), cmd.end());
    cmd_mut.push_back(L'\0');

    const std::wstring cwd = options.m_working_dir.wstring();
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, cmd_mut.data(), nullptr, nullptr, FALSE,
                                   EXTENDED_STARTUPINFO_PRESENT, nullptr,
                                   cwd.empty() ? nullptr : cwd.c_str(), &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList(si.lpAttributeList);
    CloseHandle(in_r);
    CloseHandle(out_w);

    if (!ok) {
        ClosePseudoConsole(hpc);
        CloseHandle(in_w);
        CloseHandle(out_r);
        return std::unexpected(PtyError::SPAWN_FAILED);
    }

    m_hpc = hpc;
    m_pipe_in_w = in_w;
    m_pipe_out_r = out_r;
    m_process = pi.hProcess;
    m_thread = pi.hThread;
    m_alive.store(true);
    m_reader_thread = std::jthread([this](std::stop_token st) { ReaderLoop(st); });
    return {};
#else
    struct winsize ws{};
    ws.ws_col = options.m_cols > 0U ? options.m_cols : 80U;
    ws.ws_row = options.m_rows > 0U ? options.m_rows : 24U;

    int master_fd = -1;
    int slave_fd = -1;
    if (openpty(&master_fd, &slave_fd, nullptr, nullptr, &ws) != 0) {
        return std::unexpected(PtyError::OPEN_PTY_FAILED);
    }

    const pid_t pid = fork();
    if (pid < 0) {
        close(master_fd);
        close(slave_fd);
        return std::unexpected(PtyError::SPAWN_FAILED);
    }

    if (pid == 0) {
        // Child process: detach into new session & attach slave PTY as controlling terminal.
        close(master_fd);
        (void)setsid();
        (void)ioctl(slave_fd, TIOCSCTTY, 0);

        dup2(slave_fd, STDIN_FILENO);
        dup2(slave_fd, STDOUT_FILENO);
        dup2(slave_fd, STDERR_FILENO);
        if (slave_fd > STDERR_FILENO) {
            close(slave_fd);
        }

        if (!options.m_working_dir.empty()) {
            if (chdir(options.m_working_dir.c_str()) != 0) {
                // Fall back to inherited cwd if target directory vanished.
            }
        }

        setenv("TERM", "xterm-256color", 1);
        setenv("COLORTERM", "truecolor", 1);
        setenv("UYAWA_TERMINAL", "1", 1);

        std::vector<std::string> argv_storage;
        argv_storage.push_back(shell);
        for (const auto &a : options.m_args) {
            argv_storage.push_back(a);
        }
        std::vector<char *> argv_ptrs;
        argv_ptrs.reserve(argv_storage.size() + 1U);
        for (auto &s : argv_storage) {
            argv_ptrs.push_back(s.data());
        }
        argv_ptrs.push_back(nullptr);

        execvp(shell.c_str(), argv_ptrs.data());
        _exit(127);
    }

    close(slave_fd);

    const int flags = fcntl(master_fd, F_GETFL, 0);
    if (flags >= 0) {
        (void)fcntl(master_fd, F_SETFL, flags | O_NONBLOCK);
    }
    (void)fcntl(master_fd, F_SETFD, FD_CLOEXEC);

    m_master_fd = master_fd;
    m_child_pid = static_cast<int>(pid);
    m_alive.store(true);
    m_reader_thread = std::jthread([this](std::stop_token st) { ReaderLoop(st); });
    return {};
#endif
}

void PtySession::Stop() {
    m_alive.store(false);
    if (m_reader_thread.joinable()) {
        m_reader_thread.request_stop();
    }

#ifdef _WIN32
    if (m_hpc != nullptr) {
        ClosePseudoConsole(static_cast<HPCON>(m_hpc));
        m_hpc = nullptr;
    }
    if (m_pipe_in_w != nullptr) {
        CloseHandle(static_cast<HANDLE>(m_pipe_in_w));
        m_pipe_in_w = nullptr;
    }
    if (m_pipe_out_r != nullptr) {
        CloseHandle(static_cast<HANDLE>(m_pipe_out_r));
        m_pipe_out_r = nullptr;
    }
    if (m_reader_thread.joinable()) {
        m_reader_thread.join();
    }
    if (m_process != nullptr) {
        TerminateProcess(static_cast<HANDLE>(m_process), 0);
        WaitForSingleObject(static_cast<HANDLE>(m_process), 500);
        CloseHandle(static_cast<HANDLE>(m_process));
        m_process = nullptr;
    }
    if (m_thread != nullptr) {
        CloseHandle(static_cast<HANDLE>(m_thread));
        m_thread = nullptr;
    }
#else
    if (m_child_pid > 0) {
        (void)kill(static_cast<pid_t>(m_child_pid), SIGHUP);
    }
    if (m_reader_thread.joinable()) {
        m_reader_thread.join();
    }
    if (m_master_fd >= 0) {
        close(m_master_fd);
        m_master_fd = -1;
    }
    if (m_child_pid > 0) {
        int status = 0;
        if (waitpid(static_cast<pid_t>(m_child_pid), &status, WNOHANG) == 0) {
            (void)kill(static_cast<pid_t>(m_child_pid), SIGKILL);
            (void)waitpid(static_cast<pid_t>(m_child_pid), &status, 0);
        }
        m_child_pid = -1;
    }
#endif
}

auto PtySession::Write(std::string_view bytes) -> std::expected<void, PtyError> {
    if (!m_alive.load()) {
        return std::unexpected(PtyError::NOT_RUNNING);
    }
    if (bytes.empty()) {
        return {};
    }

#ifdef _WIN32
    if (m_pipe_in_w == nullptr) {
        return std::unexpected(PtyError::NOT_RUNNING);
    }
    DWORD written = 0;
    if (!WriteFile(static_cast<HANDLE>(m_pipe_in_w), bytes.data(), static_cast<DWORD>(bytes.size()),
                   &written, nullptr)) {
        return std::unexpected(PtyError::WRITE_FAILED);
    }
    return {};
#else
    if (m_master_fd < 0) {
        return std::unexpected(PtyError::NOT_RUNNING);
    }
    std::size_t total = 0U;
    while (total < bytes.size()) {
        const ssize_t n = write(m_master_fd, bytes.data() + total, bytes.size() - total);
        if (n > 0) {
            total += static_cast<std::size_t>(n);
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd{};
            pfd.fd = m_master_fd;
            pfd.events = POLLOUT;
            if (poll(&pfd, 1, 50) <= 0) {
                return std::unexpected(PtyError::WRITE_FAILED);
            }
        } else {
            return std::unexpected(PtyError::WRITE_FAILED);
        }
    }
    return {};
#endif
}

auto PtySession::Resize(std::uint16_t cols, std::uint16_t rows) -> std::expected<void, PtyError> {
    if (!m_alive.load() || cols == 0U || rows == 0U) {
        return std::unexpected(PtyError::NOT_RUNNING);
    }

#ifdef _WIN32
    if (m_hpc == nullptr) {
        return std::unexpected(PtyError::NOT_RUNNING);
    }
    COORD sz{};
    sz.X = static_cast<SHORT>(cols);
    sz.Y = static_cast<SHORT>(rows);
    if (FAILED(ResizePseudoConsole(static_cast<HPCON>(m_hpc), sz))) {
        return std::unexpected(PtyError::RESIZE_FAILED);
    }
    return {};
#else
    if (m_master_fd < 0) {
        return std::unexpected(PtyError::NOT_RUNNING);
    }
    struct winsize ws{};
    ws.ws_col = cols;
    ws.ws_row = rows;
    if (ioctl(m_master_fd, TIOCSWINSZ, &ws) != 0) {
        return std::unexpected(PtyError::RESIZE_FAILED);
    }
    return {};
#endif
}

void PtySession::ReaderLoop(std::stop_token stop) {
    std::array<char, 8192> buf{};
    int exit_code = 0;

#ifdef _WIN32
    while (!stop.stop_requested() && m_pipe_out_r != nullptr) {
        DWORD avail = 0;
        if (!PeekNamedPipe(static_cast<HANDLE>(m_pipe_out_r), nullptr, 0, nullptr, &avail,
                           nullptr)) {
            break;
        }
        if (avail > 0) {
            DWORD bytes_read = 0;
            const DWORD to_read = std::min<DWORD>(avail, static_cast<DWORD>(buf.size()));
            const BOOL ok = ReadFile(static_cast<HANDLE>(m_pipe_out_r), buf.data(), to_read,
                                     &bytes_read, nullptr);
            if (!ok || bytes_read == 0) {
                break;
            }
            if (m_on_output) {
                m_on_output(std::string_view(buf.data(), bytes_read));
            }
            continue;
        }

        // No bytes ready: check whether the child shell (e.g. PowerShell after `exit`)
        // has terminated. ConPTY keeps the output pipe open until ClosePseudoConsole(),
        // so polling the process handle prevents ReadFile from hanging forever on exit.
        if (m_process != nullptr &&
            WaitForSingleObject(static_cast<HANDLE>(m_process), 15) == WAIT_OBJECT_0) {
            // Drain any final bytes emitted right before process exit.
            while (PeekNamedPipe(static_cast<HANDLE>(m_pipe_out_r), nullptr, 0, nullptr, &avail,
                                 nullptr) &&
                   avail > 0) {
                DWORD bytes_read = 0;
                const DWORD to_read = std::min<DWORD>(avail, static_cast<DWORD>(buf.size()));
                if (!ReadFile(static_cast<HANDLE>(m_pipe_out_r), buf.data(), to_read, &bytes_read,
                              nullptr) ||
                    bytes_read == 0) {
                    break;
                }
                if (m_on_output) {
                    m_on_output(std::string_view(buf.data(), bytes_read));
                }
            }
            break;
        }
    }
    if (m_process != nullptr) {
        DWORD code = 0;
        if (GetExitCodeProcess(static_cast<HANDLE>(m_process), &code)) {
            exit_code = static_cast<int>(code);
        }
    }
#else
    while (!stop.stop_requested() && m_master_fd >= 0) {
        struct pollfd pfd{};
        pfd.fd = m_master_fd;
        pfd.events = POLLIN;

        const int ready = poll(&pfd, 1, 10);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (ready == 0) {
            continue;
        }
        if ((pfd.revents & POLLIN) != 0) {
            const ssize_t n = read(m_master_fd, buf.data(), buf.size());
            if (n > 0) {
                if (m_on_output) {
                    m_on_output(std::string_view(buf.data(), static_cast<std::size_t>(n)));
                }
            } else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
                break;
            }
        }
        if ((pfd.revents & (POLLHUP | POLLERR)) != 0) {
            // Drain any remaining bytes before exiting.
            while (true) {
                const ssize_t n = read(m_master_fd, buf.data(), buf.size());
                if (n > 0 && m_on_output) {
                    m_on_output(std::string_view(buf.data(), static_cast<std::size_t>(n)));
                } else {
                    break;
                }
            }
            break;
        }
    }

    if (m_child_pid > 0) {
        int status = 0;
        if (waitpid(static_cast<pid_t>(m_child_pid), &status, WNOHANG) > 0) {
            if (WIFEXITED(status)) {
                exit_code = WEXITSTATUS(status);
            }
        }
    }
#endif

    m_alive.store(false);
    if (!stop.stop_requested() && m_on_exit) {
        m_on_exit(exit_code);
    }
}

}  // namespace uyawa::terminal
