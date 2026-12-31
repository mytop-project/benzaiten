# Benzaiten

Benzaiten is the Onii Rainbow web browser: one browser for Lavender (Linux desktop), Lilac (Linux mobile) and Android, as a standalone Android app. Engines are separate modules behind the Rainbow Engine Interface (REI), so engines and the browser update on their own schedules.

Design of record: [tracker #1029](https://github.com/mytop-project/tracker/issues/1029). This repository holds code only; designs, decisions and mockups live in the tracker.

## Layout

| Path | What it is |
|---|---|
| `spec/rei.md`, `include/rei/rei.h` | The engine interface (REI 0.1) |
| `spec/core-api.md`, `core/` | The engine-neutral shell core, standard C |
| `engines/blink-cef/` | Blink core for Linux, on CEF with off-screen rendering (M0) |
| `engines/webkit-wpe/` | WebKit core on WPE WebKit (M1; not built yet, Fedora 45 doesn't ship WPE) |
| `shell/linux/` | Linux shell, Qt 6 / QML with Kirigami |
| `tests/` | Core unit tests, headless engine test, synthetic fixtures |
| `packaging/` | RPM specs (the browser, and each engine as its own package), pinned CEF version and its fetch script |
| `.github/workflows/` | Manual-dispatch CI and the unstable release flow |

## Status

M0 (tracker #1029 section 6). Builds and tests run in CI only. Nothing here has been tested on a real Wayland session, GPU, touch screen or with Orca yet.

## Licence

GPL-3.0-or-later. Engines keep their own licences.

## Packages

| Package | Version | Contents |
|---|---|---|
| `onii-benzaiten` | browser release | Linux shell; provides `benzaiten-rei-host` for each REI version it hosts; recommends the Blink engine |
| `onii-benzaiten-libs` | browser release | `libbenzaiten-core.so.0`, owns the engine directory |
| `onii-benzaiten-devel` | browser release | `rei/rei.h`, `benzaiten/core.h` |
| `onii-benzaiten-engine-blink` | CEF release | Blink module, helper, `blink-cef.rei-module` manifest and its own CEF runtime; requires a shell in its REI range |

Engines install, update and uninstall on their own. Without one, the browser shows its "no engine installed" page.
