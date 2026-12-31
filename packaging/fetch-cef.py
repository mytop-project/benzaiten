#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fetch and verify a CEF minimal binary distribution for Linux.

Usage: fetch-cef.py <cef.version file> <platform: linux64|linuxarm64> <dest dir>
Prints KEY=VALUE lines (CEF_VERSION, CEF_TARBALL, CEF_SHA1) for $GITHUB_ENV.
Source: CEF's official build index, https://cef-builds.spotifycdn.com/index.json
"""
import hashlib
import json
import os
import sys
import urllib.parse
import urllib.request

BASE = "https://cef-builds.spotifycdn.com/"


def main():
    version_file, platform, dest = sys.argv[1:4]
    wanted = [l.strip() for l in open(version_file) if l.strip() and not l.startswith("#")][0]
    with urllib.request.urlopen(BASE + "index.json", timeout=120) as r:
        index = json.load(r)
    versions = index[platform]["versions"]
    if wanted == "stable":
        candidates = [v for v in versions if v.get("channel") == "stable"]
    else:
        candidates = [v for v in versions if v.get("cef_version") == wanted]
    if not candidates:
        sys.exit(f"no CEF build matches {wanted!r} for {platform}")
    build = candidates[0]
    files = [f for f in build["files"] if f.get("type") == "minimal"]
    if not files:
        sys.exit(f"CEF {build['cef_version']} has no minimal distribution")
    f = files[0]
    os.makedirs(dest, exist_ok=True)
    path = os.path.join(dest, f["name"])
    url = BASE + urllib.parse.quote(f["name"])
    sha1 = hashlib.sha1()
    with urllib.request.urlopen(url, timeout=600) as r, open(path, "wb") as out:
        while True:
            chunk = r.read(1 << 20)
            if not chunk:
                break
            sha1.update(chunk)
            out.write(chunk)
    if sha1.hexdigest() != f["sha1"]:
        sys.exit(f"checksum mismatch for {f['name']}: {sha1.hexdigest()} != {f['sha1']}")
    print(f"CEF_VERSION={build['cef_version']}")
    print(f"CEF_CHROMIUM_VERSION={build.get('chromium_version', '')}")
    print(f"CEF_TARBALL={path}")
    print(f"CEF_SHA1={f['sha1']}")


if __name__ == "__main__":
    main()
