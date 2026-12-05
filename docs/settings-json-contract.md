# Living Bowl Settings BLE Contract

## Scope and status

This is the proposed app-facing contract for all Living Bowl settings. The
initial implementation must exercise production-shaped discovery, encrypted
access, full settings pull, staged push, validation, conflicts, results and
revision indications against the Android app.

The Arduino is the **authoritative settings server**. The app is a client for
displaying its state and requesting changes; app defaults, saved values and
drafts never override the Arduino. At the BLE level the Android app is the
GATT central/client and the Arduino is the peripheral/server; these roles do
not make the app authoritative.

The initial backend is a **mock**: settings and simulated local changes live
in RAM, and no pump, mist or LED device is controlled. An accepted commit
means the mock applied the complete configuration in memory; it does **not**
mean the settings survive reboot. The app must not present this backend as
real equipment or a durable save. Persistent bonding is required and tested
separately. Actual field limits, production persistence, actuator safety and
authenticated pairing remain release gates, not capabilities proved by the
mock.

The selected transport is the JSON/group/transaction design from
[the settings proposal](./ble-proposal.md). The earlier compact-binary
contract is superseded; it is not an alternative implementation of this
contract. The app project should link to its local
`ble-settings-pull-push-proposal.md` when copying this document.

## Expected flow

1. The sketch starts and initializes the mock backend with all six settings
   groups and revision `1`.
2. A non-blocking timer makes a valid random settings change every second,
   even when no app is connected. Each actual change advances the revision.
   No physical device is controlled.
3. The Arduino starts BLE advertising and accepts an app connection. The app
   explicitly starts bonding when no bond exists, or reconnects using its
   bond; it then discovers the service, verifies Protocol Info and subscribes
   to revision indications.
4. The app pulls the Arduino's six groups and checks the revision before and
   after the pull. It displays the settings only as a consistent snapshot; if
   they change during the read, it retries a bounded number of times or
   reports that settings are changing.
5. While connected, the Arduino indicates the latest revision when settings
   change. Multiple changes may be coalesced into one indication. The app
   uses indications to learn that settings changed and pulls again. The
   Arduino remains the source of truth; an indication carries a revision,
   not the full settings.
6. To configure settings, the app keeps edits locally, begins a transaction
   against its last confirmed revision, writes all six groups and commits.
   The Arduino validates and either applies all settings together or rejects
   the request. The app waits for the matching result and reads back the
   Arduino's accepted values.
7. If a dummy change occurs after the app's pull but before commit, the
   Arduino reports a conflict rather than overwriting newer settings. The app
   preserves the draft and asks the user to reload or resolve it. The mock's
   optional Simulation Control can pause changes for a repeatable round trip;
   the app must visibly indicate the pause.
8. On disconnect, the Arduino discards incomplete transactions and continues
   dummy changes. The app reconnects, re-establishes subscriptions and pulls
   fresh settings rather than trusting its old baseline.

## Transport gate

Each settings group is a complete UTF-8 JSON object, at most 240 encoded
bytes. Writes use GATT Write With Response and require a negotiated ATT MTU
of at least 247. Long reads must work for Protocol Info, settings groups and
Last Error, including at the default MTU. Measure the actual MTU and verify
the largest supported group write and 512-byte Last Error read on the Nano
and Android. Also test values whose byte lengths are exact multiples of
`MTU - 1`: the local ArduinoBLE read-blob handler returns an invalid-offset
error when the next offset equals the value length. Verify that the client
receives the complete value without falsely reporting failure; if not, fix
the library or agree an interoperable client behavior before proceeding.
Never silently accept a truncated value. Record iOS results before production
adoption.

**Stop before implementing the app protocol if the measured transport cannot
meet these requirements.** Do not silently substitute binary framing,
chunking, or long writes; agree a revised contract with the app team first.
On the Nano with the current ArduinoBLE build, the controller reported a
256-byte LE buffer and the library calculated a maximum ATT MTU of 247. The
Nano and nRF Connect both reported a negotiated MTU of 247, including on an
encrypted connection. A test read returned the 512-byte pattern, but its
complete length was not verified. A test write reported success and the
Nano received 240 bytes. After the operator added one hex byte, the client
again reported success and the Nano received 240 bytes; the actual transmitted
length was not captured. The library's truncation path remains a blocker.
An invalid-offset error was also reported during subsequent testing, but its
operation was not established. The exact-boundary read and full transport
gate remain unverified.

## Naming and discovery

- GAP and advertised device name: `LivingBowl`. Advertise the service UUID in
  the scan response if it does not fit alongside the name.
- One custom `Living Bowl Settings` service. The UUIDs below are the proposed
  mock integration identifiers, not final production IDs. The app team should
  review them before implementation; do not reuse the earlier handshake or
  binary-contract UUIDs.
- Add readable Characteristic User Description descriptors (`0x2901`) with
  the names in the table below. Preserve library-managed notification/
  indication CCCDs without adding duplicates. Use a presentation-format
  descriptor for Revision only if supported and verified.
- Generic explorers may display UUIDs without descriptions. The app must
  identify the service and characteristics by UUID and verify Protocol Info,
  not trust name or descriptor text as device identity.

## GATT contract

Protected characteristic access requires an encrypted connection from a
recognized bonded client. This includes Protocol Info, Revision, settings,
Transaction Control, Last Error and Simulation Control. Never send
indications over an unencrypted or unrecognized connection.

All UUIDs use the suffix `-6C1D-4A37-9C3F-65D6497B1000`. The proposed
service prefix is `B1E20000`:

| Prefix | Characteristic and `0x2901` description | Properties | Value |
|---|---|---|---|
| `B1E20001` | Protocol Info | Read | UTF-8 JSON described below |
| `B1E20002` | Config Revision | Read, Indicate | Current revision, `u32` little-endian |
| `B1E20003` | Automation Settings | Read, Write with Response | Complete automation JSON object |
| `B1E20004` | Pump 1 Settings | Read, Write with Response | Complete pump 1 JSON object |
| `B1E20005` | Pump 2 Settings | Read, Write with Response | Complete pump 2 JSON object |
| `B1E20006` | Pump 3 Settings | Read, Write with Response | Complete pump 3 JSON object |
| `B1E20007` | Mist Settings | Read, Write with Response | Complete mist JSON object |
| `B1E20008` | LED Settings | Read, Write with Response | Complete LED JSON object |
| `B1E20009` | Transaction Control | Write with Response | Binary transaction commands below |
| `B1E2000A` | Transaction Result | Indicate | Binary result below |
| `B1E2000B` | Last Error | Read | Bounded UTF-8 JSON error for the latest rejected transaction |
| `B1E2000C` | Simulation Control | Read, Write with Response | Mock-only one-byte simulation state |

Proposed Protocol Info for this mock:

```json
{"protocolMajor":1,"protocolMinor":0,"settingsSchemaVersion":1,"model":"LivingBowl","firmwareVersion":"0.1.0","deviceId":"MOCK-001","backend":"mock","persistence":"volatile","capabilities":{"simulationControl":true}}
```

Protocol and schema versions are JSON integers; model, firmware version,
device ID, backend and persistence are strings. `capabilities` is an object
whose `simulationControl` field is a boolean: `true` means Simulation
Control is present; `false` means it is absent. `deviceId` is a non-secret
mock identifier, not proof of device identity or uniqueness. The app must
recognize `backend: "mock"` and `persistence: "volatile"` and must not
present this as a real controller or a durable save.

For the mock backend only, add an encrypted `Simulation Control`
characteristic with Read and Write With Response. Its one-byte value is `1`
while dummy changes are running and `0` while paused. An app can set either
value, then read it back; reject any other value or length at the ATT boundary
with a GATT error before changing state. This is diagnostic
functionality, not a production settings field or an actuator command.
Report its presence through `capabilities.simulationControl` and omit it from
a real controller. A missing characteristic when the capability is `true` is
an error. Add a `0x2901` description of `Simulation Control`.

## Settings schema

Require exactly these 44 fields, using the names and units in the existing
proposal:

- Automation: `evolutionCycleMs`, `evolutionBlendFactor`.
- Each pump: `overrideEnabled`, `manualFlow`, `minFlow`, `maxFlow`,
  `onDurationMinMs`, `onDurationMaxMs`, `offDurationMinMs`,
  `offDurationMaxMs`, `rampMs`, `activePwmFloor`.
- Mist: `overrideEnabled`, `manualLevel`, `rampMs`, `holdMs`, `fadeMs`,
  `burstPeriodMs`.
- LED: `overrideEnabled`, `manualBrightness`, `idleBrightness`,
  `activityWeight`, `mistWeight`, `rampMs`.

### Proposed mock types and ranges

These are complete proposed **mock** semantics, not hardware limits. Initial
values are approximately midway through their mock ranges; duration minima
and maxima sit on either side of the midpoint. These values are not intended
to be realistic operating settings. Durations are integer milliseconds; flow
is L/min; PWM and brightness are integers in 0..255. The mock mist level is a
normalized number in 0..1; its real scale is unconfirmed.

| Field | JSON type and allowed mock values | Default |
|---|---|---|
| Every `overrideEnabled` | Boolean | `false` |
| `evolutionCycleMs` | Integer 1000..86400000 | `43200500` |
| `evolutionBlendFactor`, `activityWeight`, `mistWeight` | Number 0..1, at most three decimal places | `0.5` |
| Pump `manualFlow`, `minFlow`, `maxFlow` | Number 0..10, at most three decimal places | `5.0`, `4.0`, `6.0` |
| Pump on/off duration minima and maxima, `rampMs` | Integer 0..86400000 | `36000000`, `50400000`, `36000000`, `50400000`, `43200000`, in the schema order above |
| `activePwmFloor` | Integer 0..255 | `128` |
| Mist `manualLevel` | Number 0..1, at most three decimal places | `0.5` |
| Mist `rampMs`, `holdMs`, `fadeMs`, `burstPeriodMs` | Integer 0..86400000 | `43200000`, `43200000`, `43200000`, `43200000` |
| LED `manualBrightness`, `idleBrightness` | Integer 0..255 | `128`, `128` |
| LED `rampMs` | Integer 0..86400000 | `43200000` |

Each pump has the same defaults. Require `minFlow <= maxFlow`,
`onDurationMinMs <= onDurationMaxMs`, and
`offDurationMinMs <= offDurationMaxMs` for each pump. No additional
cross-field rules are asserted for this mock. For bounded decimal fields,
the numerical value must be an exact multiple of 0.001; parse and validate
with a representation that avoids binary floating-point rounding falsely
rejecting values such as `0.2`.

Default JSON objects, with no optional fields:

```json
{"evolutionCycleMs":43200500,"evolutionBlendFactor":0.5}
```

```json
{"overrideEnabled":false,"manualFlow":5.0,"minFlow":4.0,"maxFlow":6.0,"onDurationMinMs":36000000,"onDurationMaxMs":50400000,"offDurationMinMs":36000000,"offDurationMaxMs":50400000,"rampMs":43200000,"activePwmFloor":128}
```

```json
{"overrideEnabled":false,"manualLevel":0.5,"rampMs":43200000,"holdMs":43200000,"fadeMs":43200000,"burstPeriodMs":43200000}
```

```json
{"overrideEnabled":false,"manualBrightness":128,"idleBrightness":128,"activityWeight":0.5,"mistWeight":0.5,"rampMs":43200000}
```

The second object is the default for each of the three pump characteristics;
the third and fourth are Mist and LED respectively. JSON object key order is
not significant. Reject duplicate keys, missing or unknown fields, malformed
or non-UTF-8 input, non-finite values, strings or booleans in numeric fields,
non-integral integer fields, invalid precision, out-of-range values and
invalid combinations. The mock validates a complete staged configuration
before applying any group.

Whitespace and numeric spelling still count toward the 240-byte limit.
Clients should send compact JSON with bounded decimal precision; firmware
returns compact JSON without exponent notation or unnecessary trailing
fractional zeroes. Group field order in firmware output follows the schema
order above, although receivers must not depend on key order. Verify the
encoded size for each proposed maximum configuration. Actual limits, mist
units and actuator interlocks must be agreed before real hardware control.

## Pull and change notifications

1. Connect, establish encrypted bonding, discover the service and verify
   Protocol Info and the mock capability. Subscribe to Config Revision
   indications before reading settings.
2. Read revision, all six groups, then revision again. Accept only if the
   revisions match and every group parses and validates. Before showing the
   result as current, also compare its revision with the highest revision
   observed from reads and indications, including indications received while
   the pull was in flight. If a newer revision has already been observed,
   mark the snapshot stale and queue a fresh pull rather than overwriting
   newer app state. Bound retries, coalesce pending refreshes and report
   changing settings if a current snapshot cannot be obtained.
3. Each accepted configuration change increments revision once. Indicate the
   latest revision to a connected, subscribed app; coalesce multiple pending
   changes when necessary. An accepted no-op does neither. On reconnect and
   app foreground, pull again. Preserve drafts and show a conflict rather
   than silently replacing unsaved edits.
4. Within one connection, ignore delayed indications older than the highest
   observed revision. If a Revision read is overtaken by a newer indication,
   keep the newer value and use bounded serialized confirmation if needed.
5. Revision is RAM-only in the initial mock and starts at `1` on boot.
   Do not compare it across connections or boots; reject changes before
   `u32` rollover rather than silently wrapping. Production requires durable
   revision semantics and a separately verified reset strategy.

The dummy backend changes valid settings once per second using non-blocking
scheduling. It may make a pull or write conflict. For a repeatable app-only
round trip, explicitly pause using Simulation Control, read back its state,
pull a fresh snapshot, push and read back settings, then resume. The app must
show that simulation is paused. Serial `p` and `r` may control the same
state; a concurrent resume or change can still produce a conflict. Resuming
schedules the next change one second later. Updates resume on disconnect.
Also test app-visible conflicts while changes are running.

With mutations running, the app may display the last complete snapshot with
a clear stale/changing indicator while it retries; it must not present mixed
groups as current. It may offer the operator an explicit pause and fresh pull
if repeated reads cannot complete consistently. Do not silently pause dummy
changes. The live-update verification gate below must pass while updates are
running; a successful paused test alone is insufficient.

### Mock timing limits

These are proposed integration-test limits, not verified production
guarantees:

- Allow 60 seconds for an interactive bonding attempt. Report cancellation,
  failure or timeout; do not silently repeat pairing.
- Allow 10 seconds for each serialized GATT operation and 10 seconds after a
  successful Transaction Control write callback for its matching result. A
  timeout is an ambiguous outcome: stop the transaction and follow the
  reconnect/pull recovery flow; do not claim success.
- Listen for Transaction Result before sending a control write. Retain a
  matching result received before its write callback, and handle an expiry
  result immediately. If the callback fails or times out despite a result,
  treat the outcome as ambiguous and reconnect/pull.
- A snapshot pull gets at most three attempts when revisions change. Wait at
  least 250 ms between attempts; after exhaustion show changing/stale state
  and wait at least five seconds before another automatic pull cycle. Do not
  run concurrent pull cycles.
- The Arduino waits at most five seconds for each indication confirmation.
  If confirmation is missing, disconnect and let the app recover by pulling.
  The transaction inactivity timeout remains 30 seconds.

## Staged push

One transaction per connection. Each transaction has a nonzero `u32` ID
that is not reused during that connection. Begin, all subsequent control
operations and their results use that same ID; integers are little-endian.

| Operation | Transaction Control packet |
|---|---|
| Begin | `0x01 + transactionId:u32 + baseRevision:u32` |
| Commit | `0x02 + transactionId:u32` |
| Abort | `0x03 + transactionId:u32` |

1. App reads a consistent snapshot, subscribes to Transaction Result, then
   begins against that snapshot's revision. Wait for the matching accepted
   Begin result before sending group writes.
2. On accepted Begin, write all six complete groups into a staged copy.
   GATT write success means transport acceptance only; it is not commit
   success. Reject group writes outside an active transaction. Active reads
   continue to return active settings, not staged values; the implementation
   must prevent the library's incoming write from replacing the readable
   active value. If a group write fails, stop staging, do not Commit and
   preserve the draft. If the connection and transaction are still active,
   send Abort and wait for its accepted result; if Abort cannot be confirmed,
   disconnect. Pull fresh settings before reconciling the draft or retrying.
   A missing write callback is ambiguous and requires disconnect/pull recovery
   rather than sending Abort on an uncertain GATT operation.
3. Commit validates all six groups and cross-field rules and checks the base
   revision again. On acceptance, atomically replace the complete RAM
   configuration, increment revision only if changed, and send a correlated
   result. On rejection leave active settings and revision unchanged.
   Either outcome ends the matching transaction and discards its staging.
   An accepted Abort also ends the matching transaction and discards staging.
   A command with a different transaction ID must not end the active
   transaction. After a transaction ends, a new one may begin.
4. Transaction Result is
   `transactionId:u32 + operation:u8 + result:u8 + revision:u32`.
   Operations are `0x01` Begin, `0x02` Commit, `0x03` Abort and `0x04`
   timeout. Emit a result for each Begin, Commit and Abort, and for expiry.
   Result values are `0` accepted, `1` validation failure, `2` conflict,
   `3` unsupported schema, `4` busy, `5` timeout, `6` internal error and
   `7` incomplete transaction. The app matches both transaction ID and
   expected operation; a delayed result for a different operation is not
   success. A timeout result for the active transaction is terminal regardless
   of the operation the app is awaiting; stop staging and report the timeout.
   Serialize transaction operations and do not stage groups until Begin
   succeeds. This adds an operation byte to the earlier proposal;
   the app team must agree the revised packet before implementation.
   Last Error is a UTF-8 JSON object with exactly `transactionId` (u32 JSON
   integer), `result` (numeric code above), `invalidFields` (array of
   dot-separated field-path strings), and `truncated` (boolean). Example:

   ```json
   {"transactionId":42,"result":1,"invalidFields":["pump1.minFlow"],"truncated":false}
   ```

   Use group prefixes `automation`, `pump1`, `pump2`, `pump3`, `mist`, and
   `led`. Include only whole field paths that fit within the 512-byte UTF-8
   limit; set `truncated` if any are omitted. Use an empty array when there
   are no field-specific errors. Initially and after disconnect the value is
   `{"transactionId":0,"result":0,"invalidFields":[],"truncated":false}`.
   The app checks the ID before using a rejection's details.
5. Discard staging on disconnect or after 30 seconds without valid
   transaction activity. A repeat Begin for the active ID and same base
   revision returns the same accepted Begin result without clearing staging.
   Retain the latest terminal result for the connection so a repeat Commit
   for that ID returns the same result and never applies twice. After an
   ambiguous timeout or disconnect, the app pulls current state before
   starting another transaction.
6. On accepted commit, the app reads back all groups and revision. If
   read-back has the commit's revision, show the Arduino's returned values as
   confirmed. If it has a newer revision, report that the save was accepted
   but settings changed again; show the current values without claiming they
   are exactly the saved values. A failed or inconsistent read-back leaves
   the current settings unconfirmed. If the mock loses power or reboots, its
   settings are lost; do not claim durable recovery. Production acceptance
   requires an independently verified power-loss-safe backend.

## Required Android app behavior

The app must implement the following client behavior; it must not simulate
connected settings or independently decide what the Arduino has accepted.

1. **Connect:** discover the specified device and service. If no bond exists,
   explicitly initiate Android bonding using `BluetoothDevice.createBond()`,
   handle any pairing prompt and wait for `BOND_BONDED`; do not rely on an
   authorization failure to start pairing. For an existing bond, reconnect
   and establish link encryption. Then discover characteristics, read
   Protocol Info, and reject unsupported protocol/schema versions or
   unexpected backend capabilities. Surface connection, bonding, encryption,
   missing-service and security errors. Verify this sequence on the target
   tablet and board; do not claim bonding is complete merely because the link
   is encrypted.
2. **Synchronize:** subscribe to Config Revision indications, then perform
   the revision/six-groups/revision pull described above. Show values as
   Arduino settings only after a complete consistent pull. Do not silently
   substitute app defaults if a read fails.
3. **Observe:** on a newer revision, pull again if there are no unsaved
   edits. If there are edits, retain the draft and show that the Arduino has
   changed; let the user reload or resolve the conflict. Ignore older
   indications and use bounded retries when settings change during a pull.
4. **Edit:** keep edits local until Save. Validate for useful feedback, but
   treat the Arduino as the final validator. Associate the draft with the
   revision from which it was created.
5. **Save:** serialize GATT operations. Send Begin with a new transaction ID
   and the draft's base revision; wait for its accepted result. Write all six
   groups, then Commit, and wait for the matching Commit result. A successful
   GATT write alone is not a successful save. Treat an expiry result for the
   active transaction as terminal even if another result is pending.
6. **Confirm or recover:** after accepted Commit, pull the Arduino's current
   values and revision and compare that revision with the Commit result as
   described above. If settings changed again, report both the accepted save
   and the newer state. On validation
   rejection, read and correlate Last Error; on conflict, preserve the draft
   and prompt for resolution. On timeout, lost result or disconnect, do not
   claim success or blindly replay; reconnect as needed and pull current
   settings before another transaction.
7. **Reconnect:** discard the old connected baseline and revision, pull
   fresh state and re-establish subscriptions. Any retained draft must be
   clearly marked unconfirmed and reconciled with the new Arduino state.
8. **Mock only:** display that settings are volatile and outputs are
   simulated. Where Simulation Control is present, let the operator pause and
   resume dummy changes explicitly and show the paused state. Never expose
   that characteristic as a real device setting.

The Arduino remains responsible for applying changes atomically, enforcing
security and validation, and reporting the outcome. The app's client-side
checks and user interface do not replace those responsibilities.

For diagnostics, the app logs timestamps, negotiated MTU, GATT operation
type and result/status, transaction ID and phase, and revision transitions.
Log each revision indication receipt and each current snapshot display with
its revision and monotonic timestamp for the live-update test. Do not log full
settings, peer addresses, pairing material or raw HCI packets. Log an
unavailable MTU or missing callback as such rather than assuming success.

## Security and ArduinoBLE prerequisites

- In the handshake test, an unencrypted Protocol Info read returned an
  Android authentication failure and the connection closed; an encrypted
  read subsequently succeeded. This does not verify the protected-write,
  recognized-bond or persistent-bond requirements below.
- Implement persistent bonding on both ends, including the Arduino's
  appropriate key storage/retrieval callbacks. Verify encrypted bonded
  reconnect after both a normal disconnect and a board reboot; revoked or
  invalid bonds must fail visibly. Do not log keys. Secure storage and
  authenticated pairing remain production security gates until assessed.
- Check both encryption and recognized bond identity before granting protected
  access. Encryption by itself is not proof of a bond. Allow normal pairing,
  but deny protected operations until the bond is established and recognized;
  return a standard ATT security error and let the client retry after pairing.
  Verify that an encrypted but unbonded or revoked client cannot read or
  write protected values or receive indications.
- Fix the local library's unencrypted normal-write path: a rejected write
  must not be queued, applied after pairing, or generate a later success.
  Enforce encryption on, or reject, prepare/execute writes; test both paths
  before settings-write testing.
- Reject a settings write longer than 240 bytes at the ATT boundary, before
  ArduinoBLE can truncate it or update the characteristic. Return a GATT
  error and leave staging and active settings unchanged. Test a valid
  240-byte object followed by extra bytes as well as ordinary oversized
  inputs.
- The library's indication send currently waits indefinitely for
  confirmation. Implement bounded handling and explicit failure/connection
  cleanup; do not block dummy updates or BLE indefinitely. Allow at most one
  outstanding indication per connection across both result and revision
  characteristics. Use a bounded queue for transaction results and coalesce
  pending revision updates to the latest revision. Do not silently drop a
  transaction result; if it cannot be queued or confirmed, surface an
  ambiguous outcome and disconnect so the app pulls before retrying.
- Guard notifications and indications against unencrypted delivery even if
  an unencrypted client writes a CCCD. Verify across encryption transitions
  and reconnects.
- Raw HCI logging is off by default. Log timestamped connection, encryption,
  simulation state, transaction ID and phase, group name and encoded length,
  current/base revision, result and bounded rejection reason. Do not log full
  settings, addresses or pairing material; a missing serial monitor must not
  stall the device.
- Add a targeted disconnect event log with its HCI reason code where available,
  without dumping HCI packets or pairing data. If a board reset or USB loss
  prevents observing a reason, report it as unavailable; do not infer which
  end disconnected.

## Verification gates

1. Build the mock settings sketch and existing handshake sketch independently;
   verify no physical actuator pins are configured or driven.
2. Verify MTU, maximum group size, long reads including exact `MTU - 1`
   multiples, discoverable descriptions, explicit initial bonding, encrypted
   access, bonding persistence and the library fixes above.
3. With the Android app, pull and validate all 44 fields, observe dummy
   changes, pause mutations through Simulation Control, write all six groups,
   receive the matching Begin and Commit results and read back every field.
   Resume mutations and verify conflict handling and draft preservation.
   Force a dummy change between accepted Commit and read-back; verify the app
   reports the accepted save and the newer settings separately. Deliver a
   newer revision indication while a pull is in flight; verify the completed
   older snapshot is not shown as current. With
   updates running once per second for 60 seconds, obtain at least ten
   complete, current snapshots spanning at least two revisions. Count every
   revision indication received during those 60 seconds, including ones
   superseded by later indications. For each, measure from its receipt to
   display of a current snapshot with that revision or a newer one. If such a
   snapshot is already displayed when the indication arrives, count zero
   delay. Require at least ten indications and at least 95% resolved within
   five seconds; unresolved indications count as failures. Continue observing
   for five seconds after the test window so its final indications can
   resolve. Record pull durations, retries and observed revisions. This
   measures app-side latency, not radio or Arduino-to-app transmission
   latency. If this gate fails, the current live-pull design is blocked:
   agree a revised snapshot mechanism with the app team before claiming live
   visualization works.
4. Test malformed/oversize JSON, unknown fields, invalid ranges, missing
   groups, stale revisions, duplicate commit, no-op, transaction expiry,
   abort, disconnect during staging, lost or delayed indication
   confirmation, delayed results for the wrong operation, app-only pause/
   resume, oversize writes before truncation, and reconnect. Exercise
   a result arriving before its control-write callback, and a failed group
   write followed by both confirmed and unconfirmed Abort. Verify the draft
   survives and Commit is not sent after the failed write. Exercise
   a new transaction after an accepted Commit, rejected Commit and accepted
   Abort; verify a command with the wrong ID does not end active staging.
   Exercise
   simultaneous revision changes and transaction results with a withheld
   indication confirmation; verify bounded queues and explicit recovery. An
   expiry result received while another operation is pending must terminate
   that transaction rather than being ignored. Verify coalesced revision
   indications eventually report the latest revision and a pull after
   reconnect still finds current settings.
   No failure may appear as an accepted save or partially change active
   settings.
5. Leave the encrypted connection active for at least 90 seconds; measure
   pull/push times and record results. Repeat with the serial monitor absent.
   Explicitly verify that a board reboot loses mock settings but retains the
   bond; neither result proves production persistence or actuator safety.

The app's current handshake service does not implement this settings
contract. Both projects need implementation and hardware verification.
