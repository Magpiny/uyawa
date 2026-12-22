// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/syntax/grammar_loader.hpp
// Purpose:     Language detection and dynamic .so/.dll Tree-sitter grammar loader
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <tree_sitter/api.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace uyawa::syntax {

enum class LanguageId : std::uint8_t {
    PLAIN_TEXT,
    C,
    CPP,
    PYTHON,
    RUST,
    JAVASCRIPT,
    TYPESCRIPT,
    JSON,
    CMAKE,
    MARKDOWN,
    BASH,
    HTML,
    CSS,
    SQL,
    ELIXIR,
    KOTLIN,
    R,
    GO,
    QML
};

enum class GrammarError : std::uint8_t { LIBRARY_NOT_FOUND, SYMBOL_NOT_FOUND, ABI_MISMATCH };

[[nodiscard]] LanguageId detect_language_from_path(const std::filesystem::path &path) noexcept;
[[nodiscard]] constexpr std::string_view language_name(LanguageId lang) noexcept {
    switch (lang) {
        case LanguageId::PLAIN_TEXT:
            return "Plain Text";
        case LanguageId::C:
            return "C";
        case LanguageId::CPP:
            return "C++";
        case LanguageId::PYTHON:
            return "Python";
        case LanguageId::RUST:
            return "Rust";
        case LanguageId::JAVASCRIPT:
            return "JavaScript";
        case LanguageId::TYPESCRIPT:
            return "TypeScript";
        case LanguageId::JSON:
            return "JSON";
        case LanguageId::CMAKE:
            return "CMake";
        case LanguageId::MARKDOWN:
            return "Markdown";
        case LanguageId::BASH:
            return "Bash";
        case LanguageId::HTML:
            return "HTML";
        case LanguageId::CSS:
            return "CSS";
        case LanguageId::SQL:
            return "SQL";
        case LanguageId::ELIXIR:
            return "Elixir";
        case LanguageId::KOTLIN:
            return "Kotlin";
        case LanguageId::R:
            return "R";
        case LanguageId::GO:
            return "Go";
        case LanguageId::QML:
            return "QML";
    }
    return "Plain Text";
}

/// @brief Dynamically loads prebuilt Tree-sitter .so/.dll grammars with RAII unloading.
class GrammarLoader {
   public:
    GrammarLoader() = default;
    ~GrammarLoader();

    GrammarLoader(const GrammarLoader &) = delete;
    GrammarLoader &operator=(const GrammarLoader &) = delete;
    GrammarLoader(GrammarLoader &&) noexcept;
    GrammarLoader &operator=(GrammarLoader &&) noexcept;

    /// @brief Loads a Tree-sitter shared library and resolves `symbol_name` (e.g. "tree_sitter_c").
    [[nodiscard]] auto LoadFromLibrary(LanguageId lang, const std::filesystem::path &lib_path,
                                       std::string_view symbol_name)
        -> std::expected<const TSLanguage *, GrammarError>;

    /// @brief Returns an already-loaded TSLanguage pointer, or nullptr if not loaded.
    [[nodiscard]] const TSLanguage *GetLoaded(LanguageId lang) const noexcept;

   private:
    struct LoadedLib {
        void *m_handle{nullptr};
        const TSLanguage *m_language{nullptr};
    };

    std::unordered_map<LanguageId, LoadedLib> m_loaded;
};

}  // namespace uyawa::syntax
