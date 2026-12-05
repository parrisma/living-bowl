# Pump Settings BLE Round-Trip Test Plan

## Goal and scope

The all-settings direction is the JSON-based
[Living Bowl Settings BLE Contract](./settings-json-contract.md). It
supersedes the pump-only scope below; its security and transport gates still
require validation before implementation.

Create a **test** sketch in `src/main.cpp` that holds dummy Living Bowl pump
settings, changes them once per second, and exchanges them in both directions
with the Android app over BLE. The Arduino is authoritative for the current
test settings. This test proves data flow; it does not operate a pump or
implement the complete production settings protocol.

The current `src` directory contains `ble_test.cpp`, but `main.cpp` is
absent. The default `nano33ble` environment currently selects `main.cpp`;
create it as part of implementation. Keep the existing handshake test and its
`nano33ble-ble-test` environment independently buildable.

## Step 1: Agree the test contract

1. With the Android app owner, choose the pump fields to test, their types,
   units, default values, valid ranges and cross-field rules. Use the existing
   pump field names from [the settings proposal](./ble-proposal.md) where
   applicable; mark all defaults and ranges as **test values**, not safe
   hardware limits.
2. Agree a versioned test service, characteristic UUIDs, encoding and exact
   messages for pulling, writing, change notification and error reporting.
   Label UUIDs and the schema provisional. Retain the existing handshake
   identifiers only if their semantics remain compatible; otherwise use new
   identifiers so the app cannot mistake this test for the handshake test or
   the production protocol.
3. Agree how writes carry the expected revision, how a successful or rejected
   write is reported, and how the app correlates a result with its request.
   A successful GATT write alone must not be presented as an accepted settings
   update.
4. Measure the supported ATT MTU on the board and Android. Choose a bounded
   message representation that can actually be read and written on both; test
   the largest valid message. If it does not fit, agree a framing or transport
   design before implementation. Do not assume MTU 247 or silently change the
   production proposal's transport.
5. Define a per-connection snapshot operation: capture settings and revision
   together, assign a snapshot identifier, and keep that immutable snapshot
   available while the app reads all parts. Specify how the app requests,
   identifies and releases it, its size and lifetime limits, and explicit
   errors for expiry or disconnect. A fresh request replaces the old snapshot;
   the app must discard incomplete or mismatched parts and retry a bounded
   number of times.

**Checkpoint:** a shared contract with example valid and invalid messages is
available to both implementations before app and firmware work begins.

## Step 2: Isolate the test build

1. Create `src/main.cpp` as the test sketch selected by `nano33ble`. Do not
   configure or drive pump, mist or LED-actuator outputs; an onboard connection
   indicator is optional.
2. Reuse the local patched ArduinoBLE 2.1.1 library and established connection
   and encryption behavior from `ble_test.cpp`. Keep raw HCI tracing off by
   default; it can expose pairing material and alter timing.
3. Build both environments independently. Confirm the settings build and the
   existing handshake build each compile only their own sketch.

**Checkpoint:** both builds succeed, and the settings sketch has no actuator
side effects.

## Step 3: Model settings and dummy changes

1. Define a typed pump settings structure in `main.cpp`, initialized to the
   agreed defaults. Keep it in RAM only; do not imply settings survive reboot.
2. Add a revision initialized to a documented value. Increment it only when
   the active settings actually change, whether from the dummy update or the
   app. Define explicit behavior before revision overflow; never silently wrap.
3. Add a clearly named test-only update function that randomly changes at
   least one setting every second, using the agreed test ranges and preserving
   all cross-field invariants. Use a non-blocking `millis()` schedule so BLE
   polling continues. Define repeatable test seeding for validation.
4. Implement one validation and apply path for complete candidate settings,
   shared by dummy updates and app writes. Validate before replacing active
   state; invalid candidates leave settings and revision unchanged.
5. To make app writes observable despite the one-second mutation, agree and
   document a test-only way to pause and resume dummy updates. Report whether
   updates are paused; do not silently stop them on connection.

**Checkpoint:** defaults, one-second changes, validation, revision increments,
pause/resume and the overflow boundary behave as documented without BLE.

## Step 4: Add BLE exchange

1. Advertise the agreed test service and expose protocol/schema information,
   the current settings snapshot, revision/change indication, and a
   write-with-response path and correlated application result as specified in
   Step 1.
2. Require link encryption for settings reads and writes. On an insufficient
   encryption error, the app performs normal pairing and retries. The current
   test library does not persist bond keys or provide authenticated pairing;
   record these limitations rather than claiming production security.
   The local library's read patch does not cover writes: its unencrypted write
   path currently buffers rejected requests and applies them after encryption.
   Patch or replace that path so an insufficient-encryption error ends the
   request without buffering or applying it, including any supported long
   write paths. Verify pairing alone cannot apply the rejected write; the app
   must explicitly retry after encryption.
3. Implement the immutable per-connection snapshot from Step 1, capturing the
   active settings and revision atomically. Dummy changes continue against
   active state without altering a snapshot already being read. Discard the
   snapshot on release, expiry, replacement or disconnect. The app uses the
   snapshot revision as the write's expected revision; a newer active revision
   produces a conflict.
4. When the dummy update changes settings, indicate the new revision so the
   app pulls the latest snapshot. Coalesce pending changes and permit at most
   one unconfirmed indication per connection. The local ArduinoBLE
   `handleInd` currently waits indefinitely for confirmation while connected;
   patch it for bounded, non-blocking handling or choose a tested alternative.
   On confirmation timeout, report the failure and disconnect or otherwise
   terminate the affected connection before sending another indication. Clear
   pending state on disconnect and never treat a timeout as success.
5. On an app write, validate the entire payload, schema, bounds and expected
   revision before atomically applying it. Reject malformed, incomplete,
   unsupported, out-of-range or stale writes with an explicit correlated
   result; keep the active settings and revision unchanged. Accepted no-op
   writes do not advance the revision.
6. Handle concurrent dummy updates and app writes explicitly: a stale expected
   revision is a conflict, not a silent overwrite. On disconnect, discard
   incomplete work; after reconnect, require the app to pull fresh state.
   App-side drafts must not be silently overwritten by incoming changes.
7. Make diagnostic logging part of the implementation, not an optional
   afterthought:
   - Use timestamped serial events for startup, BLE initialization,
     connection/disconnection, encryption state and indication subscription.
   - Log dummy update and pause/resume events, old and new revisions, snapshot
     capture/release/expiry, and indication send, confirmation and timeout.
   - Log each settings request's test request ID, expected/current revision,
     accepted/rejected result and reason, including validation, conflict,
     transport and timeout failures. Never log success before application.
   - Keep logs bounded and non-blocking enough that a disconnected serial
     monitor or slow reader cannot stall BLE polling or one-second updates.
     Do not log raw HCI packets, pairing material, peer addresses or other
     personal data. Keep any more detailed trace explicitly opt-in and private.

**Checkpoint:** an unencrypted read/write is denied, valid encrypted reads and
writes succeed, and rejected writes cannot change active state, including
after later pairing. An unconfirmed indication cannot stall BLE polling or
dummy updates.

## Step 5: Exercise the Android round trip

1. Upload the `nano33ble` test build to the actual Nano 33 BLE and record the
   board, library version, firmware version, port and negotiated MTU.
2. Connect and pair from the app. Discover and verify the exact test service
   and schema. Read the initial snapshot and revision; check every field.
3. With dummy updates running, observe several one-second changes on both
   sides. Confirm the app receives change indications and pulls current
   settings without silently overwriting unsaved edits. Force a dummy change
   between snapshot parts and verify the assembled snapshot and revision
   remain consistent; also test snapshot expiry, replacement and disconnect.
4. Pause dummy updates using the agreed test mechanism. Change settings in the
   app, send a complete valid update against the current revision, wait for
   the matching accepted result, then read back every field and revision.
   Resume dummy updates and verify that changes flow again.
5. Exercise invalid values, malformed and incomplete messages, unsupported
   schema, stale revision, disconnect during a write, reconnect, and a missing
   or delayed indication confirmation. Confirm failures are visible and do
   not produce false success or partially applied settings. For an
   unencrypted write, verify that pairing afterward does not apply the
   rejected request; then explicitly retry and verify the accepted result.
   For a withheld confirmation, verify the documented timeout and connection
   cleanup while dummy updates remain responsive.
6. Leave the encrypted connection active for at least 90 seconds with dummy
   changes enabled; check that it stays responsive. Repeat using nRF Connect
   where applicable and verify an actual indication is acknowledged.
7. Capture serial logs during a successful round trip and at least one
   rejected write and indication timeout. Verify timestamps, request IDs,
   revisions and failure reasons allow the sequence to be reconstructed;
   repeat with the serial monitor disconnected to check responsiveness.

**Checkpoint:** record each check as pass, fail or blocked, including observed
values and timing. A connection alone is not a successful round trip.

## Step 6: Report and decide next steps

- Document the exact test contract, build/upload steps, Android integration
  steps, observed behavior and remaining limitations.
- Treat the one-second random updates as synthetic test behavior, not a real
  pump control strategy. No persistence, production limits, actuator control,
  durable bonding or full-settings transaction is established by this test.
- Before real control, resolve the security, storage, MTU, validation and
  atomic transaction requirements in [the production proposal](./ble-proposal.md).
