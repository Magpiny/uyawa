// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_sum_tree.cpp
// Purpose:     Unit and randomized tests for SumTree (B=16), SlabPool, and UTF-8/16 math
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "uyawa/core/piece_summary.hpp"
#include "uyawa/core/slab_allocator.hpp"
#include "uyawa/core/sum_tree.hpp"

namespace {

using uyawa::core::Piece;
using uyawa::core::Point;
using uyawa::core::SlabPool;
using uyawa::core::SumTree;
using uyawa::core::TextSummary;
using uyawa::core::Utf16Point;
using PieceTree = SumTree<Piece, TextSummary, 16>;

[[nodiscard]] std::string materialize_tree(const SlabPool &pool, const PieceTree &tree) {
    std::string out;
    out.reserve(tree.TotalSummary().m_bytes);
    tree.ForEachWhile([&](const Piece &p) {
        out.append(pool.SliceView(p.m_slice));
        return true;
    });
    return out;
}

/// @brief Reference insert helper exercising SplitAt + split_piece + Concat on PieceTree.
[[nodiscard]] PieceTree insert_at_byte(SlabPool &pool, const PieceTree &tree,
                                       std::uint64_t byte_offset, std::string_view text) {
    if (text.empty()) {
        return tree;
    }

    const auto new_slices = pool.AppendUtf8(text);
    std::vector<Piece> new_pieces;
    new_pieces.reserve(new_slices.size());
    for (const auto &s : new_slices) {
        new_pieces.push_back(uyawa::core::make_piece(pool, s));
    }
    const auto mid_tree = PieceTree::FromItems(new_pieces);

    if (tree.IsEmpty()) {
        return mid_tree;
    }
    if (byte_offset >= tree.TotalSummary().m_bytes) {
        return PieceTree::Concat(tree, mid_tree);
    }

    auto [left, right] =
        tree.SplitAt([byte_offset](const TextSummary &s) { return s.m_bytes > byte_offset; });

    const auto left_bytes = left.TotalSummary().m_bytes;
    if (left_bytes == byte_offset) {
        return PieceTree::Concat(PieceTree::Concat(left, mid_tree), right);
    }

    // Split the first piece of `right` at the exact intra-piece byte offset.
    const auto split_in_piece = static_cast<std::uint32_t>(byte_offset - left_bytes);
    const auto first_hit = right.Seek([](const TextSummary &s) { return s.m_bytes > 0U; });
    REQUIRE(first_hit.has_value());
    const auto [piece_left, piece_right] =
        uyawa::core::split_piece(pool, first_hit->m_item, split_in_piece);

    const auto first_len = first_hit->m_item.m_summary.m_bytes;
    auto [ignored_first, tail_right] =
        right.SplitAt([first_len](const TextSummary &s) { return s.m_bytes > first_len; });
    (void)ignored_first;

    auto res = left.PushBack(piece_left);
    res = PieceTree::Concat(res, mid_tree);
    res = res.PushBack(piece_right);
    return PieceTree::Concat(res, tail_right);
}

[[nodiscard]] PieceTree erase_byte_range(const SlabPool &pool, const PieceTree &tree,
                                         std::uint64_t start, std::uint64_t end) {
    if (start >= end || tree.IsEmpty()) {
        return tree;
    }

    auto split_exact = [&](const PieceTree &t,
                           std::uint64_t offset) -> std::pair<PieceTree, PieceTree> {
        if (offset == 0U) {
            return {PieceTree{}, t};
        }
        if (offset >= t.TotalSummary().m_bytes) {
            return {t, PieceTree{}};
        }
        auto [l, r] = t.SplitAt([offset](const TextSummary &s) { return s.m_bytes > offset; });
        const auto l_bytes = l.TotalSummary().m_bytes;
        if (l_bytes == offset) {
            return {l, r};
        }
        const auto hit = r.Seek([](const TextSummary &s) { return s.m_bytes > 0U; });
        REQUIRE(hit.has_value());
        const auto [pl, pr] = uyawa::core::split_piece(
            pool, hit->m_item, static_cast<std::uint32_t>(offset - l_bytes));
        const auto fl = hit->m_item.m_summary.m_bytes;
        auto [drop, tail] = r.SplitAt([fl](const TextSummary &s) { return s.m_bytes > fl; });
        (void)drop;
        return {l.PushBack(pl), PieceTree::Concat(PieceTree::FromItems(std::array{pr}), tail)};
    };

    auto [before, after_start] = split_exact(tree, start);
    auto [erased, after_end] = split_exact(after_start, end - start);
    (void)erased;
    return PieceTree::Concat(before, after_end);
}

}  // namespace

TEST_CASE("TextSummary monoid is associative across ASCII, CJK, and emoji surrogates",
          "[core][summary]") {
    const std::string a = "alpha\nbeta é";
    const std::string b = "🚀\n漢字 line";
    const std::string c = " tail\nend";

    const auto sa = uyawa::core::compute_text_summary(a);
    const auto sb = uyawa::core::compute_text_summary(b);
    const auto sc = uyawa::core::compute_text_summary(c);
    const auto all = uyawa::core::compute_text_summary(a + b + c);

    const auto lhs = TextSummary::Combine(TextSummary::Combine(sa, sb), sc);
    const auto rhs = TextSummary::Combine(sa, TextSummary::Combine(sb, sc));

    CHECK(lhs == all);
    CHECK(rhs == all);
    CHECK(all.m_lines == 3U);
    // "🚀" is 4 UTF-8 bytes and 2 UTF-16 code units.
    CHECK(uyawa::core::compute_text_summary("🚀").m_bytes == 4U);
    CHECK(uyawa::core::compute_text_summary("🚀").m_utf16_units == 2U);
}

TEST_CASE("SlabPool preserves UTF-8 codepoint boundaries across 64-byte forced slabs",
          "[core][slabs]") {
    SlabPool pool(64U);
    std::string payload;
    for (int i = 0; i < 40; ++i) {
        payload += "🚀漢字é";  // 4 + 3 + 3 + 2 = 12 bytes
    }

    const auto slices = pool.IngestBytes(std::span<const char>(payload.data(), payload.size()));
    REQUIRE(slices.size() > 5U);

    std::string rebuilt;
    for (const auto &s : slices) {
        const auto view = pool.SliceView(s);
        // First byte of every slab must never be a UTF-8 continuation byte (10xxxxxx).
        CHECK((static_cast<unsigned char>(view.front()) & 0xC0U) != 0x80U);
        rebuilt.append(view);
    }
    CHECK(rebuilt == payload);
}

TEST_CASE("SumTree bulk build, copy-on-write snapshot immutability, and Seek", "[core][sumtree]") {
    SlabPool pool(128U);
    std::vector<Piece> pieces;
    std::string expected;

    for (int i = 0; i < 600; ++i) {
        const std::string line = "line_" + std::to_string(i) + "_🚀\n";
        expected += line;
        for (const auto &s : pool.AppendUtf8(line)) {
            pieces.push_back(uyawa::core::make_piece(pool, s));
        }
    }

    const auto tree = PieceTree::FromItems(pieces);
    const auto snapshot = tree;  // O(1) copy-on-write clone

    CHECK(tree.Size() == pieces.size());
    CHECK(tree.Height() <= 3U);
    CHECK(tree.TotalSummary() == uyawa::core::compute_text_summary(expected));
    CHECK(materialize_tree(pool, tree) == expected);

    // Mutate `edited` and prove `snapshot` stays bit-for-bit identical.
    const auto edited = insert_at_byte(pool, tree, 100U, "INSERTED_CHUNK\n");
    CHECK(materialize_tree(pool, snapshot) == expected);
    CHECK(materialize_tree(pool, edited).size() == expected.size() + 15U);

    // Seek line 350 directly in O(log_16 N).
    const auto line_hit = tree.Seek([](const TextSummary &s) { return s.m_lines >= 350U; });
    REQUIRE(line_hit.has_value());
    CHECK(line_hit->m_prefix_summary.m_lines <= 350U);
}

TEST_CASE("SumTree survives 2,000 randomized insert and erase operations vs std::string oracle",
          "[core][sumtree][stress]") {
    SlabPool pool(256U);
    PieceTree tree;
    std::string oracle;

    std::mt19937 rng(0x55A4A123U);
    const std::array<std::string_view, 6> tokens{"abc", "\n", "def\nghi", "é", "漢", "🚀"};

    for (int step = 0; step < 2000; ++step) {
        const bool do_insert = oracle.empty() || (rng() % 100U) < 62U;
        if (do_insert) {
            // Pick a valid UTF-8 boundary in `oracle`.
            std::size_t pos = rng() % (oracle.size() + 1U);
            while (pos < oracle.size() &&
                   (static_cast<unsigned char>(oracle[pos]) & 0xC0U) == 0x80U) {
                ++pos;
            }
            const auto tok = tokens[rng() % tokens.size()];
            oracle.insert(pos, tok);
            tree = insert_at_byte(pool, tree, pos, tok);
        } else {
            std::size_t start = rng() % oracle.size();
            while (start > 0 && (static_cast<unsigned char>(oracle[start]) & 0xC0U) == 0x80U) {
                --start;
            }
            const std::size_t max_len = std::min<std::size_t>(oracle.size() - start, 24U);
            std::size_t end = start + 1U + (rng() % max_len);
            while (end < oracle.size() &&
                   (static_cast<unsigned char>(oracle[end]) & 0xC0U) == 0x80U) {
                ++end;
            }
            oracle.erase(start, end - start);
            tree = erase_byte_range(pool, tree, start, end);
        }

        REQUIRE(tree.TotalSummary() == uyawa::core::compute_text_summary(oracle));
    }

    CHECK(materialize_tree(pool, tree) == oracle);
}

TEST_CASE("Local UTF-8 and UTF-16 coordinate helpers round-trip surrogate pairs accurately",
          "[core][utf16]") {
    const std::string_view sample = "a🚀b\n漢字c";
    // Line 0: 'a'(1b,1u16), '🚀'(4b,2u16), 'b'(1b,1u16) -> total 6 bytes, 4 UTF-16 units before
    // '\n'.
    CHECK(uyawa::core::local_byte_to_point(sample, 5U) == Point{0U, 5U});
    CHECK(uyawa::core::local_byte_to_utf16_point(sample, 5U) == Utf16Point{0U, 3U});
    CHECK(uyawa::core::local_utf16_point_to_byte(sample, Utf16Point{0U, 3U}) == 5U);

    // Line 1 starts at byte 7 ("漢字c"): '漢' is 3 bytes / 1 UTF-16 unit.
    CHECK(uyawa::core::local_byte_to_point(sample, 10U) == Point{1U, 3U});
    CHECK(uyawa::core::local_byte_to_utf16_point(sample, 10U) == Utf16Point{1U, 1U});
    CHECK(uyawa::core::local_utf16_point_to_byte(sample, Utf16Point{1U, 1U}) == 10U);
    CHECK(uyawa::core::local_point_to_byte(sample, Point{1U, 3U}) == 10U);
}
