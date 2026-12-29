// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/icon_library.cpp
// Purpose:     Crisp MDL v2.0 vector SVG icon set with dynamic Tulivu tinting
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/icon_library.hpp"

#include <wx/image.h>
#include <wx/stdpaths.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <string>
#include <unordered_map>

namespace uyawa::ui {

std::string_view get_ui_icon_svg(UiIconId id) noexcept {
    switch (id) {
        case UiIconId::APP_LOGO:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" fill="none">
  <defs>
    <linearGradient id="bg" x1="64" y1="32" x2="448" y2="480" gradientUnits="userSpaceOnUse">
      <stop offset="0%" stop-color="#19202D"/><stop offset="100%" stop-color="#11151E"/>
    </linearGradient>
    <linearGradient id="ac" x1="112" y1="72" x2="400" y2="440" gradientUnits="userSpaceOnUse">
      <stop offset="0%" stop-color="#6FB6FE"/><stop offset="100%" stop-color="#2563EB"/>
    </linearGradient>
    <linearGradient id="pl" x1="180" y1="140" x2="356" y2="380" gradientUnits="userSpaceOnUse">
      <stop offset="0%" stop-color="#EEF2F8"/><stop offset="100%" stop-color="#CED9E8"/>
    </linearGradient>
  </defs>
  <rect x="24" y="24" width="464" height="464" rx="112" fill="url(#bg)"/>
  <rect x="26" y="26" width="460" height="460" rx="110" stroke="#2B3548" stroke-width="4"/>
  <circle cx="256" cy="256" r="188" stroke="url(#ac)" stroke-width="14"/>
  <rect x="132" y="176" width="80" height="18" rx="9" fill="#8D9BB2"/>
  <rect x="132" y="214" width="96" height="18" rx="9" fill="#6FB6FE"/>
  <rect x="132" y="252" width="64" height="18" rx="9" fill="#8D9BB2"/>
  <rect x="236" y="104" width="16" height="58" rx="8" fill="#6FB6FE"/>
  <path d="M 264 298 L 294 352 M 290 296 L 320 352" stroke="#8D9BB2" stroke-width="12" stroke-linecap="round"/>
  <rect x="248" y="348" width="96" height="14" rx="7" fill="#6FB6FE"/>
  <path d="M 226 284 L 148 386 L 172 386 L 180 376 L 194 376 L 260 302 Z" fill="url(#pl)"/>
  <path d="M 244 292 C 268 318, 308 316, 330 288 C 346 268, 348 238, 338 214 L 272 248 Z" fill="#19202D" stroke="url(#pl)" stroke-width="12" stroke-linejoin="round"/>
  <path d="M 316 144 C 290 144, 270 160, 256 184 L 184 282 L 234 294 C 266 284, 304 256, 336 222 C 340 202, 344 184, 352 178 L 388 164 L 352 150 C 342 146, 329 144, 316 144 Z" fill="url(#pl)"/>
  <path d="M 292 208 C 279 208, 261 220, 246 242 C 269 246, 290 238, 301 222 C 305 215, 301 208, 292 208 Z" fill="#6FB6FE"/>
  <rect x="322" y="160" width="12" height="12" rx="3" fill="#11151E"/>
</svg>)svg";
        case UiIconId::APP_LOGO_CHROME:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="64 64 384 384" fill="none">
  <circle cx="256" cy="256" r="176" stroke="#6FB6FE" stroke-width="22"/>
  <path d="M 226 286 L 136 402 L 166 402 L 178 388 L 196 388 L 266 306 Z" fill="#F1F5FA"/>
  <path d="M 244 294 C 272 324, 316 320, 340 288 C 358 266, 360 232, 348 206 L 274 246 Z" fill="#3B82F6" stroke="#F1F5FA" stroke-width="14" stroke-linejoin="round"/>
  <path d="M 322 132 C 292 132, 268 150, 252 178 L 172 286 L 232 300 C 268 288, 310 256, 346 218 C 350 196, 356 176, 366 168 L 408 152 L 366 136 C 354 132, 338 132, 322 132 Z" fill="#F1F5FA"/>
  <path d="M 296 202 C 280 202, 260 216, 244 242 C 270 246, 294 236, 306 218 C 311 210, 306 202, 296 202 Z" fill="#6FB6FE"/>
  <circle cx="334" cy="158" r="10" fill="#11151E"/>
</svg>)svg";
        case UiIconId::FILE_NEW:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/><line x1="12" y1="18" x2="12" y2="12"/><line x1="9" y1="15" x2="15" y2="15"/></svg>)svg";
        case UiIconId::FILE_OPEN:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/><path d="M12 11v6"/><path d="M9 14l3-3 3 3"/></svg>)svg";
        case UiIconId::FOLDER:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/></svg>)svg";
        case UiIconId::FOLDER_OPEN:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M2 6a2 2 0 0 1 2-2h5l2 2h9a2 2 0 0 1 2 2v2H2V6z"/><path d="M2 10h20l-2 9a2 2 0 0 1-2 1H6a2 2 0 0 1-2-1l-2-9z"/></svg>)svg";
        case UiIconId::FILE_CODE:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/><polyline points="10 13 8 15 10 17"/><polyline points="14 13 16 15 14 17"/></svg>)svg";
        case UiIconId::FILE_TEXT:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/><line x1="8" y1="13" x2="16" y2="13"/><line x1="8" y1="17" x2="13" y2="17"/></svg>)svg";
        case UiIconId::FILE_MARKDOWN:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"><polyline points="2.2 17.5 2.2 6.5 7.2 12.8 12.2 6.5 12.2 17.5"/><line x1="18.2" y1="6.2" x2="18.2" y2="16.4"/><polyline points="14.8 13.4 18.2 17.2 21.6 13.4"/></svg>)svg";
        case UiIconId::FILE_IMAGE:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="3" width="18" height="18" rx="2"/><circle cx="8.5" cy="8.5" r="1.5"/><polyline points="21 15 16 10 5 21"/></svg>)svg";
        case UiIconId::SAVE:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z"/><polyline points="17 21 17 13 7 13 7 21"/><polyline points="7 3 7 8 15 8"/></svg>)svg";
        case UiIconId::SEARCH:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><circle cx="11" cy="11" r="7"/><line x1="21" y1="21" x2="16.65" y2="16.65"/></svg>)svg";
        case UiIconId::PALETTE:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="9"/><circle cx="9.5" cy="9.5" r="1.2"/><circle cx="14.5" cy="9.5" r="1.2"/><circle cx="8.5" cy="14" r="1.2"/><path d="M15 14.5a2 2 0 0 1-2 2"/></svg>)svg";
        case UiIconId::SIDEBAR:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="9" y1="3" x2="9" y2="21"/></svg>)svg";
        case UiIconId::LAYOUT_RESET:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><polyline points="1 4 1 10 7 10"/><path d="M3.51 15a9 9 0 1 0 2.13-9.36L1 10"/></svg>)svg";
        case UiIconId::SETTINGS:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 0 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-4 0v-.09a1.65 1.65 0 0 0-1-1.51 1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 0 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1 0-4h.09a1.65 1.65 0 0 0 1.51-1 1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 0 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33h.01a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 0 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82v.01a1.65 1.65 0 0 0 1.51 1H21a2 2 0 0 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z"/></svg>)svg";
        case UiIconId::INFO:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none"><circle cx="12" cy="12" r="9.5" fill="currentColor" fill-opacity="0.22" stroke="currentColor" stroke-width="2.1"/><circle cx="12" cy="7.6" r="1.5" fill="currentColor"/><line x1="12" y1="11.2" x2="12" y2="17" stroke="currentColor" stroke-width="2.6" stroke-linecap="round"/></svg>)svg";
        case UiIconId::ERROR_CIRCLE:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none"><circle cx="12" cy="12" r="9.5" fill="currentColor" fill-opacity="0.22" stroke="currentColor" stroke-width="2.1"/><path d="M8.8 8.8l6.4 6.4M15.2 8.8l-6.4 6.4" stroke="currentColor" stroke-width="2.5" stroke-linecap="round"/></svg>)svg";
        case UiIconId::WARNING_TRIANGLE:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none"><path d="M10.4 3.6L1.9 18.4A1.8 1.8 0 0 0 3.5 21h17a1.8 1.8 0 0 0 1.6-2.6L13.6 3.6a1.8 1.8 0 0 0-3.2 0z" fill="currentColor" fill-opacity="0.22" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/><line x1="12" y1="8.6" x2="12" y2="14.2" stroke="currentColor" stroke-width="2.6" stroke-linecap="round"/><circle cx="12" cy="17.4" r="1.4" fill="currentColor"/></svg>)svg";
        case UiIconId::CHEVRON_RIGHT:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><polyline points="9 6 15 12 9 18"/></svg>)svg";
        case UiIconId::CHEVRON_DOWN:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><polyline points="6 9 12 15 18 9"/></svg>)svg";
        case UiIconId::DEBUG_BUG:
            return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none"><rect x="7" y="7" width="10" height="12" rx="5" stroke="currentColor" stroke-width="1.9"/><path d="M9.5 7V5.5C9.5 4.4 10.6 3.5 12 3.5C13.4 3.5 14.5 4.4 14.5 5.5V7" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><line x1="12" y1="7" x2="12" y2="19" stroke="currentColor" stroke-width="1.5"/><line x1="3.5" y1="9" x2="7" y2="10.5" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><line x1="3" y1="13" x2="7" y2="13" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><line x1="3.5" y1="17" x2="7" y2="15.5" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><line x1="20.5" y1="9" x2="17" y2="10.5" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><line x1="21" y1="13" x2="17" y2="13" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><line x1="20.5" y1="17" x2="17" y2="15.5" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>)svg";
    }
    return {};
}

wxBitmapBundle render_tinted_svg(UiIconId id, std::uint32_t rgb24, wxSize logical_size_dip) {
    if (id == UiIconId::APP_LOGO || id == UiIconId::APP_LOGO_CHROME) {
        std::error_code ec;
        const std::filesystem::path cwd = std::filesystem::current_path(ec);
        const std::filesystem::path exe_dir =
            std::filesystem::path(wxStandardPaths::Get().GetExecutablePath().utf8_string())
                .parent_path();
        const int target_px = std::max(logical_size_dip.GetWidth(), logical_size_dip.GetHeight());
        const int bucket = (target_px <= 16)    ? 16
                           : (target_px <= 24)  ? 24
                           : (target_px <= 32)  ? 32
                           : (target_px <= 48)  ? 48
                           : (target_px <= 64)  ? 64
                           : (target_px <= 128) ? 128
                                                : 256;
        const std::string sub = std::format("hicolor/{0}x{0}/apps/dev.magpiny.uyawa.png", bucket);
        const std::array<std::filesystem::path, 7> candidates{{
            exe_dir / "assets" / "icons" / sub,
            cwd / "assets" / "icons" / sub,
            exe_dir.parent_path().parent_path() / "assets" / "icons" / sub,
            exe_dir / "assets" / "icons" / "uyawa.png",
            cwd / "assets" / "icons" / "uyawa.png",
            exe_dir.parent_path() / "share" / "uyawa" / "icons" / sub,
            std::filesystem::path("/usr/share/icons") / sub,
        }};
        for (const auto &p : candidates) {
            ec.clear();
            if (!p.empty() && std::filesystem::is_regular_file(p, ec) && !ec) {
                wxImage img;
                if (img.LoadFile(wxString::FromUTF8(p.string()), wxBITMAP_TYPE_PNG) && img.IsOk()) {
                    if (img.GetWidth() != logical_size_dip.GetWidth() ||
                        img.GetHeight() != logical_size_dip.GetHeight()) {
                        img.Rescale(std::max(1, logical_size_dip.GetWidth()),
                                    std::max(1, logical_size_dip.GetHeight()),
                                    wxIMAGE_QUALITY_HIGH);
                    }
                    return wxBitmapBundle::FromBitmap(wxBitmap(img));
                }
            }
        }
    }
    std::string svg(get_ui_icon_svg(id));
    if (id != UiIconId::APP_LOGO && id != UiIconId::APP_LOGO_CHROME) {
        const std::string hex = std::format("#{:06X}", rgb24 & 0xFFFFFFU);
        constexpr std::string_view TOKEN = "currentColor";
        std::size_t pos = 0U;
        while ((pos = svg.find(TOKEN, pos)) != std::string::npos) {
            svg.replace(pos, TOKEN.size(), hex);
            pos += hex.size();
        }
    }
    return wxBitmapBundle::FromSVG(svg.c_str(), logical_size_dip);
}

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::string to_lower_copy(std::string s) {
    for (char &ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

[[nodiscard]] fs::path locate_pl_icons_dir() {
    static fs::path s_cached_dir;
    static bool s_searched = false;
    if (s_searched) {
        return s_cached_dir;
    }
    s_searched = true;

    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    const fs::path exe_path(wxStandardPaths::Get().GetExecutablePath().utf8_string());
    const fs::path exe_dir = exe_path.parent_path();

    const std::array<fs::path, 6> candidates{{
        cwd / "assets" / "icons" / "pl-icons",
        exe_dir / "assets" / "icons" / "pl-icons",
        exe_dir.parent_path() / "assets" / "icons" / "pl-icons",
        exe_dir.parent_path().parent_path() / "assets" / "icons" / "pl-icons",
        exe_dir.parent_path() / "share" / "uyawa" / "icons" / "pl-icons",
        fs::path("/usr/share/uyawa/icons/pl-icons"),
    }};

    for (const auto &dir : candidates) {
        ec.clear();
        if (!dir.empty() && fs::is_directory(dir, ec) && !ec) {
            s_cached_dir = dir;
            return s_cached_dir;
        }
    }
    return {};
}

}  // namespace

std::string resolve_pl_icon_name(const std::filesystem::path &path) {
    const std::string fname = to_lower_copy(path.filename().string());
    const std::string ext = to_lower_copy(path.extension().string());

    // Exact filenames & multi-dot framework conventions first.
    if (fname == "cmakelists.txt" || fname == "cmakepresets.json" ||
        fname == "cmakeuserpresets.json" || ext == ".cmake") {
        return "cmake";
    }
    if (fname == "build.ninja" || fname == "rules.ninja" || ext == ".ninja") {
        return "ninja";
    }
    if (fname == ".gitignore" || fname == ".gitattributes" || fname == ".gitmodules" ||
        fname == ".gitconfig") {
        return "git";
    }
    if (fname == ".clangd" || fname == ".clang-format" || fname == ".clang-tidy") {
        return "clang";
    }
    if (fname == "license" || fname == "license.md" || fname == "license.txt" ||
        fname == "copying" || fname == "copying.md") {
        return "license";
    }
    if (fname == "package.json" || fname == "package-lock.json" || fname == ".nvmrc" ||
        fname == "yarn.lock" || fname == "pnpm-lock.yaml") {
        return "nodejs";
    }
    if (fname == "angular.json" || fname.ends_with(".component.ts") ||
        fname.ends_with(".module.ts") || fname.ends_with(".service.ts") ||
        fname.ends_with(".ng.html")) {
        return "angular";
    }
    if (fname == "manage.py" || fname == "wsgi.py" || fname == "asgi.py" ||
        fname == "settings.py" || ext == ".djhtml" || ext == ".jinja" || ext == ".jinja2") {
        return "django";
    }
    if (fname == "cargo.toml" || fname == "cargo.lock" || ext == ".rs") {
        return "rust";
    }
    if (fname == "go.mod" || fname == "go.sum" || ext == ".go") {
        return "go";
    }
    if (fname.starts_with("tailwind.config")) {
        return "tailwind";
    }
    if (fname.starts_with("next.config")) {
        return "nextjs";
    }
    if (fname.starts_with("astro.config") || ext == ".astro") {
        return "astro";
    }
    if (fname.starts_with("svelte.config") || ext == ".svelte") {
        return "svelte";
    }
    if (fname == "dockerfile" || fname.starts_with("dockerfile.") || fname == ".dockerignore") {
        return "dockerfile";
    }
    if (fname == ".editorconfig") {
        return "editorconfig";
    }
    if (fname == ".env" || fname.starts_with(".env.") || ext == ".env") {
        return "env";
    }
    if (fname == "gemfile" || fname == "gemfile.lock" || fname == "rakefile" ||
        fname == "config.ru" || fname.ends_with(".erb") || fname.ends_with(".rhtml")) {
        return "rails";
    }
    if (fname == "pubspec.yaml" || fname == "pubspec.lock" || fname == ".metadata") {
        return "flutter";
    }
    if (fname == "artisan" || fname.ends_with(".blade.php")) {
        return "laravel";
    }
    if (fname == "application.properties" || fname == "pom.xml") {
        return "spring";
    }
    if (fname == ".zshrc" || fname == ".zshenv" || fname == ".zprofile" || ext == ".zsh") {
        return "zsh";
    }
    if (fname == "config.fish" || ext == ".fish") {
        return "fish";
    }
    if (fname == ".vimrc" || fname == "_vimrc" || fname == "init.vim" || ext == ".vim") {
        return "vim";
    }
    if (fname == "build.gradle" || fname == "build.gradle.kts" || fname == "settings.gradle" ||
        fname == "settings.gradle.kts" || fname == "gradlew" || fname == "gradlew.bat" ||
        fname == "gradle.properties" || ext == ".gradle") {
        return "gradle";
    }
    if (ext == ".svg") {
        return "svg";
    }
    if (fname == "androidmanifest.xml" || ext == ".apk" || ext == ".aab") {
        return "android";
    }
    if (fname == "deno.json" || fname == "deno.jsonc" || fname == "deno.lock") {
        return "deno";
    }
    if (fname == ".npmrc" || fname == ".npmignore" || fname == "npm-shrinkwrap.json") {
        return "npm";
    }
    if (fname == "redis.conf" || ext == ".rdb") {
        return "redis";
    }
    if (fname.find("mongo") != std::string::npos && ext == ".conf") {
        return "mongodb";
    }
    if (fname.find("mysql") != std::string::npos || ext == ".mysql") {
        return "mysql";
    }
    if (fname.find("postgres") != std::string::npos || ext == ".pgsql" || ext == ".psql") {
        return "postgresql";
    }
    if (ext == ".pls" || ext == ".plsql" || ext == ".ora") {
        return "oracle";
    }
    if (fname.find("redux") != std::string::npos || fname.ends_with(".slice.ts") ||
        fname.ends_with(".slice.js")) {
        return "redux";
    }
    if (fname.find("jquery") != std::string::npos) {
        return "jquery";
    }
    if (fname.find("flask") != std::string::npos) {
        return "flask";
    }
    if (fname.find("materialize") != std::string::npos) {
        return "materialize";
    }
    if (fname.find("codeigniter") != std::string::npos) {
        return "codeigniter";
    }
    if (fname == ".bashrc" || fname == ".bash_profile" || fname == ".profile" || ext == ".bash" ||
        ext == ".sh") {
        return "bash";
    }

    // Standard programming language & asset extensions.
    if (ext == ".hpp" || ext == ".hh" || ext == ".hxx" || ext == ".ipp" || ext == ".tpp") {
        return "hpp";
    }
    if (ext == ".h") {
        return "h";
    }
    if (ext == ".cpp" || ext == ".cc" || ext == ".cxx") {
        return "c++";
    }
    if (ext == ".cs" || ext == ".csx") {
        return "c#";
    }
    if (ext == ".hs" || ext == ".lhs") {
        return "haskell";
    }
    if (ext == ".kt" || ext == ".kts") {
        return "kotlin";
    }
    if (ext == ".c") {
        return "c";
    }
    if (ext == ".py" || ext == ".pyw" || ext == ".pyi") {
        return "python";
    }
    if (ext == ".js" || ext == ".mjs" || ext == ".cjs") {
        return "javascript";
    }
    if (ext == ".ts" || ext == ".mts" || ext == ".cts") {
        return "typescript";
    }
    if (ext == ".jsx" || ext == ".tsx") {
        return "react";
    }
    if (ext == ".vue") {
        return "vuejs";
    }
    if (ext == ".java" || ext == ".jar" || ext == ".class") {
        return "java";
    }
    if (ext == ".html" || ext == ".htm") {
        return "html";
    }
    if (ext == ".css" || ext == ".scss" || ext == ".sass" || ext == ".less") {
        return "css";
    }
    if (ext == ".json" || ext == ".jsonc") {
        return "json";
    }
    if (ext == ".xml" || ext == ".xsd" || ext == ".xsl" || ext == ".plist" || ext == ".ui" ||
        ext == ".rc") {
        return "xml";
    }
    if (ext == ".yml" || ext == ".yaml") {
        return "yaml";
    }
    if (ext == ".toml") {
        return "toml";
    }
    if (ext == ".ini" || ext == ".cfg" || ext == ".properties") {
        return "ini";
    }
    if (ext == ".conf" || ext == ".config" || ext == ".rc") {
        return "conf";
    }
    if (ext == ".sh" || ext == ".bash") {
        return "shell";
    }
    if (ext == ".ps1" || ext == ".psm1" || ext == ".psd1") {
        return "powershell";
    }
    if (ext == ".bat" || ext == ".cmd") {
        return "batch";
    }
    if (ext == ".ex" || ext == ".exs" || ext == ".heex" || ext == ".leex") {
        return "elixir";
    }
    if (ext == ".erl" || ext == ".hrl") {
        return "erlang";
    }
    if (ext == ".cs" || ext == ".csx" || ext == ".csproj") {
        return "csharp";
    }
    if (ext == ".cob" || ext == ".cbl" || ext == ".cpy") {
        return "cobol";
    }
    if (ext == ".pyx" || ext == ".pxd" || ext == ".pxi") {
        return "cython";
    }
    if (ext == ".dart") {
        return "dart";
    }
    if (ext == ".lua" || ext == ".luau") {
        return "lua";
    }
    if (ext == ".f" || ext == ".f90" || ext == ".f95" || ext == ".f03" || ext == ".for" ||
        ext == ".fpp") {
        return "fortran";
    }
    if (ext == ".gleam") {
        return "gleam";
    }
    if (ext == ".jl") {
        return "julia";
    }
    if (ext == ".ml" || ext == ".mli" || ext == ".mll" || ext == ".mly") {
        return "ocaml";
    }
    if (ext == ".rb" || ext == ".rbw" || ext == ".gemspec") {
        return "ruby";
    }
    if (ext == ".vala" || ext == ".vapi") {
        return "vala";
    }
    if (ext == ".zig" || ext == ".zon") {
        return "zig";
    }
    if (ext == ".swift") {
        return "swift";
    }
    if (ext == ".m" || ext == ".mm") {
        return "objc";
    }
    if (ext == ".prisma") {
        return "prisma";
    }
    if (ext == ".graphql" || ext == ".gql") {
        return "graphql";
    }
    if (ext == ".desktop" || ext == ".directory") {
        return "desktop";
    }
    if (ext == ".a" || ext == ".so" || ext == ".dll" || ext == ".dylib" || ext == ".lib" ||
        ext == ".o" || ext == ".obj" || ext == ".ko") {
        return "library";
    }
    if (ext == ".md" || ext == ".markdown" || ext == ".rst") {
        return "markdown";
    }
    if (ext == ".glsl" || ext == ".hlsl" || ext == ".vert" || ext == ".frag" || ext == ".wgsl" ||
        ext == ".comp") {
        return "shader";
    }
    if (ext == ".qml" || ext == ".qmlproject" || fname == "qmldir") {
        return "qml";
    }
    if (ext == ".pro" || ext == ".pri" || ext == ".qrc" || ext == ".ui") {
        return "qt";
    }
    if (ext == ".sql" || ext == ".sqlite" || ext == ".db") {
        return "sql";
    }
    return {};
}

wxBitmapBundle load_pl_icon_for_path(const std::filesystem::path &path,
                                     std::uint32_t fallback_rgb24, wxSize logical_size_dip) {
    const std::string stem = resolve_pl_icon_name(path);
    if (!stem.empty()) {
        const std::string cache_key = std::format("{}:{}x{}", stem, logical_size_dip.GetWidth(),
                                                  logical_size_dip.GetHeight());
        static std::unordered_map<std::string, wxBitmapBundle> s_cache;
        if (const auto it = s_cache.find(cache_key); it != s_cache.end()) {
            return it->second;
        }

        const fs::path icons_dir = locate_pl_icons_dir();
        if (!icons_dir.empty()) {
            const fs::path svg_file = icons_dir / (stem + ".svg");
            std::error_code ec;
            if (fs::is_regular_file(svg_file, ec) && !ec) {
                wxBitmapBundle bundle = wxBitmapBundle::FromSVGFile(
                    wxString::FromUTF8(svg_file.string()), logical_size_dip);
                if (bundle.IsOk()) {
                    s_cache.emplace(cache_key, bundle);
                    return bundle;
                }
            }
        }
    }

    const std::string ext = to_lower_copy(path.extension().string());
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".svg" || ext == ".webp" ||
        ext == ".bmp" || ext == ".gif" || ext == ".ico") {
        return render_tinted_svg(UiIconId::FILE_IMAGE, fallback_rgb24, logical_size_dip);
    }
    return render_tinted_svg(UiIconId::FILE_TEXT, fallback_rgb24, logical_size_dip);
}

}  // namespace uyawa::ui
