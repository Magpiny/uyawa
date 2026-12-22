/* /////////////////////////////////////////////////////////////////////////////
 * Name:        plugins/word_stats/word_stats_plugin.c
 * Purpose:     Reference Native Plugin #2 — Word & Reading-Time Counter
 * Author:      Wanjare <wanjare@magpiny.dev>
 * Created:     2026-12-22
 * Copyright:   (c) 2026 Magpiny. All rights reserved.
 * Licence:     Apache-2.0
 * ///////////////////////////////////////////////////////////////////////////// */

/* SPDX-License-Identifier: Apache-2.0 */

#include "uyawa/plugin/uyawa_plugin_abi.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define UYAWA_PLUGIN_EXPORT __declspec(dllexport)
#else
#define UYAWA_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

static const UyawaHostApi *g_host = NULL;

static void count_sample_metrics(const char *text, size_t *out_words, size_t *out_lines) {
    size_t words = 0U;
    size_t lines = 1U;
    int in_word = 0;
    for (const char *p = text; *p != '\0'; ++p) {
        if (*p == '\n') {
            ++lines;
        }
        if (isspace((unsigned char)*p)) {
            in_word = 0;
        } else if (!in_word) {
            in_word = 1;
            ++words;
        }
    }
    *out_words = words;
    *out_lines = lines;
}

static void on_word_stats_report(void *user_data) {
    (void)user_data;
    if (g_host == NULL || g_host->log_message == NULL) {
        return;
    }
    /* Demonstrates a lightweight analysis command reading README.md if present. */
    FILE *fp = fopen("README.md", "rb");
    if (fp == NULL) {
        const char *msg = "[word_stats] Ready — open a workspace with README.md to inspect stats.";
        g_host->log_message(1U, msg, strlen(msg));
        return;
    }
    char buf[8192];
    const size_t n = fread(buf, 1U, sizeof(buf) - 1U, fp);
    buf[n] = '\0';
    fclose(fp);

    size_t words = 0U;
    size_t lines = 0U;
    count_sample_metrics(buf, &words, &lines);
    const size_t read_min = (words + 199U) / 200U;

    char out[192];
    snprintf(out, sizeof(out),
             "[word_stats] README.md: %zu lines · %zu words · ~%zu min read",
             lines, words, read_min > 0U ? read_min : 1U);
    g_host->log_message(1U, out, strlen(out));
}

UYAWA_PLUGIN_EXPORT int uyawa_plugin_init(const UyawaHostApi *host,
                                          UyawaPluginDescriptor *out_desc) {
    if (host == NULL || out_desc == NULL || host->abi_version != UYAWA_PLUGIN_ABI_VERSION) {
        return -1;
    }
    g_host = host;

    out_desc->abi_version = UYAWA_PLUGIN_ABI_VERSION;
    out_desc->capabilities =
        UYAWA_CAP_READ_BUFFER | UYAWA_CAP_REGISTER_COMMAND | UYAWA_CAP_STATUS_WIDGET;
    out_desc->plugin_id = "dev.magpiny.uyawa.word_stats";
    out_desc->display_name = "Word & Reading-Time Stats";
    out_desc->semver = "1.0.0";

    if (host->register_command != NULL) {
        (void)host->register_command("word_stats.report", NULL, on_word_stats_report);
    }
    return 0;
}

UYAWA_PLUGIN_EXPORT void uyawa_plugin_shutdown(void) {
    g_host = NULL;
}
