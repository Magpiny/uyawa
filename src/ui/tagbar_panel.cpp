// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/tagbar_panel.cpp
// Purpose:     Toggleable right-side MDL Tagbar / Symbol Outline implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/tagbar_panel.hpp"

#include <wx/sizer.h>

#include <cctype>
#include <sstream>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] std::string trim_left(std::string_view s) {
    std::size_t i = 0U;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) {
        ++i;
    }
    return std::string(s.substr(i));
}

[[nodiscard]] std::string read_ident(std::string_view s, std::size_t pos) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t')) {
        ++pos;
    }
    std::size_t start = pos;
    while (pos < s.size() && (std::isalnum(static_cast<unsigned char>(s[pos])) != 0 ||
                              s[pos] == '_' || s[pos] == ':' || s[pos] == '~')) {
        ++pos;
    }
    return std::string(s.substr(start, pos - start));
}

[[nodiscard]] std::vector<OutlineTag> extract_tags(std::string_view source,
                                                   uyawa::syntax::LanguageId /*lang*/) {
    std::vector<OutlineTag> out;
    std::istringstream iss{std::string(source)};
    std::string raw;
    std::uint32_t line_no = 0U;

    while (std::getline(iss, raw) && out.size() < 400U) {
        ++line_no;
        if (!raw.empty() && raw.back() == '\r') {
            raw.pop_back();
        }
        const std::string line = trim_left(raw);
        if (line.empty() || line.starts_with("//") || line.starts_with('#') ||
            line.starts_with("/*") || line.starts_with('*')) {
            continue;
        }

        auto try_kw = [&](std::string_view kw, std::string_view kind) -> bool {
            if (line.starts_with(kw)) {
                const std::string name = read_ident(line, kw.size());
                if (!name.empty() && name != "{" && name != "(") {
                    out.push_back(OutlineTag{std::string(kind), name, line_no});
                    return true;
                }
            }
            return false;
        };

        if (try_kw("class ", "cls") || try_kw("struct ", "str") || try_kw("enum class ", "enm") ||
            try_kw("enum ", "enm") || try_kw("namespace ", "ns") || try_kw("interface ", "ifc") ||
            try_kw("trait ", "trt") || try_kw("impl ", "imp") || try_kw("mod ", "mod") ||
            try_kw("pub fn ", "fn") || try_kw("async fn ", "fn") || try_kw("pub async fn ", "fn") ||
            try_kw("fn ", "fn") || try_kw("pub struct ", "str") || try_kw("pub enum ", "enm") ||
            try_kw("pub trait ", "trt") || try_kw("def ", "fn") || try_kw("async def ", "fn") ||
            try_kw("function ", "fn") || try_kw("export function ", "fn") ||
            try_kw("export class ", "cls") || try_kw("func ", "fn")) {
            continue;
        }

        // C/C++ top-level or member function definition heuristic: `ret name(...) {`
        const auto lparen = line.find('(');
        if (lparen != std::string::npos && lparen > 2U && line.find('{') != std::string::npos &&
            !line.starts_with("if") && !line.starts_with("for") && !line.starts_with("while") &&
            !line.starts_with("switch") && !line.starts_with("catch") &&
            !line.starts_with("return") && line.find('=') == std::string::npos) {
            std::size_t end = lparen;
            while (end > 0U && line[end - 1U] == ' ') {
                --end;
            }
            std::size_t start = end;
            while (start > 0U && (std::isalnum(static_cast<unsigned char>(line[start - 1U])) != 0 ||
                                  line[start - 1U] == '_' || line[start - 1U] == ':' ||
                                  line[start - 1U] == '~')) {
                --start;
            }
            if (end > start) {
                const std::string name = line.substr(start, end - start);
                if (!name.empty() && name != "if" && name != "for" && name != "while" &&
                    name != "switch") {
                    out.push_back(OutlineTag{"fn", name, line_no});
                }
            }
        }
    }
    return out;
}

}  // namespace

TagbarPanel::TagbarPanel(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                         std::function<void(std::uint32_t one_based_line)> on_jump_line)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_on_jump_line(std::move(on_jump_line)) {
    auto *root = new wxBoxSizer(wxVERTICAL);

    m_header = new wxStaticText(this, wxID_ANY, "OUTLINE");
    wxFont hf = m_header->GetFont();
    hf.SetWeight(wxFONTWEIGHT_BOLD);
    m_header->SetFont(hf);
    root->Add(m_header, 0, wxEXPAND | wxALL, FromDIP(8));

    m_list =
        new wxListBox(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxBORDER_NONE);
    m_list->SetCursor(wxCursor(wxCURSOR_HAND));
    root->Add(m_list, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(4));

    m_list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) {
        const int sel = m_list->GetSelection();
        if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < m_tags.size() && m_on_jump_line) {
            m_on_jump_line(m_tags[static_cast<std::size_t>(sel)].m_one_based_line);
        }
    });

    SetSizer(root);
    ApplyTheme();
}

void TagbarPanel::UpdateFromSource(std::string_view source_utf8, uyawa::syntax::LanguageId lang,
                                   std::string_view filename) {
    m_tags = extract_tags(source_utf8, lang);
    m_header->SetLabel(wxString::FromUTF8("OUTLINE · " + std::string(filename)));
    m_list->Freeze();
    m_list->Clear();
    for (const auto &t : m_tags) {
        m_list->Append(wxString::FromUTF8("[" + t.m_kind + "]  " + t.m_name + "  :" +
                                          std::to_string(t.m_one_based_line)));
    }
    m_list->Thaw();
}

void TagbarPanel::ClearTags() {
    m_tags.clear();
    m_header->SetLabel("OUTLINE");
    m_list->Clear();
}

void TagbarPanel::ApplyTheme() {
    const auto &ui = m_registry->Active().m_ui;
    SetBackgroundColour(to_wx_colour(ui.m_surface));
    SetForegroundColour(to_wx_colour(ui.m_text_primary));
    m_header->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    m_list->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    m_list->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    Refresh(false);
}

}  // namespace uyawa::ui
