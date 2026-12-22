// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_i18n_catalogs.cpp
// Purpose:     Verification of GNU Gettext .po parser & all 7 language catalogs
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>

#include "uyawa/services/i18n_service.hpp"

TEST_CASE("All 7 GNU Gettext .po catalogs load and translate core UI strings", "[i18n][po]") {
    const std::filesystem::path po_dir(UYAWA_PO_DIR);
    REQUIRE(std::filesystem::is_directory(po_dir));

    uyawa::services::I18nService svc;

    // English is the default fallback.
    REQUIRE(svc.SetLanguage("en", po_dir));
    CHECK(svc.Translate("&File") == "&File");
    CHECK_FALSE(svc.IsRtl());

    // Arabic (RTL), Hindi, Swahili, French, Portuguese, Russian
    REQUIRE(svc.SetLanguage("ar", po_dir));
    CHECK(svc.IsRtl());
    CHECK(svc.EntryCount() >= 45U);
    CHECK(svc.Translate("&File") == "ملف");

    REQUIRE(svc.SetLanguage("hi", po_dir));
    CHECK(svc.EntryCount() >= 45U);
    CHECK(svc.Translate("&File") == "फ़ाइल");

    REQUIRE(svc.SetLanguage("sw", po_dir));
    CHECK(svc.EntryCount() >= 45U);
    CHECK(svc.Translate("&File") == "&Faili");

    REQUIRE(svc.SetLanguage("fr", po_dir));
    CHECK(svc.EntryCount() >= 45U);
    CHECK(svc.Translate("&File") == "&Fichier");

    REQUIRE(svc.SetLanguage("pt", po_dir));
    CHECK(svc.EntryCount() >= 45U);
    CHECK(svc.Translate("&File") == "&Arquivo");

    REQUIRE(svc.SetLanguage("ru", po_dir));
    CHECK(svc.EntryCount() >= 45U);
    CHECK(svc.Translate("&File") == "&Файл");

    // Unknown string cleanly falls back to English msgid.
    CHECK(svc.Translate("Untranslated Key") == "Untranslated Key");
}
