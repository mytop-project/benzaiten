/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <benzaiten/core.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bz_free(void *p)
{
    free(p);
}

static char *dup_range(const char *s, size_t n)
{
    char *r = malloc(n + 1);
    if (!r)
        return NULL;
    memcpy(r, s, n);
    r[n] = '\0';
    return r;
}

static void trim(const char *text, const char **start, size_t *len)
{
    const char *b = text;
    while (*b && isspace((unsigned char)*b))
        b++;
    const char *e = b + strlen(b);
    while (e > b && isspace((unsigned char)e[-1]))
        e--;
    *start = b;
    *len = (size_t)(e - b);
}

/* Schemes a person may type into the address field. Others (javascript:,
 * data:, and the rest) are treated as search text. */
static int typed_scheme_allowed(const char *s, size_t n)
{
    static const char *const allowed[] = { "http", "https", "file", "about", NULL };
    for (int i = 0; allowed[i]; i++) {
        size_t l = strlen(allowed[i]);
        if (n == l) {
            size_t k = 0;
            while (k < l && tolower((unsigned char)s[k]) == allowed[i][k])
                k++;
            if (k == l)
                return 1;
        }
    }
    return 0;
}

/* Length of a leading "scheme:" (excluding ':'), or 0. */
static size_t scheme_length(const char *s, size_t n)
{
    if (n == 0 || !isalpha((unsigned char)s[0]))
        return 0;
    size_t i = 1;
    while (i < n && (isalnum((unsigned char)s[i]) || s[i] == '+' || s[i] == '-' || s[i] == '.'))
        i++;
    return (i < n && s[i] == ':') ? i : 0;
}

static int typed_equal(const char *s, const char *lower, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)s[i]) != lower[i])
            return 0;
    return 1;
}

static int is_ipv4(const char *h, size_t n)
{
    int parts = 0, digits = 0, value = 0;
    for (size_t i = 0; i < n; i++) {
        if (isdigit((unsigned char)h[i])) {
            value = value * 10 + (h[i] - '0');
            if (++digits > 3 || value > 255)
                return 0;
        } else if (h[i] == '.') {
            if (digits == 0)
                return 0;
            parts++;
            digits = 0;
            value = 0;
        } else {
            return 0;
        }
    }
    return digits > 0 && parts == 3;
}

/* Host part of address-like text: up to / ? # or :port. */
static size_t host_length(const char *s, size_t n)
{
    size_t i = 0;
    if (n > 0 && s[0] == '[') {
        while (i < n && s[i] != ']')
            i++;
        return i < n ? i + 1 : 0;
    }
    while (i < n && s[i] != '/' && s[i] != '?' && s[i] != '#' && s[i] != ':')
        i++;
    return i;
}

static int looks_like_host(const char *h, size_t n, int *plain_http)
{
    *plain_http = 0;
    if (n == 0)
        return 0;
    if (h[0] == '[') {
        *plain_http = 1;
        return n > 2;
    }
    if (n == 9 && typed_equal(h, "localhost", 9)) {
        *plain_http = 1;
        return 1;
    }
    if (is_ipv4(h, n)) {
        *plain_http = 1;
        return 1;
    }
    /* Needs a dot, labels of letters, digits, '-' or non-ASCII, and a
     * last label of at least two characters that is not all digits. */
    const char *last = NULL;
    size_t label = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)h[i];
        if (c == '.') {
            if (label == 0)
                return 0;
            label = 0;
            last = h + i + 1;
        } else if (isalnum(c) || c == '-' || c >= 0x80) {
            label++;
        } else {
            return 0;
        }
    }
    if (!last || label < 2)
        return 0;
    int all_digits = 1;
    for (const char *p = last; p < h + n; p++)
        if (!isdigit((unsigned char)*p))
            all_digits = 0;
    return !all_digits;
}

bz_input_kind bz_input_classify(const char *text)
{
    if (!text)
        return BZ_INPUT_EMPTY;
    const char *s;
    size_t n;
    trim(text, &s, &n);
    if (n == 0)
        return BZ_INPUT_EMPTY;
    for (size_t i = 0; i < n; i++)
        if (isspace((unsigned char)s[i]))
            return BZ_INPUT_SEARCH;
    size_t sl = scheme_length(s, n);
    if (sl) {
        if (typed_scheme_allowed(s, sl))
            return BZ_INPUT_ADDRESS;
        /* "example.com:8080" has a scheme-shaped prefix too. */
        int plain;
        size_t hl = host_length(s, n);
        if (looks_like_host(s, hl, &plain))
            return BZ_INPUT_ADDRESS;
        return BZ_INPUT_SEARCH;
    }
    int plain;
    size_t hl = host_length(s, n);
    return looks_like_host(s, hl, &plain) ? BZ_INPUT_ADDRESS : BZ_INPUT_SEARCH;
}

char *bz_input_to_uri(const char *text)
{
    if (bz_input_classify(text) != BZ_INPUT_ADDRESS)
        return NULL;
    const char *s;
    size_t n;
    trim(text, &s, &n);
    size_t sl = scheme_length(s, n);
    if (sl && typed_scheme_allowed(s, sl))
        return dup_range(s, n);
    int plain = 0;
    size_t hl = host_length(s, n);
    looks_like_host(s, hl, &plain);
    const char *prefix = plain ? "http://" : "https://";
    size_t pl = strlen(prefix);
    char *r = malloc(pl + n + 2);
    if (!r)
        return NULL;
    memcpy(r, prefix, pl);
    memcpy(r + pl, s, n);
    r[pl + n] = '\0';
    if (hl == n) /* bare host: add the root path */
        strcat(r, "/");
    return r;
}

char *bz_search_uri(const char *template_uri, const char *query)
{
    if (!template_uri || !query)
        return NULL;
    const char *mark = strstr(template_uri, "%s");
    if (!mark)
        return NULL;
    const char *q;
    size_t qn;
    trim(query, &q, &qn);
    static const char hex[] = "0123456789ABCDEF";
    char *enc = malloc(qn * 3 + 1);
    if (!enc)
        return NULL;
    size_t k = 0;
    for (size_t i = 0; i < qn; i++) {
        unsigned char c = (unsigned char)q[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            enc[k++] = (char)c;
        } else if (c == ' ') {
            enc[k++] = '+';
        } else {
            enc[k++] = '%';
            enc[k++] = hex[c >> 4];
            enc[k++] = hex[c & 15];
        }
    }
    enc[k] = '\0';
    size_t before = (size_t)(mark - template_uri);
    size_t after = strlen(mark + 2);
    char *r = malloc(before + k + after + 1);
    if (r) {
        memcpy(r, template_uri, before);
        memcpy(r + before, enc, k);
        memcpy(r + before + k, mark + 2, after + 1);
    }
    free(enc);
    return r;
}

int bz_uri_emphasis(const char *uri, size_t *start, size_t *length)
{
    if (!uri || !start || !length)
        return 0;
    const char *p = strstr(uri, "://");
    if (!p)
        return 0;
    const char *auth = p + 3;
    const char *end = auth;
    while (*end && *end != '/' && *end != '?' && *end != '#')
        end++;
    const char *host = auth;
    for (const char *s = auth; s < end; s++)
        if (*s == '@')
            host = s + 1;
    const char *hend = host;
    if (*host == '[') {
        while (hend < end && *hend != ']')
            hend++;
        if (hend < end)
            hend++;
    } else {
        while (hend < end && *hend != ':')
            hend++;
    }
    if (hend == host)
        return 0;
    size_t hn = (size_t)(hend - host);
    if (*host == '[' || is_ipv4(host, hn)) {
        *start = (size_t)(host - uri);
        *length = hn;
        return 1;
    }
    /* Last two labels. A public-suffix list would do better (example.co.uk);
     * recorded as a known gap in the design issue. */
    const char *e = hend;
    while (e > host && e[-1] == '.')
        e--;
    int dots = 0;
    const char *b = e;
    while (b > host) {
        if (b[-1] == '.' && ++dots == 2)
            break;
        b--;
    }
    *start = (size_t)(b - uri);
    *length = (size_t)(e - b);
    return 1;
}
