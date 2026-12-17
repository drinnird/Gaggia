# WP27 profile service route contract (compile-only)

No HTTP listener, Wi-Fi, credential store, TLS, login, network deployment or actuator authority is installed. The caller is a single trusted service owner. The eventual transport must supply `VerifiedAccess` from authenticated session state, independently checked origin and CSRF token; **never** deserialize these booleans from client input. External requests must be rejected before reaching this layer until those checks exist. The adapter must enforce immutable request buffers, bounded reads, content-length/transfer framing, deadlines, connection and authentication rate limits, TLS or equivalent protected local transport, no permissive CORS, and JSON response content type with no sniffing. Render profile names as text, never HTML. A valid native recipe is still subject to the controller's selection and physical switch rules.

All routes have an exact case-sensitive ASCII path, canonical decimal uint32 segments, no query string or percent encoding, no trailing slash. Generation `g`, profile `id`, recipe `r`, slot `s` (0-4), offset `o`, selection ticket `t`:

| Method | Path | Meaning |
|---|---|---|
| GET | `/api/v1/catalog` | current generation |
| GET | `/api/v1/catalog/g/o` | paginated catalog, favorites |
| POST | `/api/v1/profiles/g` | create native recipe JSON |
| GET | `/api/v1/profiles/g/id/r` | export native JSON |
| PUT | `/api/v1/profiles/g/id/r` | replace with native JSON |
| DELETE | `/api/v1/profiles/g/id/r` | delete exact revision |
| PUT | `/api/v1/favorites/g/s/id` | assign favorite, id=0 clears |
| POST | `/api/v1/select/g/id/r` | enqueue exact recipe revision, not start |
| GET | `/api/v1/selection/t` | pending/applied/busy/invalid receipt |

Body required only for create/replace, exact `application/json` (future transport may normalize supported charset), max 16 KiB. No body for other routes. Every operation requires authenticated read permission; non-GET additionally requires write, same origin and CSRF verification. A configurable shared fixed-window write-attempt budget includes rejected native edits once admitted. It is not per-client, not a login limiter and not a substitute for network request limits. Test values are provisional. No control or telemetry limit is altered by rate limiting. Mutation replies require >=256 bytes before processing; no partial response is valid. Status 202 is queued only, not applied; service owner polls independently of client connections and retains one last receipt until the next accepted selection. The controller checks switches/state when consuming. No guarantee of queue cancellation on disconnect; no remote start, output, calibration, settings, manual-flow or raw command route. The existing trusted mailbox interfaces must not compete for receipt ownership when this API is connected. The compile probe never invokes any route. This is a native API, not Gen3 execution support.
