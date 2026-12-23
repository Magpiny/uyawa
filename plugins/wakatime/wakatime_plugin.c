/* /////////////////////////////////////////////////////////////////////////////
 * Name:        plugins/wakatime/wakatime_plugin.c
 * Purpose:     Reference Native Plugin #1 — WakaTime Coding Activity Tracker
 * Author:      Wanjare <wanjare@magpiny.dev>
 * Created:     2026-12-22
 * Copyright:   (c) 2026 Magpiny. All rights reserved.
 * Licence:     Apache-2.0
 * ///////////////////////////////////////////////////////////////////////////// */

/* SPDX-License-Identifier: Apache-2.0 */

#include "uyawa/plugin/uyawa_plugin_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define UYAWA_PLUGIN_EXPORT __declspec(dllexport)
#else
#define UYAWA_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

typedef struct WakaTimeState {
    const UyawaHostApi *host;
    time_t last_heartbeat_epoch;
    unsigned long heartbeats_sent;
} WakaTimeState;

static WakaTimeState g_state = {NULL, 0, 0UL};

static void log_info(const char *msg) {
    if (g_state.host != NULL && g_state.host->log_message != NULL && msg != NULL) {
        g_state.host->log_message(1U, msg, strlen(msg));
    }
}

static void on_send_heartbeat(void *user_data) {
    WakaTimeState *st = (WakaTimeState *)user_data;
    if (st == NULL) {
        return;
    }

    const time_t now = time(NULL);
    /* Rate-limit heartbeats to at most once every 120 seconds unless forced. */
    if (st->last_heartbeat_epoch != 0 && (now - st->last_heartbeat_epoch) < 120) {
        log_info("[wakatime] Heartbeat skipped (within 120s rate-limit window).");
        return;
    }

    /* Invoke wakatime-cli in the background when installed on PATH. */
#ifdef _WIN32
    const int rc = system("start /B wakatime-cli --plugin \"uyawa/1.0.3 uyawa-wakatime/1.0.3\" --entity-type app --entity uyawa >NUL 2>&1");
#else
    const int rc = system("command -v wakatime-cli >/dev/null 2>&1 && (wakatime-cli --plugin \"uyawa/1.0.3 uyawa-wakatime/1.0.3\" --entity-type app --entity uyawa >/dev/null 2>&1 &)");
#endif
    if (rc == 0) {
        st->last_heartbeat_epoch = now;
        st->heartbeats_sent += 1UL;
        log_info("[wakatime] Heartbeat dispatched to wakatime-cli.");
    } else {
        log_info("[wakatime] wakatime-cli not found on PATH. See docs/wakatime.md for setup.");
    }
}

static void on_show_status(void *user_data) {
    const WakaTimeState *st = (const WakaTimeState *)user_data;
    char buf[160];
    snprintf(buf, sizeof(buf), "[wakatime] Active · heartbeats sent this session: %lu",
             st != NULL ? st->heartbeats_sent : 0UL);
    log_info(buf);
}

UYAWA_PLUGIN_EXPORT int uyawa_plugin_init(const UyawaHostApi *host,
                                          UyawaPluginDescriptor *out_desc) {
    if (host == NULL || out_desc == NULL || host->abi_version != UYAWA_PLUGIN_ABI_VERSION) {
        return -1;
    }

    g_state.host = host;
    g_state.last_heartbeat_epoch = 0;
    g_state.heartbeats_sent = 0UL;

    out_desc->abi_version = UYAWA_PLUGIN_ABI_VERSION;
    out_desc->capabilities =
        UYAWA_CAP_READ_BUFFER | UYAWA_CAP_REGISTER_COMMAND | UYAWA_CAP_STATUS_WIDGET;
    out_desc->plugin_id = "dev.magpiny.uyawa.wakatime";
    out_desc->display_name = "WakaTime Time Tracker";
    out_desc->semver = "1.0.3";

    if (host->register_command != NULL) {
        (void)host->register_command("wakatime.heartbeat", &g_state, on_send_heartbeat);
        (void)host->register_command("wakatime.status", &g_state, on_show_status);
    }
    log_info("[wakatime] Plugin initialized (v1.0.3).");
    return 0;
}

UYAWA_PLUGIN_EXPORT void uyawa_plugin_shutdown(void) {
    log_info("[wakatime] Shutting down cleanly.");
    g_state.host = NULL;
}
