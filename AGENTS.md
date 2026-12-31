# Working on Benzaiten

- Read tracker issue #1029 (mytop-project/tracker) before changing anything. Decisions and notes go on tracker issues, never as files in the tracker repo and never only in a chat.
- Code goes on `develop`. No pull requests, no other branches; `unstable` only receives an exact develop commit that passed CI, and releases are published from it by `release-unstable.yml`. Push each commit as it is made, even if CI is red.
- Builds and tests run in CI only (`fedora.yml`, manual dispatch with a ref). No local builds.
- Keep shell code and engine code apart: nothing engine- or toolkit-specific crosses `include/rei/rei.h`. Change `spec/rei.md` and the header together, and `spec/core-api.md` with `core/`.
- Standard C by default, Rust for security code. No JVM off Android. No Wine.
- Use synthetic fixtures only; never real accounts, personal data or live devices.
- The `.onion` and `.i2p` rules (spec 0.6 sections 8.4 and 8.7) are fixed rules in the core. Do not add a path that loads such an address in a normal profile.
