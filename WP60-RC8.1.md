# WP60 RC8.1 - cross-interface integration and runner cost guard

Source checkpoint from WP60 RC8; RC6 is the last documented GitHub-verified source (71/71 stages). RC4 remains the last documented isolated-device baseline. No GitHub run, SDK build, hardware execution, or actuator authority is added by RC8.1.

## Changes

- Numeric HMI query admission independently enforces valid action/page pairs and rejects unknown actions and unpublished-generation sentinel UINT32_MAX. The host profile API test exhausts 4,608 byte-valued action/page combinations. Existing parser, optimistic catalog revision and controller selection gates remain in place.
- Existing persistence-owner regression now includes a cross-interface integration scenario: synthetic trusted boot callbacks, authenticated host API, Nextion temperature intent, shared catalog generation, actual POSIX A/B journal files, denied writes, explicit maintenance-fixture commit, runtime storage status, old and new record recovery and session revocation. No real UART, TLS handshake, LittleFS, RF, maintenance authorization, or machine hardware is exercised by the new scenario. The only commit permit is a host test fixture; no new remote or HMI save route exists.
- Local preflight includes the release-gate rejection test and cost guard. Independent suites are collected even when one fails (the source-lock failure still stops the run). Host diagnostic failure prevents the runner from installing the SDK or compiling any ESP32 images. The workflow now runs cost-guard and packaging/release fixture checks before lengthy diagnostics, catching stale packaging locks before expensive work. Three injected failure cases verify the failure report and diagnostic archive are retained and no release directory is produced. The successful mandatory 71-stage release path is unchanged; no cache eligibility relaxation.
- Source, ledger, fixture and synthetic bench marker are updated consistently to RC8.1. Asset protocol v1, development revision 60, target and flasher v1.3 contract are preserved. Flasher itself was not rebuilt or tested here. No new physical testing composition was introduced.

## Release decision

Keep RC4 on the isolated device. RC8.1 is not the planned integration completion build. Do not flash the compile-only probe or connect the ESP32 to the machine/adapter. The currently packaged synthetic USB bench still does not exercise real Nextion profile editing, credential commissioning or LittleFS persistence. Permanent save/default/reset, scale integration, independent maintenance authorization, credential persistence, the separate isolated integration firmware and all P01-P08 stages remain open.

See WP60-RC8.1-local-results.txt for exact executed verification and limitations. See WP60-RELEASE-ROADMAP.md for the next paid build gate. No paid runner cycle or firmware flash was initiated.
