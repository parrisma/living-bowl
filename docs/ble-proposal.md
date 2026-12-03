# BLE Settings Pull/Push Proposal

## Purpose

Define a BLE contract for the mobile app and Arduino controller to exchange the
controller's complete configuration:

- **Pull:** the app reads the settings currently active on the Arduino.
- **Push:** the app submits a complete edited configuration for validation and
  atomic application by the Arduino.

The current app has generic BLE discovery and connection management, but does
not yet exchange settings. Pump, mist, and LED controls remain simulated until
this protocol is agreed and implemented in controller firmware.

## Source of truth and scope

When connected, the Arduino is authoritative. The app must pull the current
configuration before presenting connected values; it must not treat mock
defaults or a previous device's settings as the controller state.

This proposal covers the 44 editable fields in
[`DeviceControlConfig`](../src/features/device-control/device-control.ts):

| Group | Fields |
|---|---|
| Automation | `evolutionCycleMs`, `evolutionBlendFactor` |
| Each of Pumps 1–3 | `overrideEnabled`, `manualFlow`, `minFlow`, `maxFlow`, `onDurationMinMs`, `onDurationMaxMs`, `offDurationMinMs`, `offDurationMaxMs`, `rampMs`, `activePwmFloor` |
| Mist | `overrideEnabled`, `manualLevel`, `rampMs`, `holdMs`, `fadeMs`, `burstPeriodMs` |
| LED | `overrideEnabled`, `manualBrightness`, `idleBrightness`, `activityWeight`, `mistWeight`, `rampMs` |

Use the existing field names and units: flow in L/min, durations in
milliseconds, PWM and brightness in 0–255 units, levels in the current
controller scale, and blend/weight values in 0–1 fractions. These are schema
units, not confirmation that the current mock bounds are safe hardware limits.
The firmware owner must provide the supported ranges and invariants before
controls are enabled.

Runtime telemetry (measured flow, PWM output, pump phase, mist state, and LED
output) is **not** configuration. Add its pull/notification contract
separately after the controller's actual sensors and units are known.

## Proposed GATT contract

Create one custom 128-bit `Living Bowl Control` service. Allocate and freeze
the service and characteristic UUIDs before firmware implementation; UUIDs
are intentionally not invented in this proposal.

| Characteristic | Properties | Purpose |
|---|---|---|
| Protocol Info | Read | Protocol major/minor, settings schema version, controller model and firmware version |
| Config Revision | Read, Indicate | Unsigned 32-bit revision, incremented after each committed settings change |
| Automation Settings | Read, Write with Response | The two automation fields |
| Pump 1 Settings | Read, Write with Response | The complete Pump 1 group |
| Pump 2 Settings | Read, Write with Response | The complete Pump 2 group |
| Pump 3 Settings | Read, Write with Response | The complete Pump 3 group |
| Mist Settings | Read, Write with Response | The complete mist group |
| LED Settings | Read, Write with Response | The complete LED group |
| Transaction Control | Write with Response | Begin, commit, or abort a staged full-config update |
| Transaction Result | Indicate | Transaction ID, result code, and resulting revision |
| Last Error | Read | Transaction ID, rejection code, and bounded invalid field paths for the latest failed transaction |

Each settings characteristic carries one UTF-8 JSON object with exactly its
group's fields. Keep each encoded group at or below 240 bytes. The full
configuration is intentionally split across groups rather than sent as one
large characteristic value. Config Revision is an indication so infrequent
configuration changes are confirmed by the connected app.

V1 requires a negotiated ATT MTU of at least 247 for settings writes. This
allows a 240-byte value plus the ATT write overhead without a second framing
protocol. If the selected Arduino board cannot negotiate this MTU with both
mobile platforms, stop and revise the transport before implementation; do not
silently add a long-write or chunking fallback to V1. Verify the negotiated
MTU and largest group write on the actual board, Android, and iOS.

### Transaction control

Settings writes are staged and never applied individually. Allow one
in-flight transaction per connection. The Arduino keeps a staged copy separate
from active settings, discards it on disconnect, and expires it after 30
seconds without valid transaction activity. Use these little-endian control
packets:

| Opcode | Packet | Meaning |
|---|---|---|
| `0x01` | opcode + `transactionId:u32` + `baseRevision:u32` | Begin a transaction against the revision the app pulled |
| `0x02` | opcode + `transactionId:u32` | Validate and atomically commit all six groups |
| `0x03` | opcode + `transactionId:u32` | Discard the staged transaction |

Generate a nonzero `transactionId:u32` for each transaction; it is unique for
the current connection. The Transaction Result indication carries
`transactionId:u32`, `result:u8`, and `revision:u32`. Define stable result
codes for `ACCEPTED`, `VALIDATION`, `CONFLICT`, `UNSUPPORTED_SCHEMA`, `BUSY`,
`TIMEOUT`, and `INTERNAL_ERROR`. On failure, the app reads Last Error and
verifies its transaction ID matches before showing the field paths. Cap Last
Error at 512 bytes and include a `truncated` flag if not all invalid fields
fit. Retrying a commit with the same transaction ID on the same connection
must not apply the same update twice. After disconnect or an ambiguous
timeout, pull current settings before starting a new transaction; never
blindly replay a previous transaction.

## Pull and push flows

### Pull current settings

1. Connect and discover the custom service. Read Protocol Info and reject
   unsupported major protocol or settings schema versions.
2. Subscribe to Config Revision indications before reading the snapshot.
3. Read the revision, all six settings groups, then the revision again.
4. Accept the snapshot only if both revisions match and every group parses and
   validates. If the revision changed during the read, retry the pull; after
   repeated changes, report that the controller is busy.
5. Use the resulting controller snapshot as the connected baseline. If the
   controller reports a newer revision while the app has no draft edits,
   pull again. If there are draft edits, show a conflict and let the user
   reload or discard them rather than silently overwriting either side. Pull
   again on reconnect and when the app returns to the foreground.

### Push edited settings

1. Keep slider and detail edits local. Do not write to BLE for every slider
   movement.
2. On Save, validate the complete draft in the app, begin a transaction using
   the pulled `baseRevision`, then write all six complete groups.
3. Commit. The Arduino validates types, firmware-supported ranges, and
   cross-field rules; writes the complete configuration and revision to the
   inactive storage slot; verifies it; then atomically switches the active
   slot and runtime configuration. If validation or persistence fails, reject
   the entire transaction and leave the active configuration and revision
   unchanged.
4. Wait for the matching Transaction Result. On acceptance, pull the
   controller's committed values and use those as the new baseline; firmware
   may normalize values. The Arduino sends `ACCEPTED` only after the durable
   commit. On rejection or timeout, keep the last confirmed state and show the
   error. After an ambiguous timeout, pull before retrying.
5. V1 persists all settings. Write non-volatile storage once per changed
   configuration, not once per staged group. An accepted no-op update leaves
   the revision unchanged and does not rewrite storage.

## Validation and safety

- The Arduino is the final authority for validation and actuator safety. App
  validation is for clear, immediate feedback and is not a safety boundary.
- Agree real firmware bounds and relationships (including min/max flow and
  duration pairs) before replacing the mock. The mock bounds in
  `device-control.ts` are explicitly provisional.
- Require every field in the selected schema and reject missing, malformed,
  non-finite, out-of-range, or unknown fields. Adding or removing a field
  requires a new settings schema version. Return field paths through Last
  Error, correlated by transaction ID.
- Persist Config Revision with the settings across reboot. Increment it only
  when the accepted configuration changes; a factory reset also advances it.
  The app always pulls after reconnect or foreground resume, so a missed
  indication cannot authorize a stale push.
- Keep override state and manual targets as configuration. The Arduino remains
  responsible for output limits, interlocks, and safe behavior after reboot,
  disconnect, or invalid stored configuration.
- Do not expose arbitrary commands, firmware updates, or device-control writes
  on unrelated BLE devices. The generic scanner may discover them, but the app
  must verify this service and Protocol Info before offering settings.

## Security and privacy

- Require encrypted, bonded access for settings reads and writes. Prefer
  authenticated LE Secure Connections pairing (for example, a verified
  passkey); if the selected Arduino hardware cannot provide authenticated
  pairing, document and explicitly accept the impersonation risk before
  release.
- Do not trust an advertised device name or BLE address as identity. Show the
  controller model and a stable, non-secret device identifier after reading
  Protocol Info.
- Advertise only the service needed for discovery. Do not broadcast settings
  or add background BLE modes.
- Store no pairing secret or controller credential in app preferences or
  source code. Use platform-managed bonding and handle revoked pairing as a
  visible connection failure.

## Decisions required before implementation

1. Confirm the Arduino board and BLE stack can negotiate ATT MTU 247 with both
   mobile platforms. If not, revise the V1 transport before implementation.
2. Confirm real units, ranges, and inter-field rules. V1 proposes that all
   accepted settings persist through power loss using atomic storage.
3. Approve the schema and assign the final service/characteristic UUIDs.
4. Choose the supported pairing method and verify the board can enforce the
   required read/write security.
5. Confirm that local Arduino configuration changes advance the durable
   revision and emit a Config Revision indication.
6. Define runtime telemetry separately if the connected dashboard should show
   measured pump, mist, or LED values.

## Acceptance criteria

- A pull returns all 44 editable settings from the controller with one
  consistent revision.
- A push round-trips every field, applies atomically, and returns the
  controller's accepted values and new revision.
- Invalid values, revision conflicts, unsupported schemas, disconnects, and
  timeouts never appear as a successful save.
- Local Arduino changes are detected without silently replacing app drafts;
  reconnect and foreground resume always pull a fresh snapshot.
- Integration tests on the selected Arduino board verify MTU 247, pairing
  enforcement, disconnect/timeout cleanup, duplicate commit handling,
  power-loss recovery, and reconnect/pull.
- Until these criteria pass on hardware, the dashboard continues to label and
  use its simulated controls; BLE connection alone does not enable them.
