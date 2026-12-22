// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/lsp/json_rpc_transport.hpp
// Purpose:     LSP 3.17 Content-Length JSON-RPC 2.0 framer & lightweight JSON codec
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace uyawa::lsp {

enum class LspError : std::uint8_t {
    JSON_PARSE_ERROR,
    INVALID_HEADER,
    TRANSPORT_CLOSED,
    PROCESS_SPAWN_FAILED,
    NOT_INITIALIZED
};

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue, std::less<>>;

/// @brief Compact C++23 JSON DOM for zero-dependency LSP 3.17 message exchange.
struct JsonValue {
    using Storage = std::variant<std::nullptr_t, bool, std::int64_t, double, std::string, JsonArray,
                                 JsonObject>;

    Storage m_value{nullptr};

    JsonValue() = default;
    explicit JsonValue(std::nullptr_t) : m_value(nullptr) {}
    explicit JsonValue(bool b) : m_value(b) {}
    explicit JsonValue(std::int64_t n) : m_value(n) {}
    explicit JsonValue(int n) : m_value(static_cast<std::int64_t>(n)) {}
    explicit JsonValue(double d) : m_value(d) {}
    explicit JsonValue(std::string s) : m_value(std::move(s)) {}
    explicit JsonValue(std::string_view s) : m_value(std::string(s)) {}
    explicit JsonValue(const char *s) : m_value(std::string(s)) {}
    explicit JsonValue(JsonArray arr) : m_value(std::move(arr)) {}
    explicit JsonValue(JsonObject obj) : m_value(std::move(obj)) {}

    [[nodiscard]] bool IsNull() const noexcept {
        return std::holds_alternative<std::nullptr_t>(m_value);
    }
    [[nodiscard]] bool IsBool() const noexcept { return std::holds_alternative<bool>(m_value); }
    [[nodiscard]] bool IsInt() const noexcept {
        return std::holds_alternative<std::int64_t>(m_value);
    }
    [[nodiscard]] bool IsDouble() const noexcept { return std::holds_alternative<double>(m_value); }
    [[nodiscard]] bool IsString() const noexcept {
        return std::holds_alternative<std::string>(m_value);
    }
    [[nodiscard]] bool IsArray() const noexcept {
        return std::holds_alternative<JsonArray>(m_value);
    }
    [[nodiscard]] bool IsObject() const noexcept {
        return std::holds_alternative<JsonObject>(m_value);
    }

    [[nodiscard]] const JsonValue *Find(std::string_view key) const noexcept {
        if (const auto *obj = std::get_if<JsonObject>(&m_value); obj != nullptr) {
            if (const auto it = obj->find(key); it != obj->end()) {
                return &it->second;
            }
        }
        return nullptr;
    }

    [[nodiscard]] std::string_view AsString(std::string_view fallback = {}) const noexcept {
        if (const auto *s = std::get_if<std::string>(&m_value); s != nullptr) {
            return *s;
        }
        return fallback;
    }

    [[nodiscard]] std::int64_t AsInt(std::int64_t fallback = 0) const noexcept {
        if (const auto *i = std::get_if<std::int64_t>(&m_value); i != nullptr) {
            return *i;
        }
        if (const auto *d = std::get_if<double>(&m_value); d != nullptr) {
            return static_cast<std::int64_t>(*d);
        }
        return fallback;
    }

    [[nodiscard]] const JsonArray *AsArray() const noexcept {
        return std::get_if<JsonArray>(&m_value);
    }

    [[nodiscard]] const JsonObject *AsObject() const noexcept {
        return std::get_if<JsonObject>(&m_value);
    }

    [[nodiscard]] std::string_view GetString(std::string_view key,
                                             std::string_view fallback = {}) const noexcept {
        const JsonValue *v = Find(key);
        return v != nullptr ? v->AsString(fallback) : fallback;
    }

    [[nodiscard]] std::int64_t GetInt(std::string_view key,
                                      std::int64_t fallback = 0) const noexcept {
        const JsonValue *v = Find(key);
        return v != nullptr ? v->AsInt(fallback) : fallback;
    }
};

[[nodiscard]] auto parse_json(std::string_view text) -> std::expected<JsonValue, LspError>;
[[nodiscard]] std::string serialize_json(const JsonValue &value);

/// @brief Wraps a JSON string with LSP 3.17 `Content-Length: N\r\n\r\n` framing.
[[nodiscard]] std::string encode_lsp_frame(std::string_view json_payload);

/// @brief Incremental byte-stream framer extracting complete JSON-RPC messages.
class JsonRpcFramer {
   public:
    JsonRpcFramer() = default;
    ~JsonRpcFramer() = default;

    /// @brief Appends raw stdout bytes and extracts zero or more complete JSON payloads.
    [[nodiscard]] auto Feed(std::string_view chunk)
        -> std::expected<std::vector<std::string>, LspError>;

   private:
    std::string m_buffer;
};

}  // namespace uyawa::lsp
