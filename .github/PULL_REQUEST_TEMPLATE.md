## Summary

<!-- What device, emulator backend, or test workflow does this change improve? -->

## Validation

- [ ] `cmake --build build -j2`
- [ ] `python3 -m py_compile tools/sensecap_simctl.py`
- [ ] `bin/sensecap-simctl start/status/stop`
- [ ] Firmware/QEMU validation, if applicable

## CLA

- [ ] I have signed the project CLA, or the CLA Assistant check confirms this.

## Safety

- [ ] No secrets, device backups, tokens, Wi-Fi credentials, or private customer
      data are included.
- [ ] Third-party assets and license terms are documented.
