/* /////////////////////////////////////////////////////////////////////////////
 * Name:        include/uyawa/plugin/uyawa_plugin_abi.h
 * Purpose:     Frozen C99/C17 FFI plugin contract (reserved v1.0, active v1.3)
 * Author:      Wanjare <wanjare@magpiny.dev>
 * Created:     2026-12-21
 * Copyright:   (c) 2026 Magpiny. All rights reserved.
 * Licence:     Apache-2.0
 * ///////////////////////////////////////////////////////////////////////////// */

/* SPDX-License-Identifier: Apache-2.0 */

#ifndef UYAWA_PLUGIN_ABI_H
#define UYAWA_PLUGIN_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UYAWA_PLUGIN_ABI_VERSION 1U

typedef enum UyawaCapabilityFlags {
    UYAWA_CAP_NONE             = 0U,
    UYAWA_CAP_READ_BUFFER      = 1U << 0U,
    UYAWA_CAP_REGISTER_COMMAND = 1U << 1U,
    UYAWA_CAP_DIAGNOSTICS      = 1U << 2U,
    UYAWA_CAP_STATUS_WIDGET    = 1U << 3U
} UyawaCapabilityFlags;

typedef struct UyawaPluginDescriptor {
    uint32_t    abi_version;
    uint32_t    capabilities;
    const char *plugin_id;
    const char *display_name;
    const char *semver;
} UyawaPluginDescriptor;

typedef struct UyawaHostApi {
    uint32_t abi_version;
    void (*log_message)(uint8_t level, const char *utf8_msg, size_t len);
    int (*register_command)(const char *command_id, void *user_data,
                            void (*callback)(void *user_data));
} UyawaHostApi;

typedef int (*UyawaPluginInitFn)(const UyawaHostApi *host, UyawaPluginDescriptor *out_desc);
typedef void (*UyawaPluginShutdownFn)(void);

#ifdef __cplusplus
}
#endif

#endif /* UYAWA_PLUGIN_ABI_H */
