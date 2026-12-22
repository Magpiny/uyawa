// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/slab_allocator.cpp
// Purpose:     Immutable 64 KB text slab pool and append-only UTF-8 edit arena
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/slab_allocator.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace uyawa::core {

namespace {

/// @brief Backs up a split boundary by up to 3 bytes so multi-byte UTF-8 sequences stay intact.
[[nodiscard]] std::size_t clamp_to_utf8_boundary(std::span<const char> data,
                                                 std::size_t max_chunk) noexcept {
    if (max_chunk >= data.size()) {
        return data.size();
    }
    std::size_t cut = max_chunk;
    // Continuation bytes match 10xxxxxx (0x80..0xBF); back up to the leading byte.
    std::size_t back = 0;
    while (cut > 0 && back < 4 && (static_cast<unsigned char>(data[cut]) & 0xC0U) == 0x80U) {
        --cut;
        ++back;
    }
    return cut == 0 ? max_chunk : cut;
}

}  // namespace

SlabPool::SlabPool(std::uint32_t slab_capacity) : m_slab_capacity(slab_capacity) {
    if (slab_capacity < 64U) {
        throw std::invalid_argument("SlabPool: slab_capacity must be at least 64 bytes");
    }
}

SlabId SlabPool::AllocateSlab(std::uint32_t capacity) {
    SlabBlock block;
    block.m_data = std::make_unique<char[]>(capacity);
    block.m_capacity = capacity;
    block.m_used = 0;

    const auto id = static_cast<SlabId>(m_slabs.size());
    m_slabs.push_back(std::move(block));
    m_total_allocated += capacity;
    return id;
}

std::vector<SlabSlice> SlabPool::IngestBytes(std::span<const char> data) {
    std::vector<SlabSlice> slices;
    if (data.empty()) {
        return slices;
    }

    slices.reserve((data.size() / m_slab_capacity) + 1U);
    std::size_t pos = 0;
    while (pos < data.size()) {
        const auto remaining = data.subspan(pos);
        const auto chunk_len =
            static_cast<std::uint32_t>(clamp_to_utf8_boundary(remaining, m_slab_capacity));

        const SlabId id = AllocateSlab(chunk_len);
        auto &slab = m_slabs[id];
        std::memcpy(slab.m_data.get(), remaining.data(), chunk_len);
        slab.m_used = chunk_len;
        m_total_used += chunk_len;

        slices.push_back(SlabSlice{id, 0U, chunk_len});
        pos += chunk_len;
    }
    return slices;
}

std::vector<SlabSlice> SlabPool::AppendUtf8(std::string_view text) {
    std::vector<SlabSlice> slices;
    if (text.empty()) {
        return slices;
    }

    const std::span<const char> bytes(text.data(), text.size());
    std::size_t pos = 0;
    while (pos < bytes.size()) {
        if (!m_has_active_append_slab ||
            m_slabs[m_active_append_slab].m_used == m_slabs[m_active_append_slab].m_capacity) {
            m_active_append_slab = AllocateSlab(m_slab_capacity);
            m_has_active_append_slab = true;
        }

        auto &slab = m_slabs[m_active_append_slab];
        const std::size_t avail = slab.m_capacity - slab.m_used;
        const auto remaining = bytes.subspan(pos);

        // If fewer than 4 bytes remain and the next UTF-8 codepoint won't fit, roll to a fresh
        // slab.
        if (avail < 4U && remaining.size() > avail) {
            m_active_append_slab = AllocateSlab(m_slab_capacity);
            continue;
        }

        const auto chunk_len = static_cast<std::uint32_t>(clamp_to_utf8_boundary(remaining, avail));
        const std::uint32_t start_offset = slab.m_used;
        std::memcpy(slab.m_data.get() + start_offset, remaining.data(), chunk_len);
        slab.m_used += chunk_len;
        m_total_used += chunk_len;

        slices.push_back(SlabSlice{m_active_append_slab, start_offset, chunk_len});
        pos += chunk_len;
    }
    return slices;
}

std::string_view SlabPool::SliceView(SlabId id, std::uint32_t offset, std::uint32_t length) const {
    if (id >= m_slabs.size()) [[unlikely]] {
        throw std::out_of_range("SlabPool::SliceView — slab id out of range");
    }
    const auto &slab = m_slabs[id];
    if (offset > slab.m_used || length > slab.m_used - offset) [[unlikely]] {
        throw std::out_of_range("SlabPool::SliceView — byte slice out of range");
    }
    return std::string_view(slab.m_data.get() + offset, length);
}

}  // namespace uyawa::core
