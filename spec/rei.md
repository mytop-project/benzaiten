# Rainbow Engine Interface (REI) 0.1

The contract between the Benzaiten shell core and an engine module. The C header `include/rei/rei.h` implements this text; they change together, and a change to either needs a version bump here. Design of record: mytop-project/tracker#1029.

## 1. Principles

- Plain C, plain data. No engine or toolkit type crosses the interface, so the same calls can later run across a process boundary (one engine host process per engine, planned for REI 0.2).
- Every struct begins with `struct_size`. Callers fill it; receivers ignore fields beyond what they know and refuse structs smaller than the fields they need.
- Engines advertise capabilities; the shell never assumes one.
- Strings are UTF-8, owned by the caller and valid only during the call. Frame pixels are valid only during the frame callback.
- An engine never proceeds past a TLS error, never opens windows itself and never decides what a navigation to a Tor or I2P address does: it asks the shell.

## 2. Versioning

`REI_VERSION_MAJOR`.`REI_VERSION_MINOR`. While the major version is 0, any minor change may break compatibility; modules declare the exact range they serve in their manifest (`rei_min`, `rei_max`) and the shell refuses modules outside it before loading the library. From 1.0, minor versions only add.

## 3. Modules

A module is a shared object exporting `rei_module_entry(host_major, host_minor)`, which returns a `rei_engine_vtable` or NULL. Beside it sits a manifest, `<id>.rei-module`:

```
id = webkit-wpe
name = WebKit
engine_version = 2.52.1
library = libbenzaiten-engine-webkit-wpe.so
rei_min = 0.1
rei_max = 0.1
platforms = linux
license = ...
channel = unstable
```

`library` is a file name in the manifest's own directory; paths are refused. Unknown keys are ignored. The shell scans the engine directory (`$BENZAITEN_ENGINE_DIR`, else `<libdir>/benzaiten/engines`). In REI 0.1 only system-installed modules load; signature checks arrive with module packaging (M1).

## 4. Capabilities

| Bit | Meaning |
|---|---|
| `REI_CAP_NAVIGATION` | load, reload, stop, back, forward, address and title events |
| `REI_CAP_SURFACE_PIXELS` | frames as CPU pixels (`REI_PIXEL_ARGB32_PREMULTIPLIED`) |
| `REI_CAP_SURFACE_DMABUF` | reserved |
| `REI_CAP_INPUT_POINTER`, `_KEYBOARD`, `_TOUCH` | input groups |
| `REI_CAP_NAVIGATION_POLICY` | every top-level and new-window navigation reaches `navigation_policy` before any DNS lookup or request |
| `REI_CAP_BLOCK_HOST_SUFFIXES` | subresource requests to `blocked_host_suffixes` are dropped before any lookup or request |
| `REI_CAP_CRASH_EVENTS` | content process ends are reported |
| `REI_CAP_TLS_ERRORS` | TLS failures are reported; the engine stops |
| `REI_CAP_GLIB_MAIN_LOOP` | the engine needs a GLib main loop on the calling thread |
| `REI_CAP_FULLSCREEN_STATE`, `REI_CAP_PIP_STATE` | reserved; required for normal browsing from REI 0.2 |

The shell does not use an engine for normal browsing without `REI_CAP_NAVIGATION_POLICY` and `REI_CAP_BLOCK_HOST_SUFFIXES`.

## 5. Engine

`engine_create(config)`: `data_dir` and `cache_dir` belong to this engine alone (sessions are never shared silently between engines). `blocked_host_suffixes` is a NULL-terminated list (the shell passes `.onion` and `.i2p`). `proxy_uri` routes every request of the engine instance (NULL: system setting). An engine that cannot apply the blocked suffixes must fail to start.

## 6. Views

`view_create(engine, callbacks, width, height, scale)` creates a page. Calls: `load_uri`, `reload`, `stop`, `go_back`, `go_forward`, `resize`, `set_visible`, `set_focus`, `input`.

Callbacks (each may be NULL): `frame`, `uri_changed`, `title_changed`, `load_event` (started, committed, finished, failed with code and text), `progress`, `history_changed`, `navigation_policy`, `crashed`, `tls_error`.

`navigation_policy(uri, kind, cause)` returns `REI_POLICY_ALLOW` or `REI_POLICY_BLOCK`. `kind` is top level or new window; new windows are never opened by the engine, whatever the answer: the shell opens a tab if it wants one. `cause` is user (gesture), script, redirect, history or other.

## 7. Input

`rei_input_event` carries pointer (logical pixels, buttons 1 to 3), scroll (pixel deltas), keyboard (XKB keysym, hardware keycode and the character the key produces) and touch (id and position).

## 8. Engine-specific feature channel

`query_extension(engine, name, version)` returns a struct defined by that extension's own spec, or NULL. Extensions are listed by name in the engine's documentation and never become part of core REI (for example, Gecko-Tor's security level).

## 9. Reserved groups

Planned by milestone (tracker#1029 section 2): cookies and storage, downloads, permission prompts through the host, proxy per request context, DRM/EME, content scripts and messaging, network hooks for webRequest, fullscreen and picture-in-picture state, accessibility tree, media capture and geolocation, clipboard and drag-and-drop, WebAuthn, print, media session, find/zoom/context menu/selection, page security state.
