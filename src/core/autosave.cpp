// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/autosave.cpp
// Purpose:     Debounced & focus-loss AutosaveController implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/autosave.hpp"

#include <algorithm>

#include "uyawa/platform/fs_atomic.hpp"

namespace uyawa::core {

void AutosaveController::NotifyEdit(TimePoint now) noexcept {
    m_last_edit_time = now;
}

AutosaveOutcome AutosaveController::Evaluate(const CommandBus &bus,
                                             const std::optional<std::filesystem::path> &file_path,
                                             AutosaveTrigger trigger,
                                             TimePoint now) const noexcept {
    if (!bus.IsDirty()) {
        return AutosaveOutcome::SKIPPED_CLEAN;
    }
    if (!file_path.has_value() || file_path->empty()) {
        return AutosaveOutcome::SKIPPED_UNTITLED;
    }
    if (bus.Buffer().Mode() == BufferMode::READ_ONLY_PAGED) {
        return AutosaveOutcome::SKIPPED_DISABLED;
    }

    if (trigger == AutosaveTrigger::MANUAL_FLUSH) {
        return AutosaveOutcome::SAVED;
    }

    switch (m_config.m_mode) {
        case AutosaveMode::OFF:
            return AutosaveOutcome::SKIPPED_DISABLED;
        case AutosaveMode::ON_FOCUS_LOSS:
            if (trigger != AutosaveTrigger::FOCUS_LOST) {
                return AutosaveOutcome::SKIPPED_DEBOUNCED;
            }
            break;
        case AutosaveMode::AFTER_DELAY:
            if (trigger == AutosaveTrigger::TIMER_TICK && m_last_edit_time.has_value()) {
                if ((now - *m_last_edit_time) < m_config.m_delay) {
                    return AutosaveOutcome::SKIPPED_DEBOUNCED;
                }
            }
            break;
    }

    if (m_backoff_until.has_value() && now < *m_backoff_until) {
        return AutosaveOutcome::SKIPPED_BACKOFF;
    }
    return AutosaveOutcome::SAVED;
}

auto AutosaveController::Tick(CommandBus &bus,
                              const std::optional<std::filesystem::path> &file_path,
                              AutosaveTrigger trigger, TimePoint now)
    -> std::expected<AutosaveOutcome, IoError> {
    const auto decision = Evaluate(bus, file_path, trigger, now);
    if (decision != AutosaveOutcome::SAVED) {
        return decision;
    }

    const auto sync_policy = (trigger == AutosaveTrigger::MANUAL_FLUSH)
                                 ? uyawa::platform::SyncPolicy::FSYNC_DATA_AND_DIR
                                 : uyawa::platform::SyncPolicy::FLUSH_ONLY;

    const std::string payload = bus.Buffer().SerializeForDisk();
    auto write_res = uyawa::platform::write_file_atomic(*file_path, payload, sync_policy);
    if (!write_res) {
        ++m_consecutive_failures;
        const std::uint32_t shift = std::min<std::uint32_t>(m_consecutive_failures - 1U, 5U);
        const auto scaled = m_config.m_initial_backoff * (1U << shift);
        const auto capped = std::min(scaled, m_config.m_max_backoff);
        m_backoff_until = now + capped;
        return std::unexpected(write_res.error());
    }

    m_consecutive_failures = 0U;
    m_backoff_until = std::nullopt;
    bus.MarkSaved();
    return AutosaveOutcome::SAVED;
}

}  // namespace uyawa::core
