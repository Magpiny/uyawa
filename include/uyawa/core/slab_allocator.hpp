// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/slab_allocator.hpp
// Purpose:     Immutable 64 KB text slab pool and append-only UTF-8 edit arena
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "uyawa/core/types.hpp"

namespace uyawa::core {

inline constexpr std::uint32_t DEFAULT_SLAB_CAPACITY = 65536U;  // 64 KB immutable slabs

/// @brief Contiguous reference to bytes inside a SlabPool slab.
struct SlabSlice {
    SlabId m_slab_id{0};
    std::uint32_t m_offset{0};
    std::uint32_t m_length{0};
};

/// @brief Manages immutable loaded file slabs and chunked append-only edit slabs.
///
/// Once bytes are written into a slab, their address and content never change,
/// allowing O(1) copy-on-write SumTree snapshots and lock-free worker reads.
///
/// Thread-safety: Reads via SliceView() are thread-safe for existing SlabIds;
///                IngestBytes() and AppendUtf8() are called on the owning thread.
/// Invariant:     Every SlabSlice returned stays valid for the lifetime of the SlabPool.
class SlabPool {
   public:
    explicit SlabPool(std::uint32_t slab_capacity = DEFAULT_SLAB_CAPACITY);
    ~SlabPool() = default;

    SlabPool(const SlabPool &) = delete;
    SlabPool &operator=(const SlabPool &) = delete;
    SlabPool(SlabPool &&) noexcept = default;
    SlabPool &operator=(SlabPool &&) noexcept = default;

    /// @brief Copies file bytes into 64 KB immutable slabs without splitting UTF-8 codepoints.
    [[nodiscard]] std::vector<SlabSlice> IngestBytes(std::span<const char> data);

    /// @brief Appends newly typed/pasted UTF-8 bytes into the append-only arena.
    [[nodiscard]] std::vector<SlabSlice> AppendUtf8(std::string_view text);

    /// @brief Returns a bounds-checked read-only view into an existing slab.
    [[nodiscard]] std::string_view SliceView(SlabId id, std::uint32_t offset,
                                             std::uint32_t length) const;

    [[nodiscard]] std::string_view SliceView(const SlabSlice &slice) const {
        return SliceView(slice.m_slab_id, slice.m_offset, slice.m_length);
    }

    [[nodiscard]] std::size_t SlabCount() const noexcept { return m_slabs.size(); }
    [[nodiscard]] std::size_t TotalAllocatedBytes() const noexcept { return m_total_allocated; }
    [[nodiscard]] std::size_t TotalUsedBytes() const noexcept { return m_total_used; }

   private:
    struct SlabBlock {
        std::unique_ptr<char[]> m_data;
        std::uint32_t m_capacity{0};
        std::uint32_t m_used{0};
    };

    [[nodiscard]] SlabId AllocateSlab(std::uint32_t capacity);

    std::uint32_t m_slab_capacity{DEFAULT_SLAB_CAPACITY};
    std::vector<SlabBlock> m_slabs;
    SlabId m_active_append_slab{0};
    bool m_has_active_append_slab{false};
    std::size_t m_total_allocated{0};
    std::size_t m_total_used{0};
};

}  // namespace uyawa::core
