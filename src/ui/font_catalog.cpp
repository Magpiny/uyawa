// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/font_catalog.cpp
// Purpose:     System font discovery, Nerd/Symbol/Emoji fallback & picker dialog
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/font_catalog.hpp"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/statline.h>
#include <wx/stattext.h>
#include <wx/stdpaths.h>
#include <wx/textctrl.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <unordered_map>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::string to_lower_str(std::string s) {
    for (char &ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

[[nodiscard]] bool is_scalable_font_ext(const fs::path &p) {
    const std::string ext = to_lower_str(p.extension().string());
    return ext == ".ttf" || ext == ".otf" || ext == ".ttc";
}

[[nodiscard]] bool looks_monospace_name(std::string_view family) {
    const std::string low = to_lower_str(std::string(family));
    return low.find("mono") != std::string::npos || low.find("code") != std::string::npos ||
           low.find("nerd") != std::string::npos || low.find("console") != std::string::npos ||
           low.find("consola") != std::string::npos || low.find("cascadia") != std::string::npos ||
           low.find("courier") != std::string::npos || low.find("cour") == 0U ||
           low.find("lucon") == 0U || low.find("fixed") != std::string::npos ||
           low.find("fira") != std::string::npos || low.find("jetbrains") != std::string::npos ||
           low.find("hack") != std::string::npos || low.find("meslo") != std::string::npos ||
           low.find("iosevka") != std::string::npos ||
           low.find("inconsolata") != std::string::npos ||
           low.find("terminus") != std::string::npos || low.find("menlo") != std::string::npos ||
           low.find("monaco") != std::string::npos || low.find("victor") != std::string::npos ||
           low.find("fantasque") != std::string::npos || low.find("sarasa") != std::string::npos ||
           low.find("maple") != std::string::npos || low.find("pro") != std::string::npos;
}

[[nodiscard]] int regular_weight_score(const fs::path &p) {
    const std::string low = to_lower_str(p.filename().string());
    if (low.find("regular") != std::string::npos) {
        return 100;
    }
    if (low.find("bold") == std::string::npos && low.find("italic") == std::string::npos &&
        low.find("light") == std::string::npos && low.find("thin") == std::string::npos &&
        low.find("black") == std::string::npos && low.find("oblique") == std::string::npos) {
        return 80;
    }
    if (low.find("medium") != std::string::npos && low.find("italic") == std::string::npos) {
        return 60;
    }
    return 10;
}

[[nodiscard]] fs::path locate_bundled_fonts_dir() {
    std::error_code ec;
    const fs::path exe_dir =
        fs::path(wxStandardPaths::Get().GetExecutablePath().utf8_string()).parent_path();
    const std::array<fs::path, 6> candidates{{
        exe_dir / "assets" / "fonts",
        exe_dir.parent_path() / "assets" / "fonts",
        fs::current_path(ec) / "assets" / "fonts",
        exe_dir.parent_path() / "share" / "uyawa" / "fonts",
        fs::path("/usr/share/uyawa/fonts"),
        fs::path("/usr/local/share/uyawa/fonts"),
    }};
    for (const auto &d : candidates) {
        if (!d.empty() && fs::is_directory(d, ec) && !ec) {
            return d;
        }
        ec.clear();
    }
    return {};
}

#ifdef _WIN32
[[nodiscard]] std::string clean_win_font_display_name(std::string name) {
    for (const std::string_view suffix : {" (TrueType)", " (OpenType)", " (All res)"}) {
        if (const auto pos = name.find(suffix); pos != std::string::npos) {
            name.erase(pos);
        }
    }
    while (!name.empty() && name.back() == ' ') {
        name.pop_back();
    }
    return name;
}

void enumerate_win_registry_fonts(HKEY root_hive, const fs::path &default_dir,
                                  std::unordered_map<std::string, SystemFontEntry> &out) {
    HKEY key = nullptr;
    if (RegOpenKeyExA(root_hive, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 0,
                      KEY_READ, &key) != ERROR_SUCCESS) {
        return;
    }
    DWORD index = 0;
    std::array<char, 512> val_name{};
    std::array<BYTE, 1024> val_data{};
    std::error_code ec;
    while (true) {
        DWORD name_len = static_cast<DWORD>(val_name.size());
        DWORD data_len = static_cast<DWORD>(val_data.size() - 1U);
        DWORD type = 0;
        const LONG rc = RegEnumValueA(key, index++, val_name.data(), &name_len, nullptr, &type,
                                      val_data.data(), &data_len);
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || data_len == 0) {
            continue;
        }
        val_data[data_len] = 0;
        const std::string raw_path(reinterpret_cast<const char *>(val_data.data()));
        fs::path file_path(raw_path);
        if (file_path.is_relative()) {
            file_path = default_dir / file_path;
        }
        ec.clear();
        if (!is_scalable_font_ext(file_path) || !fs::is_regular_file(file_path, ec) || ec) {
            continue;
        }
        const std::string family =
            clean_win_font_display_name(std::string(val_name.data(), name_len));
        if (family.empty()) {
            continue;
        }
        const bool is_mono =
            looks_monospace_name(family) || looks_monospace_name(file_path.stem().string());
        const auto it = out.find(family);
        if (it == out.end() ||
            regular_weight_score(file_path) > regular_weight_score(it->second.m_file_path)) {
            out[family] = SystemFontEntry{
                .m_family = family,
                .m_file_path = file_path,
                .m_is_monospace = is_mono,
            };
        }
    }
    RegCloseKey(key);
}
#endif

}  // namespace

std::vector<SystemFontEntry> enumerate_system_fonts() {
    std::unordered_map<std::string, SystemFontEntry> best_by_family;

    // 1. Register bundled Nerd / coding fonts shipped in assets/fonts/ first.
    if (const auto bundled = locate_bundled_fonts_dir(); !bundled.empty()) {
        std::error_code ec;
        for (const auto &entry : fs::directory_iterator(bundled, ec)) {
            if (ec || !entry.is_regular_file(ec) || !is_scalable_font_ext(entry.path())) {
                continue;
            }
            const std::string stem = entry.path().stem().string();
            std::string label = stem;
            if (stem.find("JetBrainsMono") != std::string::npos) {
                label = "JetBrains Mono (Bundled)";
            } else if (stem.find("MesloLGS") != std::string::npos) {
                label = "MesloLGS Nerd Font Mono (Bundled)";
            } else if (stem.find("FiraCode") != std::string::npos) {
                label = "FiraCode Nerd Font Mono (Bundled)";
            }
            best_by_family[label] = SystemFontEntry{
                .m_family = label,
                .m_file_path = entry.path(),
                .m_is_monospace = true,
            };
        }
    }

#ifndef _WIN32
    FILE *pipe = popen("fc-list --format='%{family}|%{file}|%{spacing}\n' 2>/dev/null", "r");
    if (pipe != nullptr) {
        std::array<char, 1024> buf{};
        while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
            std::string line(buf.data());
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
                line.pop_back();
            }
            const auto p1 = line.find('|');
            if (p1 == std::string::npos) {
                continue;
            }
            const auto p2 = line.find('|', p1 + 1U);
            if (p2 == std::string::npos) {
                continue;
            }
            std::string family = line.substr(0U, p1);
            if (const auto comma = family.find(','); comma != std::string::npos) {
                family.resize(comma);
            }
            const fs::path file_path(line.substr(p1 + 1U, p2 - p1 - 1U));
            const std::string spacing = line.substr(p2 + 1U);
            if (family.empty() || !is_scalable_font_ext(file_path)) {
                continue;
            }
            const bool is_mono = (spacing == "100" || spacing == "90" || spacing == "110") ||
                                 looks_monospace_name(family);

            const auto it = best_by_family.find(family);
            if (it == best_by_family.end() ||
                regular_weight_score(file_path) > regular_weight_score(it->second.m_file_path)) {
                best_by_family[family] = SystemFontEntry{
                    .m_family = family,
                    .m_file_path = file_path,
                    .m_is_monospace = is_mono,
                };
            }
        }
        (void)pclose(pipe);
    }
#else
    const fs::path win_fonts("C:/Windows/Fonts");
    enumerate_win_registry_fonts(HKEY_LOCAL_MACHINE, win_fonts, best_by_family);
    enumerate_win_registry_fonts(HKEY_CURRENT_USER, win_fonts, best_by_family);

    // Also scan C:\Windows\Fonts and %LOCALAPPDATA%\Microsoft\Windows\Fonts directly
    // in case a font was installed without a registry entry (e.g. WinBoat/portable).
    std::vector<fs::path> scan_dirs{win_fonts};
    if (const char *local_app = std::getenv("LOCALAPPDATA");
        local_app != nullptr && local_app[0] != '\0') {
        scan_dirs.push_back(fs::path(local_app) / "Microsoft" / "Windows" / "Fonts");
    }
    std::error_code ec;
    for (const auto &dir : scan_dirs) {
        ec.clear();
        if (!fs::is_directory(dir, ec) || ec) {
            continue;
        }
        for (const auto &entry : fs::directory_iterator(dir, ec)) {
            if (ec) {
                break;
            }
            if (!is_scalable_font_ext(entry.path())) {
                continue;
            }
            // Skip if this exact file is already registered with a nicer display name.
            bool already_present = false;
            for (const auto &[_, existing] : best_by_family) {
                if (existing.m_file_path == entry.path()) {
                    already_present = true;
                    break;
                }
            }
            if (already_present) {
                continue;
            }
            const std::string stem = entry.path().stem().string();
            best_by_family[stem] = SystemFontEntry{
                .m_family = stem,
                .m_file_path = entry.path(),
                .m_is_monospace = looks_monospace_name(stem),
            };
        }
    }
#endif

    std::vector<SystemFontEntry> out;
    out.reserve(best_by_family.size());
    for (auto &[_, entry] : best_by_family) {
        out.push_back(std::move(entry));
    }

    std::ranges::sort(out, [](const SystemFontEntry &a, const SystemFontEntry &b) {
        if (a.m_is_monospace != b.m_is_monospace) {
            return a.m_is_monospace;
        }
        return to_lower_str(a.m_family) < to_lower_str(b.m_family);
    });
    return out;
}

SystemFontEntry find_default_coding_font() {
    const std::array<std::pair<const char *, const char *>, 11> preferred{{
        {"JetBrains Mono", "/usr/share/fonts/TTF/JetBrainsMono-Regular.ttf"},
        {"MesloLGS Nerd Font Mono", "/usr/share/fonts/TTF/MesloLGSNerdFontMono-Regular.ttf"},
        {"MesloLGL Nerd Font", "/usr/share/fonts/TTF/MesloLGLNerdFont-Regular.ttf"},
        {"Noto Sans Mono", "/usr/share/fonts/noto/NotoSansMono-Regular.ttf"},
        {"DejaVu Sans Mono", "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"},
        {"DejaVu Sans Mono", "/usr/share/fonts/TTF/DejaVuSansMono.ttf"},
        {"Liberation Mono", "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf"},
        {"Liberation Mono", "/usr/share/fonts/liberation/LiberationMono-Regular.ttf"},
        {"Consolas", "C:/Windows/Fonts/consola.ttf"},
        {"Lucida Console", "C:/Windows/Fonts/lucon.ttf"},
        {"Courier New", "C:/Windows/Fonts/cour.ttf"},
    }};
    std::error_code ec;
    if (const auto bundled = locate_bundled_fonts_dir(); !bundled.empty()) {
        const std::array<std::pair<const char *, const char *>, 3> bundled_pref{{
            {"JetBrains Mono", "JetBrainsMono-Regular.ttf"},
            {"MesloLGS Nerd Font Mono", "MesloLGSNerdFontMono-Regular.ttf"},
            {"FiraCode Nerd Font Mono", "FiraCodeNerdFontMono-Regular.ttf"},
        }};
        for (const auto &[family, fname] : bundled_pref) {
            const auto p = bundled / fname;
            if (fs::is_regular_file(p, ec) && !ec) {
                return SystemFontEntry{
                    .m_family = family,
                    .m_file_path = p,
                    .m_is_monospace = true,
                };
            }
            ec.clear();
        }
    }
    for (const auto &[family, path] : preferred) {
        if (fs::is_regular_file(path, ec) && !ec) {
            return SystemFontEntry{
                .m_family = family,
                .m_file_path = fs::path(path),
                .m_is_monospace = true,
            };
        }
        ec.clear();
    }
    const auto all = enumerate_system_fonts();
    if (!all.empty()) {
        return all.front();
    }
    return {};
}

std::vector<std::filesystem::path> discover_symbol_fallback_fonts() {
    static const std::vector<std::filesystem::path> cached = []() {
        const std::array<const char *, 10> candidates{{
            "/usr/share/fonts/TTF/SymbolsNerdFontMono-Regular.ttf",
            "/usr/share/fonts/TTF/SymbolsNerdFont-Regular.ttf",
            "/usr/share/fonts/TTF/MesloLGSNerdFontMono-Regular.ttf",
            "/usr/share/fonts/TTF/FantasqueSansMNerdFontMono-Regular.ttf",
            "/usr/share/fonts/awesome-terminal-fonts/fontawesome-regular.ttf",
            "/usr/share/fonts/noto/NotoSansSymbols2-Regular.ttf",
            "/usr/share/fonts/noto/NotoSansSymbols-Regular.ttf",
            "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
            "/usr/share/fonts/noto/NotoColorEmoji.ttf",
            "C:/Windows/Fonts/seguiemj.ttf",
        }};
        std::vector<fs::path> found;
        std::error_code ec;
        if (const auto bundled = locate_bundled_fonts_dir(); !bundled.empty()) {
            const auto meslo = bundled / "MesloLGSNerdFontMono-Regular.ttf";
            if (fs::is_regular_file(meslo, ec) && !ec) {
                found.push_back(meslo);
            }
            ec.clear();
        }
        for (const char *path : candidates) {
            if (fs::is_regular_file(path, ec) && !ec) {
                found.emplace_back(path);
            }
            ec.clear();
        }
        return found;
    }();
    return cached;
}

void show_font_picker_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                             const std::string &current_family, FontSelectedCallback on_selected) {
    const auto &ui = registry.Active().m_ui;
    const auto all_fonts = enumerate_system_fonts();

    wxDialog dlg(parent, wxID_ANY, "Select System Font — Uyawa", wxDefaultPosition,
                 wxSize(560, 480), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *root = new wxBoxSizer(wxVERTICAL);

    auto *heading = new wxStaticText(&dlg, wxID_ANY, "Choose Editor && UI Font");
    wxFont h_font = heading->GetFont();
    h_font.SetPointSize(h_font.GetPointSize() + 2);
    h_font.SetWeight(wxFONTWEIGHT_BOLD);
    heading->SetFont(h_font);
    heading->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(heading, 0, wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(14));

    auto *filter_row = new wxBoxSizer(wxHORIZONTAL);
    auto *search_input = new wxTextCtrl(&dlg, wxID_ANY, "");
    search_input->SetHint("Filter system fonts (e.g. JetBrains, Nerd, Fira, Mono)...");
    search_input->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    search_input->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    filter_row->Add(search_input, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(10));

    auto *mono_only_cb = new wxCheckBox(&dlg, wxID_ANY, "Coding / Monospace only");
    mono_only_cb->SetValue(true);
    mono_only_cb->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    filter_row->Add(mono_only_cb, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(filter_row, 0, wxEXPAND | wxALL, dlg.FromDIP(12));

    auto *list = new wxListBox(&dlg, wxID_ANY);
    list->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    list->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT, dlg.FromDIP(12));

    auto *preview = new wxStaticText(
        &dlg, wxID_ANY,
        "Preview: fn main() -> Result<()> { if a != b && x >= y => true; /* ★ ⎇ λ */ }");
    preview->SetForegroundColour(to_wx_colour(ui.m_accent));
    root->Add(preview, 0, wxEXPAND | wxALL, dlg.FromDIP(12));

    std::vector<SystemFontEntry> visible;
    auto rebuild_list = [&]() {
        visible.clear();
        list->Clear();
        const std::string needle = to_lower_str(search_input->GetValue().utf8_string());
        const bool mono_only = mono_only_cb->GetValue();
        int match_idx = 0;

        for (const auto &f : all_fonts) {
            if (mono_only && !f.m_is_monospace) {
                continue;
            }
            if (!needle.empty() && to_lower_str(f.m_family).find(needle) == std::string::npos) {
                continue;
            }
            if (f.m_family == current_family) {
                match_idx = static_cast<int>(visible.size());
            }
            visible.push_back(f);
            list->Append(wxString::FromUTF8(f.m_family));
        }
        if (list->GetCount() > 0U) {
            list->SetSelection(match_idx);
        }
    };

    auto update_preview = [&]() {
        const int sel = list->GetSelection();
        if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < visible.size()) {
            wxFont pf(11, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL, false,
                      wxString::FromUTF8(visible[static_cast<std::size_t>(sel)].m_family));
            if (pf.IsOk()) {
                preview->SetFont(pf);
            }
            dlg.Layout();
        }
    };

    rebuild_list();
    update_preview();

    search_input->Bind(wxEVT_TEXT, [&](wxCommandEvent &) {
        rebuild_list();
        update_preview();
    });
    mono_only_cb->Bind(wxEVT_CHECKBOX, [&](wxCommandEvent &) {
        rebuild_list();
        update_preview();
    });
    list->Bind(wxEVT_LISTBOX, [&](wxCommandEvent &) { update_preview(); });

    auto apply_selected = [&]() {
        const int sel = list->GetSelection();
        if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < visible.size() && on_selected) {
            on_selected(visible[static_cast<std::size_t>(sel)]);
        }
    };
    list->Bind(wxEVT_LISTBOX_DCLICK, [&](wxCommandEvent &) {
        apply_selected();
        dlg.EndModal(wxID_OK);
    });

    root->Add(new wxStaticLine(&dlg), 0, wxEXPAND | wxLEFT | wxRIGHT, dlg.FromDIP(12));

    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    btn_row->AddStretchSpacer(1);

    auto *apply_btn = new wxButton(&dlg, wxID_APPLY, "Apply");
    apply_btn->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { apply_selected(); });
    btn_row->Add(apply_btn, 0, wxRIGHT, dlg.FromDIP(8));

    auto *cancel_btn = new wxButton(&dlg, wxID_CANCEL, "Cancel");
    btn_row->Add(cancel_btn, 0, wxRIGHT, dlg.FromDIP(8));

    auto *ok_btn = new wxButton(&dlg, wxID_OK, "Use Font");
    ok_btn->SetDefault();
    ok_btn->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
        apply_selected();
        dlg.EndModal(wxID_OK);
    });
    btn_row->Add(ok_btn, 0);

    root->Add(btn_row, 0, wxEXPAND | wxALL, dlg.FromDIP(12));

    dlg.SetSizer(root);
    dlg.CentreOnParent();
    search_input->SetFocus();
    (void)dlg.ShowModal();
}

}  // namespace uyawa::ui
