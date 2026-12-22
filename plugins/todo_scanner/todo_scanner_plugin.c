/* /////////////////////////////////////////////////////////////////////////////
 * Name:        plugins/todo_scanner/todo_scanner_plugin.c
 * Purpose:     Reference Native Plugin #3 — TODO / FIXME / HACK Scanner
 * Author:      Wanjare <wanjare@magpiny.dev>
 * Created:     2026-12-22
 * Copyright:   (c) 2026 Magpiny. All rights reserved.
 * Licence:     Apache-2.0
 * ///////////////////////////////////////////////////////////////////////////// */

/* SPDX-License-Identifier: Apache-2.0 */

#include "uyawa/plugin/uyawa_plugin_abi.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define UYAWA_PLUGIN_EXPORT __declspec(dllexport)
#else
#define UYAWA_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

static const UyawaHostApi *g_host = NULL;

static void on_scan_todos(void *user_data) {
    (void)user_data;
    if (g_host == NULL || g_host->log_message == NULL) {
        return;
    }

#ifdef _WIN32
    FILE *pipe = _popen("findstr /S /N \"TODO: FIXME: HACK:\" src\\* include\\* 2>NUL", "r");
#else
    FILE *pipe = popen("grep -rnE 'TODO:|FIXME:|HACK:' src include 2>/dev/null | head -n 20", "r");
#endif
    if (pipe == NULL) {
        const char *err = "[todo_scanner] Unable to invoke search helper.";
        g_host->log_message(2U, err, strlen(err));
        return;
    }

    char line[512];
    unsigned int hits = 0U;
    while (fgets(line, (int)sizeof(line), pipe) != NULL) {
        size_t len = strlen(line);
        while (len > 0U && (line[len - 1U] == '\n' || line[len - 1U] == '\r')) {
            line[--len] = '\0';
        }
        if (len > 0U) {
            ++hits;
            g_host->log_message(1U, line, len);
        }
    }
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif

    char summary[128];
    snprintf(summary, sizeof(summary), "[todo_scanner] Scan complete: %u annotation(s) reported.",
             hits);
    g_host->log_message(1U, summary, strlen(summary));
}

UYAWA_PLUGIN_EXPORT int uyawa_plugin_init(const UyawaHostApi *host,
                                          UyawaPluginDescriptor *out_desc) {
    if (host == NULL || out_desc == NULL || host->abi_version != UYAWA_PLUGIN_ABI_VERSION) {
        return -1;
    }
    g_host = host;

    out_desc->abi_version = UYAWA_PLUGIN_ABI_VERSION;
    out_desc->capabilities =
        UYAWA_CAP_READ_BUFFER | UYAWA_CAP_REGISTER_COMMAND | UYAWA_CAP_DIAGNOSTICS;
    out_desc->plugin_id = "dev.magpiny.uyawa.todo_scanner";
    out_desc->display_name = "TODO & FIXME Scanner";
    out_desc->semver = "1.0.0";

    if (host->register_command != NULL) {
        (void)host->register_command("todo_scanner.scan", NULL, on_scan_todos);
    }
    return 0;
}

UYAWA_PLUGIN_EXPORT void uyawa_plugin_shutdown(void) {
    g_host = NULL;
}
