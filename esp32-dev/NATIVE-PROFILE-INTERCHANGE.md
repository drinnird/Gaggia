# Native profile interchange v1 (development candidate)

This is an independent, versioned interchange format for the currently implemented native recipe representation, NOT the Gen 3 community format. No network route or physical operation is enabled. Native JSON preview does not modify a library, select a recipe or start brewing. An explicit trusted service-owner insert checks the current library generation, allocates a fresh local identity and validates the recipe again. User-supplied identities and revisions are not accepted. Selection remains an independent operation. Exported data is JSON, not HTML or Nextion command text.

Example:

```json
{"format":"gaggia-native-v1","name":"Classic pressure","stop":[30000,36,-1],"phases":[{"predictive":[true,true,false,false,0,0,0],"target":[-1,9,-1,4,0],"stop":[-1,-1,-1,-1,-1,-1,-1]}]}
```

All four root fields and all three fields of each phase object are required, with arbitrary object key order; duplicates and unknown fields are rejected in this native version. Array positions are fixed. The exported file does not contain identity, revision, favorite slot, calibration, machine settings, authentication data or a start command.

- `stop` (root): time in milliseconds, weight in grams, water volume in mL. Legacy sentinel -1 means disabled; global zero conditions retain existing native semantics.
- `predictive`: pressure mode, preinfusion finished, soak enabled, reduce rising flow (four booleans); preinfusion target, multi-flow-start and transition-flow-start (three existing native estimator metadata fields; preserve the existing native semantics, not inferred Gen 3 fields).
- `target`: start, end, opposite-dimension restriction, curve enum (0 ease-in-out, 1 ease-in, 2 ease-out, 3 linear, 4 instant), transition time in milliseconds. Target units are bar in pressure mode and mL/s in flow mode, restriction uses the opposite units. Legacy automatic-start/restriction/soak sentinel handling is unchanged.
- `stop` (phase): elapsed phase time ms, pressure above/below bar, flow above/below mL/s, weight g, water mL in phase. Legacy zero and -1 semantics are unchanged.

Current development envelope: at most 16 phases (existing native Program capacity), 16 KiB input/output, 96 UTF-8 name bytes, bounded numeric tokens and fixed schema depth. No dynamic memory or I/O in the parser itself; C library number formatting/conversion may use implementation-specific resources. Binary32 recipe values are serialized as round-trippable decimals. The parser checks finite values, overflow, underflow, type, shape, sentinel spelling and recipe validation with caller-supplied limits. It uses C-locale numeric conversion (target locale and actual stack/heap consumption still need verification); it is not an arbitrary-precision decimal parser. No claim that a valid recipe is physically qualified. Host mutation tests are not proof of security. Authentication, upload throttling, service ownership, buffer lifetime, UI escaping and target validation remain required before exposing this externally.

The format does not yet represent per-phase temperature, Gen 3 manual switches, arbitrary Gen 3 curves/volume semantics or recipe metadata beyond the native representation. Those must not be silently discarded on community import. Existing Gen 3 host preflight remains preview-only.

## WP38 update

Native v2 now supports optional profile and phase temperature targets. See `PROFILE-TEMPERATURE.md` for the exact six-key schema, inheritance, binary compatibility, provisional validation bounds and controller semantics. V1 is unchanged. The final paragraph above describes the original v1 format; Gen 3 conversion remains disabled.

## WP49: native v3 preview

Optional adaptive metadata uses `gaggia-native-v3` with the v2 root fields and an eight-element `adaptive` array: `[learning,minSamples,spacingMs,windowMs,minFlow,maxFlow,maxSpread,slewPerSecond]`. Index zero-based; time in ms, flow/spread in mL/s, slew in mL/s per second. See `CALIBRATION-ADAPTIVE-WP49.md` for restrictions. The conventional following phase is the only executable fallback. Unchanged recipes retain byte-compatible v1/v2 and GPL1/GPL2 images; GPL3 stores the optional policy. Do not downgrade an unqualified filesystem containing GPL3. No physical adaptive authority or Gen 3 conversion is enabled.
