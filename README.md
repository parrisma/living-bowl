# Living Bowl firmware

PlatformIO firmware for the Arduino Nano 33 BLE.

## Build and upload

Install PlatformIO Core or the PlatformIO IDE extension, then run:

```sh
pio run -e nano33ble
pio run -e nano33ble -t upload
```

PlatformIO detects the upload port automatically. If necessary, specify it
explicitly, for example `pio run -e nano33ble -t upload --upload-port COM4`.

The separate BLE handshake test can be built and uploaded with the
`nano33ble-ble-test` environment instead. See
[the BLE phone app handover](docs/ble-phone-app-handover.md) for its test
details and limitations.

The local `lib/ArduinoBLE` library is a patched copy used by the BLE test; keep
it in the project rather than replacing it with an unmodified library.

## Git

Build outputs and machine-specific PlatformIO editor files are ignored. Review
changes for credentials and other private information before committing; the
ignore rules are not a substitute for that review.
