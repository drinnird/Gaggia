# RC10 Fix4: SDK static DRAM overflow

## Observed failure
GitHub run 50669067139 attempt 1: 63 passed, 2 failed, 6 skipped out of 71 stages. The prior TLS compiler error is absent. Xtensa ld reports `.dram0.bss` will not fit and `dram0_0_seg` overflowed by 62704 bytes for esp32-wroom-sdk-probe. The extra startup compositions were not reached. The provided diagnostics do not contain a linker map.

## Changes
- Delivery capture: allocate the 512-window workspace only at capture admission. Allocation failure does not admit a capture. No allocation in observation. Cancel/interruption releases the workspace; complete evidence is retained until explicit cancellation or a replacement capture.
- Online catalog and worker reply: allocate on demand, move ownership on successful catalog receipt, and retain the in-flight reply until the worker acknowledges completion. Recipe download allocates exactly the declared bounded size instead of a permanent 16 KiB buffer. TLS verification, hash validation and deadlines remain.
- Shot trace: allocate the existing 768-entry workspace once before operational task launch; do not reserve it in the inert SDK probe or acquisition-only startup. Failed admission does not start the controller. No allocation in the live trace update path.
- Wi-Fi: boot-only enrollment staging buffers allocated on demand, wiped and released after transfer to the existing service. Storage record formats unchanged.
- Failed target link: preserve a compressed linker map in diagnostics when the toolchain produces one.
- New host allocation and ownership regression is attached to the existing settings verification gate.
- ProfileJournal.h was deliberately restored to its exact Fix3 bytes to preserve the frozen USB candidate pin. No journal workspace optimization is included in this package.

## Memory and verification boundaries
The host ABI reports capture window storage 24,576 bytes, trace 24,736 bytes, online reply 10,472 bytes, catalog 9,224 bytes. Those formerly resident buffers plus the 16,384-byte download buffer alone total 85,392 bytes (host ABI estimate, not Xtensa section measurement). Boot staging changes are additional. Dynamic allocation is not equivalent to eliminating peak RAM requirements: the commissioned runtime still needs the trace, online working memory, Wi-Fi/TLS, task stacks and sufficient contiguous heap. No PSRAM assumption, partition change, reduced buffer capacity or SDK upgrade. Actual link placement, flash/RAM reports and on-device heap/stack margins must be verified. Allocation failures are handled for new workspaces, not claimed to cover every existing SDK allocation.

Focused final host tests passed: memory workspace fault injection, capture and functional closure under ASan/UBSan, 11 online transport cases, 7 compile-orchestration cases, station/profile/task syntax against host fixtures (task type shim). Full settings/delivery scripts were not completed locally due to execution limits. No target compiler here; this is not a verified linked image. Existing 71 mandatory stages remain byte-identical and the isolated RC10 web candidate matches the 91-file v1.8 flasher source pin. Frozen legacy bench dependency checks passed. No paid CI run was initiated.

Upload this cumulative source to esp32-firmware, commit, and run Gaggia ESP32 Verify and Release against that commit. If linking still fails, supply the new diagnostics artifact, including the compressed failed map when present. The actual commissioned machine target remains compile-only, and physical calibration and reviewed operating configuration remain required. The flasher continues to support only the approved isolated candidate.
