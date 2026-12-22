/* /////////////////////////////////////////////////////////////////////////////
 * Name:        plugins/uuid_timestamp/uuid_timestamp_plugin.c
 * Purpose:     Reference Native Plugin #4 — UUID v4 & ISO-8601 Timestamp Generator
 * Author:      Wanjare <wanjare@magpiny.dev>
 * Created:     2026-12-22
 * Copyright:   (c) 2026 Magpiny. All rights reserved.
 * Licence:     Apache-2.0
 * ///////////////////////////////////////////////////////////////////////////// */

/* SPDX-License-Identifier: Apache-2.0 */

#include "uyawa/plugin/uyawa_plugin_abi.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define UYAWA_PLUGIN_EXPORT __declspec(dllexport)
#else
#define UYAWA_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

static const UyawaHostApi *g_host = NULL;

static void on_generate_uuid(void *user_data) {
    (void)user_data;
    if (g_host == NULL || g_host->log_message == NULL) {
        return;
    }

    uint8_t bytes[16];
    for (size_t i = 0U; i < 16U; ++i) {
        bytes[i] = (uint8_t)(rand() & 0xFF);
    }
    /* Set RFC-4122 version 4 and variant bits. */
    bytes[6] = (uint8_t)((bytes[6] & 0x0FU) | 0x40U);
    bytes[8] = (uint8_t)((bytes[8] & 0x3FU) | 0x80U);

    char out[96];
    snprintf(out, sizeof(out),
             "[uuid] %02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
             bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
    g_host->log_message(1U, out, strlen(out));
}

static void on_iso8601_now(void *user_data) {
    (void)user_data;
    if (g_host == NULL || g_host->log_message == NULL) {
        return;
    }
    const time_t now = time(NULL);
    struct tm utc_tm;
#ifdef _WIN32
    gmtime_s(&utc_tm, &now);
#else
    gmtime_r(&now, &utc_tm);
#endif
    char out[64];
    strftime(out, sizeof(out), "[timestamp] %Y-%m-%dT%H:%M:%SZ", &utc_tm);
    g_host->log_message(1U, out, strlen(out));
}

UYAWA_PLUGIN_EXPORT int uyawa_plugin_init(const UyawaHostApi *host,
                                          UyawaPluginDescriptor *out_desc) {
    if (host == NULL || out_desc == NULL || host->abi_version != UYAWA_PLUGIN_ABI_VERSION) {
        return -1;
    }
    g_host = host;
    srand((unsigned int)time(NULL));

    out_desc->abi_version = UYAWA_PLUGIN_ABI_VERSION;
    out_desc->capabilities = UYAWA_CAP_REGISTER_COMMAND;
    out_desc->plugin_id = "dev.magpiny.uyawa.uuid_timestamp";
    out_desc->display_name = "UUID v4 & ISO-8601 Timestamp";
    out_desc->semver = "1.0.0";

    if (host->register_command != NULL) {
        (void)host->register_command("util.generate_uuid_v4", NULL, on_generate_uuid);
        (void)host->register_command("util.iso8601_timestamp", NULL, on_iso8601_now);
    }
    return 0;
}

UYAWA_PLUGIN_EXPORT void uyawa_plugin_shutdown(void) {
    g_host = NULL;
}
