# Gaggia ESP32 - WP03 cumulative development overlay

**Host development only; NOT flashable firmware.** Supersedes WP02 and the separate profile security increment. Existing STM32 source and automatic build/release workflows are untouched. The SDK probe is still compile-only and must not be flashed.

## Reproduce all tests

Extract this archive and the owner-supplied Gaggia-build-5-1 archive separately. Requires Python 3, git and g++ with address/undefined-behavior sanitizers on Linux.

```sh
python3 tools/esp32_port/run_wp03.py --source /path/to/Gaggia-build-5-1
```

This runs the WP02 baseline/hash/pin/phase/pump tests against disposable source copies and then the strict profile intake and Gen 3 preview tests. The baseline sanitizer failures in the earlier test suite are intentionally reproduced defects. No SDK build, network access, flashing or production source changes are performed.

## Preview Gen 3 JSON on a computer

```sh
python3 tools/esp32_port/profile_security/preview_cli.py /path/to/profile.json
```

This is a structural preview tool only. It emits newline-delimited JSON, not a firmware import/export file. It does not approve operating values; there is no default machine policy. For unit tests only, `screen_preview` additionally checks supplied trusted range limits. Neither function can create an executable profile. Unknown fields fail closed, even if a newer profile format uses legitimate fields not yet recognized. Do not render untrusted metadata as HTML or raw Nextion commands.

## Contents and status

- Rev A/Rev B hardware maps, phase/pump candidate fixes, PSM host models and SDK probe from WP02.
- `tools/esp32_port/profile_security/`: strengthened JSON preflight, immutable Gen 3 preview types, screening-policy test reference, CLI, automated tests.
- `docs/esp32/WP03_STATUS.md`: new source references, design decisions, evidence and open gates.
- `docs/esp32/wp03-test-output.txt`: cumulative regression log.
- `docs/esp32/PROFILE_IMPORT_SECURITY.md`: original security requirements; WP03 status supersedes its earlier implementation description.
- `docs/esp32/WP02_README.md` and `WP02_STATUS.md`: previous implementation details and target compile gate.

## Next integration gate

On a development machine with PlatformIO, compile (do not upload) the isolated SDK probe:

```sh
pio run -d tools/esp32_port/sdk_probe -e esp32-wroom-sdk-probe
```

Follow the probe README and freeze the resolved SDK packages. Reassess SDK security before networking. Continue PSM timer backend, bounded sensors, actuator authorization and consolidated D1 diagnostics. Profile work proceeds in parallel: obtain versioned local community fixtures, qualify the format semantics and predictive weight behavior, port the host oracle into bounded C++ and verify conformance. Do not enable profile execution based on successful preview or screening. Keep all work off the automatic STM32 main release path until qualified.
