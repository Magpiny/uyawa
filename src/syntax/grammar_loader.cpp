// /////////////////////////////////////////////////////////////////////////////
// Name:        src/syntax/grammar_loader.cpp
// Purpose:     Language detection and cross-platform dynamic grammar loader
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/syntax/grammar_loader.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace uyawa::syntax {

namespace {

using TsLangFn = const TSLanguage *(*)();

void close_native_lib(void *handle) noexcept {
    if (handle == nullptr) {
        return;
    }
#ifdef _WIN32
    FreeLibrary(static_cast<HMODULE>(handle));
#else
    dlclose(handle);
#endif
}

[[nodiscard]] std::string lower_str(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return s;
}

}  // namespace

LanguageId detect_language_from_path(const std::filesystem::path &path) noexcept {
    const std::string fname = lower_str(path.filename().string());
    if (fname == "cmakelists.txt") {
        return LanguageId::CMAKE;
    }

    const std::string ext = lower_str(path.extension().string());
    if (ext == ".c" || ext == ".h") {
        return LanguageId::C;
    }
    if (ext == ".cpp" || ext == ".hpp" || ext == ".cc" || ext == ".cxx" || ext == ".hxx") {
        return LanguageId::CPP;
    }
    if (ext == ".py" || ext == ".pyi") {
        return LanguageId::PYTHON;
    }
    if (ext == ".rs") {
        return LanguageId::RUST;
    }
    if (ext == ".js" || ext == ".mjs" || ext == ".jsx") {
        return LanguageId::JAVASCRIPT;
    }
    if (ext == ".ts" || ext == ".tsx") {
        return LanguageId::TYPESCRIPT;
    }
    if (ext == ".json" || ext == ".jsonc") {
        return LanguageId::JSON;
    }
    if (ext == ".cmake") {
        return LanguageId::CMAKE;
    }
    if (ext == ".md" || ext == ".markdown") {
        return LanguageId::MARKDOWN;
    }
    if (ext == ".sh" || ext == ".bash" || ext == ".zsh") {
        return LanguageId::BASH;
    }
    if (ext == ".html" || ext == ".htm") {
        return LanguageId::HTML;
    }
    if (ext == ".css" || ext == ".scss" || ext == ".less") {
        return LanguageId::CSS;
    }
    if (ext == ".sql") {
        return LanguageId::SQL;
    }
    if (ext == ".ex" || ext == ".exs") {
        return LanguageId::ELIXIR;
    }
    if (ext == ".kt" || ext == ".kts") {
        return LanguageId::KOTLIN;
    }
    if (ext == ".r" || ext == ".rmd") {
        return LanguageId::R;
    }
    if (ext == ".go") {
        return LanguageId::GO;
    }
    if (ext == ".qml" || ext == ".qmlproject" || fname == "qmldir") {
        return LanguageId::QML;
    }
    return LanguageId::PLAIN_TEXT;
}

GrammarLoader::~GrammarLoader() {
    for (auto &[lang, lib] : m_loaded) {
        (void)lang;
        close_native_lib(lib.m_handle);
    }
}

GrammarLoader::GrammarLoader(GrammarLoader &&other) noexcept : m_loaded(std::move(other.m_loaded)) {
    other.m_loaded.clear();
}

GrammarLoader &GrammarLoader::operator=(GrammarLoader &&other) noexcept {
    if (this != &other) {
        for (auto &[lang, lib] : m_loaded) {
            (void)lang;
            close_native_lib(lib.m_handle);
        }
        m_loaded = std::move(other.m_loaded);
        other.m_loaded.clear();
    }
    return *this;
}

auto GrammarLoader::LoadFromLibrary(LanguageId lang, const std::filesystem::path &lib_path,
                                    std::string_view symbol_name)
    -> std::expected<const TSLanguage *, GrammarError> {
    if (const auto it = m_loaded.find(lang); it != m_loaded.end()) {
        return it->second.m_language;
    }

    const std::string sym(symbol_name);
    void *handle = nullptr;
    void *raw_fn = nullptr;

#ifdef _WIN32
    HMODULE mod = LoadLibraryW(lib_path.c_str());
    if (mod == nullptr) {
        return std::unexpected(GrammarError::LIBRARY_NOT_FOUND);
    }
    handle = static_cast<void *>(mod);
    raw_fn = reinterpret_cast<void *>(GetProcAddress(mod, sym.c_str()));
#else
    handle = dlopen(lib_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        return std::unexpected(GrammarError::LIBRARY_NOT_FOUND);
    }
    raw_fn = dlsym(handle, sym.c_str());
#endif

    if (raw_fn == nullptr) {
        close_native_lib(handle);
        return std::unexpected(GrammarError::SYMBOL_NOT_FOUND);
    }

    TsLangFn fn = nullptr;
    std::memcpy(&fn, &raw_fn, sizeof(TsLangFn));
    const TSLanguage *ts_lang = fn();
    if (ts_lang == nullptr) {
        close_native_lib(handle);
        return std::unexpected(GrammarError::ABI_MISMATCH);
    }

    const std::uint32_t abi = ts_language_abi_version(ts_lang);
    if (abi < TREE_SITTER_MIN_COMPATIBLE_LANGUAGE_VERSION || abi > TREE_SITTER_LANGUAGE_VERSION) {
        close_native_lib(handle);
        return std::unexpected(GrammarError::ABI_MISMATCH);
    }

    m_loaded.emplace(lang, LoadedLib{handle, ts_lang});
    return ts_lang;
}

const TSLanguage *GrammarLoader::GetLoaded(LanguageId lang) const noexcept {
    if (const auto it = m_loaded.find(lang); it != m_loaded.end()) {
        return it->second.m_language;
    }
    return nullptr;
}

}  // namespace uyawa::syntax
