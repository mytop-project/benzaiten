/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * WebKit core for Benzaiten on Linux, built on WPE WebKit (wpe-webkit-2.0)
 * with the WPEPlatform headless display. The engine is toolkit-free: it
 * hands finished frames to the shell as pixels through REI.
 *
 * Needs a GLib main loop on the thread that calls it (REI_CAP_GLIB_MAIN_LOOP).
 */
#include <rei/rei.h>

#include <string.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>
#include <wpe/headless/wpe-headless.h>

#ifndef BZ_WEBKIT_VERSION_STRING
#define BZ_WEBKIT_VERSION_STRING "unknown"
#endif

struct rei_engine {
    WPEDisplay *display;
    WebKitNetworkSession *session;
    WebKitUserContentFilterStore *filter_store;
    WebKitUserContentFilter *filter; /* NULL until compiled */
    gboolean filter_failed;
    GPtrArray *views;                 /* rei_view*, to attach the filter late */
    char *filter_dir;
};

struct rei_view {
    rei_engine *engine;
    WebKitWebView *web_view;
    WPEView *wpe_view;
    rei_view_callbacks cb;
    double scale;
    gulong buffer_handler;
};

/* Content-blocker rules: subresources to these host suffixes are dropped
 * in the network process before any request or lookup. WebKit's rule
 * syntax has no alternation, so each suffix gets two rules. */
static char *build_filter_json(const char *const *suffixes)
{
    GString *json = g_string_new("[");
    gboolean first = TRUE;
    for (int i = 0; suffixes && suffixes[i]; i++) {
        const char *suffix = suffixes[i];
        if (suffix[0] != '.' || strlen(suffix) < 2)
            continue;
        GString *escaped = g_string_new(NULL);
        for (const char *p = suffix + 1; *p; p++) {
            if (g_ascii_isalnum(*p) || *p == '-')
                g_string_append_c(escaped, g_ascii_tolower(*p));
            else if (*p == '.')
                g_string_append(escaped, "\\\\.");
        }
        const char *tails[] = { "\\\\.?[:/?#]", "\\\\.?$" };
        for (int t = 0; t < 2; t++) {
            g_string_append_printf(json,
                "%s{\"trigger\":{\"url-filter\":\"^[a-z][a-z0-9+.-]*://[^/?#]*\\\\.%s%s\"},"
                "\"action\":{\"type\":\"block\"}}",
                first ? "" : ",", escaped->str, tails[t]);
            first = FALSE;
        }
        g_string_free(escaped, TRUE);
    }
    g_string_append(json, "]");
    return g_string_free(json, FALSE);
}

static void attach_filter(rei_view *view)
{
    if (view->engine->filter) {
        WebKitUserContentManager *ucm = webkit_web_view_get_user_content_manager(view->web_view);
        webkit_user_content_manager_add_filter(ucm, view->engine->filter);
    }
}

static void filter_saved(GObject *source, GAsyncResult *result, gpointer data)
{
    rei_engine *engine = data;
    GError *error = NULL;
    WebKitUserContentFilter *filter =
        webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(source), result, &error);
    if (!filter) {
        g_warning("benzaiten-webkit: content filter failed to compile: %s", error ? error->message : "?");
        g_clear_error(&error);
        engine->filter_failed = TRUE;
        return;
    }
    engine->filter = filter;
    for (guint i = 0; i < engine->views->len; i++)
        attach_filter(g_ptr_array_index(engine->views, i));
}

static rei_engine *engine_create(const rei_engine_config *config)
{
    if (!config || config->struct_size < sizeof(rei_engine_config) || !config->data_dir || !config->cache_dir)
        return NULL;
    rei_engine *engine = g_new0(rei_engine, 1);
    engine->display = wpe_display_headless_new();
    GError *error = NULL;
    if (!wpe_display_connect(engine->display, &error)) {
        g_warning("benzaiten-webkit: cannot connect display: %s", error ? error->message : "?");
        g_clear_error(&error);
        g_object_unref(engine->display);
        g_free(engine);
        return NULL;
    }
    engine->session = webkit_network_session_new(config->data_dir, config->cache_dir);
    if (config->proxy_uri && *config->proxy_uri) {
        WebKitNetworkProxySettings *proxy = webkit_network_proxy_settings_new(config->proxy_uri, NULL);
        webkit_network_session_set_proxy_settings(engine->session, WEBKIT_NETWORK_PROXY_MODE_CUSTOM, proxy);
        webkit_network_proxy_settings_free(proxy);
    }
    engine->views = g_ptr_array_new();
    engine->filter_dir = g_build_filename(config->cache_dir, "benzaiten-filters", NULL);
    engine->filter_store = webkit_user_content_filter_store_new(engine->filter_dir);

    if (config->blocked_host_suffixes && config->blocked_host_suffixes[0]) {
        char *json = build_filter_json(config->blocked_host_suffixes);
        GBytes *bytes = g_bytes_new_take(json, strlen(json));
        webkit_user_content_filter_store_save(engine->filter_store, "benzaiten-blocked-hosts", bytes,
                                              NULL, filter_saved, engine);
        g_bytes_unref(bytes);
        /* Wait for the compiled rules so no view can load before they apply. */
        GMainContext *ctx = g_main_context_default();
        gint64 deadline = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
        while (!engine->filter && !engine->filter_failed && g_get_monotonic_time() < deadline)
            g_main_context_iteration(ctx, TRUE);
        if (!engine->filter) {
            /* Fail closed: an engine that cannot block those hosts does not start. */
            g_warning("benzaiten-webkit: blocked-host rules unavailable; refusing to start");
            g_ptr_array_unref(engine->views);
            g_object_unref(engine->filter_store);
            g_object_unref(engine->session);
            g_object_unref(engine->display);
            g_free(engine->filter_dir);
            g_free(engine);
            return NULL;
        }
    }
    return engine;
}

static void engine_destroy(rei_engine *engine)
{
    if (!engine)
        return;
    g_clear_object(&engine->filter_store);
    if (engine->filter)
        webkit_user_content_filter_unref(engine->filter);
    g_ptr_array_unref(engine->views);
    g_clear_object(&engine->session);
    g_clear_object(&engine->display);
    g_free(engine->filter_dir);
    g_free(engine);
}

/* ---- callbacks from WebKit -------------------------------------------- */

static void on_buffer_rendered(WPEView *wpe_view, WPEBuffer *buffer, gpointer data)
{
    (void)wpe_view;
    rei_view *view = data;
    if (!view->cb.frame)
        return;
    int width = wpe_buffer_get_width(buffer), height = wpe_buffer_get_height(buffer);
    if (width <= 0 || height <= 0)
        return;
    GBytes *pixels = NULL;
    guint stride = 0;
    if (WPE_IS_BUFFER_SHM(buffer)) {
        pixels = g_bytes_ref(wpe_buffer_shm_get_data(WPE_BUFFER_SHM(buffer)));
        stride = wpe_buffer_shm_get_stride(WPE_BUFFER_SHM(buffer));
    } else {
        GError *error = NULL;
        pixels = wpe_buffer_import_to_pixels(buffer, &error);
        if (!pixels) {
            g_warning("benzaiten-webkit: cannot read frame: %s", error ? error->message : "?");
            g_clear_error(&error);
            return;
        }
        stride = (guint)(g_bytes_get_size(pixels) / (gsize)height);
    }
    gsize size = 0;
    const guint8 *data_ptr = g_bytes_get_data(pixels, &size);
    if (data_ptr && stride >= (guint)width * 4 && size >= (gsize)stride * (gsize)height) {
        rei_frame frame = {
            .struct_size = sizeof(rei_frame),
            .width = (uint32_t)width,
            .height = (uint32_t)height,
            .stride = stride,
            .format = REI_PIXEL_ARGB32_PREMULTIPLIED,
            .pixels = data_ptr,
        };
        view->cb.frame(view->cb.user_data, &frame);
    }
    g_bytes_unref(pixels);
}

static void on_notify_title(WebKitWebView *web_view, GParamSpec *pspec, gpointer data)
{
    (void)pspec;
    rei_view *view = data;
    if (view->cb.title_changed) {
        const char *title = webkit_web_view_get_title(web_view);
        view->cb.title_changed(view->cb.user_data, title ? title : "");
    }
}

static void report_history(rei_view *view)
{
    if (view->cb.history_changed)
        view->cb.history_changed(view->cb.user_data, webkit_web_view_can_go_back(view->web_view),
                                 webkit_web_view_can_go_forward(view->web_view));
}

static void on_notify_uri(WebKitWebView *web_view, GParamSpec *pspec, gpointer data)
{
    (void)pspec;
    rei_view *view = data;
    if (view->cb.uri_changed) {
        const char *uri = webkit_web_view_get_uri(web_view);
        view->cb.uri_changed(view->cb.user_data, uri ? uri : "");
    }
    report_history(view);
}

static void on_notify_progress(WebKitWebView *web_view, GParamSpec *pspec, gpointer data)
{
    (void)pspec;
    rei_view *view = data;
    if (view->cb.progress)
        view->cb.progress(view->cb.user_data, webkit_web_view_get_estimated_load_progress(web_view));
}

static void on_load_changed(WebKitWebView *web_view, WebKitLoadEvent event, gpointer data)
{
    rei_view *view = data;
    const char *uri = webkit_web_view_get_uri(web_view);
    if (view->cb.load_event) {
        rei_load_event e = 0;
        switch (event) {
        case WEBKIT_LOAD_STARTED: e = REI_LOAD_STARTED; break;
        case WEBKIT_LOAD_COMMITTED: e = REI_LOAD_COMMITTED; break;
        case WEBKIT_LOAD_FINISHED: e = REI_LOAD_FINISHED; break;
        default: break;
        }
        if (e)
            view->cb.load_event(view->cb.user_data, e, uri ? uri : "", 0, NULL);
    }
    report_history(view);
}

static gboolean on_load_failed(WebKitWebView *web_view, WebKitLoadEvent event, const char *failing_uri,
                               GError *error, gpointer data)
{
    (void)web_view;
    (void)event;
    rei_view *view = data;
    /* A navigation we cancelled ourselves is not a failure the user sees. */
    if (error && g_error_matches(error, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE))
        return TRUE;
    if (error && g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED))
        return TRUE;
    if (view->cb.load_event)
        view->cb.load_event(view->cb.user_data, REI_LOAD_FAILED, failing_uri ? failing_uri : "",
                            error ? error->code : -1, error ? error->message : "");
    return TRUE; /* the shell draws its own error page */
}

static gboolean on_tls_errors(WebKitWebView *web_view, const char *failing_uri, GTlsCertificate *certificate,
                              GTlsCertificateFlags errors, gpointer data)
{
    (void)web_view;
    (void)certificate;
    rei_view *view = data;
    if (view->cb.tls_error)
        view->cb.tls_error(view->cb.user_data, failing_uri ? failing_uri : "", (uint32_t)errors);
    return TRUE; /* never proceed by ourselves */
}

static void on_process_terminated(WebKitWebView *web_view, WebKitWebProcessTerminationReason reason, gpointer data)
{
    (void)web_view;
    rei_view *view = data;
    if (view->cb.crashed)
        view->cb.crashed(view->cb.user_data,
                         reason == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? REI_CRASH_MEMORY_LIMIT : REI_CRASH_PROCESS);
}

static rei_nav_cause nav_cause(WebKitNavigationAction *action)
{
    if (webkit_navigation_action_is_redirect(action))
        return REI_NAV_CAUSE_REDIRECT;
    switch (webkit_navigation_action_get_navigation_type(action)) {
    case WEBKIT_NAVIGATION_TYPE_BACK_FORWARD:
    case WEBKIT_NAVIGATION_TYPE_RELOAD:
        return REI_NAV_CAUSE_HISTORY;
    case WEBKIT_NAVIGATION_TYPE_LINK_CLICKED:
    case WEBKIT_NAVIGATION_TYPE_FORM_SUBMITTED:
    case WEBKIT_NAVIGATION_TYPE_FORM_RESUBMITTED:
        return webkit_navigation_action_is_user_gesture(action) ? REI_NAV_CAUSE_USER : REI_NAV_CAUSE_SCRIPT;
    default:
        return webkit_navigation_action_is_user_gesture(action) ? REI_NAV_CAUSE_USER : REI_NAV_CAUSE_OTHER;
    }
}

static gboolean on_decide_policy(WebKitWebView *web_view, WebKitPolicyDecision *decision,
                                 WebKitPolicyDecisionType type, gpointer data)
{
    (void)web_view;
    rei_view *view = data;
    if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION)
        return FALSE;
    WebKitNavigationAction *action =
        webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    if (!action) {
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }
    /* Frame navigations are asked about too; the shell treats anything
     * without a user gesture as non-user-initiated. */
    const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(action));
    rei_nav_kind kind = type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION ? REI_NAV_NEW_WINDOW : REI_NAV_TOP_LEVEL;
    rei_policy policy = REI_POLICY_ALLOW;
    if (view->cb.navigation_policy)
        policy = view->cb.navigation_policy(view->cb.user_data, uri ? uri : "", kind, nav_cause(action));
    /* New windows are opened by the shell as tabs, never by the engine. */
    if (policy == REI_POLICY_BLOCK || kind == REI_NAV_NEW_WINDOW)
        webkit_policy_decision_ignore(decision);
    else
        webkit_policy_decision_use(decision);
    return TRUE;
}

/* ---- view API ----------------------------------------------------------- */

static rei_view *view_create(rei_engine *engine, const rei_view_callbacks *callbacks, uint32_t width,
                             uint32_t height, double scale)
{
    if (!engine || !callbacks || callbacks->struct_size < sizeof(rei_view_callbacks))
        return NULL;
    rei_view *view = g_new0(rei_view, 1);
    view->engine = engine;
    view->cb = *callbacks;
    view->scale = scale > 0 ? scale : 1.0;

    WebKitSettings *settings = webkit_settings_new();
    /* No DNS prefetching: nothing may resolve hosts the shell has not approved. */
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(settings), "enable-dns-prefetching"))
        g_object_set(settings, "enable-dns-prefetching", FALSE, NULL);
    view->web_view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
                                                  "display", engine->display,
                                                  "network-session", engine->session,
                                                  "settings", settings,
                                                  NULL));
    g_object_unref(settings);
    attach_filter(view);
    g_ptr_array_add(engine->views, view);

    view->wpe_view = webkit_web_view_get_wpe_view(view->web_view);
    view->buffer_handler = g_signal_connect(view->wpe_view, "buffer-rendered", G_CALLBACK(on_buffer_rendered), view);
    wpe_view_resized(view->wpe_view, (int)(width ? width : 800), (int)(height ? height : 600));
    wpe_view_map(view->wpe_view);
    wpe_view_set_visible(view->wpe_view, TRUE);

    g_signal_connect(view->web_view, "notify::title", G_CALLBACK(on_notify_title), view);
    g_signal_connect(view->web_view, "notify::uri", G_CALLBACK(on_notify_uri), view);
    g_signal_connect(view->web_view, "notify::estimated-load-progress", G_CALLBACK(on_notify_progress), view);
    g_signal_connect(view->web_view, "load-changed", G_CALLBACK(on_load_changed), view);
    g_signal_connect(view->web_view, "load-failed", G_CALLBACK(on_load_failed), view);
    g_signal_connect(view->web_view, "load-failed-with-tls-errors", G_CALLBACK(on_tls_errors), view);
    g_signal_connect(view->web_view, "web-process-terminated", G_CALLBACK(on_process_terminated), view);
    g_signal_connect(view->web_view, "decide-policy", G_CALLBACK(on_decide_policy), view);
    return view;
}

static void view_destroy(rei_view *view)
{
    if (!view)
        return;
    g_ptr_array_remove(view->engine->views, view);
    if (view->buffer_handler)
        g_signal_handler_disconnect(view->wpe_view, view->buffer_handler);
    g_signal_handlers_disconnect_by_data(view->web_view, view);
    g_object_unref(view->web_view);
    g_free(view);
}

static rei_status load_uri(rei_view *view, const char *uri)
{
    if (!view || !uri || !*uri)
        return REI_ERR_INVALID;
    webkit_web_view_load_uri(view->web_view, uri);
    return REI_OK;
}

static void reload(rei_view *view) { if (view) webkit_web_view_reload(view->web_view); }
static void stop(rei_view *view) { if (view) webkit_web_view_stop_loading(view->web_view); }
static void go_back(rei_view *view) { if (view) webkit_web_view_go_back(view->web_view); }
static void go_forward(rei_view *view) { if (view) webkit_web_view_go_forward(view->web_view); }

static void resize(rei_view *view, uint32_t width, uint32_t height, double scale)
{
    if (!view || width == 0 || height == 0)
        return;
    view->scale = scale > 0 ? scale : 1.0;
    wpe_view_resized(view->wpe_view, (int)width, (int)height);
}

static void set_visible(rei_view *view, int visible)
{
    if (view)
        wpe_view_set_visible(view->wpe_view, visible ? TRUE : FALSE);
}

static void set_focus(rei_view *view, int focused)
{
    if (!view)
        return;
    if (focused)
        wpe_view_focus_in(view->wpe_view);
    else
        wpe_view_focus_out(view->wpe_view);
}

static WPEModifiers modifiers(uint32_t m)
{
    WPEModifiers r = 0;
    if (m & REI_MOD_CONTROL) r |= WPE_MODIFIER_KEYBOARD_CONTROL;
    if (m & REI_MOD_SHIFT) r |= WPE_MODIFIER_KEYBOARD_SHIFT;
    if (m & REI_MOD_ALT) r |= WPE_MODIFIER_KEYBOARD_ALT;
    if (m & REI_MOD_META) r |= WPE_MODIFIER_KEYBOARD_META;
    return r;
}

static void input(rei_view *view, const rei_input_event *ev)
{
    if (!view || !ev || ev->struct_size < sizeof(rei_input_event))
        return;
    WPEView *v = view->wpe_view;
    WPEModifiers mods = modifiers(ev->modifiers);
    WPEEvent *event = NULL;
    switch (ev->type) {
    case REI_INPUT_POINTER_MOVE:
        event = wpe_event_pointer_move_new(WPE_EVENT_POINTER_MOVE, v, WPE_INPUT_SOURCE_MOUSE, ev->time_ms, mods,
                                           ev->x, ev->y, 0, 0);
        break;
    case REI_INPUT_POINTER_DOWN:
    case REI_INPUT_POINTER_UP: {
        WPEEventType t = ev->type == REI_INPUT_POINTER_DOWN ? WPE_EVENT_POINTER_DOWN : WPE_EVENT_POINTER_UP;
        guint count = ev->press_count ? ev->press_count : 1;
        if (ev->type == REI_INPUT_POINTER_DOWN)
            count = wpe_view_compute_press_count(v, ev->x, ev->y, ev->button, ev->time_ms);
        event = wpe_event_pointer_button_new(t, v, WPE_INPUT_SOURCE_MOUSE, ev->time_ms, mods, ev->button, ev->x,
                                             ev->y, count);
        break;
    }
    case REI_INPUT_SCROLL:
        event = wpe_event_scroll_new(v, WPE_INPUT_SOURCE_MOUSE, ev->time_ms, mods, ev->delta_x, ev->delta_y, TRUE,
                                     FALSE, ev->x, ev->y);
        break;
    case REI_INPUT_KEY_DOWN:
    case REI_INPUT_KEY_UP:
        event = wpe_event_keyboard_new(ev->type == REI_INPUT_KEY_DOWN ? WPE_EVENT_KEYBOARD_KEY_DOWN
                                                                      : WPE_EVENT_KEYBOARD_KEY_UP,
                                       v, WPE_INPUT_SOURCE_KEYBOARD, ev->time_ms, mods, ev->keycode, ev->keyval);
        break;
    case REI_INPUT_TOUCH_DOWN:
    case REI_INPUT_TOUCH_MOVE:
    case REI_INPUT_TOUCH_UP: {
        WPEEventType t = ev->type == REI_INPUT_TOUCH_DOWN ? WPE_EVENT_TOUCH_DOWN
                         : ev->type == REI_INPUT_TOUCH_MOVE ? WPE_EVENT_TOUCH_MOVE : WPE_EVENT_TOUCH_UP;
        event = wpe_event_touch_new(t, v, WPE_INPUT_SOURCE_TOUCHSCREEN, ev->time_ms, mods, ev->touch_id, ev->x, ev->y);
        break;
    }
    default:
        return;
    }
    if (event) {
        wpe_view_event(v, event);
        wpe_event_unref(event);
    }
}

static const void *query_extension(rei_engine *engine, const char *name, uint32_t version)
{
    (void)engine;
    (void)name;
    (void)version;
    return NULL; /* none yet */
}

static const rei_engine_vtable vtable = {
    .struct_size = sizeof(rei_engine_vtable),
    .rei_major = REI_VERSION_MAJOR,
    .rei_minor = REI_VERSION_MINOR,
    .engine_name = "WebKit",
    .engine_version = BZ_WEBKIT_VERSION_STRING,
    .capabilities = REI_CAP_NAVIGATION | REI_CAP_SURFACE_PIXELS | REI_CAP_INPUT_POINTER | REI_CAP_INPUT_KEYBOARD |
                    REI_CAP_INPUT_TOUCH | REI_CAP_NAVIGATION_POLICY | REI_CAP_BLOCK_HOST_SUFFIXES |
                    REI_CAP_CRASH_EVENTS | REI_CAP_TLS_ERRORS | REI_CAP_GLIB_MAIN_LOOP,
    .engine_create = engine_create,
    .engine_destroy = engine_destroy,
    .view_create = view_create,
    .view_destroy = view_destroy,
    .load_uri = load_uri,
    .reload = reload,
    .stop = stop,
    .go_back = go_back,
    .go_forward = go_forward,
    .resize = resize,
    .set_visible = set_visible,
    .set_focus = set_focus,
    .input = input,
    .query_extension = query_extension,
};

G_MODULE_EXPORT const rei_engine_vtable *rei_module_entry(uint32_t host_major, uint32_t host_minor)
{
    (void)host_minor;
    if (host_major != REI_VERSION_MAJOR)
        return NULL;
    return &vtable;
}
