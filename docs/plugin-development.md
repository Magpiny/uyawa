# Writing Uyawa Plugins

Uyawa ships with a fast, capability-enforced **Native C99 Plugin ABI** (`include/uyawa/plugin/uyawa_plugin_abi.h`). Because the ABI is pure C99, you can author plugins in **C, C++, Rust (`cdylib`), or Zig** with zero runtime overhead.

---

## 1. Anatomy of an Uyawa Plugin

Every plugin lives in its own folder under your plugins directory (`~/.config/uyawa/plugins/<plugin_name>/` on Linux, `%APPDATA%\uyawa\plugins\<plugin_name>\` on Windows) and contains two files:

1. **`plugin.json`** — Human-readable metadata & capability manifest.
2. **A shared library** (`.so` on Linux, `.dll` on Windows) exporting two symbols:
   - `int uyawa_plugin_init(const UyawaHostApi *host, UyawaPluginDescriptor *out_desc)`
   - `void uyawa_plugin_shutdown(void)`

---

## 2. The Frozen C99 ABI (`uyawa_plugin_abi.h`)

```c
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
```

### Capability Enforcement
When Uyawa loads a native plugin, `PluginHost::LoadNativePlugin()` verifies:
1. `out_desc.abi_version == UYAWA_PLUGIN_ABI_VERSION`
2. `(out_desc.capabilities & ~allowed_capabilities) == 0`

If a plugin requests a capability not granted by the host policy, it is rejected immediately (`PluginError::CAPABILITY_DENIED`) before any command runs.

---

## 3. Step-by-Step: Your First Plugin

### Step 1: Create `plugin.json`
```json
{
  "id": "com.example.hello_uyawa",
  "name": "Hello Uyawa",
  "version": "1.0.0",
  "description": "Logs a greeting when invoked from the Command Palette.",
  "kind": "native",
  "entry": "libhello_uyawa.so",
  "capabilities": ["register_command"]
}
```

### Step 2: Write `hello_uyawa.c`
```c
#include "uyawa/plugin/uyawa_plugin_abi.h"
#include <string.h>

#ifdef _WIN32
#define PLUGIN_EXPORT __declspec(dllexport)
#else
#define PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

static const UyawaHostApi *g_host = NULL;

static void on_say_hello(void *user_data) {
    (void)user_data;
    const char *msg = "[hello_uyawa] Hello from a native C99 plugin!";
    if (g_host && g_host->log_message) {
        g_host->log_message(1U, msg, strlen(msg));
    }
}

PLUGIN_EXPORT int uyawa_plugin_init(const UyawaHostApi *host,
                                    UyawaPluginDescriptor *out_desc) {
    if (!host || !out_desc || host->abi_version != UYAWA_PLUGIN_ABI_VERSION) {
        return -1;
    }
    g_host = host;

    out_desc->abi_version  = UYAWA_PLUGIN_ABI_VERSION;
    out_desc->capabilities = UYAWA_CAP_REGISTER_COMMAND;
    out_desc->plugin_id    = "com.example.hello_uyawa";
    out_desc->display_name = "Hello Uyawa";
    out_desc->semver       = "1.0.0";

    if (host->register_command) {
        host->register_command("hello_uyawa.greet", NULL, on_say_hello);
    }
    return 0;
}

PLUGIN_EXPORT void uyawa_plugin_shutdown(void) {
    g_host = NULL;
}
```

### Step 3: Compile & Install
```bash
# Linux
cc -std=c17 -shared -fPIC -O2 -I/path/to/uyawa/include \
   hello_uyawa.c -o libhello_uyawa.so

mkdir -p ~/.config/uyawa/plugins/hello_uyawa
cp plugin.json libhello_uyawa.so ~/.config/uyawa/plugins/hello_uyawa/
```

Open **Settings → Extensions & Plugins… (`Ctrl+Shift+X`)** in Uyawa to inspect and manage installed plugins.

---

## 4. Five Bundled Reference Plugins to Learn From

Uyawa includes **5 working, compiled native plugins** in [`plugins/`](../plugins/) that are automatically built alongside the editor (`build/<preset>/plugins/<name>/`):

| # | Plugin | Source | What It Demonstrates |
| :-: | :--- | :--- | :--- |
| 1 | **WakaTime Time Tracker** | [`plugins/wakatime/wakatime_plugin.c`](../plugins/wakatime/wakatime_plugin.c) | Stateful `user_data` struct, 120s rate limiting, external CLI (`wakatime-cli`) dispatch |
| 2 | **Word & Reading-Time Stats** | [`plugins/word_stats/word_stats_plugin.c`](../plugins/word_stats/word_stats_plugin.c) | File inspection, text tokenization, formatted status logging |
| 3 | **TODO & FIXME Scanner** | [`plugins/todo_scanner/todo_scanner_plugin.c`](../plugins/todo_scanner/todo_scanner_plugin.c) | Cross-platform workspace scanning and `UYAWA_CAP_DIAGNOSTICS` reporting |
| 4 | **UUID v4 & ISO-8601 Timestamp** | [`plugins/uuid_timestamp/uuid_timestamp_plugin.c`](../plugins/uuid_timestamp/uuid_timestamp_plugin.c) | Registering multiple commands from a single plugin (`util.generate_uuid_v4`, `util.iso8601_timestamp`) |
| 5 | **Git Quick Summary** | [`plugins/git_quick_summary/git_quick_summary_plugin.c`](../plugins/git_quick_summary/git_quick_summary_plugin.c) | Safe subprocess execution and `UYAWA_CAP_STATUS_WIDGET` integration |
