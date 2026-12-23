// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/i18n_service.cpp
// Purpose:     GNU Gettext .po Internationalization service implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/i18n_service.hpp"

#include <array>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace uyawa::services {

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::string parse_po_quoted(std::string_view line) {
    const auto first = line.find('"');
    const auto last = line.rfind('"');
    if (first == std::string_view::npos || last == std::string_view::npos || last <= first) {
        return {};
    }
    std::string out;
    out.reserve(last - first);
    for (std::size_t i = first + 1U; i < last; ++i) {
        if (line[i] == '\\' && i + 1U < last) {
            ++i;
            switch (line[i]) {
                case 'n':
                    out.push_back('\n');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                default:
                    out.push_back(line[i]);
                    break;
            }
        } else {
            out.push_back(line[i]);
        }
    }
    return out;
}

[[nodiscard]] fs::path current_executable_dir() {
#ifdef _WIN32
    std::array<wchar_t, 4096> buf{};
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len > 0 && len < buf.size()) {
        return fs::path(std::wstring(buf.data(), len)).parent_path();
    }
#else
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !exe.empty()) {
        return exe.parent_path();
    }
#endif
    return {};
}

[[nodiscard]] fs::path locate_po_dir() {
    std::error_code ec;
    const fs::path exe_dir = current_executable_dir();
    const fs::path cwd = fs::current_path(ec);
    const std::array<fs::path, 8> candidates{{
        exe_dir / "po",
        exe_dir.parent_path() / "po",
        exe_dir.parent_path() / "share" / "uyawa" / "po",
        cwd / "po",
        cwd.parent_path() / "po",
        cwd.parent_path().parent_path() / "po",
        fs::path("/usr/share/uyawa/po"),
        fs::path("/usr/local/share/uyawa/po"),
    }};
    for (const auto &d : candidates) {
        ec.clear();
        if (!d.empty() && fs::is_directory(d, ec) && !ec) {
            return d;
        }
    }
    return {};
}

}  // namespace

I18nService &I18nService::Global() {
    static I18nService s_instance;
    return s_instance;
}

bool I18nService::LoadPoFile(const fs::path &po_path) {
    std::ifstream ifs(po_path);
    if (!ifs.is_open()) {
        return false;
    }

    m_catalog.clear();
    std::string cur_id;
    std::string cur_str;
    enum class State { NONE, IN_ID, IN_STR };
    State state = State::NONE;

    const auto flush_entry = [&]() {
        if (!cur_id.empty() && !cur_str.empty()) {
            m_catalog[cur_id] = cur_str;
        }
        cur_id.clear();
        cur_str.clear();
    };

    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::size_t p = 0U;
        while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) {
            ++p;
        }
        const std::string_view trimmed = std::string_view(line).substr(p);
        if (trimmed.empty() || trimmed.front() == '#') {
            continue;
        }
        if (trimmed.starts_with("msgid ")) {
            flush_entry();
            cur_id = parse_po_quoted(trimmed.substr(6U));
            state = State::IN_ID;
        } else if (trimmed.starts_with("msgstr ")) {
            cur_str = parse_po_quoted(trimmed.substr(7U));
            state = State::IN_STR;
        } else if (trimmed.front() == '"') {
            if (state == State::IN_ID) {
                cur_id += parse_po_quoted(trimmed);
            } else if (state == State::IN_STR) {
                cur_str += parse_po_quoted(trimmed);
            }
        }
    }
    flush_entry();
    return true;
}

bool I18nService::SetLanguage(std::string_view lang_code, const fs::path &po_dir_override) {
    m_lang_code = lang_code.empty() ? "en" : std::string(lang_code);
    m_catalog.clear();
    if (m_lang_code == "en") {
        return true;
    }
    const fs::path po_dir = po_dir_override.empty() ? locate_po_dir() : po_dir_override;
    if (po_dir.empty()) {
        return false;
    }
    return LoadPoFile(po_dir / (m_lang_code + ".po"));
}

std::string I18nService::Translate(std::string_view msgid) const {
    if (m_catalog.empty() || msgid.empty()) {
        return std::string(msgid);
    }
    if (const auto it = m_catalog.find(std::string(msgid)); it != m_catalog.end()) {
        return it->second;
    }
    return std::string(msgid);
}

}  // namespace uyawa::services
