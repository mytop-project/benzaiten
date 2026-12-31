/* SPDX-License-Identifier: GPL-3.0-or-later
 * Unit tests for libbenzaiten-core. Usage: core-test <scratch-dir>
 */
#include <benzaiten/core.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { int ok_ = (cond) ? 1 : 0; printf(ok_ ? "ok   " : "FAIL "); if (!ok_) failures++; printf(__VA_ARGS__); printf("\n"); } while (0)

static void host_is(const char *uri, const char *expected)
{
    char h[256];
    int ok = bz_uri_host(uri, h, sizeof h);
    if (!expected)
        CHECK(!ok, "no host in %s", uri);
    else
        CHECK(ok && strcmp(h, expected) == 0, "host of %s is %s (got %s)", uri, expected, ok ? h : "-");
}

static void route_is(const char *uri, int user, bz_route expected)
{
    bz_route r = bz_policy_route(uri, user);
    CHECK(r == expected, "route %s (user=%d) = %d (got %d)", uri, user, expected, r);
}

static void input_is(const char *text, bz_input_kind kind, const char *uri)
{
    bz_input_kind k = bz_input_classify(text);
    char *u = bz_input_to_uri(text);
    CHECK(k == kind && ((!uri && !u) || (uri && u && strcmp(u, uri) == 0)),
          "input \"%s\" -> kind %d uri %s (got %d %s)", text, kind, uri ? uri : "-", k, u ? u : "-");
    bz_free(u);
}

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *scratch = argc > 1 ? argv[1] : ".";

    host_is("https://Example.COM/path", "example.com");
    host_is("http://user:pw@host.example:8080/x", "host.example");
    host_is("http://abc.onion./", "abc.onion");
    host_is("http://abc%2Eonion/", "abc.onion");
    host_is("http://abc\xef\xbc\x8eonion/", "abc.onion");
    host_is("http://abc\xe3\x80\x82onion/", "abc.onion");
    host_is("http:\\\\abc.onion\\x", "abc.onion");
    host_is("http://x.onion@example.com/", "example.com");
    host_is("http://[::1]:80/", "[::1]");
    host_is("about:blank", NULL);
    host_is("file:///tmp/a.html", NULL);

    route_is("http://abc.onion/", 1, BZ_ROUTE_ONION_DIALOG);
    route_is("http://ABC.ONION/", 1, BZ_ROUTE_ONION_DIALOG);
    route_is("http://abc.onion/", 0, BZ_ROUTE_BLOCK);
    route_is("http://site.i2p/", 1, BZ_ROUTE_I2P_HANDOFF);
    route_is("http://site.i2p/", 0, BZ_ROUTE_BLOCK);
    route_is("http://onion.example.com/", 1, BZ_ROUTE_LOAD);
    route_is("http://notonion/", 1, BZ_ROUTE_LOAD);
    route_is("http://a.onion.example.com/", 1, BZ_ROUTE_LOAD);
    route_is("http://x.onion@example.com/", 1, BZ_ROUTE_LOAD);
    route_is("https://example.org/", 0, BZ_ROUTE_LOAD);

    bz_dialog_limiter lim = { 0 };
    CHECK(bz_dialog_limiter_allow(&lim, 10000), "first dialog allowed");
    CHECK(!bz_dialog_limiter_allow(&lim, 10500), "second dialog within the interval refused");
    CHECK(bz_dialog_limiter_allow(&lim, 12000), "dialog allowed after the interval");

    input_is("", BZ_INPUT_EMPTY, NULL);
    input_is("   ", BZ_INPUT_EMPTY, NULL);
    input_is("example.com", BZ_INPUT_ADDRESS, "https://example.com/");
    input_is("  example.com/path?q=1 ", BZ_INPUT_ADDRESS, "https://example.com/path?q=1");
    input_is("example.com:8080", BZ_INPUT_ADDRESS, "https://example.com:8080");
    input_is("localhost:3000", BZ_INPUT_ADDRESS, "http://localhost:3000");
    input_is("192.168.1.1", BZ_INPUT_ADDRESS, "http://192.168.1.1/");
    input_is("http://example.com", BZ_INPUT_ADDRESS, "http://example.com");
    input_is("abc.onion", BZ_INPUT_ADDRESS, "https://abc.onion/");
    input_is("how to cook rice", BZ_INPUT_SEARCH, NULL);
    input_is("rice", BZ_INPUT_SEARCH, NULL);
    input_is("javascript:alert(1)", BZ_INPUT_SEARCH, NULL);
    input_is("data:text/html,hi", BZ_INPUT_SEARCH, NULL);
    input_is("1.5", BZ_INPUT_SEARCH, NULL);
    input_is("about:blank", BZ_INPUT_ADDRESS, "about:blank");

    char *s = bz_search_uri("https://search.example/?q=%s&x=1", "c++ & rice");
    CHECK(s && strcmp(s, "https://search.example/?q=c%2B%2B+%26+rice&x=1") == 0, "search uri encodes: %s", s ? s : "-");
    bz_free(s);
    CHECK(bz_search_uri("https://search.example/", "x") == NULL, "template without %%s refused");

    size_t st, len;
    const char *u = "https://www.example.com/a";
    CHECK(bz_uri_emphasis(u, &st, &len) && strncmp(u + st, "example.com", len) == 0 && len == 11, "emphasis example.com");
    u = "http://192.168.0.1:8080/";
    CHECK(bz_uri_emphasis(u, &st, &len) && strncmp(u + st, "192.168.0.1", len) == 0 && len == 11, "emphasis IPv4");

    /* Manifests. */
    char dir[512], path[600];
    snprintf(dir, sizeof dir, "%s/manifests", scratch);
    char cmd[700];
    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", dir);
    if (system(cmd) != 0) return 2;
    snprintf(path, sizeof path, "%s/good.rei-module", dir);
    write_file(path, "# test\nid = test-engine\nname = Test\nengine_version = 1.0\nlibrary = libtest.so\n"
                     "rei_min = 0.1\nrei_max = 0.3\nlicense = MIT\nplatforms = linux\nchannel = unstable\nfuture_key = x\n");
    bz_module_info info;
    char err[256] = "";
    CHECK(bz_manifest_parse(path, &info, err, sizeof err), "valid manifest parses %s", err);
    char expect[700];
    snprintf(expect, sizeof expect, "%s/libtest.so", dir);
    CHECK(strcmp(info.library, expect) == 0, "library resolved beside the manifest: %s", info.library);
    CHECK(bz_rei_range_ok(&info, 0, 1) && bz_rei_range_ok(&info, 0, 3), "REI range includes its ends");
    CHECK(!bz_rei_range_ok(&info, 0, 4) && !bz_rei_range_ok(&info, 1, 0), "REI range excludes newer versions");

    snprintf(path, sizeof path, "%s/escape.rei-module", dir);
    write_file(path, "id = escape\nname = Escape\nlibrary = ../../evil.so\nrei_min = 0.1\nrei_max = 0.1\n");
    CHECK(!bz_manifest_parse(path, &info, err, sizeof err), "library path outside the directory refused: %s", err);
    snprintf(path, sizeof path, "%s/missing.rei-module", dir);
    write_file(path, "id = missing\nname = Missing\nrei_min = 0.1\nrei_max = 0.1\n");
    CHECK(!bz_manifest_parse(path, &info, err, sizeof err), "manifest without a library refused");
    snprintf(path, sizeof path, "%s/backwards.rei-module", dir);
    write_file(path, "id = b\nname = B\nlibrary = b.so\nrei_min = 0.3\nrei_max = 0.1\n");
    CHECK(!bz_manifest_parse(path, &info, err, sizeof err), "inverted REI range refused");

    bz_module_info *list = NULL;
    size_t n = bz_modules_scan(dir, &list);
    CHECK(n == 1 && strcmp(list[0].id, "test-engine") == 0, "scan lists only valid manifests (%zu)", n);
    bz_free(list);
    snprintf(path, sizeof path, "%s/good.rei-module", dir);
    bz_manifest_parse(path, &info, err, sizeof err);
    CHECK(bz_module_load(&info, err, sizeof err) == NULL, "missing library is reported, not loaded: %s", err);

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
