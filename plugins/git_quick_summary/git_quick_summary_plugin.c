/* /////////////////////////////////////////////////////////////////////////////
 * Name:        plugins/git_quick_summary/git_quick_summary_plugin.c
 * Purpose:     Reference Native Plugin #5 — Git Branch & Dirty-Status Summary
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

static void read_single_line_cmd(const char *cmd, char *out, size_t out_cap) {
    out[0] = '\0';
#ifdef _WIN32
    FILE *fp = _popen(cmd, "r");
#else
    FILE *fp = popen(cmd, "r");
#endif
    if (fp == NULL) {
        return;
    }
    if (fgets(out, (int)out_cap, fp) != NULL) {
        size_t len = strlen(out);
        while (len > 0U && (out[len - 1U] == '\n' || out[len - 1U] == '\r')) {
            out[--len] = '\0';
        }
    }
#ifdef _WIN32
    _pclose(fp);
#else
    pclose(fp);
#endif
}

static void on_git_summary(void *user_data) {
    (void)user_data;
    if (g_host == NULL || g_host->log_message == NULL) {
        return;
    }
    char branch[96];
    char sha[32];
    read_single_line_cmd("git rev-parse --abbrev-ref HEAD 2>/dev/null", branch, sizeof(branch));
    read_single_line_cmd("git rev-parse --short HEAD 2>/dev/null", sha, sizeof(sha));

    if (branch[0] == '\0') {
        const char *msg = "[git_summary] Current workspace is not a Git repository.";
        g_host->log_message(1U, msg, strlen(msg));
        return;
    }

    char out[224];
    snprintf(out, sizeof(out), "[git_summary] branch=%s · HEAD=%s", branch,
             sha[0] != '\0' ? sha : "none");
    g_host->log_message(1U, out, strlen(out));
}

UYAWA_PLUGIN_EXPORT int uyawa_plugin_init(const UyawaHostApi *host,
                                          UyawaPluginDescriptor *out_desc) {
    if (host == NULL || out_desc == NULL || host->abi_version != UYAWA_PLUGIN_ABI_VERSION) {
        return -1;
    }
    g_host = host;

    out_desc->abi_version = UYAWA_PLUGIN_ABI_VERSION;
    out_desc->capabilities = UYAWA_CAP_REGISTER_COMMAND | UYAWA_CAP_STATUS_WIDGET;
    out_desc->plugin_id = "dev.magpiny.uyawa.git_quick_summary";
    out_desc->display_name = "Git Quick Summary";
    out_desc->semver = "1.0.0";

    if (host->register_command != NULL) {
        (void)host->register_command("git_summary.status", NULL, on_git_summary);
    }
    return 0;
}

UYAWA_PLUGIN_EXPORT void uyawa_plugin_shutdown(void) {
    g_host = NULL;
}
