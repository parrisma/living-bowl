# Superseded: Full Settings BLE Binary Contract

**Do not implement this draft.** The agreed direction is the JSON-based
[Living Bowl Settings BLE Contract](./settings-json-contract.md). This file
is retained only as historical context.

This is a **proposed test contract**, not an implemented protocol or a
production specification. It exchanges all 44 fields from
[the settings proposal](./ble-proposal.md), using RAM-only dummy values. It
does not control actuators, persist settings or establish durable bonding.
Both projects must agree to this document before implementation.
The linked proposal is in this Arduino project; the Android project's
corresponding document is `ble-settings-pull-push-proposal.md`. A copied
contract must use the appropriate link for that project.

## Review decisions

- The previous counter-proposal did not define chunk layout, retries,
  snapshots, or a complete schema. This draft specifies them below.
- A 20-byte value fits an ordinary ATT write at the default MTU of 23. This is
  a design limit, **not a measured guarantee**: verify on the actual Nano and
  Android before claiming support.
- One-second mutations can make a multi-part pull inconsistent and make writes
  conflict. Frozen snapshots and an explicit test-only pause, available to the
  app as well as over serial, address this. A paused round trip does not prove
  writes can succeed while mutations are running.
- **Implementation prerequisite:** the current local ArduinoBLE library must
  be changed before any settings-write testing:
  reject unencrypted requests without retaining them, and reject prepare/
  execute writes for this service unless their security is separately fixed
  and verified. The existing read-only encryption patch does not fix those
  paths. A failed prerequisite blocks the settings test.
- Use revision notifications as hints, not confirmed indications. The current
  ArduinoBLE indication code can block indefinitely. Read revision on connect
  and periodically thereafter so a missed notification cannot hide a change.
- **Implementation prerequisite:** protect notifications at the library or
  transport layer. ArduinoBLE currently sends a notification on a
  characteristic update whenever its CCCD is enabled, without checking link
  encryption. Updating the readable revision must not send a notification
  over an unencrypted link, even if an unencrypted client enabled its CCCD.

## Encoding and schema

All multibyte integers and IEEE-754 binary32 floats use little-endian byte
order. A complete configuration is **176 bytes**, 44 consecutive four-byte
slots in the exact order below. `bool` is encoded as `u32`, strictly 0 or 1;
`u32` must be integral; `f32` must be finite. Values, ranges and defaults
below are synthetic test values, **not approved hardware limits or real mist
units**. The app must not use them to drive real equipment.

| Slots | Group | Field order, encoding, default and allowed test range |
|---|---|---|
| 0-1 | Automation | `evolutionCycleMs` u32 = 60000 (1000..86400000); `evolutionBlendFactor` f32 = 0.5 (0..1) |
| 2-11 | Pump 1 | Pump fields below |
| 12-21 | Pump 2 | Pump fields below |
| 22-31 | Pump 3 | Pump fields below |
| 32-37 | Mist | `overrideEnabled` bool = 0; `manualLevel` f32 = 0.5 (0..1); `rampMs`, `holdMs`, `fadeMs`, `burstPeriodMs` u32 = 1000, 1000, 1000, 10000 (each 0..86400000) |
| 38-43 | LED | `overrideEnabled` bool = 0; `manualBrightness`, `idleBrightness` u32 = 128, 32 (0..255); `activityWeight`, `mistWeight` f32 = 0.5, 0.5 (0..1); `rampMs` u32 = 1000 (0..86400000) |

Each pump uses this slot order and identical test defaults:

1. `overrideEnabled` bool = 0.
2. `manualFlow`, `minFlow`, `maxFlow` f32 = 0.5, 0.2, 1.0; each 0..10
   L/min, with `minFlow <= maxFlow`.
3. `onDurationMinMs`, `onDurationMaxMs`, `offDurationMinMs`,
   `offDurationMaxMs`, `rampMs` u32 = 1000, 5000, 1000, 5000, 1000;
   each 0..86400000 ms, with each duration minimum <= its maximum.
4. `activePwmFloor` u32 = 32; 0..255.

Reject the whole configuration if any slot is missing, extra, malformed,
non-finite, out of range, or violates these test invariants. Preserve unchanged
f32 bit patterns in the app rather than recomputing untouched fields. The
schema intentionally uses four bytes even for booleans and PWM values to keep
the packet layout simple. Real firmware types and validation remain to be
agreed.

## Provisional GATT service

Use the common UUID suffix `-6C1D-4A37-9C3F-65D6497B1000` and these
provisional prefixes. These identifiers are for this test only.

| Prefix | Characteristic | Properties and value |
|---|---|---|
| `B1E10000` | Service | Living Bowl Settings service |
| `B1E10001` | Protocol Info | Read, encrypted: exactly four bytes `01 00 01 00` = protocol major 1, minor 0, schema 1 as u16 LE |
| `B1E10002` | Control | Write with response, encrypted: 1..20-byte request |
| `B1E10003` | Response | Read, encrypted: exactly 20-byte response to the most recent control request |
| `B1E10004` | Revision | Read and notify, encrypted: current revision as u32 LE |

Advertising name: `LivingBowl`. Put the service UUID in the scan response if
it does not fit alongside the name; verify discovery with the app. Do not
identify a device by name or address alone.

### Discoverable names and descriptions

- Set the GAP device name to `LivingBowl`. Advertise the
  provisional service UUID as space permits, using scan-response data when
  needed. Generic BLE clients identify a custom service by UUID; a
  human-readable service label is not guaranteed by BLE or every client.
- Attach a read-only Characteristic User Description descriptor (`0x2901`)
  containing UTF-8 text to each characteristic:

  | Characteristic | Description |
  |---|---|
  | Protocol Info | `Protocol Info` |
  | Control | `Settings Control` |
  | Response | `Settings Response` |
  | Revision | `Revision u32 LE` |

  These descriptions are non-sensitive, static metadata, not settings or
  credentials. The local ArduinoBLE API supports custom descriptors; verify
  their actual discovery and readability on the board. The app must identify
  characteristics by UUID and properties, not by descriptor text, because
  some generic clients do not display user descriptions.
- Preserve the library-managed Client Characteristic Configuration Descriptor
  (`0x2902`) for Revision notifications; do not add a duplicate. Where
  supported and tested, add a Characteristic Presentation Format descriptor
  (`0x2904`) for Revision identifying an unsigned 32-bit, little-endian,
  unitless value. Do not attach a misleading scalar presentation format to
  the compound binary Control, Response or Protocol Info values.
- The 44 fields are carried inside the binary snapshot, not exposed as 44
  separate characteristics. Their field names, units and slot layout are
  defined in this contract; generic BLE explorers cannot automatically infer
  the complete schema from the short descriptors.

Only one client is supported. Reset its snapshot, transaction, response and
result history on disconnect. Dummy updates resume on disconnect, including
after a pause requested through BLE or serial. The app discards any draft
baseline on reconnect and pulls again. Revision starts at 1 on each boot and
is **not persistent**; do not compare revisions across boots or connections.
On reaching `UINT32_MAX`, reject further changes and log an explicit error
rather than wrapping.

## Control and response framing

The app must serialize requests: write one Control value, wait for the GATT
write callback, read Response, verify its opcode and ID, then send the next
request. A GATT write success means only that the packet was received; the
Response status determines application success. If a response is lost, the
app may repeat the exact request as described below. Do not send another
request concurrently.

For every Control request accepted at the GATT layer, firmware must finish
processing it and publish the complete Response **before** sending the ATT
write response. Therefore a successful Control write callback permits the app
to read the corresponding Response immediately; this ordering must be
verified on hardware, not assumed from the API. If the GATT write fails or
times out, Response may still describe an earlier request and must not be
treated as the result. Operations in this RAM-only test must not defer their
application result until after the write callback.

Source inspection supports this approach: in the local ArduinoBLE library,
`ATTClass::writeReqOrCmd` calls the characteristic's `writeValue` before
sending the ATT write response, and `BLELocalCharacteristic::writeValue`
invokes the `BLEWritten` callback synchronously. A Control callback can
therefore populate the separate, read-only Response characteristic before it
returns. This is not hardware verification; implement and test the ordering,
including error responses and any library security changes, before relying on
it in the app.

Each request begins with `opcode:u8, id:u32`. IDs are nonzero and unique for
the current connection; never reuse an ID within that connection for a new
operation. The same transaction ID is reused for all of that transaction's
operations. A snapshot ID is likewise reused for its chunks and release.

Response is always 20 bytes:

```text
opcode:u8 | id:u32 | status:u8 | offset:u16 | data[12]
```

Unused bytes are zero. `opcode` and `id` echo the request; `offset` is zero
unless specified. Invalid requests too short to contain an ID return ID zero.
Response describes the latest request only and is reset on disconnect. The
app must treat an unexpected opcode/ID, disconnect or response timeout as an
ambiguous outcome, reconnect or re-read state, and never assume success.
For a successful `SNAPSHOT_CHUNK`, also verify the echoed offset equals the
requested offset. For a successful `CHUNK`, verify the returned next offset
matches the expected result for that chunk or an explicitly retried chunk;
reject mismatches instead of assembling or staging further data. On
`INVALID_SETTINGS`, offset has the error meaning below, not the chunk meaning.

Status codes: `0 OK`, `1 BAD_PACKET`, `2 BAD_ID`, `3 BUSY`,
`4 CONFLICT`, `5 INVALID_SETTINGS`, `6 INCOMPLETE`, `7 EXPIRED`,
`8 BAD_OFFSET`, `9 INTERNAL_ERROR`, `10 REVISION_EXHAUSTED`.
For `INVALID_SETTINGS`, `offset` contains the first invalid slot index
(0..43); `0xFFFF` means a non-field-specific error. The serial log records a
bounded reason without exposing pairing material.

### Pull commands

| Opcode | Request after opcode and ID | Response |
|---|---|---|
| `0x01 SNAPSHOT_BEGIN` | none | Capture active revision and all 176 bytes atomically. `data[0..3]` is revision; `data[4..5]` is length = 176. |
| `0x02 SNAPSHOT_CHUNK` | `offset:u16` | `offset` echoes request; `data` contains 12 bytes at that offset from the frozen snapshot. |
| `0x03 SNAPSHOT_RELEASE` | none | Discard the matching snapshot. |

The app reads offsets 0, 12, ..., 168; the final response carries eight
bytes and four zero padding bytes. Only one snapshot is retained per
connection. It expires after 30 seconds from begin, regardless of reads.
A new begin with a new ID replaces the old snapshot; repeating begin with
the same ID returns the existing snapshot metadata without recapturing.
Repeating a successful release for the most recently released snapshot ID
returns `OK` without affecting another snapshot. Expired or unknown IDs fail
explicitly. Data from different snapshot IDs must never be combined.

### Test mutation control

| Opcode | Request after opcode and ID | Response |
|---|---|---|
| `0x20 SET_MUTATION` | `enabled:u8` (0 or 1) | Set the dummy update state; `data[0]` is the resulting state and `data[1..4]` is the current revision as u32 LE. |
| `0x21 GET_MUTATION` | none | Return the current state and revision in the same format. |

These are encrypted, test-only controls; they do not represent real pump
settings. `SET_MUTATION` completes synchronously. An invalid state is
`BAD_PACKET`; repeating an identical set is a no-op. Pausing does not alter
settings or revision and does not apply or discard a snapshot or transaction.
Resuming schedules the next dummy mutation one second later, without
replaying missed ticks. The app reads the returned state and revision, and
must request a new snapshot after pausing before using a write baseline. An
operator can still use serial `p` and `r`; either interface changes the same
state. The app uses `GET_MUTATION` to check for external changes before a
test. On disconnect updates resume as described above.

### Push commands

| Opcode | Request after opcode and ID | Response |
|---|---|---|
| `0x10 BEGIN` | `baseRevision:u32` | Create one empty 176-byte staged buffer if revision matches. |
| `0x11 CHUNK` | `offset:u16, data:1..13 bytes` | Append bytes at the next expected offset; response offset is the next expected offset. |
| `0x12 COMMIT` | none | Validate the entire buffer, recheck base revision and atomically apply, or reject. `data[0..3]` is the current revision. |
| `0x13 ABORT` | none | Discard staging without changing active settings. |

Chunks must cover offsets 0..175 in order; typical payloads are 13 bytes,
with seven bytes in the last chunk at offset 169. Reject overflow or gaps.
Repeating an already accepted chunk with the same offset and identical bytes
returns the next expected offset without appending again; conflicting
retransmissions fail. Incomplete commits fail without applying anything.

Allow one transaction per connection. It expires after 30 seconds without a
valid transaction request; disconnect also discards it. An expired or
aborted transaction cannot later commit. Repeating `BEGIN` with the active
transaction ID and the same base revision returns `OK` without clearing
staged bytes; a different base revision returns `BAD_PACKET`. Repeating a
successful `ABORT` for the most recently aborted ID returns `OK` without
affecting another transaction. Each valid transaction request refreshes the
timeout. On commit, compare the base revision again: a dummy change during
staging causes `CONFLICT`. A valid changed configuration advances revision
once; a valid no-op returns `OK` without incrementing. Retain the last
terminal commit result and transaction ID until disconnect, so a repeated
commit returns that result without applying twice. Do not reuse the ID.
If the connection drops before the app learns the result, it must reconnect
and pull; it must not blindly replay a commit.

## Mutation, notifications and debugging

- Mutate at least one valid setting per second using non-blocking scheduling.
  Choose a different valid candidate and advance revision only on change.
  Use a repeatable seed for automated tests.
- Serial commands `p` and `r` pause and resume dummy updates. The app test
  can also pause or resume with `SET_MUTATION`. Report state changes in serial
  logs. Updates resume on disconnect.
- For a repeatable app-only push, pause via `SET_MUTATION`, acquire a fresh
  snapshot, send and commit the complete configuration, read it back, then
  resume. The app must display that dummy updates are paused; it must not
  silently present a paused test as normal live operation. If another actor
  resumes or changes settings, a revision conflict remains possible.
- After a change, update Revision and notify an encrypted subscribed client.
  Coalesce hints if needed. The app subscribes and also reads Revision on
  connection, after foreground resume and at least every five seconds while
  connected. A newer revision triggers a fresh snapshot unless the user has
  edits, in which case show a conflict. The library or transport must check
  encryption per connection before sending each notification; merely checking
  it at subscription time is insufficient. Verify the guard when the CCCD is
  enabled before pairing, during encryption changes, and after reconnect.
  Confirm Revision remains readable with the latest value after encryption
  even when an earlier unencrypted notification was suppressed.
- Track the highest revision observed through snapshots, Revision reads and
  notifications within the current connection. Since this test never wraps,
  ignore duplicate or older notifications, including notifications delayed
  until after a newer snapshot. Reset this tracking on disconnect; never
  compare revisions across connections or boots.
- After assembling a snapshot, read Revision again. If the highest observed
  revision is greater than the snapshot revision, the snapshot is coherent
  but stale: display it as stale and do not use it as a current write baseline.
  A Revision read lower than the highest observed revision may have been
  overtaken by a notification while in flight. Treat the read as stale, keep
  the higher revision and, if confirmation is needed, issue another serialized
  Revision read. Retry confirmation at most twice; if reads still lag, report
  an unresolved state and allow a fresh pull or reconnect rather than looping
  or silently lowering the revision.
  Coalesce pending notifications and start at most one automatic refresh every
  five seconds; never loop immediately until the revision matches. If changes
  keep arriving, show that settings are changing and allow the user to pause
  dummy updates through BLE and request a fresh snapshot. While edits are
  present, retain them and show a conflict instead of silently replacing them.
- Log timestamp, connection and encryption transitions, revision changes,
  snapshot IDs/expiry, request and transaction IDs, results and error reasons.
  Logging must not block BLE or mutation when USB serial is unavailable.
  Do not log addresses, pairing material or raw HCI packets.

## Implementation gates

1. Test the library patch against ordinary and prepare/execute unencrypted
   writes. A rejected request must never be applied after pairing, even when
   the client does not retry. Reject oversized control writes before library
   truncation can turn them into valid-looking packets. These fixes and tests
   are prerequisites, not production follow-ups. Separately test that a
   subscribed but unencrypted client receives no revision notifications when
   the value changes, and that notifications work after encryption.
2. Measure real MTU and verify 20-byte ordinary writes and reads on the Nano
   and Android. If either fails, stop and agree a revised packet size; do not
   silently alter the protocol.
3. Test every schema field and default; validation, snapshot consistency
   during mutation, expiry, duplicate chunks/commit, stale revisions,
   disconnects, notification loss, overflow and serial disconnection. Verify
   Response is ready when each successful Control write callback fires and
   that stale or wrong-offset responses are rejected. Under continuous
   mutation, verify the app reports stale state and limits refresh frequency;
   deliver an older notification after a newer snapshot and verify it is
   ignored without a false conflict or refresh. Deliver a newer notification
   during an older Revision read and verify the app retains the newer value
   and uses bounded serialized confirmation instead of reconnecting
   immediately.
4. On hardware, pair, pull all 44 fields, observe mutations, pause using the
   app over BLE, acquire a fresh snapshot, push and read back every field,
   resume, and stay responsive for at least 90 seconds. Disconnect while
   paused and verify mutations resume. Also attempt a write during active
   mutation and verify a concurrent change yields a visible conflict rather
   than silent overwrite. Record actual results. Repeat with the Android app;
   nRF Connect may assist but is not a substitute for app integration.
5. With updates paused, measure at least 10 complete snapshot pulls and 10
   full successful pushes on the Nano and Android, including control writes,
   response reads and read-back. Record negotiated MTU, operation counts,
   minimum/median/maximum duration, timeouts and failures. Each pull must
   complete before the 30-second snapshot expiry, and each push must complete
   without transaction expiry. Also measure refresh behavior with one-second
   mutations running. Report whether snapshots are current or stale and
   whether the app remains responsive. Compare alternatives only with measured
   results; this design is not asserted to be optimal.
6. With a generic BLE explorer, verify the device name, service and
   characteristic UUIDs, properties, four `0x2901` descriptions and Revision
   CCCD are discoverable. If a Revision `0x2904` descriptor is implemented,
   verify its reported format. Record client limitations rather than assuming
   every explorer renders custom names.

For production, separately resolve authenticated persistent bonding, genuine
field semantics and limits, durable atomic storage, revision persistence,
production UUIDs, iOS compatibility and actuator safety. RAM-only settings,
five-second polling and non-persistent bonding are acceptable only for this
test. The current Android app supports the earlier handshake service, not
this settings service; both sides require implementation and hardware tests.
