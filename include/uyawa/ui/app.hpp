// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/app.hpp
// Purpose:     Uyawa wxApp entry point with Win32 dark mode & CLI initialization
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/app.h>

namespace uyawa::ui {

class UyawaApp final : public wxApp {
   public:
    bool OnInit() override;
    int OnRun() override;

   private:
    bool m_exit_immediately{false};
};

}  // namespace uyawa::ui
