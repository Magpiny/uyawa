// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/lsp/i_intelligence_provider.hpp
// Purpose:     Unified intelligence & diagnostics contract merging Tree-sitter + LSP
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "uyawa/core/types.hpp"

namespace uyawa::lsp {

enum class DiagnosticSeverity : std::uint8_t { ERROR = 1, WARNING = 2, INFORMATION = 3, HINT = 4 };

enum class DiagnosticSource : std::uint8_t { TREE_SITTER, LSP };

struct UnifiedDiagnostic {
    uyawa::core::Utf16Point m_start;
    uyawa::core::Utf16Point m_end;
    DiagnosticSeverity m_severity{DiagnosticSeverity::ERROR};
    DiagnosticSource m_source{DiagnosticSource::LSP};
    std::string m_message;
    std::string m_code;
};

struct CompletionItem {
    std::string m_label;
    std::string m_detail;
    std::string m_insert_text;
    std::uint32_t m_kind{1};
};

struct HoverInfo {
    std::string m_markdown;
};

struct Location {
    std::string m_uri;
    uyawa::core::Utf16Point m_start;
    uyawa::core::Utf16Point m_end;
};

/// @brief Converts a local OS file path to an RFC 8089 `file://` URI for LSP 3.17.
[[nodiscard]] inline std::string file_path_to_uri(const std::filesystem::path &path) {
    std::string generic = path.generic_string();
    if (!generic.empty() && generic.front() != '/') {
        generic.insert(generic.begin(), '/');  // Windows drive letter: C:/... -> /C:/...
    }
    return "file://" + generic;
}

/// @brief Converts an RFC 8089 `file://` URI back to a local filesystem path.
[[nodiscard]] inline std::filesystem::path uri_to_file_path(std::string_view uri) {
    constexpr std::string_view kPrefix = "file://";
    if (!uri.starts_with(kPrefix)) {
        return std::filesystem::path(uri);
    }
    std::string_view rest = uri.substr(kPrefix.size());
    // Strip optional localhost authority.
    if (rest.starts_with("localhost/")) {
        rest.remove_prefix(9U);
    }
    std::string decoded;
    decoded.reserve(rest.size());
    auto hex_val = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return 10 + (c - 'a');
        }
        if (c >= 'A' && c <= 'F') {
            return 10 + (c - 'A');
        }
        return -1;
    };
    for (std::size_t i = 0U; i < rest.size(); ++i) {
        if (rest[i] == '%' && i + 2U < rest.size()) {
            const int hi = hex_val(rest[i + 1U]);
            const int lo = hex_val(rest[i + 2U]);
            if (hi >= 0 && lo >= 0) {
                decoded.push_back(static_cast<char>((hi << 4) | lo));
                i += 2U;
                continue;
            }
        }
        decoded.push_back(rest[i]);
    }
#ifdef _WIN32
    if (decoded.size() >= 3U && decoded[0] == '/' && decoded[2] == ':') {
        decoded.erase(decoded.begin());
    }
#endif
    return std::filesystem::path(decoded);
}

/// @brief Thread-safe store merging Tree-sitter and LSP diagnostics per document URI.
class DiagnosticsStore {
   public:
    DiagnosticsStore() = default;
    ~DiagnosticsStore() = default;

    void ReplaceForSource(const std::string &uri, DiagnosticSource source,
                          std::vector<UnifiedDiagnostic> diagnostics) {
        std::lock_guard lock(m_mutex);
        auto &bucket = m_by_uri[uri];
        if (source == DiagnosticSource::TREE_SITTER) {
            bucket.m_ts_diags = std::move(diagnostics);
        } else {
            bucket.m_lsp_diags = std::move(diagnostics);
        }
    }

    [[nodiscard]] std::vector<UnifiedDiagnostic> MergedForUri(const std::string &uri) const {
        std::lock_guard lock(m_mutex);
        const auto it = m_by_uri.find(uri);
        if (it == m_by_uri.end()) {
            return {};
        }
        std::vector<UnifiedDiagnostic> out;
        out.reserve(it->second.m_ts_diags.size() + it->second.m_lsp_diags.size());
        out.insert(out.end(), it->second.m_ts_diags.begin(), it->second.m_ts_diags.end());
        out.insert(out.end(), it->second.m_lsp_diags.begin(), it->second.m_lsp_diags.end());
        return out;
    }

   private:
    struct UriBucket {
        std::vector<UnifiedDiagnostic> m_ts_diags;
        std::vector<UnifiedDiagnostic> m_lsp_diags;
    };

    mutable std::mutex m_mutex;
    std::unordered_map<std::string, UriBucket> m_by_uri;
};

}  // namespace uyawa::lsp
