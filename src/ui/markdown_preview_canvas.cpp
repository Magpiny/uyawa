// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/markdown_preview_canvas.cpp
// Purpose:     Native wxWebView GFM Markdown, HTML, Image, Link & LaTeX renderer
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/markdown_preview_canvas.hpp"

#include <wx/sizer.h>
#include <wx/utils.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <format>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] std::string rgb_hex(std::uint32_t rgb) {
    return std::format("#{:06X}", rgb & 0xFFFFFFU);
}

[[nodiscard]] std::string html_escape(std::string_view in) {
    std::string out;
    out.reserve(in.size() + 16U);
    for (char ch : in) {
        switch (ch) {
            case '&':
                out += "&amp;";
                break;
            case '<':
                out += "&lt;";
                break;
            case '>':
                out += "&gt;";
                break;
            case '"':
                out += "&quot;";
                break;
            default:
                out.push_back(ch);
                break;
        }
    }
    return out;
}

[[nodiscard]] std::string trim_copy(std::string_view sv) {
    std::size_t a = 0U;
    while (a < sv.size() && (sv[a] == ' ' || sv[a] == '\t' || sv[a] == '\r')) {
        ++a;
    }
    std::size_t b = sv.size();
    while (b > a && (sv[b - 1U] == ' ' || sv[b - 1U] == '\t' || sv[b - 1U] == '\r')) {
        --b;
    }
    return std::string(sv.substr(a, b - a));
}

[[nodiscard]] std::string render_latex_expr(std::string_view raw, bool display_block) {
    std::string s = html_escape(trim_copy(raw));

    // Convert \frac{a}{b} into inline stacked fraction markup.
    std::size_t pos = 0U;
    while ((pos = s.find("\\frac{", pos)) != std::string::npos) {
        const auto a_start = pos + 6U;
        const auto a_end = s.find('}', a_start);
        if (a_end == std::string::npos || a_end + 1U >= s.size() || s[a_end + 1U] != '{') {
            break;
        }
        const auto b_start = a_end + 2U;
        const auto b_end = s.find('}', b_start);
        if (b_end == std::string::npos) {
            break;
        }
        const std::string num = s.substr(a_start, a_end - a_start);
        const std::string den = s.substr(b_start, b_end - b_start);
        const std::string rep = "<span class=\"math-frac\"><span class=\"math-num\">" + num +
                                "</span><span class=\"math-den\">" + den + "</span></span>";
        s.replace(pos, (b_end - pos) + 1U, rep);
        pos += rep.size();
    }

    // Convert \sqrt{x} into √<span class="math-rad">x</span>.
    pos = 0U;
    while ((pos = s.find("\\sqrt{", pos)) != std::string::npos) {
        const auto x_start = pos + 6U;
        const auto x_end = s.find('}', x_start);
        if (x_end == std::string::npos) {
            break;
        }
        const std::string inner = s.substr(x_start, x_end - x_start);
        const std::string rep = "&radic;<span class=\"math-rad\">" + inner + "</span>";
        s.replace(pos, (x_end - pos) + 1U, rep);
        pos += rep.size();
    }

    constexpr std::array<std::pair<std::string_view, std::string_view>, 28> kSymbols{{
        {"\\alpha", "&alpha;"},   {"\\beta", "&beta;"},       {"\\gamma", "&gamma;"},
        {"\\delta", "&delta;"},   {"\\epsilon", "&epsi;"},    {"\\theta", "&theta;"},
        {"\\lambda", "&lambda;"}, {"\\mu", "&mu;"},           {"\\pi", "&pi;"},
        {"\\sigma", "&sigma;"},   {"\\omega", "&omega;"},     {"\\Omega", "&Omega;"},
        {"\\Delta", "&Delta;"},   {"\\Sigma", "&Sigma;"},     {"\\sum", "&sum;"},
        {"\\prod", "&prod;"},     {"\\int", "&int;"},         {"\\infty", "&infin;"},
        {"\\pm", "&plusmn;"},     {"\\times", "&times;"},     {"\\cdot", "&middot;"},
        {"\\leq", "&le;"},        {"\\geq", "&ge;"},          {"\\neq", "&ne;"},
        {"\\approx", "&asymp;"},  {"\\rightarrow", "&rarr;"}, {"\\Rightarrow", "&rArr;"},
        {"\\to", "&rarr;"},
    }};
    for (const auto &[cmd, sym] : kSymbols) {
        pos = 0U;
        while ((pos = s.find(cmd, pos)) != std::string::npos) {
            s.replace(pos, cmd.size(), sym);
            pos += sym.size();
        }
    }

    // Superscripts ^{...} / ^x and subscripts _{...} / _x.
    std::string out;
    out.reserve(s.size() + 32U);
    for (std::size_t i = 0U; i < s.size(); ++i) {
        if ((s[i] == '^' || s[i] == '_') && i + 1U < s.size()) {
            const char *tag = (s[i] == '^') ? "sup" : "sub";
            if (s[i + 1U] == '{') {
                const auto close = s.find('}', i + 2U);
                if (close != std::string::npos) {
                    out += "<";
                    out += tag;
                    out += ">";
                    out += s.substr(i + 2U, close - (i + 2U));
                    out += "</";
                    out += tag;
                    out += ">";
                    i = close;
                    continue;
                }
            } else {
                out += "<";
                out += tag;
                out += ">";
                out.push_back(s[i + 1U]);
                out += "</";
                out += tag;
                out += ">";
                ++i;
                continue;
            }
        }
        out.push_back(s[i]);
    }

    if (display_block) {
        return "<div class=\"math-block\">" + out + "</div>";
    }
    return "<span class=\"math-inline\">" + out + "</span>";
}

/// @brief Converts inline GFM (images, links, badges, bold, italic, code, LaTeX) while
///        preserving raw inline HTML tags (<img ...>, <strong>, <sup>, <br/>, <a>, etc.).
[[nodiscard]] std::string render_inline_md(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 64U);
    const std::size_t n = text.size();
    std::size_t i = 0U;

    while (i < n) {
        // 1. Pass through raw HTML tags intact (e.g. <img ...>, <strong>, <br/>, <sup>).
        if (text[i] == '<' && i + 1U < n &&
            (std::isalpha(static_cast<unsigned char>(text[i + 1U])) != 0 || text[i + 1U] == '/' ||
             text[i + 1U] == '!')) {
            const auto close = text.find('>', i + 1U);
            if (close != std::string_view::npos) {
                out.append(text.substr(i, (close - i) + 1U));
                i = close + 1U;
                continue;
            }
        }

        // 2. Inline code `...`
        if (text[i] == '`') {
            const auto close = text.find('`', i + 1U);
            if (close != std::string_view::npos) {
                out += "<code>";
                out += html_escape(text.substr(i + 1U, close - i - 1U));
                out += "</code>";
                i = close + 1U;
                continue;
            }
        }

        // 3. Inline LaTeX $...$
        if (text[i] == '$' && i + 1U < n && text[i + 1U] != '$' && text[i + 1U] != ' ') {
            const auto close = text.find('$', i + 1U);
            if (close != std::string_view::npos && close > i + 1U) {
                out += render_latex_expr(text.substr(i + 1U, close - i - 1U), false);
                i = close + 1U;
                continue;
            }
        }

        // 4. Linked image badge: [![alt](img_url)](link_url)
        if (i + 2U < n && text[i] == '[' && text[i + 1U] == '!' && text[i + 2U] == '[') {
            const auto alt_end = text.find("](", i + 3U);
            if (alt_end != std::string_view::npos) {
                const auto img_end = text.find(")](", alt_end + 2U);
                if (img_end != std::string_view::npos) {
                    const auto href_end = text.find(')', img_end + 3U);
                    if (href_end != std::string_view::npos) {
                        const auto alt = html_escape(text.substr(i + 3U, alt_end - (i + 3U)));
                        const auto src =
                            html_escape(text.substr(alt_end + 2U, img_end - (alt_end + 2U)));
                        const auto href =
                            html_escape(text.substr(img_end + 3U, href_end - (img_end + 3U)));
                        out += "<a href=\"" + href + "\"><img src=\"" + src + "\" alt=\"" + alt +
                               "\" /></a>";
                        i = href_end + 1U;
                        continue;
                    }
                }
            }
        }

        // 5. Image: ![alt](src)
        if (i + 1U < n && text[i] == '!' && text[i + 1U] == '[') {
            const auto alt_end = text.find("](", i + 2U);
            if (alt_end != std::string_view::npos) {
                const auto src_end = text.find(')', alt_end + 2U);
                if (src_end != std::string_view::npos) {
                    const auto alt = html_escape(text.substr(i + 2U, alt_end - (i + 2U)));
                    const auto src =
                        html_escape(text.substr(alt_end + 2U, src_end - (alt_end + 2U)));
                    out += "<img src=\"" + src + "\" alt=\"" + alt + "\" />";
                    i = src_end + 1U;
                    continue;
                }
            }
        }

        // 6. Link: [label](href)
        if (text[i] == '[') {
            const auto lbl_end = text.find("](", i + 1U);
            if (lbl_end != std::string_view::npos) {
                const auto href_end = text.find(')', lbl_end + 2U);
                if (href_end != std::string_view::npos) {
                    const auto lbl = render_inline_md(text.substr(i + 1U, lbl_end - (i + 1U)));
                    const auto href =
                        html_escape(text.substr(lbl_end + 2U, href_end - (lbl_end + 2U)));
                    out += "<a href=\"" + href + "\">" + lbl + "</a>";
                    i = href_end + 1U;
                    continue;
                }
            }
        }

        // 7. Bold **...**
        if (i + 1U < n && text[i] == '*' && text[i + 1U] == '*') {
            const auto close = text.find("**", i + 2U);
            if (close != std::string_view::npos) {
                out += "<strong>";
                out += render_inline_md(text.substr(i + 2U, close - (i + 2U)));
                out += "</strong>";
                i = close + 2U;
                continue;
            }
        }

        // 8. Strikethrough ~~...~~
        if (i + 1U < n && text[i] == '~' && text[i + 1U] == '~') {
            const auto close = text.find("~~", i + 2U);
            if (close != std::string_view::npos) {
                out += "<del>";
                out += render_inline_md(text.substr(i + 2U, close - (i + 2U)));
                out += "</del>";
                i = close + 2U;
                continue;
            }
        }

        // 9. Italic *...*
        if (text[i] == '*' && i + 1U < n && text[i + 1U] != ' ') {
            const auto close = text.find('*', i + 1U);
            if (close != std::string_view::npos && close > i + 1U) {
                out += "<em>";
                out += render_inline_md(text.substr(i + 1U, close - (i + 1U)));
                out += "</em>";
                i = close + 1U;
                continue;
            }
        }

        // Default: escape bare HTML special chars.
        if (text[i] == '&') {
            // Preserve existing HTML entities like &amp; or &mdash;.
            const auto semi = text.find(';', i + 1U);
            if (semi != std::string_view::npos && semi - i <= 10U) {
                out.append(text.substr(i, (semi - i) + 1U));
                i = semi + 1U;
                continue;
            }
            out += "&amp;";
        } else if (text[i] == '<') {
            out += "&lt;";
        } else if (text[i] == '>') {
            out += "&gt;";
        } else {
            out.push_back(text[i]);
        }
        ++i;
    }
    return out;
}

[[nodiscard]] std::vector<std::string> split_table_cells(std::string_view line) {
    std::string t = trim_copy(line);
    if (!t.empty() && t.front() == '|') {
        t.erase(t.begin());
    }
    if (!t.empty() && t.back() == '|') {
        t.pop_back();
    }
    std::vector<std::string> cells;
    std::size_t start = 0U;
    while (start <= t.size()) {
        const auto bar = t.find('|', start);
        if (bar == std::string::npos) {
            cells.push_back(trim_copy(std::string_view(t).substr(start)));
            break;
        }
        cells.push_back(trim_copy(std::string_view(t).substr(start, bar - start)));
        start = bar + 1U;
    }
    return cells;
}

[[nodiscard]] bool is_table_separator(std::string_view line) {
    const std::string t = trim_copy(line);
    if (t.find('|') == std::string::npos || t.find('-') == std::string::npos) {
        return false;
    }
    for (char ch : t) {
        if (ch != '|' && ch != '-' && ch != ':' && ch != ' ' && ch != '\t') {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string markdown_to_html_body(std::string_view md) {
    std::vector<std::string> lines;
    {
        std::istringstream iss{std::string(md)};
        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(std::move(line));
        }
    }

    std::string html;
    html.reserve(md.size() * 2U + 512U);

    bool in_ul = false;
    bool in_ol = false;
    const auto close_lists = [&]() {
        if (in_ul) {
            html += "</ul>\n";
            in_ul = false;
        }
        if (in_ol) {
            html += "</ol>\n";
            in_ol = false;
        }
    };

    for (std::size_t i = 0U; i < lines.size(); ++i) {
        const std::string &raw = lines[i];
        const std::string t = trim_copy(raw);

        if (t.empty()) {
            close_lists();
            continue;
        }

        // Fenced code block ```...```
        if (t.starts_with("```")) {
            close_lists();
            const std::string lang = trim_copy(std::string_view(t).substr(3U));
            html += "<pre><code class=\"lang-" + html_escape(lang) + "\">";
            ++i;
            while (i < lines.size() && !trim_copy(lines[i]).starts_with("```")) {
                html += html_escape(lines[i]);
                html += "\n";
                ++i;
            }
            html += "</code></pre>\n";
            continue;
        }

        // Display LaTeX math block $$...$$
        if (t.starts_with("$$")) {
            close_lists();
            if (t.size() > 4U && t.ends_with("$$")) {
                html += render_latex_expr(std::string_view(t).substr(2U, t.size() - 4U), true);
            } else {
                std::string expr = t.substr(2U);
                ++i;
                while (i < lines.size() && !trim_copy(lines[i]).ends_with("$$")) {
                    expr += " " + lines[i];
                    ++i;
                }
                if (i < lines.size()) {
                    const std::string tail = trim_copy(lines[i]);
                    if (tail.size() > 2U) {
                        expr += " " + tail.substr(0U, tail.size() - 2U);
                    }
                }
                html += render_latex_expr(expr, true);
            }
            html += "\n";
            continue;
        }

        // Raw HTML block lines (<div...>, </div>, <img...>, <p...>, <details>, <br/>, etc.)
        if (t.front() == '<' && t.back() == '>') {
            close_lists();
            html += raw + "\n";
            continue;
        }

        // Horizontal rule
        if (t == "---" || t == "***" || t == "___") {
            close_lists();
            html += "<hr />\n";
            continue;
        }

        // ATX Headings (#..######)
        if (t[0] == '#') {
            std::size_t lvl = 0U;
            while (lvl < t.size() && lvl < 6U && t[lvl] == '#') {
                ++lvl;
            }
            if (lvl < t.size() && t[lvl] == ' ') {
                close_lists();
                html += std::format("<h{0}>{1}</h{0}>\n", lvl,
                                    render_inline_md(std::string_view(t).substr(lvl + 1U)));
                continue;
            }
        }

        // GFM Table
        if (t.find('|') != std::string::npos && i + 1U < lines.size() &&
            is_table_separator(lines[i + 1U])) {
            close_lists();
            const auto headers = split_table_cells(t);
            html += "<table><thead><tr>";
            for (const auto &h : headers) {
                html += "<th>" + render_inline_md(h) + "</th>";
            }
            html += "</tr></thead><tbody>\n";
            i += 2U;
            while (i < lines.size() && trim_copy(lines[i]).find('|') != std::string::npos) {
                const auto cells = split_table_cells(lines[i]);
                html += "<tr>";
                for (const auto &c : cells) {
                    html += "<td>" + render_inline_md(c) + "</td>";
                }
                html += "</tr>\n";
                ++i;
            }
            --i;
            html += "</tbody></table>\n";
            continue;
        }

        // Blockquote
        if (t.starts_with("> ")) {
            close_lists();
            html += "<blockquote><p>" + render_inline_md(std::string_view(t).substr(2U)) +
                    "</p></blockquote>\n";
            continue;
        }

        // Unordered list item (- / * / +) including task lists
        if (t.size() >= 2U && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ') {
            if (in_ol) {
                html += "</ol>\n";
                in_ol = false;
            }
            if (!in_ul) {
                html += "<ul>\n";
                in_ul = true;
            }
            std::string_view item = std::string_view(t).substr(2U);
            if (item.starts_with("[x] ") || item.starts_with("[X] ")) {
                html += "<li class=\"task\"><input type=\"checkbox\" checked disabled /> " +
                        render_inline_md(item.substr(4U)) + "</li>\n";
            } else if (item.starts_with("[ ] ")) {
                html += "<li class=\"task\"><input type=\"checkbox\" disabled /> " +
                        render_inline_md(item.substr(4U)) + "</li>\n";
            } else {
                html += "<li>" + render_inline_md(item) + "</li>\n";
            }
            continue;
        }

        // Ordered list item (1. ...)
        {
            std::size_t d = 0U;
            while (d < t.size() && std::isdigit(static_cast<unsigned char>(t[d])) != 0) {
                ++d;
            }
            if (d > 0U && d + 1U < t.size() && t[d] == '.' && t[d + 1U] == ' ') {
                if (in_ul) {
                    html += "</ul>\n";
                    in_ul = false;
                }
                if (!in_ol) {
                    html += "<ol>\n";
                    in_ol = true;
                }
                html += "<li>" + render_inline_md(std::string_view(t).substr(d + 2U)) + "</li>\n";
                continue;
            }
        }

        // Paragraph
        close_lists();
        html += "<p>" + render_inline_md(raw) + "</p>\n";
    }

    close_lists();
    return html;
}

}  // namespace

MarkdownPreviewCanvas::MarkdownPreviewCanvas(wxWindow *parent,
                                             const uyawa::theme::ThemeRegistry &registry,
                                             std::string_view markdown_utf8,
                                             std::filesystem::path base_dir)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_markdown(markdown_utf8),
      m_base_dir(std::move(base_dir)) {
    auto *sizer = new wxBoxSizer(wxVERTICAL);
    m_webview = wxWebView::New(this, wxID_ANY, "about:blank", wxDefaultPosition, wxDefaultSize,
                               wxWebViewBackendDefault, wxBORDER_NONE);
    if (m_webview != nullptr) {
        m_webview->Bind(wxEVT_WEBVIEW_NAVIGATING, [](wxWebViewEvent &evt) {
            const wxString url = evt.GetURL();
            if (url.StartsWith("http://") || url.StartsWith("https://")) {
                evt.Veto();
                wxLaunchDefaultBrowser(url);
            }
        });
        m_webview->Bind(wxEVT_WEBVIEW_LOADED, [this](wxWebViewEvent &) { m_page_loaded = true; });
        sizer->Add(m_webview, 1, wxEXPAND);
    }
    SetSizer(sizer);
    RenderDocument();
}

void MarkdownPreviewCanvas::SetMarkdown(std::string_view markdown_utf8,
                                        std::filesystem::path base_dir) {
    m_markdown = std::string(markdown_utf8);
    if (!base_dir.empty()) {
        m_base_dir = std::move(base_dir);
    }
    if (m_webview != nullptr && m_page_loaded) {
        // Live DOM swap preserves scroll position with zero flicker while editing!
        const std::string body = markdown_to_html_body(m_markdown);
        std::string js;
        js.reserve(body.size() + 128U);
        js += "(function(){var m=document.querySelector('main');if(m){m.innerHTML=\"";
        for (char ch : body) {
            switch (ch) {
                case '\\':
                    js += "\\\\";
                    break;
                case '"':
                    js += "\\\"";
                    break;
                case '\n':
                    js += "\\n";
                    break;
                case '\r':
                    break;
                default:
                    js.push_back(ch);
                    break;
            }
        }
        js += "\";}})();";
        m_webview->RunScript(wxString::FromUTF8(js));
        return;
    }
    RenderDocument();
}

void MarkdownPreviewCanvas::ApplyTheme() {
    m_page_loaded = false;
    RenderDocument();
}

void MarkdownPreviewCanvas::RenderDocument() {
    if (m_webview == nullptr || m_registry == nullptr) {
        return;
    }
    const auto &ui = m_registry->Active().m_ui;
    SetBackgroundColour(to_wx_colour(ui.m_canvas));

    const std::string bg = rgb_hex(ui.m_canvas);
    const std::string surface = rgb_hex(ui.m_surface);
    const std::string sunken = rgb_hex(ui.m_sunken);
    const std::string fg = rgb_hex(ui.m_text_primary);
    const std::string muted = rgb_hex(ui.m_text_muted);
    const std::string accent = rgb_hex(ui.m_accent);
    const std::string border = rgb_hex(ui.m_border);

    std::string base_url = "file:///";
    if (!m_base_dir.empty()) {
        std::string p = m_base_dir.generic_string();
        if (!p.ends_with('/')) {
            p.push_back('/');
        }
        base_url = p.starts_with('/') ? ("file://" + p) : ("file:///" + p);
    }

    const std::string body = markdown_to_html_body(m_markdown);
    const std::string doc = std::format(
        R"html(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8" />
<style>
  :root {{ color-scheme: dark light; }}
  html, body {{
    margin: 0; padding: 0;
    background: {0}; color: {1};
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Inter, Roboto, sans-serif;
    font-size: 14.5px; line-height: 1.62;
  }}
  main {{
    max-width: 880px; margin: 0 auto; padding: 24px 32px 64px 32px;
  }}
  h1, h2, h3, h4 {{ color: {1}; font-weight: 650; margin-top: 1.4em; margin-bottom: 0.5em; }}
  h1 {{ font-size: 2.0em; border-bottom: 1px solid {6}; padding-bottom: 0.25em; }}
  h2 {{ font-size: 1.5em; border-bottom: 1px solid {6}; padding-bottom: 0.2em; }}
  p {{ margin: 0.65em 0; }}
  a {{ color: {5}; text-decoration: none; }}
  a:hover {{ text-decoration: underline; }}
  img {{ max-width: 100%; height: auto; border-radius: 6px; }}
  code {{
    font-family: "JetBrains Mono", "Fira Code", monospace;
    background: {3}; padding: 0.15em 0.4em; border-radius: 4px; font-size: 0.9em;
  }}
  pre {{
    background: {3}; border: 1px solid {6}; border-radius: 8px;
    padding: 14px 16px; overflow-x: auto;
  }}
  pre code {{ background: transparent; padding: 0; font-size: 0.88em; }}
  blockquote {{
    margin: 1em 0; padding: 8px 16px;
    background: {2}; border-left: 3px solid {5}; border-radius: 4px; color: {4};
  }}
  table {{
    border-collapse: collapse; width: 100%; margin: 1em 0;
    background: {2}; border-radius: 6px; overflow: hidden;
  }}
  th, td {{ border: 1px solid {6}; padding: 8px 12px; text-align: left; }}
  th {{ background: {3}; font-weight: 600; }}
  hr {{ border: 0; border-top: 1px solid {6}; margin: 1.5em 0; }}
  ul, ol {{ padding-left: 1.6em; }}
  li {{ margin: 0.3em 0; }}
  li.task {{ list-style: none; margin-left: -1.2em; }}
  .math-block {{
    display: block; text-align: center; margin: 1.1em 0; padding: 10px;
    background: {2}; border-radius: 6px; font-family: "Cambria Math", Georgia, serif;
    font-size: 1.15em; font-style: italic;
  }}
  .math-inline {{ font-family: "Cambria Math", Georgia, serif; font-style: italic; }}
  .math-frac {{
    display: inline-flex; flex-direction: column; vertical-align: middle;
    text-align: center; margin: 0 3px; font-size: 0.9em;
  }}
  .math-num {{ border-bottom: 1px solid {1}; padding: 0 3px; }}
  .math-den {{ padding: 0 3px; }}
  .math-rad {{ border-top: 1px solid {1}; padding: 0 2px; }}
</style>
</head>
<body><main>{7}</main></body>
</html>)html",
        bg, fg, surface, sunken, muted, accent, border, body);

    m_webview->SetPage(wxString::FromUTF8(doc), wxString::FromUTF8(base_url));
}

}  // namespace uyawa::ui
