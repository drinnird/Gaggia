# Gaggia v1.1 operational roadmap

Target: Gaggia Classic Pro, PCBv3a, Rev-B ESP32 WROOM 4 MiB, 110 V / 60 Hz, ULKA E5, ADS1015 and 0.5-4.5 V 12-bar transducer, NX3224F028_011. No physical scale/flowmeter. Factory brew 93 C, steam 140 C, offset 8 C, existing PSM coefficient 0.2225. No first-time calibration wizard, owner password, HTTPS requirement or dashboard splash. Wi-Fi-independent machine startup. No legacy periodic idle relief. Adaptive relief after thermal readiness with countdown.

| Milestone | Status |
|---|---|
| Lean repository, original PSM, nominal pressure and pump startup | Implemented and host verified |
| Optional pressure tare, Quick/Advanced calibration algorithms, adaptive countdown | Implemented and host verified; numeric policy proposals now supplied; physical review pending |
| ESP32 compilation/linking | Prior GitHub fast run 51482262808: all 21 stages passed with nondeployable fixture. New revision not SDK compiled yet. |
| Factory-only migration and build simplification | Implemented: obsolete six-run delivery journal ignored, no mandatory legacy delivery fields, root platform file or repository secret, single target build and optional regressions. |
| Native HTTP first-installation networking and source cleanup | Implemented: no certificate/password-verifier requirement for qualified local HTTP startup; retired synthetic distribution removed; current source automatically hashed. |
| Complete actual platform configuration | Proposed 11-bar physical boundary separated from 10-bar nominal model range; duplicate pump count settings removed from compact template. Manual edge-rate selection removed; existing detector supplies the rate to optional calibration. Physical review and existing approval outstanding. Normal adaptive relief uses offset-corrected temperature; high-pressure guard retains raw discharge limit. Changed normal discharge envelope remains subject to physical review. |
| Build and package actual operational candidate | Reviewed build 51522535244 / 5d0c7be compiled and packaged; next push builds and publishes a development prerelease. |
| Supervised ESP32 integration | Outstanding |
| Matching native Nextion TFT | Deferred; not an ESP32 build dependency |
| Release | ESP32 prereleases automatically publish four images and manifest; TFT is independent and deferred. Hardware qualification remains separate. |

No additional verification frameworks are planned. Keep runtime sensor freshness, watchdog, pressure/thermal and actuator lease protections; do not conflate them with per-user calibration. Use actual build failures and hardware observations to drive corrections. See INSTALL.md for the single platform configuration and routine build commands.
