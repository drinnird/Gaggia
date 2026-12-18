# WP33 read-only web monitoring and build resources

## HTTP routes (existing authenticated TLS service; still compile-only)

All endpoints require the same valid TLS/Host/session and origin checks as native profile reads. A read-only session may use them. GET only, no body. No setting changes, storage writes or actuator commands. No external networking is started by the SDK probe.

- `GET /api/v1/telemetry`: existing schema-1 live machine snapshot, age and freshness. Missing/stale snapshot is `{ "schema":1, "fresh":false }`. Missing or invalid individual fields are null. Logical pump percentage is a command estimate, not a physical waveform. Weight and flow are estimates, not scale measurements.
- `GET /api/v1/shot`: most recent shot summary, including ID, count, first ordinal, missed sample slots, live/completed state and estimated final weight where available. Before the first shot, ID is `"0"` with zero samples. During a temporary service-copy collision, 503 permits a retry.
- `GET /api/v1/shot/<id>/<ordinal>`: at most 16 consecutive retained points. `shot_id`, `first_ordinal`, `next_ordinal` and `available_end` are decimal strings. `available_end` is exclusive. Start at the summary's `first_ordinal`, advance using `next_ordinal`, stop at `available_end`; request a new summary while a shot is running. A valid empty page at the end is allowed. A replaced or overwritten cursor returns 409, requiring a refreshed summary; a missing shot or malformed cursor returns 404. An insufficient response buffer returns 507 and no partial success. A point's unavailable values are null; its `gap_before` flag describes actual missed sampling slots. Manual or unknown phase is null. Use a gap-aware plot. A 30-second trace at the existing 5 Hz nominal sampling rate contains about 150 points in ten pages.

The recorder stays owned by the Core-0 display/recording service. It continues even if UART initialization fails, provided that service task exists. The live reader peeks the existing FreeRTOS snapshot queue. A lock-free-word try-lock protects only a bounded trace copy/record operation between service readers and writer; neither waits on the machine controller. JSON encoding takes place after release. Contention may skip a recording opportunity or cause a retry; the existing timestamp/gap semantics describe skipped samples. No new control deadline or operating restriction. The entire history is not duplicated. Target atomic implementation, actual task scheduling, stack/heap costs and sustained polling still need measurement.

## Compile-probe flash layout

WP32 used 1,098,429 bytes of the 1,310,720-byte app partition (83.8%); actual binary was 1,105,008 bytes. The new probe selects a custom 4 MiB candidate with two 1,835,008-byte slots, 393,216 bytes of filesystem space, and the existing Arduino NVS, OTA data and coredump labels. `spiffs` is the Arduino-compatible partition label/subtype used for LittleFS. This is a partition-layout candidate, NOT a deployment or migration plan. No OTA service, automatic filesystem format, coredump enablement, or actual partition writes are added. Coredump data may be sensitive; review policy before any production use.

| Name | Offset | Size |
|---|---:|---:|
| Reserved boot/table region | 0x0 | 0x9000 |
| nvs | 0x9000 | 0x5000 |
| otadata | 0xe000 | 0x2000 |
| app0 | 0x10000 | 0x1c0000 |
| app1 | 0x1d0000 | 0x1c0000 |
| spiffs (LittleFS) | 0x390000 | 0x60000 |
| coredump | 0x3f0000 | 0x10000 |

This trades filesystem capacity for application space while preserving two equally sized slots for possible future authenticated update design. Actual board flash size, persistent profile/asset capacity and future security/migration plan are not established. A layout change would require deliberate preservation/reprovisioning of data before a later deployment. The existing STM32 production workflow remains untouched.

The mandatory `partition_budget_regressions` host stage validates the independent expected table, malformed and corrupted binary cases, alignment/bounds and build-size parser. The `sdk_partition_budget` target stage checks the generated `partitions.bin` including its MD5, compares actual binary entries to the reviewed CSV and independently reviewed contract, verifies the reported app limit and actual image size, and reports the largest size-bearing ELF symbols. The 20% binary-headroom notice is an engineering advisory only. Static RAM is not available runtime heap: measure actual minimum free heap, largest contiguous block and per-task stack high-water marks under TLS and acquisition workloads in future runtime diagnostics. No app-image or partition-table binary is provided as a deployable release.

Reference: ESP-IDF 4.4 partition guide https://docs.espressif.com/projects/esp-idf/en/v4.4.1/esp32/api-guides/partition-tables.html .
