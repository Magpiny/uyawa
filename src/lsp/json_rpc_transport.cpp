// /////////////////////////////////////////////////////////////////////////////
// Name:        src/lsp/json_rpc_transport.cpp
// Purpose:     LSP 3.17 Content-Length JSON-RPC 2.0 framer & JSON codec
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/lsp/json_rpc_transport.hpp"

#include <cctype>
#include <charconv>
#include <format>

namespace uyawa::lsp {

namespace {

class JsonParser {
   public:
    explicit JsonParser(std::string_view input) noexcept : m_in(input) {}

    [[nodiscard]] auto Parse() -> std::expected<JsonValue, LspError> {
        SkipWs();
        auto val = ParseValue();
        if (!val) {
            return std::unexpected(val.error());
        }
        SkipWs();
        if (m_pos != m_in.size()) {
            return std::unexpected(LspError::JSON_PARSE_ERROR);
        }
        return val;
    }

   private:
    void SkipWs() noexcept {
        while (m_pos < m_in.size() && (m_in[m_pos] == ' ' || m_in[m_pos] == '\t' ||
                                       m_in[m_pos] == '\r' || m_in[m_pos] == '\n')) {
            ++m_pos;
        }
    }

    [[nodiscard]] auto ParseValue() -> std::expected<JsonValue, LspError> {
        SkipWs();
        if (m_pos >= m_in.size()) {
            return std::unexpected(LspError::JSON_PARSE_ERROR);
        }
        const char ch = m_in[m_pos];
        if (ch == '{') {
            return ParseObject();
        }
        if (ch == '[') {
            return ParseArray();
        }
        if (ch == '"') {
            auto s = ParseString();
            if (!s) {
                return std::unexpected(s.error());
            }
            return JsonValue(std::move(*s));
        }
        if (ch == 't' && m_in.substr(m_pos).starts_with("true")) {
            m_pos += 4U;
            return JsonValue(true);
        }
        if (ch == 'f' && m_in.substr(m_pos).starts_with("false")) {
            m_pos += 5U;
            return JsonValue(false);
        }
        if (ch == 'n' && m_in.substr(m_pos).starts_with("null")) {
            m_pos += 4U;
            return JsonValue(nullptr);
        }
        if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            return ParseNumber();
        }
        return std::unexpected(LspError::JSON_PARSE_ERROR);
    }

    [[nodiscard]] auto ParseString() -> std::expected<std::string, LspError> {
        if (m_pos >= m_in.size() || m_in[m_pos] != '"') {
            return std::unexpected(LspError::JSON_PARSE_ERROR);
        }
        ++m_pos;
        std::string out;
        while (m_pos < m_in.size()) {
            const char ch = m_in[m_pos++];
            if (ch == '"') {
                return out;
            }
            if (ch == '\\') {
                if (m_pos >= m_in.size()) {
                    return std::unexpected(LspError::JSON_PARSE_ERROR);
                }
                const char esc = m_in[m_pos++];
                switch (esc) {
                    case '"':
                        out.push_back('"');
                        break;
                    case '\\':
                        out.push_back('\\');
                        break;
                    case '/':
                        out.push_back('/');
                        break;
                    case 'b':
                        out.push_back('\b');
                        break;
                    case 'f':
                        out.push_back('\f');
                        break;
                    case 'n':
                        out.push_back('\n');
                        break;
                    case 'r':
                        out.push_back('\r');
                        break;
                    case 't':
                        out.push_back('\t');
                        break;
                    case 'u': {
                        if (m_pos + 4U > m_in.size()) {
                            return std::unexpected(LspError::JSON_PARSE_ERROR);
                        }
                        std::uint32_t cp = 0U;
                        const auto res =
                            std::from_chars(m_in.data() + m_pos, m_in.data() + m_pos + 4U, cp, 16);
                        if (res.ec != std::errc{}) {
                            return std::unexpected(LspError::JSON_PARSE_ERROR);
                        }
                        m_pos += 4U;
                        if (cp < 0x80U) {
                            out.push_back(static_cast<char>(cp));
                        } else if (cp < 0x800U) {
                            out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
                            out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
                        } else {
                            out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
                            out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
                            out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
                        }
                        break;
                    }
                    default:
                        return std::unexpected(LspError::JSON_PARSE_ERROR);
                }
            } else {
                out.push_back(ch);
            }
        }
        return std::unexpected(LspError::JSON_PARSE_ERROR);
    }

    [[nodiscard]] auto ParseNumber() -> std::expected<JsonValue, LspError> {
        const std::size_t start = m_pos;
        bool is_float = false;
        if (m_in[m_pos] == '-') {
            ++m_pos;
        }
        while (m_pos < m_in.size() && std::isdigit(static_cast<unsigned char>(m_in[m_pos])) != 0) {
            ++m_pos;
        }
        if (m_pos < m_in.size() && m_in[m_pos] == '.') {
            is_float = true;
            ++m_pos;
            while (m_pos < m_in.size() &&
                   std::isdigit(static_cast<unsigned char>(m_in[m_pos])) != 0) {
                ++m_pos;
            }
        }
        if (m_pos < m_in.size() && (m_in[m_pos] == 'e' || m_in[m_pos] == 'E')) {
            is_float = true;
            ++m_pos;
            if (m_pos < m_in.size() && (m_in[m_pos] == '+' || m_in[m_pos] == '-')) {
                ++m_pos;
            }
            while (m_pos < m_in.size() &&
                   std::isdigit(static_cast<unsigned char>(m_in[m_pos])) != 0) {
                ++m_pos;
            }
        }
        const std::string_view slice = m_in.substr(start, m_pos - start);
        if (is_float) {
            double d = 0.0;
            const auto res = std::from_chars(slice.data(), slice.data() + slice.size(), d);
            if (res.ec != std::errc{}) {
                return std::unexpected(LspError::JSON_PARSE_ERROR);
            }
            return JsonValue(d);
        }
        std::int64_t n = 0;
        const auto res = std::from_chars(slice.data(), slice.data() + slice.size(), n);
        if (res.ec != std::errc{}) {
            return std::unexpected(LspError::JSON_PARSE_ERROR);
        }
        return JsonValue(n);
    }

    [[nodiscard]] auto ParseArray() -> std::expected<JsonValue, LspError> {
        ++m_pos;  // '['
        JsonArray arr;
        SkipWs();
        if (m_pos < m_in.size() && m_in[m_pos] == ']') {
            ++m_pos;
            return JsonValue(std::move(arr));
        }
        while (m_pos < m_in.size()) {
            auto elem = ParseValue();
            if (!elem) {
                return std::unexpected(elem.error());
            }
            arr.push_back(std::move(*elem));
            SkipWs();
            if (m_pos < m_in.size() && m_in[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_pos < m_in.size() && m_in[m_pos] == ']') {
                ++m_pos;
                return JsonValue(std::move(arr));
            }
            return std::unexpected(LspError::JSON_PARSE_ERROR);
        }
        return std::unexpected(LspError::JSON_PARSE_ERROR);
    }

    [[nodiscard]] auto ParseObject() -> std::expected<JsonValue, LspError> {
        ++m_pos;  // '{'
        JsonObject obj;
        SkipWs();
        if (m_pos < m_in.size() && m_in[m_pos] == '}') {
            ++m_pos;
            return JsonValue(std::move(obj));
        }
        while (m_pos < m_in.size()) {
            SkipWs();
            auto key = ParseString();
            if (!key) {
                return std::unexpected(key.error());
            }
            SkipWs();
            if (m_pos >= m_in.size() || m_in[m_pos] != ':') {
                return std::unexpected(LspError::JSON_PARSE_ERROR);
            }
            ++m_pos;
            auto val = ParseValue();
            if (!val) {
                return std::unexpected(val.error());
            }
            obj.emplace(std::move(*key), std::move(*val));
            SkipWs();
            if (m_pos < m_in.size() && m_in[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_pos < m_in.size() && m_in[m_pos] == '}') {
                ++m_pos;
                return JsonValue(std::move(obj));
            }
            return std::unexpected(LspError::JSON_PARSE_ERROR);
        }
        return std::unexpected(LspError::JSON_PARSE_ERROR);
    }

    std::string_view m_in;
    std::size_t m_pos{0};
};

void write_escaped_string(std::string &out, std::string_view s) {
    out.push_back('"');
    for (const char ch : s) {
        switch (ch) {
            case '"':
                out.append("\\\"");
                break;
            case '\\':
                out.append("\\\\");
                break;
            case '\b':
                out.append("\\b");
                break;
            case '\f':
                out.append("\\f");
                break;
            case '\n':
                out.append("\\n");
                break;
            case '\r':
                out.append("\\r");
                break;
            case '\t':
                out.append("\\t");
                break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20U) {
                    out.append(std::format("\\u{:04x}", static_cast<unsigned char>(ch)));
                } else {
                    out.push_back(ch);
                }
                break;
        }
    }
    out.push_back('"');
}

void write_json_value(std::string &out, const JsonValue &v) {
    if (v.IsNull()) {
        out.append("null");
    } else if (v.IsBool()) {
        out.append(std::get<bool>(v.m_value) ? "true" : "false");
    } else if (v.IsInt()) {
        out.append(std::to_string(std::get<std::int64_t>(v.m_value)));
    } else if (v.IsDouble()) {
        out.append(std::format("{}", std::get<double>(v.m_value)));
    } else if (v.IsString()) {
        write_escaped_string(out, std::get<std::string>(v.m_value));
    } else if (const auto *arr = v.AsArray(); arr != nullptr) {
        out.push_back('[');
        for (std::size_t i = 0U; i < arr->size(); ++i) {
            if (i > 0U) {
                out.push_back(',');
            }
            write_json_value(out, (*arr)[i]);
        }
        out.push_back(']');
    } else if (const auto *obj = v.AsObject(); obj != nullptr) {
        out.push_back('{');
        bool first = true;
        for (const auto &[k, val] : *obj) {
            if (!first) {
                out.push_back(',');
            }
            first = false;
            write_escaped_string(out, k);
            out.push_back(':');
            write_json_value(out, val);
        }
        out.push_back('}');
    }
}

}  // namespace

auto parse_json(std::string_view text) -> std::expected<JsonValue, LspError> {
    return JsonParser(text).Parse();
}

std::string serialize_json(const JsonValue &value) {
    std::string out;
    out.reserve(128U);
    write_json_value(out, value);
    return out;
}

std::string encode_lsp_frame(std::string_view json_payload) {
    return std::format("Content-Length: {}\r\n\r\n{}", json_payload.size(), json_payload);
}

auto JsonRpcFramer::Feed(std::string_view chunk)
    -> std::expected<std::vector<std::string>, LspError> {
    m_buffer.append(chunk);
    std::vector<std::string> messages;

    while (true) {
        const std::size_t sep = m_buffer.find("\r\n\r\n");
        if (sep == std::string::npos) {
            break;
        }
        const std::string_view headers(m_buffer.data(), sep);
        std::size_t content_len = 0U;
        bool found_len = false;

        std::size_t pos = 0U;
        while (pos < headers.size()) {
            std::size_t nl = headers.find("\r\n", pos);
            if (nl == std::string_view::npos) {
                nl = headers.size();
            }
            const std::string_view line = headers.substr(pos, nl - pos);
            pos = nl + 2U;

            constexpr std::string_view PREFIX = "Content-Length:";
            if (line.size() > PREFIX.size() && line.substr(0, PREFIX.size()) == PREFIX) {
                std::string_view num_sv = line.substr(PREFIX.size());
                while (!num_sv.empty() && num_sv.front() == ' ') {
                    num_sv.remove_prefix(1U);
                }
                const auto res =
                    std::from_chars(num_sv.data(), num_sv.data() + num_sv.size(), content_len);
                if (res.ec != std::errc{}) {
                    return std::unexpected(LspError::INVALID_HEADER);
                }
                found_len = true;
            }
        }

        if (!found_len) {
            return std::unexpected(LspError::INVALID_HEADER);
        }

        const std::size_t body_start = sep + 4U;
        if (m_buffer.size() < body_start + content_len) {
            break;  // Wait for remaining payload bytes.
        }

        messages.emplace_back(m_buffer.substr(body_start, content_len));
        m_buffer.erase(0U, body_start + content_len);
    }

    return messages;
}

}  // namespace uyawa::lsp
