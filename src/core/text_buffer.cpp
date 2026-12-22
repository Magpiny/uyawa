// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/text_buffer.cpp
// Purpose:     TextBuffer implementation, tiered slab loader, and encoding/EOL detection
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/text_buffer.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <system_error>

namespace uyawa::core {

namespace {

constexpr std::size_t PROBE_BYTES = 8192U;
constexpr std::size_t STREAM_CHUNK_LEN = 262144U;  // 256 KB streaming chunk for >64 MB files

[[nodiscard]] bool is_valid_utf8(std::string_view bytes) noexcept {
    std::size_t i = 0;
    while (i < bytes.size()) {
        const auto c = static_cast<unsigned char>(bytes[i]);
        if (c < 0x80U) {
            ++i;
            continue;
        }
        std::size_t extra = 0;
        if ((c & 0xE0U) == 0xC0U && c >= 0xC2U) {
            extra = 1;
        } else if ((c & 0xF0U) == 0xE0U) {
            extra = 2;
        } else if ((c & 0xF8U) == 0xF0U && c <= 0xF4U) {
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= bytes.size()) {
            return false;
        }
        for (std::size_t k = 1; k <= extra; ++k) {
            if ((static_cast<unsigned char>(bytes[i + k]) & 0xC0U) != 0x80U) {
                return false;
            }
        }
        i += extra + 1U;
    }
    return true;
}

[[nodiscard]] bool looks_binary(std::string_view probe) noexcept {
    if (probe.empty()) {
        return false;
    }
    std::size_t suspicious = 0;
    for (const char raw : probe) {
        const auto ch = static_cast<unsigned char>(raw);
        if (ch == 0x00U) {
            return true;
        }
        if ((ch < 0x08U) || (ch >= 0x0EU && ch < 0x20U && ch != 0x1BU)) {
            ++suspicious;
        }
    }
    return (suspicious * 10U) > probe.size();
}

void append_utf8_codepoint(std::string &out, std::uint32_t cp) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

[[nodiscard]] std::string decode_utf16_to_utf8(std::string_view raw, bool little_endian) {
    std::string out;
    out.reserve(raw.size());
    std::size_t i = 0;
    while (i + 1U < raw.size()) {
        const auto b0 = static_cast<unsigned char>(raw[i]);
        const auto b1 = static_cast<unsigned char>(raw[i + 1U]);
        const std::uint16_t u1 = little_endian ? static_cast<std::uint16_t>(b0 | (b1 << 8U))
                                               : static_cast<std::uint16_t>((b0 << 8U) | b1);
        i += 2U;

        if (u1 >= 0xD800U && u1 <= 0xDBFFU && i + 1U < raw.size()) {
            const auto b2 = static_cast<unsigned char>(raw[i]);
            const auto b3 = static_cast<unsigned char>(raw[i + 1U]);
            const std::uint16_t u2 = little_endian ? static_cast<std::uint16_t>(b2 | (b3 << 8U))
                                                   : static_cast<std::uint16_t>((b2 << 8U) | b3);
            if (u2 >= 0xDC00U && u2 <= 0xDFFFU) {
                i += 2U;
                const std::uint32_t cp =
                    0x10000U + ((static_cast<std::uint32_t>(u1 - 0xD800U) << 10U) |
                                static_cast<std::uint32_t>(u2 - 0xDC00U));
                append_utf8_codepoint(out, cp);
                continue;
            }
        }
        append_utf8_codepoint(out, u1);
    }
    return out;
}

[[nodiscard]] std::string decode_latin1_to_utf8(std::string_view raw) {
    std::string out;
    out.reserve(raw.size() + (raw.size() / 8U));
    for (const char ch : raw) {
        append_utf8_codepoint(out, static_cast<unsigned char>(ch));
    }
    return out;
}

[[nodiscard]] std::pair<std::string, LineEnding> normalize_line_endings(std::string_view text) {
    std::size_t crlf_count = 0;
    std::size_t lf_count = 0;

    std::string normalized;
    normalized.reserve(text.size());

    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r' && (i + 1U < text.size()) && text[i + 1U] == '\n') {
            ++crlf_count;
            normalized.push_back('\n');
            ++i;
        } else {
            if (text[i] == '\n') {
                ++lf_count;
            }
            normalized.push_back(text[i]);
        }
    }

    const LineEnding detected = (crlf_count > lf_count) ? LineEnding::CRLF : LineEnding::LF;
    return {std::move(normalized), detected};
}

}  // namespace

TextBuffer::TextBuffer() : m_pool(std::make_shared<SlabPool>()) {}

TextBuffer TextBuffer::FromUtf8(std::string_view text) {
    TextBuffer buf;
    if (text.empty()) {
        return buf;
    }

    auto [normalized, eol] = normalize_line_endings(text);
    buf.m_line_ending = eol;
    buf.m_encoding = TextEncoding::UTF8;

    const auto slices =
        buf.m_pool->IngestBytes(std::span<const char>(normalized.data(), normalized.size()));
    std::vector<Piece> pieces;
    pieces.reserve(slices.size());
    for (const auto &s : slices) {
        pieces.push_back(make_piece(*buf.m_pool, s));
    }
    buf.m_tree = PieceTree::FromItems(pieces);
    return buf;
}

auto TextBuffer::FromFile(const std::filesystem::path &path, LoadOptions options)
    -> std::expected<TextBuffer, IoError> {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return std::unexpected(IoError::FILE_NOT_FOUND);
    }
    const auto file_size = std::filesystem::file_size(path, ec);
    if (ec) {
        return std::unexpected(IoError::ACCESS_DENIED);
    }

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::unexpected(IoError::ACCESS_DENIED);
    }

    // Read initial probe window to detect BOM, encoding, and binary content.
    std::string probe(std::min<std::uint64_t>(file_size, PROBE_BYTES), '\0');
    if (!probe.empty()) {
        file.read(probe.data(), static_cast<std::streamsize>(probe.size()));
        if (file.bad()) {
            return std::unexpected(IoError::READ_FAILED);
        }
        probe.resize(static_cast<std::size_t>(file.gcount()));
    }

    TextEncoding encoding = TextEncoding::UTF8;
    std::size_t bom_skip = 0U;
    if (probe.size() >= 3U && static_cast<unsigned char>(probe[0]) == 0xEFU &&
        static_cast<unsigned char>(probe[1]) == 0xBBU &&
        static_cast<unsigned char>(probe[2]) == 0xBFU) {
        encoding = TextEncoding::UTF8_BOM;
        bom_skip = 3U;
    } else if (probe.size() >= 2U && static_cast<unsigned char>(probe[0]) == 0xFFU &&
               static_cast<unsigned char>(probe[1]) == 0xFEU) {
        encoding = TextEncoding::UTF16_LE;
        bom_skip = 2U;
    } else if (probe.size() >= 2U && static_cast<unsigned char>(probe[0]) == 0xFEU &&
               static_cast<unsigned char>(probe[1]) == 0xFFU) {
        encoding = TextEncoding::UTF16_BE;
        bom_skip = 2U;
    } else {
        if (options.m_binary_policy == BinaryPolicy::REJECT_BINARY && looks_binary(probe)) {
            return std::unexpected(IoError::BINARY_FILE_DETECTED);
        }
        if (!is_valid_utf8(probe)) {
            encoding = TextEncoding::LATIN1;
        }
    }

    // Large File Streaming Pager (> threshold, default 64 MB): index line offsets, close FD.
    if (file_size > options.m_large_file_threshold) {
        TextBuffer buf;
        buf.m_mode = BufferMode::READ_ONLY_PAGED;
        buf.m_encoding = encoding;
        buf.m_paged.m_path = path;
        buf.m_paged.m_file_bytes = file_size;
        buf.m_paged.m_line_starts.push_back(0U);

        file.clear();
        file.seekg(0, std::ios::beg);
        std::vector<char> chunk(STREAM_CHUNK_LEN);
        std::uint64_t abs_offset = 0U;
        std::uint64_t cur_line_start = 0U;
        std::size_t crlf_hits = 0U;
        std::size_t lf_hits = 0U;
        char prev_char = '\0';

        while (file) {
            file.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
            const auto got = static_cast<std::size_t>(file.gcount());
            if (got == 0U) {
                break;
            }
            for (std::size_t i = 0; i < got; ++i) {
                if (chunk[i] == '\n') {
                    const auto line_len = static_cast<std::uint32_t>(
                        std::min<std::uint64_t>((abs_offset + i) - cur_line_start, UINT32_MAX));
                    buf.m_paged.m_max_line_bytes = std::max(buf.m_paged.m_max_line_bytes, line_len);
                    buf.m_paged.m_line_starts.push_back(abs_offset + i + 1U);
                    cur_line_start = abs_offset + i + 1U;
                    if (prev_char == '\r') {
                        ++crlf_hits;
                    } else {
                        ++lf_hits;
                    }
                }
                prev_char = chunk[i];
            }
            abs_offset += got;
        }
        const auto tail_len = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(file_size - cur_line_start, UINT32_MAX));
        buf.m_paged.m_max_line_bytes = std::max(buf.m_paged.m_max_line_bytes, tail_len);
        buf.m_line_ending = (crlf_hits > lf_hits) ? LineEnding::CRLF : LineEnding::LF;
        file.close();
        return buf;
    }

    // Standard editable file (<= threshold): read once, close OS handle immediately.
    std::string raw(static_cast<std::size_t>(file_size), '\0');
    file.clear();
    file.seekg(0, std::ios::beg);
    if (!raw.empty()) {
        file.read(raw.data(), static_cast<std::streamsize>(raw.size()));
        if (file.bad()) {
            return std::unexpected(IoError::READ_FAILED);
        }
        raw.resize(static_cast<std::size_t>(file.gcount()));
    }
    file.close();

    const std::string_view payload(raw.data() + bom_skip, raw.size() - bom_skip);
    std::string utf8_data;
    switch (encoding) {
        case TextEncoding::UTF8:
        case TextEncoding::UTF8_BOM:
            if (is_valid_utf8(payload)) {
                utf8_data.assign(payload);
            } else {
                encoding = TextEncoding::LATIN1;
                utf8_data = decode_latin1_to_utf8(payload);
            }
            break;
        case TextEncoding::UTF16_LE:
            utf8_data = decode_utf16_to_utf8(payload, true);
            break;
        case TextEncoding::UTF16_BE:
            utf8_data = decode_utf16_to_utf8(payload, false);
            break;
        case TextEncoding::LATIN1:
            utf8_data = decode_latin1_to_utf8(payload);
            break;
    }

    TextBuffer buf = FromUtf8(utf8_data);
    buf.m_encoding = encoding;
    return buf;
}

ByteOffset TextBuffer::ByteLength() const noexcept {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return m_paged.m_file_bytes;
    }
    return m_tree.TotalSummary().m_bytes;
}

LineIndex TextBuffer::LineCount() const noexcept {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return static_cast<LineIndex>(m_paged.m_line_starts.size());
    }
    return m_tree.TotalSummary().m_lines + 1U;
}

std::uint32_t TextBuffer::MaxLineBytes() const noexcept {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return m_paged.m_max_line_bytes;
    }
    return m_tree.TotalSummary().m_max_line_bytes;
}

std::uint64_t TextBuffer::Utf16Length() const noexcept {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return m_paged.m_file_bytes;
    }
    return m_tree.TotalSummary().m_utf16_units;
}

TextSnapshot TextBuffer::Snapshot() const noexcept {
    return TextSnapshot{m_pool, m_tree, m_version};
}

auto TextBuffer::ByteToPoint(ByteOffset offset) const -> std::expected<Point, BufferError> {
    if (offset > ByteLength()) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        const auto it =
            std::upper_bound(m_paged.m_line_starts.begin(), m_paged.m_line_starts.end(), offset);
        const auto row =
            static_cast<LineIndex>(std::distance(m_paged.m_line_starts.begin(), it) - 1);
        const auto col = static_cast<ColumnOffset>(offset - m_paged.m_line_starts[row]);
        return Point{row, col};
    }
    if (offset == 0U) {
        return Point{0U, 0U};
    }
    if (offset == ByteLength()) {
        return m_tree.TotalSummary().EndPoint();
    }

    const auto hit = m_tree.Seek([offset](const TextSummary &s) { return s.m_bytes > offset; });
    if (!hit) {
        return m_tree.TotalSummary().EndPoint();
    }
    const auto local_byte = static_cast<std::size_t>(offset - hit->m_prefix_summary.m_bytes);
    const auto local_pt = local_byte_to_point(m_pool->SliceView(hit->m_item.m_slice), local_byte);
    if (local_pt.m_row == 0U) {
        return Point{hit->m_prefix_summary.m_lines,
                     hit->m_prefix_summary.m_last_line_bytes + local_pt.m_column};
    }
    return Point{hit->m_prefix_summary.m_lines + local_pt.m_row, local_pt.m_column};
}

auto TextBuffer::PointToByte(Point point) const -> std::expected<ByteOffset, BufferError> {
    if (point.m_row >= LineCount()) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        const auto range = LineByteRange(point.m_row);
        if (!range) {
            return std::unexpected(range.error());
        }
        return std::min<ByteOffset>(range->m_start + point.m_column, range->m_end);
    }

    const auto range = LineByteRange(point.m_row);
    if (!range) {
        return std::unexpected(range.error());
    }
    return std::min<ByteOffset>(range->m_start + point.m_column, range->m_end);
}

auto TextBuffer::ByteToUtf16Point(ByteOffset offset) const
    -> std::expected<Utf16Point, BufferError> {
    if (offset > ByteLength()) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (offset == 0U) {
        return Utf16Point{0U, 0U};
    }
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        const auto pt = ByteToPoint(offset);
        if (!pt) {
            return std::unexpected(pt.error());
        }
        const auto line = LineText(pt->m_row);
        if (!line) {
            return std::unexpected(line.error());
        }
        const auto u16 = local_byte_to_utf16_point(*line, pt->m_column);
        return Utf16Point{pt->m_row, u16.m_column};
    }
    if (offset == ByteLength()) {
        return m_tree.TotalSummary().EndUtf16Point();
    }

    const auto hit = m_tree.Seek([offset](const TextSummary &s) { return s.m_bytes > offset; });
    if (!hit) {
        return m_tree.TotalSummary().EndUtf16Point();
    }
    const auto local_byte = static_cast<std::size_t>(offset - hit->m_prefix_summary.m_bytes);
    const auto local_pt =
        local_byte_to_utf16_point(m_pool->SliceView(hit->m_item.m_slice), local_byte);
    if (local_pt.m_row == 0U) {
        return Utf16Point{hit->m_prefix_summary.m_lines,
                          hit->m_prefix_summary.m_last_line_utf16 + local_pt.m_column};
    }
    return Utf16Point{hit->m_prefix_summary.m_lines + local_pt.m_row, local_pt.m_column};
}

auto TextBuffer::Utf16PointToByte(Utf16Point point) const
    -> std::expected<ByteOffset, BufferError> {
    if (point.m_row >= LineCount()) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    const auto range = LineByteRange(point.m_row);
    if (!range) {
        return std::unexpected(range.error());
    }
    const auto line = SliceText(*range);
    if (!line) {
        return std::unexpected(line.error());
    }
    const auto local = local_utf16_point_to_byte(*line, Utf16Point{0U, point.m_column});
    return range->m_start + local;
}

auto TextBuffer::LineByteRange(LineIndex line) const -> std::expected<ByteRange, BufferError> {
    if (line >= LineCount()) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        const ByteOffset start = m_paged.m_line_starts[line];
        ByteOffset end = (line + 1U < m_paged.m_line_starts.size())
                             ? (m_paged.m_line_starts[line + 1U] - 1U)
                             : m_paged.m_file_bytes;
        if (end > start && m_line_ending == LineEnding::CRLF) {
            const auto tail = ReadPagedRange(ByteRange{end - 1U, end});
            if (tail && *tail == "\r") {
                --end;
            }
        }
        return ByteRange{start, end};
    }

    auto find_line_start = [this](LineIndex target_line) -> ByteOffset {
        if (target_line == 0U) {
            return 0U;
        }
        const auto hit =
            m_tree.Seek([target_line](const TextSummary &s) { return s.m_lines >= target_line; });
        if (!hit) {
            return ByteLength();
        }
        const LineIndex need_breaks = target_line - hit->m_prefix_summary.m_lines;
        const auto view = m_pool->SliceView(hit->m_item.m_slice);
        LineIndex seen = 0U;
        for (std::size_t i = 0; i < view.size(); ++i) {
            if (view[i] == '\n') {
                ++seen;
                if (seen == need_breaks) {
                    return hit->m_prefix_summary.m_bytes + i + 1U;
                }
            }
        }
        return hit->m_prefix_summary.m_bytes + view.size();
    };

    const ByteOffset start = find_line_start(line);
    const ByteOffset end =
        (line + 1U < LineCount()) ? (find_line_start(line + 1U) - 1U) : ByteLength();
    return ByteRange{start, end};
}

auto TextBuffer::LineText(LineIndex line) const -> std::expected<std::string, BufferError> {
    const auto range = LineByteRange(line);
    if (!range) {
        return std::unexpected(range.error());
    }
    return SliceText(*range);
}

auto TextBuffer::ReadPagedRange(ByteRange range) const -> std::expected<std::string, BufferError> {
    if (range.m_end > m_paged.m_file_bytes || range.m_start > range.m_end) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (range.IsEmpty()) {
        return std::string{};
    }
    std::ifstream file(m_paged.m_path, std::ios::binary);
    if (!file.is_open()) {
        return std::unexpected(BufferError::READ_ONLY_LARGE_FILE);
    }
    file.seekg(static_cast<std::streamoff>(range.m_start), std::ios::beg);
    std::string out(static_cast<std::size_t>(range.Length()), '\0');
    file.read(out.data(), static_cast<std::streamsize>(out.size()));
    out.resize(static_cast<std::size_t>(file.gcount()));
    return out;
}

auto TextBuffer::SliceText(ByteRange range) const -> std::expected<std::string, BufferError> {
    if (range.m_end > ByteLength() || range.m_start > range.m_end) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (range.IsEmpty()) {
        return std::string{};
    }
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return ReadPagedRange(range);
    }

    auto [before, from_start] = SplitTreeAtByte(range.m_start);
    (void)before;
    const auto len = range.Length();
    auto [slice_tree, tail] =
        from_start.SplitAt([len](const TextSummary &s) { return s.m_bytes >= len; });
    (void)tail;

    // Collect exact bytes across piece boundaries.
    std::string out;
    out.reserve(static_cast<std::size_t>(len));
    from_start.ForEachWhile([&](const Piece &p) {
        if (out.size() >= len) {
            return false;
        }
        const auto view = m_pool->SliceView(p.m_slice);
        const auto take =
            std::min<std::size_t>(view.size(), static_cast<std::size_t>(len) - out.size());
        out.append(view.substr(0, take));
        return out.size() < len;
    });
    return out;
}

std::string TextBuffer::FullText() const {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        auto res = ReadPagedRange(ByteRange{0U, m_paged.m_file_bytes});
        return res ? std::move(*res) : std::string{};
    }
    std::string out;
    out.reserve(static_cast<std::size_t>(ByteLength()));
    m_tree.ForEachWhile([&](const Piece &p) {
        out.append(m_pool->SliceView(p.m_slice));
        return true;
    });
    return out;
}

std::string TextBuffer::SerializeForDisk() const {
    const std::string text = FullText();
    if (m_line_ending == LineEnding::LF) {
        return text;
    }

    std::string out;
    out.reserve(text.size() + LineCount());
    for (const char ch : text) {
        if (ch == '\n') {
            out.push_back('\r');
        }
        out.push_back(ch);
    }
    return out;
}

bool TextBuffer::IsValidUtf8Boundary(ByteOffset offset) const noexcept {
    if (offset == 0U || offset == ByteLength()) {
        return true;
    }
    if (offset > ByteLength()) {
        return false;
    }
    const auto hit = m_tree.Seek([offset](const TextSummary &s) { return s.m_bytes > offset; });
    if (!hit) {
        return true;
    }
    const auto local = static_cast<std::size_t>(offset - hit->m_prefix_summary.m_bytes);
    const auto view = m_pool->SliceView(hit->m_item.m_slice);
    return (static_cast<unsigned char>(view[local]) & 0xC0U) != 0x80U;
}

std::pair<PieceTree, PieceTree> TextBuffer::SplitTreeAtByte(ByteOffset offset) const {
    if (offset == 0U) {
        return {PieceTree{}, m_tree};
    }
    if (offset >= ByteLength()) {
        return {m_tree, PieceTree{}};
    }

    auto [left, right] =
        m_tree.SplitAt([offset](const TextSummary &s) { return s.m_bytes > offset; });
    const auto left_bytes = left.TotalSummary().m_bytes;
    if (left_bytes == offset) {
        return {std::move(left), std::move(right)};
    }

    const auto hit = right.Seek([](const TextSummary &s) { return s.m_bytes > 0U; });
    const auto split_in_piece = static_cast<std::uint32_t>(offset - left_bytes);
    const auto [pl, pr] = split_piece(*m_pool, hit->m_item, split_in_piece);

    const auto first_len = hit->m_item.m_summary.m_bytes;
    auto [ignored, tail] =
        right.SplitAt([first_len](const TextSummary &s) { return s.m_bytes > first_len; });
    (void)ignored;

    const std::array<Piece, 1> pr_arr{pr};
    return {left.PushBack(pl), PieceTree::Concat(PieceTree::FromItems(pr_arr), tail)};
}

auto TextBuffer::Insert(ByteOffset offset, std::string_view utf8_text)
    -> std::expected<void, BufferError> {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return std::unexpected(BufferError::READ_ONLY_LARGE_FILE);
    }
    if (offset > ByteLength()) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (!IsValidUtf8Boundary(offset)) {
        return std::unexpected(BufferError::INVALID_UTF8_BOUNDARY);
    }
    if (utf8_text.empty()) {
        return {};
    }

    auto [normalized, ignored_eol] = normalize_line_endings(utf8_text);
    (void)ignored_eol;

    const auto slices = m_pool->AppendUtf8(normalized);
    std::vector<Piece> pieces;
    pieces.reserve(slices.size());
    for (const auto &s : slices) {
        pieces.push_back(make_piece(*m_pool, s));
    }
    const auto mid_tree = PieceTree::FromItems(pieces);

    auto [left, right] = SplitTreeAtByte(offset);
    m_tree = PieceTree::Concat(PieceTree::Concat(left, mid_tree), right);
    ++m_version;
    return {};
}

auto TextBuffer::Erase(ByteRange range) -> std::expected<void, BufferError> {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return std::unexpected(BufferError::READ_ONLY_LARGE_FILE);
    }
    if (range.m_end > ByteLength() || range.m_start > range.m_end) {
        return std::unexpected(BufferError::OUT_OF_RANGE);
    }
    if (!IsValidUtf8Boundary(range.m_start) || !IsValidUtf8Boundary(range.m_end)) {
        return std::unexpected(BufferError::INVALID_UTF8_BOUNDARY);
    }
    if (range.IsEmpty()) {
        return {};
    }

    auto [before, after_start] = SplitTreeAtByte(range.m_start);
    // Split `after_start` at `range.Length()` without mutating m_tree yet.
    TextBuffer temp_tail;
    temp_tail.m_pool = m_pool;
    temp_tail.m_tree = std::move(after_start);
    auto [erased, after_end] = temp_tail.SplitTreeAtByte(range.Length());
    (void)erased;

    m_tree = PieceTree::Concat(before, after_end);
    ++m_version;
    return {};
}

auto TextBuffer::Replace(ByteRange range, std::string_view utf8_text)
    -> std::expected<void, BufferError> {
    if (auto res = Erase(range); !res) {
        return std::unexpected(res.error());
    }
    return Insert(range.m_start, utf8_text);
}

auto TextBuffer::RestoreTree(PieceTree tree) -> std::expected<void, BufferError> {
    if (m_mode == BufferMode::READ_ONLY_PAGED) {
        return std::unexpected(BufferError::READ_ONLY_LARGE_FILE);
    }
    m_tree = std::move(tree);
    ++m_version;
    return {};
}

}  // namespace uyawa::core
