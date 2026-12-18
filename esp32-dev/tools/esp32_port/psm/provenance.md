# PSM review-only core

This is a small independently implemented host model of the shared modulation recurrence, not a complete vendored upstream library, hardware driver, or production firmware. Original references inspected 2026-12-16:

- Banoz PSM `8a920d6`, `feature/timer`: https://github.com/banoz/PSM.Library/tree/8a920d6
- GaggiMate PSM `main`: https://github.com/gaggimate/PSM.Library (moving branch; exact revision still to be frozen)
- Gaggia build-5-1: `fa92ccacad4749b980c0c201c5eb3f32d8bfc025`, `src/peripherals/pump.cpp` and `src/pindef.h`.

Reference behavior: integer accumulator, initial divider phase of one, decision counter increments on enabled modulation decisions, held decision on intermediate edges. The Banoz timer branch updates output on all accepted edges and clears gate via TIM9; GaggiMate updates output only at decisions and has no equivalent timeout. Both use an internal pull-up in the constructor, unsuitable for GPIO34. GaggiMate uses explicit initialization and unsigned elapsed-time filtering. Neither counter reset is atomic. Both upstream projects declare The Unlicense; verify exact source snapshots and retain notices before integration.

The candidate core adds immediate logical cancellation when demand is zero; it preserves the accumulator. It intentionally has no GPIO, interrupt, synchronization, wall clock, edge filtering, frequency measurement, output authorization, timer backend or stopAfter implementation. It must never directly drive an actuator. The test compares against an independent transcription of the legacy steady-demand recurrence (not execution of upstream library). A core match is necessary but insufficient to establish hardware equivalence. Test source can be built using g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined test_psm.cpp -o test_psm. Run ./test_psm.

Next: freeze exact upstream sources/license; audit callers of stopAfter/phase shift/CPS; design bounded hardware gate timer and atomic accounting using a pinned ESP32 framework; validate on isolated low-voltage fixture. Preserve all original STM32 files and dependencies.
