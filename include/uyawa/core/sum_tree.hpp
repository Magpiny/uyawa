// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/sum_tree.hpp
// Purpose:     Persistent copy-on-write cache-aligned B-Tree SumTree (B = 16)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace uyawa::core {

template<typename Summary>
concept MonoidSummary = std::default_initializable<Summary> && std::copyable<Summary> &&
                        requires(const Summary &a, const Summary &b) {
                            { Summary::Combine(a, b) } -> std::same_as<Summary>;
                        };

template<typename Item, typename Summary>
concept SummarizableItem =
    MonoidSummary<Summary> && std::copyable<Item> && requires(const Item &item) {
        { item.Summary() } -> std::convertible_to<Summary>;
    };

/// @brief Persistent Copy-on-Write B-Tree aggregating monoid summaries at every node.
///
/// Copying a SumTree is O(1) (atomic shared_ptr refcount bump), enabling lock-free
/// background Tree-sitter/search snapshots and instant O(1) undo/redo root restoration.
///
/// @tparam Item             Leaf element satisfying SummarizableItem.
/// @tparam Summary          Associative monoid summary satisfying MonoidSummary.
/// @tparam BranchingFactor  Maximum items/children per node (default 16 for cache locality).
///
/// Thread-safety: Immutable once constructed; concurrent readers on copies are lock-free.
/// Invariant:     Every leaf sits at height 0; every non-root node has [B/2, B] entries.
template<typename Item, typename Summary, std::size_t BranchingFactor = 16>
    requires SummarizableItem<Item, Summary> && (BranchingFactor >= 4)
class SumTree {
   public:
    static constexpr std::size_t MAX_ENTRIES = BranchingFactor;
    static constexpr std::size_t MIN_ENTRIES = BranchingFactor / 2U;

    struct SeekResult {
        Item m_item;
        Summary m_prefix_summary;
        std::size_t m_item_index{0};
    };

    SumTree() = default;
    ~SumTree() = default;

    SumTree(const SumTree &) = default;
    SumTree &operator=(const SumTree &) = default;
    SumTree(SumTree &&) noexcept = default;
    SumTree &operator=(SumTree &&) noexcept = default;

    [[nodiscard]] bool IsEmpty() const noexcept { return m_root == nullptr; }

    [[nodiscard]] std::size_t Size() const noexcept {
        return m_root != nullptr ? m_root->m_item_count : 0U;
    }

    [[nodiscard]] std::uint8_t Height() const noexcept {
        return m_root != nullptr ? m_root->m_height : 0U;
    }

    [[nodiscard]] Summary TotalSummary() const noexcept {
        return m_root != nullptr ? m_root->m_summary : Summary{};
    }

    /// @brief Builds a balanced SumTree bottom-up from a contiguous span of items in O(N).
    [[nodiscard]] static SumTree FromItems(std::span<const Item> items) {
        if (items.empty()) {
            return SumTree{};
        }

        std::vector<NodePtr> level;
        level.reserve((items.size() / MAX_ENTRIES) + 1U);

        std::size_t pos = 0;
        while (pos < items.size()) {
            const std::size_t rem = items.size() - pos;
            std::size_t take = MAX_ENTRIES;
            if (rem <= MAX_ENTRIES) {
                take = rem;
            } else if (rem < MAX_ENTRIES + MIN_ENTRIES) {
                // Split evenly so the final sibling satisfies MIN_ENTRIES.
                take = rem / 2U;
            }
            level.push_back(MakeLeaf(items.subspan(pos, take)));
            pos += take;
        }

        std::uint8_t height = 1U;
        while (level.size() > 1U) {
            std::vector<NodePtr> next_level;
            next_level.reserve((level.size() / MAX_ENTRIES) + 1U);
            std::size_t idx = 0;
            while (idx < level.size()) {
                const std::size_t rem = level.size() - idx;
                std::size_t take = MAX_ENTRIES;
                if (rem <= MAX_ENTRIES) {
                    take = rem;
                } else if (rem < MAX_ENTRIES + MIN_ENTRIES) {
                    take = rem / 2U;
                }
                next_level.push_back(
                    MakeInternal(height, std::span<const NodePtr>(level.data() + idx, take)));
                idx += take;
            }
            level = std::move(next_level);
            ++height;
        }

        return SumTree(std::move(level[0]));
    }

    /// @brief Appends a single item to the right edge in O(log_B N).
    [[nodiscard]] SumTree PushBack(const Item &item) const {
        const std::array<Item, 1> single{item};
        return Concat(*this, FromItems(single));
    }

    /// @brief Concatenates two balanced SumTrees of arbitrary height in O(|h1 - h2|).
    [[nodiscard]] static SumTree Concat(const SumTree &left, const SumTree &right) {
        if (left.IsEmpty()) {
            return right;
        }
        if (right.IsEmpty()) {
            return left;
        }
        return SumTree(ConcatNodes(left.m_root, right.m_root));
    }

    /// @brief Splits this tree at the first item where `pred(prefix_including_item)` is true.
    ///
    /// All items strictly before the matching item go into `first`; the matching item and
    /// all following items go into `second`.
    template<typename Predicate>
        requires std::predicate<Predicate, const Summary &>
    [[nodiscard]] std::pair<SumTree, SumTree> SplitAt(Predicate &&pred) const {
        if (IsEmpty()) {
            return {SumTree{}, SumTree{}};
        }
        Summary running{};
        auto [left_node, right_node] = SplitNode(m_root, running, pred);
        return {SumTree(std::move(left_node)), SumTree(std::move(right_node))};
    }

    /// @brief Locates the first item where `pred(prefix_including_item)` becomes true in O(log_B
    /// N).
    template<typename Predicate>
        requires std::predicate<Predicate, const Summary &>
    [[nodiscard]] std::optional<SeekResult> Seek(Predicate &&pred) const {
        if (IsEmpty()) {
            return std::nullopt;
        }
        if (!pred(m_root->m_summary)) {
            return std::nullopt;
        }

        const Node *node = m_root.get();
        Summary prefix = Summary{};
        std::size_t item_index = 0U;

        while (node->m_height > 0U) {
            const auto &internal = std::get<InternalData>(node->m_data);
            bool descended = false;
            for (std::uint8_t i = 0U; i < internal.m_len; ++i) {
                const auto &child = internal.m_children[i];
                const auto next = Summary::Combine(prefix, child->m_summary);
                if (pred(next)) {
                    node = child.get();
                    descended = true;
                    break;
                }
                prefix = next;
                item_index += child->m_item_count;
            }
            if (!descended) {
                return std::nullopt;
            }
        }

        const auto &leaf = std::get<LeafData>(node->m_data);
        for (std::uint8_t i = 0U; i < leaf.m_len; ++i) {
            const auto &item = leaf.m_items[i];
            const auto next = Summary::Combine(prefix, item.Summary());
            if (pred(next)) {
                return SeekResult{item, prefix, item_index};
            }
            prefix = next;
            ++item_index;
        }
        return std::nullopt;
    }

    /// @brief Visits every leaf item left-to-right; stops early if `fn(item)` returns false.
    template<typename Visitor>
    void ForEachWhile(Visitor &&fn) const {
        if (m_root != nullptr) {
            VisitNode(m_root.get(), fn);
        }
    }

   private:
    struct Node;
    using NodePtr = std::shared_ptr<const Node>;

    struct LeafData {
        std::array<Item, MAX_ENTRIES> m_items{};
        std::uint8_t m_len{0};
    };

    struct InternalData {
        std::array<NodePtr, MAX_ENTRIES> m_children{};
        std::uint8_t m_len{0};
    };

    struct Node {
        std::uint8_t m_height{0};
        Summary m_summary{};
        std::size_t m_item_count{0};
        std::variant<LeafData, InternalData> m_data{LeafData{}};
    };

    explicit SumTree(NodePtr root) noexcept : m_root(std::move(root)) {}

    [[nodiscard]] static NodePtr MakeLeaf(std::span<const Item> items) {
        auto node = std::make_shared<Node>();
        node->m_height = 0U;
        LeafData leaf;
        leaf.m_len = static_cast<std::uint8_t>(items.size());

        Summary sum{};
        for (std::size_t i = 0; i < items.size(); ++i) {
            leaf.m_items[i] = items[i];
            sum = Summary::Combine(sum, items[i].Summary());
        }
        node->m_summary = sum;
        node->m_item_count = items.size();
        node->m_data = std::move(leaf);
        return node;
    }

    [[nodiscard]] static NodePtr MakeInternal(std::uint8_t height,
                                              std::span<const NodePtr> children) {
        auto node = std::make_shared<Node>();
        node->m_height = height;
        InternalData internal;
        internal.m_len = static_cast<std::uint8_t>(children.size());

        Summary sum{};
        std::size_t count = 0U;
        for (std::size_t i = 0; i < children.size(); ++i) {
            internal.m_children[i] = children[i];
            sum = Summary::Combine(sum, children[i]->m_summary);
            count += children[i]->m_item_count;
        }
        node->m_summary = sum;
        node->m_item_count = count;
        node->m_data = std::move(internal);
        return node;
    }

    /// @brief Joins two nodes of identical height into 1 or 2 valid nodes of that same height.
    [[nodiscard]] static std::pair<NodePtr, NodePtr> JoinSameHeight(const NodePtr &a,
                                                                    const NodePtr &b) {
        if (a->m_height == 0U) {
            const auto &la = std::get<LeafData>(a->m_data);
            const auto &lb = std::get<LeafData>(b->m_data);
            const std::size_t tot = static_cast<std::size_t>(la.m_len) + lb.m_len;

            if (tot <= MAX_ENTRIES) {
                std::array<Item, MAX_ENTRIES> merged{};
                for (std::size_t i = 0; i < la.m_len; ++i) {
                    merged[i] = la.m_items[i];
                }
                for (std::size_t i = 0; i < lb.m_len; ++i) {
                    merged[la.m_len + i] = lb.m_items[i];
                }
                return {MakeLeaf(std::span<const Item>(merged.data(), tot)), nullptr};
            }
            if (la.m_len >= MIN_ENTRIES && lb.m_len >= MIN_ENTRIES) {
                return {a, b};
            }
            // Rebalance across two leaves so both satisfy MIN_ENTRIES.
            std::array<Item, MAX_ENTRIES * 2U> combined{};
            for (std::size_t i = 0; i < la.m_len; ++i) {
                combined[i] = la.m_items[i];
            }
            for (std::size_t i = 0; i < lb.m_len; ++i) {
                combined[la.m_len + i] = lb.m_items[i];
            }
            const std::size_t left_count = tot / 2U;
            return {
                MakeLeaf(std::span<const Item>(combined.data(), left_count)),
                MakeLeaf(std::span<const Item>(combined.data() + left_count, tot - left_count))};
        }

        const auto &ia = std::get<InternalData>(a->m_data);
        const auto &ib = std::get<InternalData>(b->m_data);
        const std::size_t tot = static_cast<std::size_t>(ia.m_len) + ib.m_len;
        const std::uint8_t h = a->m_height;

        if (tot <= MAX_ENTRIES) {
            std::array<NodePtr, MAX_ENTRIES> merged{};
            for (std::size_t i = 0; i < ia.m_len; ++i) {
                merged[i] = ia.m_children[i];
            }
            for (std::size_t i = 0; i < ib.m_len; ++i) {
                merged[ia.m_len + i] = ib.m_children[i];
            }
            return {MakeInternal(h, std::span<const NodePtr>(merged.data(), tot)), nullptr};
        }
        if (ia.m_len >= MIN_ENTRIES && ib.m_len >= MIN_ENTRIES) {
            return {a, b};
        }

        std::array<NodePtr, MAX_ENTRIES * 2U> combined{};
        for (std::size_t i = 0; i < ia.m_len; ++i) {
            combined[i] = ia.m_children[i];
        }
        for (std::size_t i = 0; i < ib.m_len; ++i) {
            combined[ia.m_len + i] = ib.m_children[i];
        }
        const std::size_t left_count = tot / 2U;
        return {MakeInternal(h, std::span<const NodePtr>(combined.data(), left_count)),
                MakeInternal(
                    h, std::span<const NodePtr>(combined.data() + left_count, tot - left_count))};
    }

    [[nodiscard]] static std::pair<NodePtr, NodePtr> ConcatRecursive(const NodePtr &a,
                                                                     const NodePtr &b) {
        if (a->m_height == b->m_height) {
            return JoinSameHeight(a, b);
        }

        if (a->m_height > b->m_height) {
            const auto &ia = std::get<InternalData>(a->m_data);
            auto [joined_first, joined_second] = ConcatRecursive(ia.m_children[ia.m_len - 1U], b);

            std::array<NodePtr, MAX_ENTRIES + 1U> children{};
            std::size_t count = 0U;
            for (std::uint8_t i = 0U; i + 1U < ia.m_len; ++i) {
                children[count++] = ia.m_children[i];
            }
            children[count++] = std::move(joined_first);
            if (joined_second != nullptr) {
                children[count++] = std::move(joined_second);
            }

            if (count <= MAX_ENTRIES) {
                return {MakeInternal(a->m_height, std::span<const NodePtr>(children.data(), count)),
                        nullptr};
            }
            const std::size_t left_count = count / 2U;
            return {
                MakeInternal(a->m_height, std::span<const NodePtr>(children.data(), left_count)),
                MakeInternal(a->m_height, std::span<const NodePtr>(children.data() + left_count,
                                                                   count - left_count))};
        }

        const auto &ib = std::get<InternalData>(b->m_data);
        auto [joined_first, joined_second] = ConcatRecursive(a, ib.m_children[0]);

        std::array<NodePtr, MAX_ENTRIES + 1U> children{};
        std::size_t count = 0U;
        children[count++] = std::move(joined_first);
        if (joined_second != nullptr) {
            children[count++] = std::move(joined_second);
        }
        for (std::uint8_t i = 1U; i < ib.m_len; ++i) {
            children[count++] = ib.m_children[i];
        }

        if (count <= MAX_ENTRIES) {
            return {MakeInternal(b->m_height, std::span<const NodePtr>(children.data(), count)),
                    nullptr};
        }
        const std::size_t left_count = count / 2U;
        return {MakeInternal(b->m_height, std::span<const NodePtr>(children.data(), left_count)),
                MakeInternal(b->m_height, std::span<const NodePtr>(children.data() + left_count,
                                                                   count - left_count))};
    }

    [[nodiscard]] static NodePtr ConcatNodes(const NodePtr &a, const NodePtr &b) {
        if (a == nullptr) {
            return b;
        }
        if (b == nullptr) {
            return a;
        }
        auto [first, second] = ConcatRecursive(a, b);
        if (second == nullptr) {
            return first;
        }
        const std::array<NodePtr, 2> roots{std::move(first), std::move(second)};
        return MakeInternal(static_cast<std::uint8_t>(roots[0]->m_height + 1U), roots);
    }

    template<typename Predicate>
    [[nodiscard]] static std::pair<NodePtr, NodePtr> SplitNode(const NodePtr &node,
                                                               Summary &running, Predicate &pred) {
        if (node->m_height == 0U) {
            const auto &leaf = std::get<LeafData>(node->m_data);
            std::size_t split = leaf.m_len;
            for (std::uint8_t i = 0U; i < leaf.m_len; ++i) {
                const auto next = Summary::Combine(running, leaf.m_items[i].Summary());
                if (pred(next)) {
                    split = i;
                    break;
                }
                running = next;
            }
            NodePtr left_leaf =
                split > 0U ? MakeLeaf(std::span<const Item>(leaf.m_items.data(), split)) : nullptr;
            NodePtr right_leaf = split < leaf.m_len
                                     ? MakeLeaf(std::span<const Item>(leaf.m_items.data() + split,
                                                                      leaf.m_len - split))
                                     : nullptr;
            return {std::move(left_leaf), std::move(right_leaf)};
        }

        const auto &internal = std::get<InternalData>(node->m_data);
        std::uint8_t split = internal.m_len;
        for (std::uint8_t i = 0U; i < internal.m_len; ++i) {
            const auto next = Summary::Combine(running, internal.m_children[i]->m_summary);
            if (pred(next)) {
                split = i;
                break;
            }
            running = next;
        }

        if (split == internal.m_len) {
            return {node, nullptr};
        }

        auto [mid_left, mid_right] = SplitNode(internal.m_children[split], running, pred);

        NodePtr left_acc = nullptr;
        for (std::uint8_t i = 0U; i < split; ++i) {
            left_acc = ConcatNodes(left_acc, internal.m_children[i]);
        }
        left_acc = ConcatNodes(left_acc, mid_left);

        NodePtr right_acc = mid_right;
        for (std::uint8_t i = static_cast<std::uint8_t>(split + 1U); i < internal.m_len; ++i) {
            right_acc = ConcatNodes(right_acc, internal.m_children[i]);
        }
        return {std::move(left_acc), std::move(right_acc)};
    }

    template<typename Visitor>
    static bool VisitNode(const Node *node, Visitor &fn) {
        if (node->m_height == 0U) {
            const auto &leaf = std::get<LeafData>(node->m_data);
            for (std::uint8_t i = 0U; i < leaf.m_len; ++i) {
                if (!fn(leaf.m_items[i])) {
                    return false;
                }
            }
            return true;
        }
        const auto &internal = std::get<InternalData>(node->m_data);
        for (std::uint8_t i = 0U; i < internal.m_len; ++i) {
            if (!VisitNode(internal.m_children[i].get(), fn)) {
                return false;
            }
        }
        return true;
    }

    NodePtr m_root;
};

}  // namespace uyawa::core
