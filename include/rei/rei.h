/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Rainbow Engine Interface (REI), version 0.1.
 *
 * The contract between the Benzaiten shell core and an engine module.
 * spec/rei.md is the normative description; this header must match it.
 *
 * Rules:
 *  - Plain C, plain data. No engine or toolkit type crosses this boundary,
 *    so a process boundary can wrap the same calls later.
 *  - Every struct starts with struct_size so it can grow compatibly.
 *  - Engines report capabilities; the shell never assumes one.
 *  - Strings are UTF-8, owned by the caller, valid only for the call.
 */
#ifndef REI_REI_H
#define REI_REI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define REI_VERSION_MAJOR 0
#define REI_VERSION_MINOR 1

/* Symbol every module exports. */
#define REI_MODULE_ENTRY_SYMBOL "rei_module_entry"

typedef struct rei_engine rei_engine; /* opaque, owned by the module */
typedef struct rei_view rei_view;     /* opaque, owned by the module */

typedef enum {
    REI_OK = 0,
    REI_ERR_UNSUPPORTED = 1,
    REI_ERR_INVALID = 2,
    REI_ERR_FAILED = 3
} rei_status;

/* Capability bits (spec/rei.md section 4). */
#define REI_CAP_NAVIGATION          (UINT64_C(1) << 0)
#define REI_CAP_SURFACE_PIXELS      (UINT64_C(1) << 1) /* frames as CPU pixels */
#define REI_CAP_SURFACE_DMABUF      (UINT64_C(1) << 2) /* reserved */
#define REI_CAP_INPUT_POINTER       (UINT64_C(1) << 3)
#define REI_CAP_INPUT_KEYBOARD      (UINT64_C(1) << 4)
#define REI_CAP_INPUT_TOUCH         (UINT64_C(1) << 5)
#define REI_CAP_NAVIGATION_POLICY   (UINT64_C(1) << 6) /* top-level hook before network */
#define REI_CAP_BLOCK_HOST_SUFFIXES (UINT64_C(1) << 7) /* subresource block before network */
#define REI_CAP_CRASH_EVENTS        (UINT64_C(1) << 8)
#define REI_CAP_TLS_ERRORS          (UINT64_C(1) << 9)
#define REI_CAP_GLIB_MAIN_LOOP      (UINT64_C(1) << 10) /* needs a GLib loop on the calling thread */
#define REI_CAP_FULLSCREEN_STATE    (UINT64_C(1) << 11) /* reserved, required from REI 0.2 */
#define REI_CAP_PIP_STATE           (UINT64_C(1) << 12) /* reserved, required from REI 0.2 */

/* Pixel formats for rei_frame. */
typedef enum {
    /* 32-bit native-endian 0xAARRGGBB, premultiplied alpha. */
    REI_PIXEL_ARGB32_PREMULTIPLIED = 1
} rei_pixel_format;

typedef struct {
    uint32_t struct_size;
    uint32_t width;
    uint32_t height;
    uint32_t stride;          /* bytes per row */
    uint32_t format;          /* rei_pixel_format */
    const uint8_t *pixels;    /* valid only during the callback */
} rei_frame;

typedef enum {
    REI_LOAD_STARTED = 1,
    REI_LOAD_COMMITTED = 2,
    REI_LOAD_FINISHED = 3,
    REI_LOAD_FAILED = 4
} rei_load_event;

typedef enum {
    REI_NAV_TOP_LEVEL = 1,
    REI_NAV_NEW_WINDOW = 2
} rei_nav_kind;

typedef enum {
    REI_NAV_CAUSE_USER = 1,     /* link click or form submit with a user gesture */
    REI_NAV_CAUSE_SCRIPT = 2,   /* script, no user gesture */
    REI_NAV_CAUSE_REDIRECT = 3,
    REI_NAV_CAUSE_HISTORY = 4,  /* back, forward, reload */
    REI_NAV_CAUSE_OTHER = 5
} rei_nav_cause;

typedef enum {
    REI_POLICY_ALLOW = 0,
    REI_POLICY_BLOCK = 1
} rei_policy;

typedef enum {
    REI_CRASH_PROCESS = 1,      /* content process ended unexpectedly */
    REI_CRASH_MEMORY_LIMIT = 2
} rei_crash_reason;

/* Callbacks from engine to shell, per view. Any pointer may be NULL. */
typedef struct {
    uint32_t struct_size;
    void *user_data;
    void (*frame)(void *user_data, const rei_frame *frame);
    void (*uri_changed)(void *user_data, const char *uri);
    void (*title_changed)(void *user_data, const char *title);
    void (*load_event)(void *user_data, rei_load_event event, const char *uri,
                       int error_code, const char *error_text);
    void (*progress)(void *user_data, double fraction);
    void (*history_changed)(void *user_data, int can_go_back, int can_go_forward);
    /* Called before any DNS lookup or request for the navigation.
     * Returning REI_POLICY_BLOCK cancels it with nothing sent. */
    rei_policy (*navigation_policy)(void *user_data, const char *uri,
                                    rei_nav_kind kind, rei_nav_cause cause);
    void (*crashed)(void *user_data, rei_crash_reason reason);
    /* The load was stopped for a TLS error. The engine never proceeds by itself. */
    void (*tls_error)(void *user_data, const char *uri, uint32_t engine_flags);
} rei_view_callbacks;

typedef struct {
    uint32_t struct_size;
    const char *data_dir;   /* profile storage for this engine; never shared with another engine */
    const char *cache_dir;
    /* NULL-terminated list of host suffixes such as ".onion" whose
     * subresource requests must be dropped before any network activity. */
    const char *const *blocked_host_suffixes;
    /* Proxy for every request of this engine instance, such as
     * "http://127.0.0.1:8080" or "socks5://127.0.0.1:1080". NULL means
     * the system setting. Per-request routing arrives with the proxy
     * manager (M3) as a capability. */
    const char *proxy_uri;
} rei_engine_config;

typedef enum {
    REI_INPUT_POINTER_MOVE = 1,
    REI_INPUT_POINTER_DOWN = 2,
    REI_INPUT_POINTER_UP = 3,
    REI_INPUT_SCROLL = 4,
    REI_INPUT_KEY_DOWN = 5,
    REI_INPUT_KEY_UP = 6,
    REI_INPUT_TOUCH_DOWN = 7,
    REI_INPUT_TOUCH_MOVE = 8,
    REI_INPUT_TOUCH_UP = 9
} rei_input_type;

#define REI_MOD_CONTROL (1u << 0)
#define REI_MOD_SHIFT   (1u << 1)
#define REI_MOD_ALT     (1u << 2)
#define REI_MOD_META    (1u << 3)

typedef struct {
    uint32_t struct_size;
    uint32_t type;        /* rei_input_type */
    uint32_t time_ms;
    uint32_t modifiers;   /* REI_MOD_* */
    double x, y;          /* view coordinates, logical pixels */
    uint32_t button;      /* 1 primary, 2 middle, 3 secondary */
    uint32_t press_count;
    double delta_x, delta_y; /* scroll, logical pixels */
    uint32_t keyval;      /* XKB keysym */
    uint32_t keycode;     /* hardware keycode */
    uint32_t touch_id;
    uint32_t unicode;     /* character the key produces, 0 if none */
} rei_input_event;

typedef struct {
    uint32_t struct_size;
    uint32_t rei_major;
    uint32_t rei_minor;
    const char *engine_name;     /* "WebKit" */
    const char *engine_version;  /* "2.52.1" */
    uint64_t capabilities;       /* REI_CAP_* */

    rei_engine *(*engine_create)(const rei_engine_config *config);
    void (*engine_destroy)(rei_engine *engine);

    rei_view *(*view_create)(rei_engine *engine, const rei_view_callbacks *callbacks,
                             uint32_t width, uint32_t height, double scale);
    void (*view_destroy)(rei_view *view);

    rei_status (*load_uri)(rei_view *view, const char *uri);
    void (*reload)(rei_view *view);
    void (*stop)(rei_view *view);
    void (*go_back)(rei_view *view);
    void (*go_forward)(rei_view *view);
    void (*resize)(rei_view *view, uint32_t width, uint32_t height, double scale);
    void (*set_visible)(rei_view *view, int visible);
    void (*set_focus)(rei_view *view, int focused);
    void (*input)(rei_view *view, const rei_input_event *event);

    /* Engine-specific feature channel: named, versioned, advertised by
     * name. Returns NULL when the engine does not offer it. */
    const void *(*query_extension)(rei_engine *engine, const char *name, uint32_t version);
} rei_engine_vtable;

/* A module exports this. It returns NULL if it cannot serve the host's
 * REI version. */
typedef const rei_engine_vtable *(*rei_module_entry_fn)(uint32_t host_major, uint32_t host_minor);

#ifdef __cplusplus
}
#endif

#endif /* REI_REI_H */
