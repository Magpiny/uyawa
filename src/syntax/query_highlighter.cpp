// /////////////////////////////////////////////////////////////////////////////
// Name:        src/syntax/query_highlighter.cpp
// Purpose:     Tree-sitter highlights.scm query compiler & AST span extractor
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/syntax/query_highlighter.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>
#include <string>

namespace uyawa::syntax {

namespace {

namespace fs = std::filesystem;

struct LanguageGrammarSpec {
    const char *m_slug;
    const char *m_symbol;
};

[[nodiscard]] LanguageGrammarSpec grammar_spec_for(LanguageId lang) noexcept {
    switch (lang) {
        case LanguageId::C:
            return {"c", "tree_sitter_c"};
        case LanguageId::CPP:
            return {"cpp", "tree_sitter_cpp"};
        case LanguageId::PYTHON:
            return {"python", "tree_sitter_python"};
        case LanguageId::RUST:
            return {"rust", "tree_sitter_rust"};
        case LanguageId::JAVASCRIPT:
            return {"javascript", "tree_sitter_javascript"};
        case LanguageId::TYPESCRIPT:
            return {"typescript", "tree_sitter_typescript"};
        case LanguageId::JSON:
            return {"json", "tree_sitter_json"};
        case LanguageId::CMAKE:
            return {"cmake", "tree_sitter_cmake"};
        case LanguageId::MARKDOWN:
            return {"markdown", "tree_sitter_markdown"};
        case LanguageId::BASH:
            return {"bash", "tree_sitter_bash"};
        case LanguageId::HTML:
            return {"html", "tree_sitter_html"};
        case LanguageId::CSS:
            return {"css", "tree_sitter_css"};
        case LanguageId::SQL:
            return {"sql", "tree_sitter_sql"};
        case LanguageId::ELIXIR:
            return {"elixir", "tree_sitter_elixir"};
        case LanguageId::KOTLIN:
            return {"kotlin", "tree_sitter_kotlin"};
        case LanguageId::R:
            return {"r", "tree_sitter_r"};
        case LanguageId::GO:
            return {"go", "tree_sitter_go"};
        case LanguageId::QML:
            return {"qml", "tree_sitter_qmljs"};
        case LanguageId::PLAIN_TEXT:
            return {nullptr, nullptr};
    }
    return {nullptr, nullptr};
}

[[nodiscard]] fs::path find_grammar_library(std::string_view slug, const fs::path &queries_root) {
#ifdef _WIN32
    const std::string lib_name = "tree-sitter-" + std::string(slug) + ".dll";
#else
    const std::string lib_name = "libtree-sitter-" + std::string(slug) + ".so";
#endif
    const std::array<fs::path, 5> candidates{{
        queries_root.parent_path() / "grammars" / lib_name,
        fs::path("/usr/lib") / lib_name,
        fs::path("/usr/local/lib") / lib_name,
        fs::path("/usr/lib/x86_64-linux-gnu") / lib_name,
        fs::path("/usr/lib64") / lib_name,
    }};
    std::error_code ec;
    for (const auto &p : candidates) {
        if (!p.empty() && fs::is_regular_file(p, ec) && !ec) {
            return p;
        }
        ec.clear();
    }
    return {};
}

}  // namespace

SyntaxTokenKind capture_name_to_token_kind(std::string_view capture_name) noexcept {
    if (capture_name.starts_with("keyword")) {
        return SyntaxTokenKind::KEYWORD;
    }
    if (capture_name.starts_with("type")) {
        return SyntaxTokenKind::TYPE;
    }
    if (capture_name.starts_with("function")) {
        return SyntaxTokenKind::FUNCTION;
    }
    if (capture_name.starts_with("variable.parameter") || capture_name.starts_with("parameter")) {
        return SyntaxTokenKind::PARAMETER;
    }
    if (capture_name.starts_with("variable")) {
        return SyntaxTokenKind::VARIABLE;
    }
    if (capture_name.starts_with("property") || capture_name.starts_with("field")) {
        return SyntaxTokenKind::PROPERTY;
    }
    if (capture_name.starts_with("string")) {
        return SyntaxTokenKind::STRING;
    }
    if (capture_name.starts_with("number") || capture_name.starts_with("float")) {
        return SyntaxTokenKind::NUMBER;
    }
    if (capture_name.starts_with("constant") || capture_name.starts_with("boolean")) {
        return SyntaxTokenKind::CONSTANT;
    }
    if (capture_name.starts_with("operator")) {
        return SyntaxTokenKind::OPERATOR;
    }
    if (capture_name.starts_with("comment")) {
        return SyntaxTokenKind::COMMENT;
    }
    if (capture_name.starts_with("macro") || capture_name.starts_with("preproc")) {
        return SyntaxTokenKind::MACRO;
    }
    return SyntaxTokenKind::PLAIN;
}

std::filesystem::path locate_queries_directory() {
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    const std::array<fs::path, 4> candidates{{
        cwd / "assets" / "queries",
        cwd.parent_path() / "assets" / "queries",
        cwd.parent_path().parent_path() / "assets" / "queries",
        fs::path("/usr/share/uyawa/queries"),
    }};
    for (const auto &d : candidates) {
        if (!d.empty() && fs::is_directory(d, ec) && !ec) {
            return d;
        }
        ec.clear();
    }
    return {};
}

QueryHighlighter::~QueryHighlighter() {
    StopAsyncWorker();
}

void QueryHighlighter::StopAsyncWorker() {
    if (m_worker.joinable()) {
        m_worker.request_stop();
        m_queue_cv.notify_all();
        m_worker.join();
    }
    std::scoped_lock lock(m_queue_mutex);
    m_pending.reset();
}

bool QueryHighlighter::IsActive() const noexcept {
    std::scoped_lock lock(m_tree_mutex);
    return m_language != nullptr && m_query != nullptr && m_tree != nullptr;
}

bool QueryHighlighter::HasGrammarAndQuery() const noexcept {
    std::scoped_lock lock(m_tree_mutex);
    return m_language != nullptr && m_query != nullptr;
}

std::uint32_t QueryHighlighter::SyntaxErrorCount() const noexcept {
    std::scoped_lock lock(m_tree_mutex);
    return m_error_count;
}

bool QueryHighlighter::LoadLanguage(LanguageId lang, const std::filesystem::path &queries_root) {
    StopAsyncWorker();
    std::scoped_lock lock(m_tree_mutex);
    m_language = nullptr;
    m_query.reset();
    m_tree.reset();
    m_capture_kinds.clear();
    m_error_count = 0U;

    const auto spec = grammar_spec_for(lang);
    if (spec.m_slug == nullptr) {
        return false;
    }

    const fs::path q_root = queries_root.empty() ? locate_queries_directory() : queries_root;
    if (q_root.empty()) {
        return false;
    }

    const fs::path scm_path = q_root / spec.m_slug / "highlights.scm";
    std::error_code ec;
    if (!fs::is_regular_file(scm_path, ec) || ec) {
        return false;
    }

    const fs::path lib_path = find_grammar_library(spec.m_slug, q_root);
    if (lib_path.empty()) {
        return false;
    }

    auto loaded = m_loader.LoadFromLibrary(lang, lib_path, spec.m_symbol);
    if (!loaded) {
        return false;
    }

    std::ifstream ifs(scm_path);
    if (!ifs) {
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    const std::string scm_source = oss.str();
    if (scm_source.empty()) {
        return false;
    }

    uint32_t err_offset = 0U;
    TSQueryError err_type = TSQueryErrorNone;
    TsQueryPtr query(ts_query_new(*loaded, scm_source.data(),
                                  static_cast<uint32_t>(scm_source.size()), &err_offset,
                                  &err_type));
    if (!query || err_type != TSQueryErrorNone) {
        return false;
    }

    const uint32_t cap_count = ts_query_capture_count(query.get());
    m_capture_kinds.resize(cap_count, SyntaxTokenKind::PLAIN);
    for (uint32_t i = 0U; i < cap_count; ++i) {
        uint32_t name_len = 0U;
        const char *name = ts_query_capture_name_for_id(query.get(), i, &name_len);
        if (name != nullptr) {
            m_capture_kinds[i] = capture_name_to_token_kind(std::string_view(name, name_len));
        }
    }

    if (!m_parser) {
        m_parser.reset(ts_parser_new());
    }
    if (!m_parser || !ts_parser_set_language(m_parser.get(), *loaded)) {
        return false;
    }

    m_language = *loaded;
    m_query = std::move(query);
    return true;
}

void QueryHighlighter::ParseSource(std::string_view source_utf8) {
    std::scoped_lock lock(m_tree_mutex);
    m_tree.reset();
    m_error_count = 0U;
    if (!m_parser || m_language == nullptr) {
        return;
    }
    m_tree.reset(ts_parser_parse_string(m_parser.get(), nullptr, source_utf8.data(),
                                        static_cast<uint32_t>(source_utf8.size())));
    if (m_tree) {
        CountSyntaxErrors(ts_tree_root_node(m_tree.get()), m_error_count);
    }
}

void QueryHighlighter::SubmitParseAsync(std::string source_utf8, std::uint64_t version,
                                        AsyncParseDoneCallback on_done) {
    if (!HasGrammarAndQuery()) {
        return;
    }
    {
        std::scoped_lock lock(m_queue_mutex);
        m_pending = PendingParse{std::move(source_utf8), version, std::move(on_done)};
        if (!m_worker.joinable()) {
            m_worker = std::jthread([this](std::stop_token st) { AsyncWorkerLoop(st); });
        }
    }
    m_queue_cv.notify_one();
}

void QueryHighlighter::AsyncWorkerLoop(std::stop_token stop) {
    TsParserPtr worker_parser(ts_parser_new());
    const TSLanguage *bound_lang = nullptr;

    while (!stop.stop_requested()) {
        PendingParse job;
        {
            std::unique_lock lock(m_queue_mutex);
            m_queue_cv.wait(lock, stop, [this]() { return m_pending.has_value(); });
            if (stop.stop_requested() || !m_pending.has_value()) {
                break;
            }
            job = std::move(*m_pending);
            m_pending.reset();
        }

        const TSLanguage *lang = nullptr;
        {
            std::scoped_lock lock(m_tree_mutex);
            lang = m_language;
        }
        if (lang == nullptr || !worker_parser) {
            continue;
        }
        if (bound_lang != lang) {
            if (!ts_parser_set_language(worker_parser.get(), lang)) {
                continue;
            }
            bound_lang = lang;
        }

        TsTreePtr new_tree(ts_parser_parse_string(worker_parser.get(), nullptr, job.m_source.data(),
                                                  static_cast<uint32_t>(job.m_source.size())));
        std::uint32_t errors = 0U;
        if (new_tree) {
            CountSyntaxErrors(ts_tree_root_node(new_tree.get()), errors);
        }

        {
            std::scoped_lock lock(m_tree_mutex);
            if (m_language == lang) {
                m_tree = std::move(new_tree);
                m_error_count = errors;
            }
        }

        if (!stop.stop_requested() && job.m_on_done) {
            job.m_on_done(job.m_version, errors);
        }
    }
}

void QueryHighlighter::CountSyntaxErrors(TSNode node, std::uint32_t &out) noexcept {
    if (ts_node_is_error(node) || ts_node_is_missing(node)) {
        ++out;
        return;
    }
    if (!ts_node_has_error(node)) {
        return;
    }
    const uint32_t count = ts_node_child_count(node);
    for (uint32_t i = 0U; i < count; ++i) {
        CountSyntaxErrors(ts_node_child(node, i), out);
    }
}

std::vector<HighlightSpan> QueryHighlighter::HighlightLineRange(std::uint32_t line_start_byte,
                                                                std::uint32_t line_end_byte) const {
    std::vector<HighlightSpan> spans;
    std::scoped_lock lock(m_tree_mutex);
    if (m_language == nullptr || m_query == nullptr || m_tree == nullptr ||
        line_end_byte <= line_start_byte) {
        return spans;
    }

    TsQueryCursorPtr cursor(ts_query_cursor_new());
    if (!cursor) {
        return spans;
    }

    ts_query_cursor_set_byte_range(cursor.get(), line_start_byte, line_end_byte);
    ts_query_cursor_exec(cursor.get(), m_query.get(), ts_tree_root_node(m_tree.get()));

    TSQueryMatch match{};
    uint32_t cap_idx = 0U;
    while (ts_query_cursor_next_capture(cursor.get(), &match, &cap_idx)) {
        const TSQueryCapture &cap = match.captures[cap_idx];
        if (cap.index >= m_capture_kinds.size()) {
            continue;
        }
        const SyntaxTokenKind kind = m_capture_kinds[cap.index];
        if (kind == SyntaxTokenKind::PLAIN) {
            continue;
        }
        const std::uint32_t s = std::max(ts_node_start_byte(cap.node), line_start_byte);
        const std::uint32_t e = std::min(ts_node_end_byte(cap.node), line_end_byte);
        if (e > s) {
            spans.push_back(HighlightSpan{s - line_start_byte, e - line_start_byte, kind});
        }
    }

    std::ranges::sort(spans, [](const HighlightSpan &a, const HighlightSpan &b) {
        if (a.m_start_byte != b.m_start_byte) {
            return a.m_start_byte < b.m_start_byte;
        }
        return a.m_end_byte < b.m_end_byte;
    });
    return spans;
}

}  // namespace uyawa::syntax
