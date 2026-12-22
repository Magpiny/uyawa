// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/extensions_dialog.cpp
// Purpose:     Stage 1.3 MDL Extensions & Plugin Host Manager dialog
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/extensions_dialog.hpp"

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/filedlg.h>
#include <wx/listbox.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/statline.h>
#include <wx/stattext.h>

#include <format>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] std::string kind_label(uyawa::plugin::PluginKind kind) {
    switch (kind) {
        case uyawa::plugin::PluginKind::NATIVE_C_ABI:
            return "Native C-ABI";
        case uyawa::plugin::PluginKind::WASM_WASI:
            return "WASM/WASI";
        case uyawa::plugin::PluginKind::DECLARATIVE_PACK:
            return "Declarative Pack";
    }
    return "Extension";
}

}  // namespace

void show_extensions_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                            uyawa::plugin::PluginHost &host,
                            const std::filesystem::path &plugins_dir) {
    const auto &ui = registry.Active().m_ui;
    wxDialog dlg(parent, wxID_ANY, "Extensions & Plugins — Uyawa", wxDefaultPosition,
                 wxSize(620, 440), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *root = new wxBoxSizer(wxVERTICAL);

    auto *heading = new wxStaticText(&dlg, wxID_ANY, "Uyawa Plugin Host (ABI v1)");
    wxFont hf = heading->GetFont();
    hf.SetPointSize(hf.GetPointSize() + 2);
    hf.SetWeight(wxFONTWEIGHT_BOLD);
    heading->SetFont(hf);
    heading->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(heading, 0, wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(14));

    auto *dir_lbl = new wxStaticText(
        &dlg, wxID_ANY,
        wxString::FromUTF8("Plugins directory: " +
                           (plugins_dir.empty() ? "(unavailable)" : plugins_dir.string())));
    dir_lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    root->Add(dir_lbl, 0, wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, dlg.FromDIP(10));

    auto *list = new wxListBox(&dlg, wxID_ANY);
    list->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    list->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(12));

    auto populate = [&]() {
        list->Clear();
        const auto &loaded = host.LoadedPlugins();
        for (const auto &p : loaded) {
            list->Append(
                wxString::FromUTF8(std::format("[ACTIVE] {} v{} ({}) — {}", p.m_display_name,
                                               p.m_semver, kind_label(p.m_kind), p.m_id)));
        }
        const auto discovered = host.DiscoverManifests(plugins_dir);
        for (const auto &d : discovered) {
            if (!d.m_loaded) {
                list->Append(
                    wxString::FromUTF8(std::format("[AVAILABLE] {} v{} ({}) — {}", d.m_display_name,
                                                   d.m_semver, kind_label(d.m_kind), d.m_id)));
            }
        }
        if (list->GetCount() == 0U) {
            list->Append(
                "No plugins installed yet. Drop plugin folders in the plugins directory "
                "or load a native .so/.dll plugin.");
        }
    };
    populate();

    root->Add(new wxStaticLine(&dlg), 0, wxEXPAND | wxLEFT | wxRIGHT, dlg.FromDIP(12));

    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    auto *load_btn = new wxButton(&dlg, wxID_ANY, "Load Native Plugin...");
    load_btn->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
#ifdef _WIN32
        const char *wild = "Uyawa Native Plugins (*.dll)|*.dll|All files (*.*)|*.*";
#else
        const char *wild = "Uyawa Native Plugins (*.so)|*.so|All files (*.*)|*.*";
#endif
        wxFileDialog fd(&dlg, "Load Native Uyawa Plugin", wxString::FromUTF8(plugins_dir.string()),
                        "", wild, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (fd.ShowModal() == wxID_OK) {
            const auto res =
                host.LoadNativePlugin(std::filesystem::path(fd.GetPath().utf8_string()));
            if (!res) {
                wxMessageBox(
                    "Failed to load plugin (ABI mismatch, missing symbol, or denied "
                    "capability).",
                    "Plugin Load Error", wxOK | wxICON_ERROR, &dlg);
            } else {
                populate();
            }
        }
    });
    btn_row->Add(load_btn, 0, wxRIGHT, dlg.FromDIP(8));

    btn_row->AddStretchSpacer(1);
    auto *close_btn = new wxButton(&dlg, wxID_OK, "Close");
    close_btn->SetDefault();
    btn_row->Add(close_btn, 0);

    root->Add(btn_row, 0, wxEXPAND | wxALL, dlg.FromDIP(12));

    dlg.SetSizer(root);
    dlg.CentreOnParent();
    (void)dlg.ShowModal();
}

}  // namespace uyawa::ui
