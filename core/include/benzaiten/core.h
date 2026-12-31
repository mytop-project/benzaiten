/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * libbenzaiten-core: the engine-neutral shell core.
 * API described in spec/core-api.md; keep the two in step.
 */
#ifndef BENZAITEN_CORE_H
#define BENZAITEN_CORE_H

#include <stddef.h>
#include <stdint.h>

#include <rei/rei.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Navigation policy (spec 0.6 sections 8.4 and 8.7) ---------------- */

typedef enum {
    BZ_ROUTE_LOAD = 0,         /* load normally */
    BZ_ROUTE_ONION_DIALOG = 1, /* user-initiated .onion: ask, never load here */
    BZ_ROUTE_I2P_HANDOFF = 2,  /* user-initiated .i2p: hand off to I2P mode, never load here */
    BZ_ROUTE_BLOCK = 3         /* anything else for those networks: drop silently */
} bz_route;

/* Copies the lower-case host of uri into out (percent-decoding, folding
 * the ideographic and full-width full stops to '.', dropping trailing
 * dots). Returns 1 on success, 0 if the URI has no host. */
int bz_uri_host(const char *uri, char *out, size_t out_len);

/* 1 if host equals suffix without its leading dot, or ends with suffix. */
int bz_host_has_suffix(const char *host, const char *suffix);

/* Host suffixes whose traffic never leaves a normal profile. NULL-terminated. */
const char *const *bz_policy_blocked_suffixes(void);

/* Routes a top-level navigation. user_initiated is 1 for typed addresses,
 * bookmarks, history, link clicks with a user gesture and links from
 * other apps. */
bz_route bz_policy_route(const char *uri, int user_initiated);

/* Pages must not be able to show the dialog repeatedly: at most one
 * dialog per BZ_DIALOG_MIN_INTERVAL_MS per window. */
#define BZ_DIALOG_MIN_INTERVAL_MS 1500u
typedef struct {
    uint64_t last_ms;
    int shown;
} bz_dialog_limiter;
/* Returns 1 (and records the time) if a dialog may be shown now. */
int bz_dialog_limiter_allow(bz_dialog_limiter *limiter, uint64_t now_ms);

/* ---- Address and search fields ----------------------------------------- */

typedef enum {
    BZ_INPUT_EMPTY = 0,
    BZ_INPUT_ADDRESS = 1,
    BZ_INPUT_SEARCH = 2
} bz_input_kind;

bz_input_kind bz_input_classify(const char *text);

/* Address text to a URI (adds https://, or http:// for localhost and
 * literal IP addresses). Returns a malloc'd string, or NULL if the text
 * is not an address. Free with bz_free. */
char *bz_input_to_uri(const char *text);

/* Fills a search template ("https://example.org/?q=%s") with the
 * percent-encoded query. Returns a malloc'd string or NULL. */
char *bz_search_uri(const char *template_uri, const char *query);

/* Registrable-domain emphasis for the address field: writes the byte
 * range of the part to emphasise (the last two labels, or the whole host
 * for IP literals and single labels) within uri. Returns 1 on success. */
int bz_uri_emphasis(const char *uri, size_t *start, size_t *length);

void bz_free(void *p);

/* ---- Engine modules ----------------------------------------------------- */

typedef struct {
    char id[64];             /* "webkit-wpe" */
    char name[64];           /* "WebKit" */
    char engine_version[64];
    char library[512];       /* absolute path after parsing */
    char license[64];
    char platforms[64];
    char channel[32];
    uint32_t rei_min_major, rei_min_minor;
    uint32_t rei_max_major, rei_max_minor;
} bz_module_info;

/* Parses a .rei-module manifest. Returns 1 on success; on failure writes
 * a reason into err. */
int bz_manifest_parse(const char *path, bz_module_info *out, char *err, size_t err_len);

/* 1 if the host REI version lies within the module's declared range. */
int bz_rei_range_ok(const bz_module_info *info, uint32_t host_major, uint32_t host_minor);

/* Lists manifests in dir (sorted by id). *out is malloc'd; free with
 * bz_free. Returns the number of valid manifests found. Invalid ones are
 * skipped. */
size_t bz_modules_scan(const char *dir, bz_module_info **out);

/* The engine directory: $BENZAITEN_ENGINE_DIR if set, else the build-time
 * default. */
const char *bz_engine_dir(void);

typedef struct bz_module bz_module;

/* Loads the library, checks the REI range and the vtable. NULL on
 * failure with a reason in err. */
bz_module *bz_module_load(const bz_module_info *info, char *err, size_t err_len);
const rei_engine_vtable *bz_module_vtable(const bz_module *module);
const bz_module_info *bz_module_get_info(const bz_module *module);
void bz_module_unload(bz_module *module);

#ifdef __cplusplus
}
#endif

#endif /* BENZAITEN_CORE_H */
