# Contributing

Thank you for helping build a device-level firmware simulation and regression
platform.

## Before opening a pull request

1. Read `CLA.md`.
2. Sign the CLA when the GitHub CLA Assistant check asks you to do so.
3. Do not submit firmware secrets, Wi-Fi credentials, device backups, API
   tokens, or private customer data.
4. Keep board-specific behavior behind an adapter. Do not turn the core
   simulator into a SenseCAP-only implementation.
5. Add or update a scenario, test command, or validation note for behavior
   changes.

## Local validation

```sh
cmake -S . -B build -G Ninja
cmake --build build -j2
python3 -m py_compile tools/sensecap_simctl.py
bin/sensecap-simctl start
bin/sensecap-simctl status
bin/sensecap-simctl stop
```

For ESP32-S3 firmware work, install the ESP-IDF QEMU dependency and use:

```sh
bin/sensecap-simctl firmware load path/to/merged-binary.bin
bin/sensecap-simctl firmware refresh path/to/merged-binary.bin
bin/sensecap-simctl firmware stop
```

## Licensing

The project is available under `LICENSE-AGPLv3` unless a separate commercial
license has been signed. Contributions must be covered by `CLA.md` so the
copyright holder can continue offering both licenses.

## Pull requests

Explain:

- which device adapter or emulator backend changed;
- how to reproduce the behavior;
- which local and firmware tests passed;
- whether a physical device is still required.
