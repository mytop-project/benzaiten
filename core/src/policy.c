/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <benzaiten/core.h>

#include <ctype.h>
#include <string.h>

static const char *const blocked_suffixes[] = { ".onion", ".i2p", NULL };

const char *const *bz_policy_blocked_suffixes(void)
{
    return blocked_suffixes;
}

static int hex_value(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c = tolower(c);
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

int bz_uri_host(const char *uri, char *out, size_t out_len)
{
    if (!uri || !out || out_len == 0)
        return 0;
    out[0] = '\0';

    /* scheme ":" "//" */
    const char *p = uri;
    while (*p == ' ' || *p == '\t')
        p++;
    const char *colon = strchr(p, ':');
    if (!colon || colon == p)
        return 0;
    for (const char *s = p; s < colon; s++) {
        if (!(isalnum((unsigned char)*s) || *s == '+' || *s == '-' || *s == '.'))
            return 0;
    }
    const char *auth = colon + 1;
    if (colon - p == 4 && tolower((unsigned char)p[0]) == 'f' && tolower((unsigned char)p[1]) == 'i' &&
        tolower((unsigned char)p[2]) == 'l' && tolower((unsigned char)p[3]) == 'e') {
        /* file://host/path: the host sits between exactly two slashes. */
        if (auth[0] != '/' || auth[1] != '/')
            return 0;
        auth += 2;
    } else {
        /* Tolerate any number of slashes and backslashes, as URL parsers
         * do for special schemes. */
        if (*auth != '/' && *auth != '\\')
            return 0;
        while (*auth == '/' || *auth == '\\')
            auth++;
    }

    /* Authority ends at / ? # \ */
    const char *end = auth;
    while (*end && *end != '/' && *end != '?' && *end != '#' && *end != '\\')
        end++;
    /* Drop userinfo: the host follows the last '@'. */
    const char *host = auth;
    for (const char *s = auth; s < end; s++) {
        if (*s == '@')
            host = s + 1;
    }

    size_t n = 0;
    const char *s = host;
    if (*s == '[') { /* IPv6 literal: copy up to ']' */
        while (s < end && *s != ']') {
            if (n + 1 >= out_len)
                return 0;
            out[n++] = (char)tolower((unsigned char)*s++);
        }
        if (s < end && *s == ']') {
            if (n + 1 >= out_len)
                return 0;
            out[n++] = ']';
        }
        out[n] = '\0';
        return n > 0;
    }

    while (s < end && *s != ':') {
        unsigned char c = (unsigned char)*s;
        if (c == '%' && s + 2 < end && hex_value(s[1]) >= 0 && hex_value(s[2]) >= 0) {
            c = (unsigned char)(hex_value(s[1]) * 16 + hex_value(s[2]));
            s += 3;
        } else if (c == 0xE3 && s + 2 < end && (unsigned char)s[1] == 0x80 && (unsigned char)s[2] == 0x82) {
            c = '.'; /* U+3002 ideographic full stop */
            s += 3;
        } else if (c == 0xEF && s + 2 < end && (unsigned char)s[1] == 0xBC && (unsigned char)s[2] == 0x8E) {
            c = '.'; /* U+FF0E full-width full stop */
            s += 3;
        } else if (c == 0xEF && s + 2 < end && (unsigned char)s[1] == 0xBD && (unsigned char)s[2] == 0xA1) {
            c = '.'; /* U+FF61 half-width ideographic full stop */
            s += 3;
        } else {
            s++;
        }
        if (n + 1 >= out_len)
            return 0;
        out[n++] = (char)tolower(c);
    }
    while (n > 0 && out[n - 1] == '.')
        n--;
    out[n] = '\0';
    return n > 0;
}

int bz_host_has_suffix(const char *host, const char *suffix)
{
    if (!host || !suffix || suffix[0] != '.')
        return 0;
    size_t hl = strlen(host), sl = strlen(suffix);
    if (hl == sl - 1 && strcmp(host, suffix + 1) == 0)
        return 1;
    return hl > sl && strcmp(host + hl - sl, suffix) == 0;
}

bz_route bz_policy_route(const char *uri, int user_initiated)
{
    char host[512];
    if (!bz_uri_host(uri, host, sizeof host))
        return BZ_ROUTE_LOAD;
    if (bz_host_has_suffix(host, ".onion"))
        return user_initiated ? BZ_ROUTE_ONION_DIALOG : BZ_ROUTE_BLOCK;
    if (bz_host_has_suffix(host, ".i2p"))
        return user_initiated ? BZ_ROUTE_I2P_HANDOFF : BZ_ROUTE_BLOCK;
    return BZ_ROUTE_LOAD;
}

int bz_dialog_limiter_allow(bz_dialog_limiter *limiter, uint64_t now_ms)
{
    if (!limiter)
        return 0;
    if (limiter->shown && now_ms - limiter->last_ms < BZ_DIALOG_MIN_INTERVAL_MS)
        return 0;
    limiter->shown = 1;
    limiter->last_ms = now_ms;
    return 1;
}
