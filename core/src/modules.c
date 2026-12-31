/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <benzaiten/core.h>

#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef BZ_DEFAULT_ENGINE_DIR
#define BZ_DEFAULT_ENGINE_DIR "/usr/lib64/benzaiten/engines"
#endif

struct bz_module {
    bz_module_info info;
    void *handle;
    const rei_engine_vtable *vtable;
};

const char *bz_engine_dir(void)
{
    const char *env = getenv("BENZAITEN_ENGINE_DIR");
    return (env && *env) ? env : BZ_DEFAULT_ENGINE_DIR;
}

static void set_err(char *err, size_t len, const char *msg, const char *detail)
{
    if (err && len)
        snprintf(err, len, "%s%s%s", msg, detail ? ": " : "", detail ? detail : "");
}

static char *strip(char *s)
{
    while (isspace((unsigned char)*s))
        s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = '\0';
    return s;
}

static int copy_field(char *dst, size_t dst_len, const char *value)
{
    size_t n = strlen(value);
    if (n == 0 || n >= dst_len)
        return 0;
    memcpy(dst, value, n + 1);
    return 1;
}

static int parse_version(const char *v, uint32_t *major, uint32_t *minor)
{
    char *end;
    unsigned long a = strtoul(v, &end, 10);
    if (end == v || *end != '.')
        return 0;
    const char *m = end + 1;
    unsigned long b = strtoul(m, &end, 10);
    if (end == m || *end != '\0' || a > 1000 || b > 1000)
        return 0;
    *major = (uint32_t)a;
    *minor = (uint32_t)b;
    return 1;
}

int bz_manifest_parse(const char *path, bz_module_info *out, char *err, size_t err_len)
{
    if (!path || !out) {
        set_err(err, err_len, "invalid arguments", NULL);
        return 0;
    }
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "r");
    if (!f) {
        set_err(err, err_len, "cannot open manifest", path);
        return 0;
    }
    char line[1024];
    int have_min = 0, have_max = 0, ok = 1;
    char library[512] = "";
    while (ok && fgets(line, sizeof line, f)) {
        char *s = strip(line);
        if (*s == '\0' || *s == '#')
            continue;
        char *eq = strchr(s, '=');
        if (!eq) {
            set_err(err, err_len, "line without '='", s);
            ok = 0;
            break;
        }
        *eq = '\0';
        char *key = strip(s), *value = strip(eq + 1);
        if (strcmp(key, "id") == 0)
            ok = copy_field(out->id, sizeof out->id, value);
        else if (strcmp(key, "name") == 0)
            ok = copy_field(out->name, sizeof out->name, value);
        else if (strcmp(key, "engine_version") == 0)
            ok = copy_field(out->engine_version, sizeof out->engine_version, value);
        else if (strcmp(key, "library") == 0)
            ok = copy_field(library, sizeof library, value);
        else if (strcmp(key, "license") == 0)
            ok = copy_field(out->license, sizeof out->license, value);
        else if (strcmp(key, "platforms") == 0)
            ok = copy_field(out->platforms, sizeof out->platforms, value);
        else if (strcmp(key, "channel") == 0)
            ok = copy_field(out->channel, sizeof out->channel, value);
        else if (strcmp(key, "rei_min") == 0)
            ok = have_min = parse_version(value, &out->rei_min_major, &out->rei_min_minor);
        else if (strcmp(key, "rei_max") == 0)
            ok = have_max = parse_version(value, &out->rei_max_major, &out->rei_max_minor);
        /* Unknown keys are ignored so manifests can grow. */
        if (!ok)
            set_err(err, err_len, "bad value for key", key);
    }
    fclose(f);
    if (!ok)
        return 0;
    if (!out->id[0] || !out->name[0] || !library[0] || !have_min || !have_max) {
        set_err(err, err_len, "manifest needs id, name, library, rei_min and rei_max", path);
        return 0;
    }
    if (out->rei_min_major > out->rei_max_major ||
        (out->rei_min_major == out->rei_max_major && out->rei_min_minor > out->rei_max_minor)) {
        set_err(err, err_len, "rei_min is above rei_max", path);
        return 0;
    }
    /* Library names are file names in the manifest's directory; no paths,
     * so a manifest cannot point outside the engine directory. */
    if (strchr(library, '/') || strcmp(library, "..") == 0 || strcmp(library, ".") == 0) {
        set_err(err, err_len, "library must be a file name in the manifest's directory", library);
        return 0;
    }
    const char *slash = strrchr(path, '/');
    size_t dir_len = slash ? (size_t)(slash - path) : 1;
    const char *dir = slash ? path : ".";
    if (dir_len + 1 + strlen(library) + 1 > sizeof out->library) {
        set_err(err, err_len, "library path too long", library);
        return 0;
    }
    memcpy(out->library, dir, dir_len);
    out->library[dir_len] = '/';
    memcpy(out->library + dir_len + 1, library, strlen(library) + 1);
    return 1;
}

int bz_rei_range_ok(const bz_module_info *info, uint32_t major, uint32_t minor)
{
    if (!info)
        return 0;
    uint64_t h = ((uint64_t)major << 32) | minor;
    uint64_t lo = ((uint64_t)info->rei_min_major << 32) | info->rei_min_minor;
    uint64_t hi = ((uint64_t)info->rei_max_major << 32) | info->rei_max_minor;
    return h >= lo && h <= hi;
}

static int has_suffix(const char *s, const char *suffix)
{
    size_t a = strlen(s), b = strlen(suffix);
    return a > b && strcmp(s + a - b, suffix) == 0;
}

static int compare_info(const void *a, const void *b)
{
    return strcmp(((const bz_module_info *)a)->id, ((const bz_module_info *)b)->id);
}

size_t bz_modules_scan(const char *dir, bz_module_info **out)
{
    if (!out)
        return 0;
    *out = NULL;
    if (!dir)
        return 0;
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    size_t count = 0, cap = 0;
    bz_module_info *list = NULL;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!has_suffix(e->d_name, ".rei-module"))
            continue;
        char path[1024];
        if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= sizeof path)
            continue;
        bz_module_info info;
        char err[256];
        if (!bz_manifest_parse(path, &info, err, sizeof err))
            continue;
        if (count == cap) {
            size_t ncap = cap ? cap * 2 : 4;
            bz_module_info *n = realloc(list, ncap * sizeof *n);
            if (!n)
                break;
            list = n;
            cap = ncap;
        }
        list[count++] = info;
    }
    closedir(d);
    if (count > 1)
        qsort(list, count, sizeof *list, compare_info);
    *out = list;
    return count;
}

bz_module *bz_module_load(const bz_module_info *info, char *err, size_t err_len)
{
    if (!info) {
        set_err(err, err_len, "invalid arguments", NULL);
        return NULL;
    }
    if (!bz_rei_range_ok(info, REI_VERSION_MAJOR, REI_VERSION_MINOR)) {
        set_err(err, err_len, "engine does not support this REI version", info->id);
        return NULL;
    }
    void *handle = dlopen(info->library, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        set_err(err, err_len, "cannot load engine library", dlerror());
        return NULL;
    }
    rei_module_entry_fn entry;
    *(void **)(&entry) = dlsym(handle, REI_MODULE_ENTRY_SYMBOL);
    if (!entry) {
        set_err(err, err_len, "engine library has no " REI_MODULE_ENTRY_SYMBOL, info->library);
        dlclose(handle);
        return NULL;
    }
    const rei_engine_vtable *vt = entry(REI_VERSION_MAJOR, REI_VERSION_MINOR);
    if (!vt || vt->struct_size < offsetof(rei_engine_vtable, query_extension) ||
        vt->rei_major != REI_VERSION_MAJOR || !vt->engine_create || !vt->engine_destroy ||
        !vt->view_create || !vt->view_destroy || !vt->load_uri) {
        set_err(err, err_len, "engine returned no usable REI table", info->id);
        dlclose(handle);
        return NULL;
    }
    bz_module *m = calloc(1, sizeof *m);
    if (!m) {
        dlclose(handle);
        set_err(err, err_len, "out of memory", NULL);
        return NULL;
    }
    m->info = *info;
    m->handle = handle;
    m->vtable = vt;
    return m;
}

const rei_engine_vtable *bz_module_vtable(const bz_module *module)
{
    return module ? module->vtable : NULL;
}

const bz_module_info *bz_module_get_info(const bz_module *module)
{
    return module ? &module->info : NULL;
}

void bz_module_unload(bz_module *module)
{
    if (!module)
        return;
    /* Engines such as WebKit register GTypes and threads that cannot be
     * unloaded safely, so the library stays mapped for the process. */
    free(module);
}
