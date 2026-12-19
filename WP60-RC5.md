# WP60 RC5 - combined web and Nextion integration checkpoint

**Source candidate, not a completed operational release.** Based on RC4 GitHub run
50414662458-1 (4c9e01843dbb5408f4a9e93db14b2f5ef97f7420), which passed all 71
stages. RC4's actual isolated USB run established HTTP/TLS service performance.
No new physical qualification is claimed. Keep the RC4 board isolated.

## Integrated paths

- A shared catalog remains owned by the service task. Nextion favorite selection,
  explicit whole-degree favorite-profile temperature, and a representable main
  profile can use the same generation-checked profile API as the browser.
- Page 3 reads and writes the seven preserved main profiling fields after reading
  the favorite slot. Projection must be exact: one conventional phase, explicit
  start/end/restriction in tenths, integral transition seconds, supported curve,
  unchanged phase type and enable state. Other native data (including stop rules)
  is retained. Unsupported or stale edits are rejected, not partially applied.
- Page 3 and page 7 request their initial projection on page entry. The UART
  owner keeps one query outstanding; fragmented replies, page/context changes,
  stale generations and invalid values cannot become an edit of a different
  profile. Page 3 refresh is explicitly supported. No automatic flash writes.
- The browser checks catalog generation at five-second intervals while the
  profile library is visible, through the existing single-request scheduler.
  A change refreshes the catalog and preserves an unsaved draft, but blocks
  saving an old-generation draft until reloaded or explicitly copied. The
  existing authenticated, CSRF-checked API and CSP remain in place.
- A callable shadow boot coordinator restores both journals, accepts optional
  locally supplied enrollment, and starts the five existing tasks behind the
  task-creation barrier. Failed storage, enrollment or launch fails closed;
  there is no automatic retry. The restored configuration is used by the
  controller constructor. A successful launch result is task creation evidence,
  not confirmation of every peripheral or listener. The SDK probe has no
  commissioning caller; setup/loop remain empty. No physical output sink.

## Explicit limits and remaining work

| Area | Remaining |
| --- | --- |
| Web | Invoke startup through a qualified local commissioning entry, mount/validate storage, provision station credentials and owner/certificate material, verify real target authentication and live settings/profile paths. |
| Nextion | Full legacy preinfusion/transition/multi-stage recipe conversion and page field mapping; boiler settings other than supported profile temperature; legacy reset/default/save-to-flash, scales and other triggers; physical HMI command/acknowledgment and rendering verification. |
| Recipe compatibility | Arbitrary multi-phase/adaptive, fractional temperature and inherited temperature are not losslessly representable by the existing legacy fields; use the native browser editor. |
| Calibration / adaptive | Retain RC4 shadow implementations; physical measurement and live control are not enabled. |
| Safety | All eight physical qualification stages remain NOT_RUN. Do not connect the machine, adapter, sensors or actuators to this isolated USB bench. |

All sixteen page IDs and nine legacy trigger IDs are decoded. Only trigger 7
(home selection), trigger 1 (restricted page 3 edit / page 7 temperature),
and trigger 6 (page 3 refresh) have supported action routes. The other six IDs
and unsupported contexts of the supported IDs report unavailable. Existing HMI
and TFT assets are unchanged. No claim of full legacy menu parity.

## Verification and use

Focused host regressions, synthetic browser DOM, packaging, and qualification
ledger results are in WP60-RC5-local-results.txt. No pinned ESP32 SDK compile
was performed locally. The existing GitHub workflow is the next compile gate.
The isolated runtime bench is unchanged apart from its version marker; it does
not contain these operational service changes. Do not repeat RC4 HTTP/TLS
bench testing or flash the SDK probe to test these interfaces. Keep the existing
flasher v1.3. This source checkpoint can be committed to esp32-firmware when
ready, preferably with subsequent interface work consolidated before device
qualification. GitHub source and binary gates do not authorize operation.
