// SPDX-License-Identifier: GPL-3.0-or-later
//
// Blink core for Benzaiten on Linux, built on the Chromium Embedded
// Framework (CEF) with off-screen rendering. Frames go to the shell as
// pixels through REI; no toolkit type crosses the interface.
//
// CEF runs its UI thread on the caller's thread with an external message
// pump driven from the GLib main loop (REI_CAP_GLIB_MAIN_LOOP).

#include <rei/rei.h>

#include <dlfcn.h>
#include <glib.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_request_context.h"
#include "include/cef_version.h"

namespace {

std::string module_dir()
{
    Dl_info info {};
    if (dladdr(reinterpret_cast<void *>(&module_dir), &info) && info.dli_fname) {
        std::string p = info.dli_fname;
        auto slash = p.rfind('/');
        if (slash != std::string::npos)
            return p.substr(0, slash);
    }
    return ".";
}

std::string runtime_dir()
{
    const char *env = getenv("BENZAITEN_CEF_DIR");
    return (env && *env) ? std::string(env) : module_dir() + "/blink-cef";
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// Host of a URL as Chromium normalised it (lower case, punycode).
std::string url_host(const std::string &url)
{
    auto p = url.find("://");
    if (p == std::string::npos)
        return {};
    std::string rest = url.substr(p + 3);
    auto end = rest.find_first_of("/?#");
    std::string auth = rest.substr(0, end);
    auto at = auth.rfind('@');
    if (at != std::string::npos)
        auth = auth.substr(at + 1);
    if (!auth.empty() && auth[0] == '[')
        return lower(auth.substr(0, auth.find(']') + 1));
    auto colon = auth.find(':');
    std::string host = lower(auth.substr(0, colon));
    while (!host.empty() && host.back() == '.')
        host.pop_back();
    return host;
}

bool host_has_suffix(const std::string &host, const std::string &suffix)
{
    if (suffix.size() < 2 || suffix[0] != '.')
        return false;
    if (host == suffix.substr(1))
        return true;
    return host.size() > suffix.size() && host.compare(host.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// ---- message pump ------------------------------------------------------------

bool g_pumping = false;
guint g_pump_source = 0;

gboolean pump_once(gpointer)
{
    g_pump_source = 0;
    if (!g_pumping) {
        g_pumping = true;
        CefDoMessageLoopWork();
        g_pumping = false;
    }
    return G_SOURCE_REMOVE;
}

gboolean pump_tick(gpointer)
{
    if (!g_pumping) {
        g_pumping = true;
        CefDoMessageLoopWork();
        g_pumping = false;
    }
    return G_SOURCE_CONTINUE;
}

struct ScheduleData {
    int64_t delay;
};

gboolean schedule_on_main(gpointer data)
{
    auto *d = static_cast<ScheduleData *>(data);
    if (g_pump_source)
        g_source_remove(g_pump_source);
    const int64_t delay = std::clamp<int64_t>(d->delay, 0, 33);
    g_pump_source = delay <= 0 ? g_idle_add(pump_once, nullptr) : g_timeout_add(guint(delay), pump_once, nullptr);
    delete d;
    return G_SOURCE_REMOVE;
}

// ---- CefApp -------------------------------------------------------------------

class App : public CefApp, public CefBrowserProcessHandler {
public:
    App(std::string proxy, std::vector<std::string> extra)
        : m_proxy(std::move(proxy)), m_extra(std::move(extra)) {}

    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }

    void OnBeforeCommandLineProcessing(const CefString &process_type, CefRefPtr<CefCommandLine> cmd) override
    {
        if (!process_type.empty())
            return;
        // Windowless rendering needs no display server of its own.
        cmd->AppendSwitchWithValue("ozone-platform", "headless");
        // Nothing may resolve hosts the shell has not approved.
        cmd->AppendSwitch("dns-prefetch-disable");
        cmd->AppendSwitch("disable-background-networking");
        cmd->AppendSwitchWithValue("disable-features", "NetworkPrediction,Translate,MediaRouter,OptimizationHints");
        if (!m_proxy.empty())
            cmd->AppendSwitchWithValue("proxy-server", m_proxy);
        for (const std::string &arg : m_extra) {
            std::string a = arg.rfind("--", 0) == 0 ? arg.substr(2) : arg;
            auto eq = a.find('=');
            if (eq == std::string::npos)
                cmd->AppendSwitch(a);
            else
                cmd->AppendSwitchWithValue(a.substr(0, eq), a.substr(eq + 1));
        }
    }

    void OnScheduleMessagePumpWork(int64_t delay_ms) override
    {
        // May be called on any thread: hop to the main context.
        g_main_context_invoke_full(nullptr, G_PRIORITY_DEFAULT, schedule_on_main, new ScheduleData { delay_ms }, nullptr);
    }

private:
    std::string m_proxy;
    std::vector<std::string> m_extra;
    IMPLEMENT_REFCOUNTING(App);
};

} // namespace

// ---- engine and view ------------------------------------------------------------

struct rei_engine {
    CefRefPtr<App> app;
    std::vector<std::string> blocked;
    int open_browsers = 0;
    guint tick = 0;
};

class Client;

struct rei_view {
    rei_engine *engine = nullptr;
    rei_view_callbacks cb {};
    CefRefPtr<Client> client;
    CefRefPtr<CefBrowser> browser;
    int width = 800, height = 600;
    double scale = 1.0;
    bool closing = false;
};

namespace {

uint32_t cef_modifiers(uint32_t m)
{
    uint32_t r = 0;
    if (m & REI_MOD_CONTROL) r |= EVENTFLAG_CONTROL_DOWN;
    if (m & REI_MOD_SHIFT) r |= EVENTFLAG_SHIFT_DOWN;
    if (m & REI_MOD_ALT) r |= EVENTFLAG_ALT_DOWN;
    if (m & REI_MOD_META) r |= EVENTFLAG_COMMAND_DOWN;
    return r;
}

// XKB keysym to the Windows virtual key code that Blink expects.
int windows_key_code(uint32_t keysym, uint32_t unicode)
{
    if (keysym >= 'a' && keysym <= 'z')
        return int(keysym - 'a' + 'A');
    if ((keysym >= 'A' && keysym <= 'Z') || (keysym >= '0' && keysym <= '9'))
        return int(keysym);
    switch (keysym) {
    case 0xff08: return 0x08; // BackSpace
    case 0xff09: return 0x09; // Tab
    case 0xff0d: case 0xff8d: return 0x0d; // Return, KP_Enter
    case 0xff1b: return 0x1b; // Escape
    case 0x0020: return 0x20; // space
    case 0xff55: return 0x21; // Prior
    case 0xff56: return 0x22; // Next
    case 0xff57: return 0x23; // End
    case 0xff50: return 0x24; // Home
    case 0xff51: return 0x25; // Left
    case 0xff52: return 0x26; // Up
    case 0xff53: return 0x27; // Right
    case 0xff54: return 0x28; // Down
    case 0xff63: return 0x2d; // Insert
    case 0xffff: return 0x2e; // Delete
    case 0xffe1: case 0xffe2: return 0x10; // Shift
    case 0xffe3: case 0xffe4: return 0x11; // Control
    case 0xffe9: case 0xffea: return 0x12; // Alt
    default: break;
    }
    if (keysym >= 0xffbe && keysym <= 0xffd5) // F1..F24
        return int(0x70 + (keysym - 0xffbe));
    if (unicode >= 'a' && unicode <= 'z')
        return int(unicode - 'a' + 'A');
    return 0;
}

} // namespace

class Client : public CefClient,
               public CefRenderHandler,
               public CefLoadHandler,
               public CefDisplayHandler,
               public CefRequestHandler,
               public CefResourceRequestHandler,
               public CefLifeSpanHandler {
public:
    explicit Client(rei_view *view) : m_view(view) {}
    void detach() { m_view = nullptr; }

    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }

    // Render
    void GetViewRect(CefRefPtr<CefBrowser>, CefRect &rect) override
    {
        rect = m_view ? CefRect(0, 0, std::max(1, m_view->width), std::max(1, m_view->height)) : CefRect(0, 0, 1, 1);
    }
    bool GetScreenInfo(CefRefPtr<CefBrowser>, CefScreenInfo &info) override
    {
        if (!m_view)
            return false;
        info.device_scale_factor = float(m_view->scale);
        return true;
    }
    void OnPaint(CefRefPtr<CefBrowser>, PaintElementType type, const RectList &, const void *buffer, int width, int height) override
    {
        if (!m_view || type != PET_VIEW || !m_view->cb.frame || width <= 0 || height <= 0)
            return;
        rei_frame f {};
        f.struct_size = sizeof f;
        f.width = uint32_t(width);
        f.height = uint32_t(height);
        f.stride = uint32_t(width) * 4;
        f.format = REI_PIXEL_ARGB32_PREMULTIPLIED; // CEF paints BGRA, premultiplied
        f.pixels = static_cast<const uint8_t *>(buffer);
        m_view->cb.frame(m_view->cb.user_data, &f);
    }

    // Load
    void OnLoadingStateChange(CefRefPtr<CefBrowser>, bool isLoading, bool canGoBack, bool canGoForward) override
    {
        if (!m_view)
            return;
        if (m_view->cb.history_changed)
            m_view->cb.history_changed(m_view->cb.user_data, canGoBack, canGoForward);
        if (!isLoading && m_view->cb.load_event && m_loadFailed.empty())
            m_view->cb.load_event(m_view->cb.user_data, REI_LOAD_FINISHED, m_lastUrl.c_str(), 0, nullptr);
    }
    void OnLoadStart(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, TransitionType) override
    {
        if (!m_view || !frame->IsMain())
            return;
        m_loadFailed.clear();
        m_lastUrl = frame->GetURL().ToString();
        if (m_view->cb.load_event)
            m_view->cb.load_event(m_view->cb.user_data, REI_LOAD_STARTED, m_lastUrl.c_str(), 0, nullptr);
        if (m_view->cb.load_event)
            m_view->cb.load_event(m_view->cb.user_data, REI_LOAD_COMMITTED, m_lastUrl.c_str(), 0, nullptr);
    }
    void OnLoadError(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, ErrorCode errorCode, const CefString &errorText,
                     const CefString &failedUrl) override
    {
        if (!m_view || !frame->IsMain() || errorCode == ERR_ABORTED)
            return;
        m_loadFailed = failedUrl.ToString();
        if (m_view->cb.load_event)
            m_view->cb.load_event(m_view->cb.user_data, REI_LOAD_FAILED, m_loadFailed.c_str(), int(errorCode),
                                  errorText.ToString().c_str());
    }

    // Display
    void OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, const CefString &url) override
    {
        if (m_view && frame->IsMain() && m_view->cb.uri_changed)
            m_view->cb.uri_changed(m_view->cb.user_data, url.ToString().c_str());
    }
    void OnTitleChange(CefRefPtr<CefBrowser>, const CefString &title) override
    {
        if (m_view && m_view->cb.title_changed)
            m_view->cb.title_changed(m_view->cb.user_data, title.ToString().c_str());
    }
    void OnLoadingProgressChange(CefRefPtr<CefBrowser>, double progress) override
    {
        if (m_view && m_view->cb.progress)
            m_view->cb.progress(m_view->cb.user_data, progress);
    }

    // Request: top-level navigations ask the shell before anything is sent.
    bool OnBeforeBrowse(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request,
                        bool user_gesture, bool is_redirect) override
    {
        if (!m_view)
            return true;
        const std::string url = request->GetURL().ToString();
        if (!frame->IsMain())
            return blocked(url); // frames are subresources
        rei_nav_cause cause = is_redirect ? REI_NAV_CAUSE_REDIRECT
                              : (request->GetTransitionType() & TT_FORWARD_BACK_FLAG) ? REI_NAV_CAUSE_HISTORY
                              : user_gesture ? REI_NAV_CAUSE_USER : REI_NAV_CAUSE_OTHER;
        if (m_view->cb.navigation_policy &&
            m_view->cb.navigation_policy(m_view->cb.user_data, url.c_str(), REI_NAV_TOP_LEVEL, cause) == REI_POLICY_BLOCK)
            return true;
        return false;
    }

    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                                   CefRefPtr<CefRequest>, bool, bool,
                                                                   const CefString &, bool &) override
    {
        return this;
    }

    // Resource: subresources to blocked hosts are dropped before the request.
    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> request,
                                     CefRefPtr<CefCallback>) override
    {
        return blocked(request->GetURL().ToString()) ? RV_CANCEL : RV_CONTINUE;
    }

    bool OnCertificateError(CefRefPtr<CefBrowser>, cef_errorcode_t cert_error, const CefString &request_url,
                            CefRefPtr<CefSSLInfo>, CefRefPtr<CefCallback>) override
    {
        if (m_view && m_view->cb.tls_error)
            m_view->cb.tls_error(m_view->cb.user_data, request_url.ToString().c_str(), uint32_t(-cert_error));
        return false; // cancel; the engine never proceeds by itself
    }

    // Both signatures, so this builds against CEF versions before and after
    // error details were added; only the matching one overrides.
    void OnRenderProcessTerminated(CefRefPtr<CefBrowser>, TerminationStatus status, int, const CefString &)
    {
        crashed(status);
    }
    void OnRenderProcessTerminated(CefRefPtr<CefBrowser>, TerminationStatus status)
    {
        crashed(status);
    }

    // Life span: popups never open engine windows; the shell decides.
    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString &target_url, const CefString &,
                       CefLifeSpanHandler::WindowOpenDisposition, bool user_gesture, const CefPopupFeatures &, CefWindowInfo &,
                       CefRefPtr<CefClient> &, CefBrowserSettings &, CefRefPtr<CefDictionaryValue> &, bool *)
    {
        return popup(target_url.ToString(), user_gesture);
    }
    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString &target_url, const CefString &,
                       CefLifeSpanHandler::WindowOpenDisposition, bool user_gesture, const CefPopupFeatures &, CefWindowInfo &,
                       CefRefPtr<CefClient> &, CefBrowserSettings &, CefRefPtr<CefDictionaryValue> &, bool *)
    {
        return popup(target_url.ToString(), user_gesture);
    }
    void OnAfterCreated(CefRefPtr<CefBrowser>) override { if (m_engine) m_engine->open_browsers++; }
    void OnBeforeClose(CefRefPtr<CefBrowser>) override { if (m_engine) m_engine->open_browsers--; }

    void set_engine(rei_engine *e) { m_engine = e; }

private:
    bool blocked(const std::string &url) const
    {
        if (!m_engine)
            return true;
        const std::string host = url_host(url);
        for (const std::string &s : m_engine->blocked)
            if (host_has_suffix(host, s))
                return true;
        return false;
    }
    bool popup(const std::string &url, bool user_gesture)
    {
        if (m_view && m_view->cb.navigation_policy)
            m_view->cb.navigation_policy(m_view->cb.user_data, url.c_str(), REI_NAV_NEW_WINDOW,
                                         user_gesture ? REI_NAV_CAUSE_USER : REI_NAV_CAUSE_SCRIPT);
        return true; // always cancel the engine's own popup
    }
    void crashed(TerminationStatus status)
    {
        if (m_view && m_view->cb.crashed)
            m_view->cb.crashed(m_view->cb.user_data, status == TS_PROCESS_OOM ? REI_CRASH_MEMORY_LIMIT : REI_CRASH_PROCESS);
    }

    rei_view *m_view;
    rei_engine *m_engine = nullptr;
    std::string m_lastUrl, m_loadFailed;
    IMPLEMENT_REFCOUNTING(Client);
};

namespace {

bool g_initialized = false;

std::vector<std::string> split_args(const char *s)
{
    std::vector<std::string> out;
    if (!s)
        return out;
    gchar **argv = nullptr;
    if (g_shell_parse_argv(s, nullptr, &argv, nullptr)) {
        for (gchar **a = argv; *a; a++)
            out.emplace_back(*a);
        g_strfreev(argv);
    }
    return out;
}

rei_engine *engine_create(const rei_engine_config *config)
{
    if (!config || config->struct_size < sizeof(rei_engine_config) || !config->data_dir || !config->cache_dir)
        return nullptr;
    if (g_initialized)
        return nullptr; // CEF starts once per process
    auto *engine = new rei_engine;
    for (const char *const *s = config->blocked_host_suffixes; s && *s; s++)
        engine->blocked.emplace_back(lower(*s));
    // Diagnostics only: extra Chromium switches, such as --no-sandbox in CI.
    engine->app = new App(config->proxy_uri ? config->proxy_uri : "", split_args(getenv("BENZAITEN_ENGINE_ARGS")));

    static char arg0[] = "benzaiten";
    static char *argv[] = { arg0, nullptr };
    CefMainArgs args(1, argv);
    CefSettings settings;
    settings.windowless_rendering_enabled = true;
    settings.external_message_pump = true;
    settings.no_sandbox = false;
    settings.log_severity = LOGSEVERITY_WARNING;
    const std::string rt = runtime_dir();
    const std::string helper = module_dir() + "/benzaiten-cef-helper";
    CefString(&settings.browser_subprocess_path) = helper;
    CefString(&settings.resources_dir_path) = rt;
    CefString(&settings.locales_dir_path) = rt + "/locales";
    CefString(&settings.root_cache_path) = config->data_dir;
    CefString(&settings.cache_path) = config->data_dir;
    if (!CefInitialize(args, settings, engine->app.get(), nullptr)) {
        g_warning("benzaiten-cef: CEF did not start (runtime %s, helper %s)", rt.c_str(), helper.c_str());
        delete engine;
        return nullptr;
    }
    g_initialized = true;
    engine->tick = g_timeout_add(33, pump_tick, nullptr);

    // Network prediction off for the whole context.
    CefRefPtr<CefRequestContext> ctx = CefRequestContext::GetGlobalContext();
    if (ctx) {
        CefRefPtr<CefValue> v = CefValue::Create();
        v->SetInt(2); // never predict
        CefString err;
        ctx->SetPreference("net.network_prediction_options", v, err);
    }
    return engine;
}

void engine_destroy(rei_engine *engine)
{
    if (!engine)
        return;
    gint64 deadline = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (engine->open_browsers > 0 && g_get_monotonic_time() < deadline) {
        CefDoMessageLoopWork();
        g_usleep(5000);
    }
    if (engine->tick)
        g_source_remove(engine->tick);
    if (g_pump_source) {
        g_source_remove(g_pump_source);
        g_pump_source = 0;
    }
    CefShutdown();
    delete engine;
}

rei_view *view_create(rei_engine *engine, const rei_view_callbacks *callbacks, uint32_t width, uint32_t height, double scale)
{
    if (!engine || !callbacks || callbacks->struct_size < sizeof(rei_view_callbacks))
        return nullptr;
    auto *view = new rei_view;
    view->engine = engine;
    view->cb = *callbacks;
    view->width = int(width ? width : 800);
    view->height = int(height ? height : 600);
    view->scale = scale > 0 ? scale : 1.0;
    view->client = new Client(view);
    view->client->set_engine(engine);

    CefWindowInfo window;
    window.SetAsWindowless(kNullWindowHandle);
#if CEF_VERSION_MAJOR >= 125
    window.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
#endif
    CefBrowserSettings bs;
    bs.windowless_frame_rate = 60;
    view->browser = CefBrowserHost::CreateBrowserSync(window, view->client, "about:blank", bs, nullptr, nullptr);
    if (!view->browser) {
        view->client->detach();
        delete view;
        return nullptr;
    }
    return view;
}

void view_destroy(rei_view *view)
{
    if (!view)
        return;
    view->client->detach();
    if (view->browser)
        view->browser->GetHost()->CloseBrowser(true);
    view->browser = nullptr;
    delete view;
}

rei_status load_uri(rei_view *view, const char *uri)
{
    if (!view || !uri || !*uri || !view->browser)
        return REI_ERR_INVALID;
    view->browser->GetMainFrame()->LoadURL(uri);
    return REI_OK;
}

void reload(rei_view *v) { if (v && v->browser) v->browser->Reload(); }
void stop(rei_view *v) { if (v && v->browser) v->browser->StopLoad(); }
void go_back(rei_view *v) { if (v && v->browser) v->browser->GoBack(); }
void go_forward(rei_view *v) { if (v && v->browser) v->browser->GoForward(); }

void resize(rei_view *v, uint32_t w, uint32_t h, double scale)
{
    if (!v || !v->browser || w == 0 || h == 0)
        return;
    const bool scaleChanged = scale > 0 && scale != v->scale;
    v->width = int(w);
    v->height = int(h);
    if (scale > 0)
        v->scale = scale;
    if (scaleChanged)
        v->browser->GetHost()->NotifyScreenInfoChanged();
    v->browser->GetHost()->WasResized();
}

void set_visible(rei_view *v, int visible) { if (v && v->browser) v->browser->GetHost()->WasHidden(!visible); }
void set_focus(rei_view *v, int focused) { if (v && v->browser) v->browser->GetHost()->SetFocus(focused != 0); }

void input(rei_view *v, const rei_input_event *ev)
{
    if (!v || !v->browser || !ev || ev->struct_size < offsetof(rei_input_event, unicode))
        return;
    CefRefPtr<CefBrowserHost> host = v->browser->GetHost();
    const uint32_t mods = cef_modifiers(ev->modifiers);
    CefMouseEvent me;
    me.x = int(ev->x);
    me.y = int(ev->y);
    me.modifiers = mods;
    auto button = [](uint32_t b) { return b == 2 ? MBT_MIDDLE : b == 3 ? MBT_RIGHT : MBT_LEFT; };
    switch (ev->type) {
    case REI_INPUT_POINTER_MOVE:
        host->SendMouseMoveEvent(me, false);
        break;
    case REI_INPUT_POINTER_DOWN:
        host->SendMouseClickEvent(me, button(ev->button), false, int(ev->press_count ? ev->press_count : 1));
        break;
    case REI_INPUT_POINTER_UP:
        host->SendMouseClickEvent(me, button(ev->button), true, int(ev->press_count ? ev->press_count : 1));
        break;
    case REI_INPUT_SCROLL:
        host->SendMouseWheelEvent(me, int(ev->delta_x), int(ev->delta_y));
        break;
    case REI_INPUT_KEY_DOWN:
    case REI_INPUT_KEY_UP: {
        CefKeyEvent ke;
        ke.modifiers = mods;
        ke.native_key_code = int(ev->keycode);
        ke.windows_key_code = windows_key_code(ev->keyval, ev->struct_size > offsetof(rei_input_event, unicode) ? ev->unicode : 0);
        ke.type = ev->type == REI_INPUT_KEY_DOWN ? KEYEVENT_RAWKEYDOWN : KEYEVENT_KEYUP;
        host->SendKeyEvent(ke);
        const uint32_t ch = ev->struct_size > offsetof(rei_input_event, unicode) ? ev->unicode : 0;
        if (ev->type == REI_INPUT_KEY_DOWN && ch && ch < 0x10000 && !(ev->modifiers & (REI_MOD_CONTROL | REI_MOD_ALT))) {
            CefKeyEvent ce = ke;
            ce.type = KEYEVENT_CHAR;
            ce.character = char16_t(ch);
            ce.unmodified_character = char16_t(ch);
            ce.windows_key_code = int(ch);
            host->SendKeyEvent(ce);
        } else if (ev->type == REI_INPUT_KEY_DOWN && ke.windows_key_code == 0x0d) {
            CefKeyEvent ce = ke;
            ce.type = KEYEVENT_CHAR;
            ce.character = u'\r';
            ce.unmodified_character = u'\r';
            host->SendKeyEvent(ce);
        }
        break;
    }
    case REI_INPUT_TOUCH_DOWN:
    case REI_INPUT_TOUCH_MOVE:
    case REI_INPUT_TOUCH_UP: {
        CefTouchEvent te;
        te.id = int(ev->touch_id);
        te.x = float(ev->x);
        te.y = float(ev->y);
        te.radius_x = te.radius_y = 0;
        te.rotation_angle = 0;
        te.pressure = 1;
        te.type = ev->type == REI_INPUT_TOUCH_DOWN ? CEF_TET_PRESSED : ev->type == REI_INPUT_TOUCH_MOVE ? CEF_TET_MOVED : CEF_TET_RELEASED;
        te.modifiers = mods;
        te.pointer_type = CEF_POINTER_TYPE_TOUCH;
        host->SendTouchEvent(te);
        break;
    }
    default:
        break;
    }
}

const void *query_extension(rei_engine *, const char *, uint32_t)
{
    return nullptr;
}

#define BZ_STR2(x) #x
#define BZ_STR(x) BZ_STR2(x)

const rei_engine_vtable vtable = {
    sizeof(rei_engine_vtable),
    REI_VERSION_MAJOR,
    REI_VERSION_MINOR,
    "Blink",
    "Chromium " BZ_STR(CHROME_VERSION_MAJOR) "." BZ_STR(CHROME_VERSION_MINOR) "." BZ_STR(CHROME_VERSION_BUILD) "." BZ_STR(CHROME_VERSION_PATCH) " (CEF " CEF_VERSION ")",
    REI_CAP_NAVIGATION | REI_CAP_SURFACE_PIXELS | REI_CAP_INPUT_POINTER | REI_CAP_INPUT_KEYBOARD | REI_CAP_INPUT_TOUCH |
        REI_CAP_NAVIGATION_POLICY | REI_CAP_BLOCK_HOST_SUFFIXES | REI_CAP_CRASH_EVENTS | REI_CAP_TLS_ERRORS |
        REI_CAP_GLIB_MAIN_LOOP,
    engine_create,
    engine_destroy,
    view_create,
    view_destroy,
    load_uri,
    reload,
    stop,
    go_back,
    go_forward,
    resize,
    set_visible,
    set_focus,
    input,
    query_extension,
};

} // namespace

extern "C" __attribute__((visibility("default"))) const rei_engine_vtable *rei_module_entry(uint32_t host_major, uint32_t)
{
    return host_major == REI_VERSION_MAJOR ? &vtable : nullptr;
}
