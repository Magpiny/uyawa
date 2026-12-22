/* /////////////////////////////////////////////////////////////////////////////
 * Name:        tests/unit/sample_plugin.c
 * Purpose:     Minimal C99 sample native plugin testing Uyawa Plugin ABI v1
 * Author:      Wanjare <wanjare@magpiny.dev>
 * Created:     2026-12-21
 * Copyright:   (c) 2026 Magpiny. All rights reserved.
 * Licence:     Apache-2.0
 * ///////////////////////////////////////////////////////////////////////////// */

/* SPDX-License-Identifier: Apache-2.0 */

#include "uyawa/plugin/uyawa_plugin_abi.h"

#ifdef _WIN32
#define UYAWA_PLUGIN_EXPORT __declspec(dllexport)
#else
#define UYAWA_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

static const UyawaHostApi *g_host = NULL;
static int g_invoked = 0;

static void sample_cmd_handler(void *user_data) {
    (void)user_data;
    ++g_invoked;
    if (g_host != NULL && g_host->log_message != NULL) {
        const char msg[] = "sample.hello invoked";
        g_host->log_message(1U, msg, sizeof(msg) - 1U);
    }
}

UYAWA_PLUGIN_EXPORT int uyawa_plugin_init(const UyawaHostApi *host,
                                          UyawaPluginDescriptor *out_desc) {
    if (host == NULL || out_desc == NULL || host->abi_version != UYAWA_PLUGIN_ABI_VERSION) {
        return -1;
    }
    g_host = host;
    out_desc->abi_version = UYAWA_PLUGIN_ABI_VERSION;
    out_desc->capabilities = UYAWA_CAP_REGISTER_COMMAND;
    out_desc->plugin_id = "dev.magpiny.sample_plugin";
    out_desc->display_name = "Uyawa Sample Plugin";
    out_desc->semver = "1.0.0";

    if (host->register_command != NULL) {
        host->register_command("sample.hello", NULL, &sample_cmd_handler);
    }
    if (host->log_message != NULL) {
        const char msg[] = "sample plugin initialized";
        host->log_message(0U, msg, sizeof(msg) - 1U);
    }
    return 0;
}

UYAWA_PLUGIN_EXPORT void uyawa_plugin_shutdown(void) {
    g_host = NULL;
}
