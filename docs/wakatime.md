# WakaTime Integration for Uyawa

Uyawa ships with a native **WakaTime Time Tracker** plugin in [`plugins/wakatime/`](../plugins/wakatime/) that dispatches coding-activity heartbeats via the official `wakatime-cli`.

---

## Setup (3 Minutes)

### 1. Install `wakatime-cli`
Download the latest binary for your OS from [wakatime/wakatime-cli](https://github.com/wakatime/wakatime-cli/releases) (or install via your package manager):
```bash
# Arch Linux (AUR)
yay -S wakatime

# Or install via Python pip
pip install wakatime
```
Verify it is on your `PATH`:
```bash
wakatime-cli --version
```

### 2. Configure Your API Key
Create or edit `~/.wakatime.cfg` (on Windows: `%USERPROFILE%\.wakatime.cfg`):
```ini
[settings]
api_key = waka_your_secret_api_key_here
```

### 3. Install the Uyawa WakaTime Plugin
After building Uyawa, copy the compiled plugin folder into Uyawa’s plugins directory:
```bash
mkdir -p ~/.config/uyawa/plugins/wakatime
cp build/linux-x64-release/plugins/wakatime/* ~/.config/uyawa/plugins/wakatime/
```

Open **Settings → Extensions & Plugins… (`Ctrl+Shift+X`)** in Uyawa to confirm **WakaTime Time Tracker (`dev.magpiny.uyawa.wakatime`)** is listed.

---

## Commands Provided
- `wakatime.heartbeat` — Dispatches a rate-limited heartbeat (at most once every 120 seconds) tagged with `--plugin "uyawa/1.0.3 uyawa-wakatime/1.0.3"`.
- `wakatime.status` — Logs the active session status and total heartbeats dispatched.
