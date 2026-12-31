# libbenzaiten-core API 0.1

The engine-neutral shell core in standard C, shared by every Benzaiten shell (Linux now, Android next). Header: `core/include/benzaiten/core.h`. Compare against this file before changing either.

## Navigation policy

- `bz_uri_host(uri, out, len)`: lower-case host; percent-decoded; U+3002, U+FF0E and U+FF61 read as dots; trailing dots dropped; userinfo skipped; backslashes treated like slashes; `file://` hosts only between exactly two slashes.
- `bz_host_has_suffix(host, ".onion")`: exact label match (`onion` itself, or ending in `.onion`).
- `bz_policy_blocked_suffixes()`: `.onion`, `.i2p`.
- `bz_policy_route(uri, user_initiated)`: `.onion` gives `BZ_ROUTE_ONION_DIALOG` when user-initiated, else `BZ_ROUTE_BLOCK`; `.i2p` gives `BZ_ROUTE_I2P_HANDOFF` or `BZ_ROUTE_BLOCK`; everything else `BZ_ROUTE_LOAD`. The rule applies to typed addresses, links, bookmarks, history and links from other apps alike.
- `bz_dialog_limiter_allow(limiter, now_ms)`: at most one dialog per 1.5 s per window, so pages cannot repeat it.

## Address and search fields

- `bz_input_classify(text)`: empty, address or search. Addresses are `http`, `https`, `file` or `about` URIs, hosts with a dot and a non-numeric top label of two or more characters, `localhost`, IPv4 and bracketed IPv6, with optional port and path. Text with spaces, other schemes (`javascript:`, `data:`) and single words are searches.
- `bz_input_to_uri(text)`: adds `https://` (or `http://` for localhost and IP literals) and a root path for bare hosts.
- `bz_search_uri(template, query)`: fills `%s` with the percent-encoded query (spaces as `+`).
- `bz_uri_emphasis(uri, &start, &length)`: the part of the address to emphasise (last two host labels, or the whole IP literal). A public suffix list is a known gap.

## Engine modules

- `bz_manifest_parse`, `bz_rei_range_ok`, `bz_modules_scan(dir)`, `bz_engine_dir()`.
- `bz_module_load(info)`: checks the REI range before `dlopen`, then the vtable's major version and required entries. Libraries stay mapped for the process.
