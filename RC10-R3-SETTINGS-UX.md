# RC10 R3 Machine settings redesign

Cumulative source based on RC10 R3 Profile Studio. Brewing, Display, Graphs and Advanced categories; original Black Pill factory defaults in an expandable reference-only section on device. Controller and storage authority unchanged. The offline fixture provides simulated thermal and startup preference responses; no physical device connection. Existing browser request queue now permits a narrowly scoped read-only continuation for brewing catalog and preference receipt reads, preserving serialization and lock until the continuation finishes.

Passed: focused offline Chromium categories, startup profile, thermal and brew defaults, display write, graph reset, reference disclosure, mobile width, no external network or page errors; machine settings and dashboard Node unit suites; shared display DOM regression; generated asset integrity and refreshed locked source check. Stop-preference DOM regression timed out; complete offline suite, native HTTPS and target compilation not run. No hardware qualification or GitHub run.

Candidate source pin: 38683fe3d537609fbb09442cb66db43b351c069d3e2994454ebfd0200d40c17b
Flasher source compatibility review remains required.
