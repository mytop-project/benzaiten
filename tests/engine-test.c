/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Headless test of an engine module through the real loader and REI.
 * Usage: engine-test <fixtures-dir>
 * Needs BENZAITEN_ENGINE_DIR pointing at a directory with the module's
 * manifest. All traffic goes through a local recording proxy, so the
 * test can prove which hosts reached the network.
 */
#include <benzaiten/core.h>

#include <dirent.h>
#include <gio/gio.h>
#include <glib.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *title;
    char *uri;
    int finished;
    int failed;
    int frames;
    int nonblank_frame;
    int crashed;
    int can_back;
    GPtrArray *policy_uris;   /* char* */
    GArray *policy_causes;    /* int */
} ViewState;

static GPtrArray *proxy_hosts; /* hosts requested through the proxy */
static int failures;

#define CHECK(cond, ...)                                       \
    do {                                                       \
        if (cond) {                                            \
            printf("ok   ");                                   \
        } else {                                               \
            printf("FAIL ");                                   \
            failures++;                                        \
        }                                                      \
        printf(__VA_ARGS__);                                   \
        printf("\n");                                          \
        fflush(stdout);                                        \
    } while (0)

/* ---- recording HTTP proxy ----------------------------------------------- */

static const guint8 png_1x1[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4,
    0x89, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0,
    0x1f, 0x00, 0x05, 0x00, 0x01, 0xff, 0x89, 0x99, 0x3d, 0x1d, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45,
    0x4e, 0x44, 0xae, 0x42, 0x60, 0x82
};

static gboolean on_proxy_client(GThreadedSocketService *service, GSocketConnection *conn, GObject *src, gpointer data)
{
    (void)service; (void)src; (void)data;
    GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(conn));
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(conn));
    GDataInputStream *din = g_data_input_stream_new(in);
    g_filter_input_stream_set_close_base_stream(G_FILTER_INPUT_STREAM(din), FALSE);
    char *line = g_data_input_stream_read_line(din, NULL, NULL, NULL);
    char host[256] = "";
    if (line) {
        /* "GET http://host/path HTTP/1.1" or "CONNECT host:443 HTTP/1.1" */
        char method[16] = "", target[1024] = "";
        if (sscanf(line, "%15s %1023s", method, target) == 2) {
            if (!bz_uri_host(target, host, sizeof host)) {
                char *colon = strchr(target, ':');
                if (colon) *colon = '\0';
                g_strlcpy(host, target, sizeof host);
            }
        }
        g_free(line);
        char *h;
        while ((h = g_data_input_stream_read_line(din, NULL, NULL, NULL)) && h[0] && strcmp(h, "\r") != 0)
            g_free(h);
        g_free(h);
    }
    if (host[0])
        g_ptr_array_add(proxy_hosts, g_strdup(host));
    if (g_str_has_prefix(host, "fail.")) {
        /* Close without an answer: the engine must report a failed load. */
    } else {
        char header[256];
        g_snprintf(header, sizeof header,
                   "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
                   sizeof png_1x1);
        g_output_stream_write_all(out, header, strlen(header), NULL, NULL, NULL);
        g_output_stream_write_all(out, png_1x1, sizeof png_1x1, NULL, NULL, NULL);
    }
    g_io_stream_close(G_IO_STREAM(conn), NULL, NULL);
    g_object_unref(din);
    return TRUE;
}

static int proxy_saw(const char *suffix)
{
    for (guint i = 0; i < proxy_hosts->len; i++)
        if (g_str_has_suffix(g_ptr_array_index(proxy_hosts, i), suffix))
            return 1;
    return 0;
}

/* ---- REI callbacks ------------------------------------------------------- */

static void cb_frame(void *ud, const rei_frame *f)
{
    ViewState *s = ud;
    s->frames++;
    if (f->format == REI_PIXEL_ARGB32_PREMULTIPLIED && f->width > 4 && f->height > 4) {
        const uint32_t *row = (const uint32_t *)(f->pixels + (f->height / 2) * f->stride);
        uint32_t px = row[f->width / 2];
        if ((px & 0x00ffffffu) != 0 && (px & 0x00ffffffu) != 0x00ffffffu)
            s->nonblank_frame = 1;
    }
}
static void cb_uri(void *ud, const char *uri) { ViewState *s = ud; g_free(s->uri); s->uri = g_strdup(uri); }
static void cb_title(void *ud, const char *t) { ViewState *s = ud; g_free(s->title); s->title = g_strdup(t); }
static void cb_load(void *ud, rei_load_event e, const char *uri, int code, const char *text)
{
    (void)uri; (void)code; (void)text;
    ViewState *s = ud;
    if (e == REI_LOAD_FINISHED) s->finished++;
    if (e == REI_LOAD_FAILED) s->failed++;
}
static void cb_history(void *ud, int back, int fwd) { (void)fwd; ((ViewState *)ud)->can_back = back; }
static rei_policy cb_policy(void *ud, const char *uri, rei_nav_kind kind, rei_nav_cause cause)
{
    (void)kind;
    ViewState *s = ud;
    g_ptr_array_add(s->policy_uris, g_strdup(uri));
    int c = (int)cause;
    g_array_append_val(s->policy_causes, c);
    /* The same decision the shell makes. */
    return bz_policy_route(uri, cause == REI_NAV_CAUSE_USER) == BZ_ROUTE_LOAD ? REI_POLICY_ALLOW : REI_POLICY_BLOCK;
}
static void cb_crashed(void *ud, rei_crash_reason r) { (void)r; ((ViewState *)ud)->crashed++; }

static void reset(ViewState *s)
{
    g_clear_pointer(&s->title, g_free);
    s->finished = s->failed = s->crashed = 0;
    g_ptr_array_set_size(s->policy_uris, 0);
    g_array_set_size(s->policy_causes, 0);
}

static gboolean wait_until(gboolean (*pred)(ViewState *), ViewState *s, int seconds)
{
    gint64 deadline = g_get_monotonic_time() + (gint64)seconds * G_USEC_PER_SEC;
    while (!pred(s) && g_get_monotonic_time() < deadline)
        g_main_context_iteration(NULL, TRUE);
    return pred(s);
}

static void spin(int ms)
{
    gint64 deadline = g_get_monotonic_time() + (gint64)ms * 1000;
    while (g_get_monotonic_time() < deadline)
        g_main_context_iteration(NULL, FALSE), g_usleep(5000);
}

static gboolean p_finished(ViewState *s) { return s->finished > 0; }
static gboolean p_failed(ViewState *s) { return s->failed > 0; }
static gboolean p_frame(ViewState *s) { return s->nonblank_frame; }
static gboolean p_crashed(ViewState *s) { return s->crashed > 0; }
static gboolean p_sub_done(ViewState *s) { return s->title && strcmp(s->title, "subresources done") == 0; }
static gboolean p_policy(ViewState *s) { return s->policy_uris->len > 0 && strstr(g_ptr_array_index(s->policy_uris, s->policy_uris->len - 1), ".onion"); }

static int policy_saw_onion(ViewState *s, int cause)
{
    for (guint i = 0; i < s->policy_uris->len; i++)
        if (strstr(g_ptr_array_index(s->policy_uris, i), ".onion") && (cause < 0 || g_array_index(s->policy_causes, int, i) == cause))
            return 1;
    return 0;
}

static int kill_web_processes(void)
{
    int killed = 0;
    DIR *d = opendir("/proc");
    if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        /* WebKit's WPEWebProcess, or a Chromium renderer (--type=renderer). */
        char path[300];
        g_snprintf(path, sizeof path, "/proc/%s/cmdline", e->d_name);
        gchar *cmd = NULL;
        gsize len = 0;
        if (!g_file_get_contents(path, &cmd, &len, NULL))
            continue;
        for (gsize i = 0; i + 1 < len; i++)
            if (cmd[i] == '\0') cmd[i] = ' ';
        if (strstr(cmd, "WPEWebProcess") || strstr(cmd, "--type=renderer")) {
            kill((pid_t)atoi(e->d_name), SIGKILL);
            killed++;
        }
        g_free(cmd);
    }
    closedir(d);
    return killed;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <fixtures-dir>\n", argv[0]);
        return 2;
    }
    char *fixtures = g_canonicalize_filename(argv[1], NULL);
    proxy_hosts = g_ptr_array_new_with_free_func(g_free);

    GSocketService *proxy = g_threaded_socket_service_new(4);
    GInetAddress *lo = g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
    GSocketAddress *addr = g_inet_socket_address_new(lo, 0);
    GSocketAddress *bound = NULL;
    if (!g_socket_listener_add_address(G_SOCKET_LISTENER(proxy), addr, G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP,
                                       NULL, &bound, NULL)) {
        fprintf(stderr, "cannot start test proxy\n");
        return 2;
    }
    g_signal_connect(proxy, "run", G_CALLBACK(on_proxy_client), NULL);
    g_socket_service_start(proxy);
    char *proxy_uri = g_strdup_printf("http://127.0.0.1:%u", g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(bound)));

    bz_module_info *infos = NULL;
    size_t n = bz_modules_scan(bz_engine_dir(), &infos);
    CHECK(n >= 1, "engine manifest found in %s (%zu)", bz_engine_dir(), n);
    if (n < 1) return 1;
    char err[512] = "";
    bz_module *module = bz_module_load(&infos[0], err, sizeof err);
    CHECK(module != NULL, "engine %s loads through the REI loader %s", infos[0].id, err);
    if (!module) return 1;
    const rei_engine_vtable *vt = bz_module_vtable(module);
    printf("     engine %s %s, capabilities 0x%llx\n", vt->engine_name, vt->engine_version,
           (unsigned long long)vt->capabilities);
    CHECK((vt->capabilities & REI_CAP_NAVIGATION_POLICY) && (vt->capabilities & REI_CAP_BLOCK_HOST_SUFFIXES),
          "engine reports the navigation policy hook and host blocking");

    char *data = g_dir_make_tmp("bz-data-XXXXXX", NULL), *cache = g_dir_make_tmp("bz-cache-XXXXXX", NULL);
    rei_engine_config cfg = {
        .struct_size = sizeof cfg, .data_dir = data, .cache_dir = cache,
        .blocked_host_suffixes = bz_policy_blocked_suffixes(), .proxy_uri = proxy_uri,
    };
    rei_engine *engine = vt->engine_create(&cfg);
    CHECK(engine != NULL, "engine starts with the blocked-host rules compiled");
    if (!engine) return 1;

    ViewState st = { .policy_uris = g_ptr_array_new_with_free_func(g_free), .policy_causes = g_array_new(FALSE, TRUE, sizeof(int)) };
    rei_view_callbacks cb = {
        .struct_size = sizeof cb, .user_data = &st, .frame = cb_frame, .uri_changed = cb_uri,
        .title_changed = cb_title, .load_event = cb_load, .history_changed = cb_history,
        .navigation_policy = cb_policy, .crashed = cb_crashed,
    };
    rei_view *view = vt->view_create(engine, &cb, 640, 480, 1.0);
    CHECK(view != NULL, "view created");
    if (!view) return 1;

    /* 1. Basic load, title, frame. */
    char *basic = g_strdup_printf("file://%s/basic.html", fixtures);
    vt->load_uri(view, basic);
    CHECK(wait_until(p_finished, &st, 30), "basic page finishes loading");
    CHECK(st.title && strcmp(st.title, "Benzaiten fixture") == 0, "title reported: %s", st.title ? st.title : "(none)");
    CHECK(st.uri && strcmp(st.uri, basic) == 0, "address reported: %s", st.uri ? st.uri : "(none)");
    CHECK(wait_until(p_frame, &st, 15), "a drawn frame reaches the shell (%d frames)", st.frames);

    /* 2. Second page, then back. */
    reset(&st);
    char *second = g_strdup_printf("file://%s/second.html", fixtures);
    vt->load_uri(view, second);
    CHECK(wait_until(p_finished, &st, 30) && st.can_back, "second page loads and Back becomes available");
    reset(&st);
    vt->go_back(view);
    CHECK(wait_until(p_finished, &st, 30) && st.uri && strcmp(st.uri, basic) == 0, "Back returns to the first page");

    /* 3. Subresources: control reaches the network, .onion and .i2p never do. */
    reset(&st);
    char *sub = g_strdup_printf("file://%s/subresources.html", fixtures);
    vt->load_uri(view, sub);
    CHECK(wait_until(p_sub_done, &st, 30), "subresource page completes");
    CHECK(proxy_saw("control.test"), "control image went through the network (proxy saw control.test)");
    CHECK(!proxy_saw(".onion"), ".onion image never reached the network");
    CHECK(!proxy_saw(".i2p"), ".i2p fetch never reached the network");
    CHECK(!policy_saw_onion(&st, -1), ".onion subresource did not ask the shell (no dialog possible)");

    /* 4. Top-level .onion by script: asked, blocked, nothing sent. */
    reset(&st);
    char *script = g_strdup_printf("file://%s/onion-script.html", fixtures);
    vt->load_uri(view, script);
    CHECK(wait_until(p_policy, &st, 30), "script navigation to .onion reached the policy hook");
    spin(1000);
    CHECK(!proxy_saw(".onion"), "blocked script navigation sent nothing");
    CHECK(st.uri && strcmp(st.uri, script) == 0, "tab stays on its page: %s", st.uri ? st.uri : "(none)");
    CHECK(!policy_saw_onion(&st, REI_NAV_CAUSE_USER), "script navigation is not counted as the user's");

    /* 5. Top-level .onion by a click: asked as user-initiated, nothing sent. */
    reset(&st);
    char *link = g_strdup_printf("file://%s/onion-link.html", fixtures);
    vt->load_uri(view, link);
    wait_until(p_finished, &st, 30);
    spin(300);
    rei_input_event ev = { .struct_size = sizeof ev, .x = 50, .y = 50, .button = 1, .press_count = 1 };
    ev.type = REI_INPUT_POINTER_MOVE; ev.time_ms = 1000; vt->input(view, &ev);
    ev.type = REI_INPUT_POINTER_DOWN; ev.time_ms = 1010; vt->input(view, &ev);
    ev.type = REI_INPUT_POINTER_UP; ev.time_ms = 1050; vt->input(view, &ev);
    CHECK(wait_until(p_policy, &st, 15), "clicked .onion link reached the policy hook");
    CHECK(policy_saw_onion(&st, REI_NAV_CAUSE_USER), "the click counts as user-initiated (dialog route)");
    spin(500);
    CHECK(!proxy_saw(".onion"), "clicked .onion link sent nothing");

    /* 6. A failed load is reported. */
    reset(&st);
    vt->load_uri(view, "http://fail.test/");
    CHECK(wait_until(p_failed, &st, 30), "failed load is reported to the shell");

    /* 7. A crashed content process is reported, and the view recovers. */
    reset(&st);
    vt->load_uri(view, basic);
    wait_until(p_finished, &st, 30);
    int killed = kill_web_processes();
    CHECK(killed > 0 && wait_until(p_crashed, &st, 15), "content process crash is reported (%d killed)", killed);
    reset(&st);
    vt->reload(view);
    CHECK(wait_until(p_finished, &st, 30), "the same view loads again after the crash");

    vt->view_destroy(view);
    vt->engine_destroy(engine);
    bz_module_unload(module);
    bz_free(infos);
    printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
