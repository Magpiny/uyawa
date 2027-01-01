// /////////////////////////////////////////////////////////////////////////////
// Name:        src/platform/process_spawner.cpp
// Purpose:     Cross-platform POSIX & Win32 stdio child process implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/platform/process_spawner.hpp"

#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#endif

namespace uyawa::platform {

#ifdef _WIN32
struct ChildProcess::Impl {
    HANDLE m_process{nullptr};
    HANDLE m_stdin_write{nullptr};
    HANDLE m_stdout_read{nullptr};
    HANDLE m_stderr_read{nullptr};
    std::uint64_t m_pid{0U};

    ~Impl() { Terminate(); }

    void CloseStdin() noexcept {
        if (m_stdin_write != nullptr) {
            CloseHandle(m_stdin_write);
            m_stdin_write = nullptr;
        }
    }

    void Terminate() noexcept {
        CloseStdin();
        if (m_stdout_read != nullptr) {
            CloseHandle(m_stdout_read);
            m_stdout_read = nullptr;
        }
        if (m_stderr_read != nullptr) {
            CloseHandle(m_stderr_read);
            m_stderr_read = nullptr;
        }
        if (m_process != nullptr) {
            if (WaitForSingleObject(m_process, 50) == WAIT_TIMEOUT) {
                TerminateProcess(m_process, 1U);
                WaitForSingleObject(m_process, 200);
            }
            CloseHandle(m_process);
            m_process = nullptr;
        }
        m_pid = 0U;
    }
};

namespace {
[[nodiscard]] std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) {
        return {};
    }
    const int needed =
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}
}  // namespace

auto ChildProcess::Spawn(const ProcessConfig &config) -> std::expected<ChildProcess, ProcessError> {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdin_r = nullptr, stdin_w = nullptr;
    HANDLE stdout_r = nullptr, stdout_w = nullptr;
    HANDLE stderr_r = nullptr, stderr_w = nullptr;
    if (!CreatePipe(&stdin_r, &stdin_w, &sa, 0) || !CreatePipe(&stdout_r, &stdout_w, &sa, 0) ||
        (config.m_capture_stderr && !CreatePipe(&stderr_r, &stderr_w, &sa, 0))) {
        if (stdin_r)
            CloseHandle(stdin_r);
        if (stdin_w)
            CloseHandle(stdin_w);
        if (stdout_r)
            CloseHandle(stdout_r);
        if (stdout_w)
            CloseHandle(stdout_w);
        if (stderr_r)
            CloseHandle(stderr_r);
        if (stderr_w)
            CloseHandle(stderr_w);
        return std::unexpected(ProcessError::PIPE_FAILED);
    }

    SetHandleInformation(stdin_w, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdout_r, HANDLE_FLAG_INHERIT, 0);
    if (stderr_r != nullptr) {
        SetHandleInformation(stderr_r, HANDLE_FLAG_INHERIT, 0);
    }

    std::string cmdline = "\"" + config.m_executable + "\"";
    for (const auto &arg : config.m_args) {
        cmdline += " \"" + arg + "\"";
    }
    std::wstring wcmd = utf8_to_wide(cmdline);

    HANDLE nul_stderr = INVALID_HANDLE_VALUE;
    if (!config.m_capture_stderr && config.m_suppress_stderr) {
        nul_stderr = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = stdin_r;
    si.hStdOutput = stdout_w;
    if (stderr_w != nullptr) {
        si.hStdError = stderr_w;
    } else if (nul_stderr != INVALID_HANDLE_VALUE) {
        si.hStdError = nul_stderr;
    } else {
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    }

    PROCESS_INFORMATION pi{};
    const wchar_t *cwd_ptr = config.m_working_dir.empty() ? nullptr : config.m_working_dir.c_str();
    const BOOL ok = CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                   nullptr, cwd_ptr, &si, &pi);

    CloseHandle(stdin_r);
    CloseHandle(stdout_w);
    if (stderr_w != nullptr) {
        CloseHandle(stderr_w);
    }
    if (nul_stderr != INVALID_HANDLE_VALUE) {
        CloseHandle(nul_stderr);
    }

    if (!ok) {
        CloseHandle(stdin_w);
        CloseHandle(stdout_r);
        if (stderr_r != nullptr) {
            CloseHandle(stderr_r);
        }
        return std::unexpected(ProcessError::SPAWN_FAILED);
    }
    CloseHandle(pi.hThread);

    ChildProcess proc;
    proc.m_impl->m_process = pi.hProcess;
    proc.m_impl->m_stdin_write = stdin_w;
    proc.m_impl->m_stdout_read = stdout_r;
    proc.m_impl->m_stderr_read = stderr_r;
    proc.m_impl->m_pid = static_cast<std::uint64_t>(pi.dwProcessId);
    return proc;
}

auto ChildProcess::WriteStdin(std::string_view bytes) -> std::expected<void, ProcessError> {
    if (m_impl->m_stdin_write == nullptr) {
        return std::unexpected(ProcessError::WRITE_FAILED);
    }
    std::size_t written = 0U;
    while (written < bytes.size()) {
        DWORD out_n = 0;
        if (!WriteFile(m_impl->m_stdin_write, bytes.data() + written,
                       static_cast<DWORD>(bytes.size() - written), &out_n, nullptr)) {
            return std::unexpected(ProcessError::WRITE_FAILED);
        }
        written += out_n;
    }
    return {};
}

auto ChildProcess::ReadStdout(std::span<char> buffer) -> std::expected<std::size_t, ProcessError> {
    if (m_impl->m_stdout_read == nullptr) {
        return std::unexpected(ProcessError::READ_EOF);
    }
    DWORD got = 0;
    if (!ReadFile(m_impl->m_stdout_read, buffer.data(), static_cast<DWORD>(buffer.size()), &got,
                  nullptr)) {
        const DWORD err = GetLastError();
        if (err == ERROR_BROKEN_PIPE) {
            return std::unexpected(ProcessError::READ_EOF);
        }
        return std::unexpected(ProcessError::READ_FAILED);
    }
    if (got == 0) {
        return std::unexpected(ProcessError::READ_EOF);
    }
    return static_cast<std::size_t>(got);
}

auto ChildProcess::ReadStderr(std::span<char> buffer) -> std::expected<std::size_t, ProcessError> {
    if (m_impl->m_stderr_read == nullptr) {
        return std::unexpected(ProcessError::READ_EOF);
    }
    DWORD got = 0;
    if (!ReadFile(m_impl->m_stderr_read, buffer.data(), static_cast<DWORD>(buffer.size()), &got,
                  nullptr)) {
        const DWORD err = GetLastError();
        if (err == ERROR_BROKEN_PIPE) {
            return std::unexpected(ProcessError::READ_EOF);
        }
        return std::unexpected(ProcessError::READ_FAILED);
    }
    if (got == 0) {
        return std::unexpected(ProcessError::READ_EOF);
    }
    return static_cast<std::size_t>(got);
}

bool ChildProcess::IsRunning() const noexcept {
    if (m_impl == nullptr || m_impl->m_process == nullptr) {
        return false;
    }
    return WaitForSingleObject(m_impl->m_process, 0) == WAIT_TIMEOUT;
}

std::uint64_t ChildProcess::ProcessId() const noexcept {
    return (m_impl != nullptr) ? m_impl->m_pid : 0U;
}

#else
struct ChildProcess::Impl {
    pid_t m_pid{-1};
    int m_stdin_fd{-1};
    int m_stdout_fd{-1};
    int m_stderr_fd{-1};

    ~Impl() { Terminate(); }

    void CloseStdin() noexcept {
        if (m_stdin_fd >= 0) {
            ::close(m_stdin_fd);
            m_stdin_fd = -1;
        }
    }

    void Terminate() noexcept {
        CloseStdin();
        if (m_stdout_fd >= 0) {
            ::close(m_stdout_fd);
            m_stdout_fd = -1;
        }
        if (m_stderr_fd >= 0) {
            ::close(m_stderr_fd);
            m_stderr_fd = -1;
        }
        if (m_pid > 0) {
            int status = 0;
            if (::waitpid(m_pid, &status, WNOHANG) == 0) {
                ::kill(m_pid, SIGTERM);
                ::waitpid(m_pid, &status, 0);
            }
            m_pid = -1;
        }
    }
};

auto ChildProcess::Spawn(const ProcessConfig &config) -> std::expected<ChildProcess, ProcessError> {
    int stdin_pipe[2]{-1, -1};
    int stdout_pipe[2]{-1, -1};
    int stderr_pipe[2]{-1, -1};
    if (::pipe(stdin_pipe) != 0 || ::pipe(stdout_pipe) != 0 ||
        (config.m_capture_stderr && ::pipe(stderr_pipe) != 0)) {
        if (stdin_pipe[0] >= 0)
            ::close(stdin_pipe[0]);
        if (stdin_pipe[1] >= 0)
            ::close(stdin_pipe[1]);
        if (stdout_pipe[0] >= 0)
            ::close(stdout_pipe[0]);
        if (stdout_pipe[1] >= 0)
            ::close(stdout_pipe[1]);
        if (stderr_pipe[0] >= 0)
            ::close(stderr_pipe[0]);
        if (stderr_pipe[1] >= 0)
            ::close(stderr_pipe[1]);
        return std::unexpected(ProcessError::PIPE_FAILED);
    }

    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(stdin_pipe[0]);
        ::close(stdin_pipe[1]);
        ::close(stdout_pipe[0]);
        ::close(stdout_pipe[1]);
        if (stderr_pipe[0] >= 0)
            ::close(stderr_pipe[0]);
        if (stderr_pipe[1] >= 0)
            ::close(stderr_pipe[1]);
        return std::unexpected(ProcessError::SPAWN_FAILED);
    }

    if (pid == 0) {
        // Child process: wire stdin/stdout/stderr and exec.
        ::dup2(stdin_pipe[0], STDIN_FILENO);
        ::dup2(stdout_pipe[1], STDOUT_FILENO);
        if (stderr_pipe[1] >= 0) {
            ::dup2(stderr_pipe[1], STDERR_FILENO);
        }
        ::close(stdin_pipe[0]);
        ::close(stdin_pipe[1]);
        ::close(stdout_pipe[0]);
        ::close(stdout_pipe[1]);
        if (stderr_pipe[0] >= 0)
            ::close(stderr_pipe[0]);
        if (stderr_pipe[1] >= 0)
            ::close(stderr_pipe[1]);

        if (!config.m_capture_stderr && config.m_suppress_stderr) {
            const int devnull = ::open("/dev/null", O_WRONLY);
            if (devnull >= 0) {
                ::dup2(devnull, STDERR_FILENO);
                ::close(devnull);
            }
        }

        if (!config.m_working_dir.empty()) {
            if (::chdir(config.m_working_dir.c_str()) != 0) {
                ::_exit(126);
            }
        }

        std::vector<char *> argv;
        argv.reserve(config.m_args.size() + 2U);
        argv.push_back(const_cast<char *>(config.m_executable.c_str()));
        for (const auto &arg : config.m_args) {
            argv.push_back(const_cast<char *>(arg.c_str()));
        }
        argv.push_back(nullptr);

        ::execvp(config.m_executable.c_str(), argv.data());
        ::_exit(127);
    }

    // Parent process
    ::close(stdin_pipe[0]);
    ::close(stdout_pipe[1]);
    if (stderr_pipe[1] >= 0) {
        ::close(stderr_pipe[1]);
        ::fcntl(stderr_pipe[0], F_SETFD, FD_CLOEXEC);
    }
    ::fcntl(stdin_pipe[1], F_SETFD, FD_CLOEXEC);
    ::fcntl(stdout_pipe[0], F_SETFD, FD_CLOEXEC);

    ChildProcess proc;
    proc.m_impl->m_pid = pid;
    proc.m_impl->m_stdin_fd = stdin_pipe[1];
    proc.m_impl->m_stdout_fd = stdout_pipe[0];
    proc.m_impl->m_stderr_fd = stderr_pipe[0];
    return proc;
}

auto ChildProcess::WriteStdin(std::string_view bytes) -> std::expected<void, ProcessError> {
    if (m_impl->m_stdin_fd < 0) {
        return std::unexpected(ProcessError::WRITE_FAILED);
    }
    std::size_t written = 0U;
    while (written < bytes.size()) {
        const ssize_t n =
            ::write(m_impl->m_stdin_fd, bytes.data() + written, bytes.size() - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return std::unexpected(ProcessError::WRITE_FAILED);
        }
        written += static_cast<std::size_t>(n);
    }
    return {};
}

auto ChildProcess::ReadStdout(std::span<char> buffer) -> std::expected<std::size_t, ProcessError> {
    if (m_impl->m_stdout_fd < 0) {
        return std::unexpected(ProcessError::READ_EOF);
    }
    while (true) {
        const ssize_t n = ::read(m_impl->m_stdout_fd, buffer.data(), buffer.size());
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return std::unexpected(ProcessError::READ_FAILED);
        }
        if (n == 0) {
            return std::unexpected(ProcessError::READ_EOF);
        }
        return static_cast<std::size_t>(n);
    }
}

auto ChildProcess::ReadStderr(std::span<char> buffer) -> std::expected<std::size_t, ProcessError> {
    if (m_impl->m_stderr_fd < 0) {
        return std::unexpected(ProcessError::READ_EOF);
    }
    while (true) {
        const ssize_t n = ::read(m_impl->m_stderr_fd, buffer.data(), buffer.size());
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return std::unexpected(ProcessError::READ_FAILED);
        }
        if (n == 0) {
            return std::unexpected(ProcessError::READ_EOF);
        }
        return static_cast<std::size_t>(n);
    }
}

bool ChildProcess::IsRunning() const noexcept {
    if (m_impl == nullptr || m_impl->m_pid <= 0) {
        return false;
    }
    int status = 0;
    return ::waitpid(m_impl->m_pid, &status, WNOHANG) == 0;
}

std::uint64_t ChildProcess::ProcessId() const noexcept {
    return (m_impl != nullptr && m_impl->m_pid > 0) ? static_cast<std::uint64_t>(m_impl->m_pid)
                                                    : 0U;
}
#endif

ChildProcess::ChildProcess() : m_impl(std::make_unique<Impl>()) {}
ChildProcess::~ChildProcess() = default;
ChildProcess::ChildProcess(ChildProcess &&) noexcept = default;
ChildProcess &ChildProcess::operator=(ChildProcess &&) noexcept = default;

void ChildProcess::CloseStdin() noexcept {
    if (m_impl != nullptr) {
        m_impl->CloseStdin();
    }
}

void ChildProcess::Terminate() noexcept {
    if (m_impl != nullptr) {
        m_impl->Terminate();
    }
}

}  // namespace uyawa::platform
