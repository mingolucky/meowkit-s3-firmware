# Changelog

## [1.0.7] - 2026-12-15

### Improvements

- Improve Air Mouse Bluetooth reconnection and calibration reliability.
- Improve infrared signal learning and native protocol transmission.
- Preserve complete AC remote control state data.
- Improve infrared transmission with hardware PWM carrier modulation.
- Add support for saving working universal remote signals.
- Add learned Power Toggle functionality.
- Improve infrared signal storage and error handling.

### Contributors

- Thanks to @fatoh2 for the Air Mouse fixes (#49)
  and Infrared improvements contributed in #50.

## [1.0.6] - 2026-12-10

- Automatically retry mounting SD cards inserted after startup, refresh the file browser when card availability changes, and detect removal with a physical sector read. Keep manual safe-eject and USB-sharing ownership intact.
- Restore App 07 and its icon in the application menu, and include its sources in the release archive.
- Regenerate embedded GIF, system sound, and Audio Meter artwork references for the current build directory.
- Update the firmware version shown by the device to v1.0.6.

## [1.0.5] - 2026-12-09

- Keep the USB download port available while the browser waits for permission during a BOOT-free update.
- Add five Audio Meter views: analog VU, waveform, spectrum, stereo vector, and particles. Press A or B to switch views and hold B to exit.
- Add Lyrebird, an offline synthesizer with songs from 2,423 bird species and solo and chorus playback. See the [credits and license](src/app/app_11/THIRD_PARTY.md).
- Add SD card mounting and ejection in System settings and coordinate local file access with USB storage sharing.
- Sync infrared and NFC saves before renaming their temporary files. Report full-card errors and keep recovery files when a rename fails.
- Simplify the Infrared remote lists and indicate learning, scanning, and transmission with a magenta LED pulse.

## [1.0.4] - 2026-11-04

- Rework Infrared learning, saved remotes, and universal-library scanning with decoded and RAW signals.
- Use a consistent, faster white LED strobe during infrared learning and universal scanning.
- Fix Infrared resets when returning from learning or exiting with B.
- Return to the app menu when an app requests its own exit.
- Add the NFC application with ST25R3916 and RFAL integration.
- Improve BadUSB USB/BLE transport reliability and keyboard handling.
- Improve native USB download-mode entry and bound USB CDC/HID callbacks.
- Consolidate build scripts and SD-card resources while retaining bundled library dependencies.

## [1.0.3] - 2026-10-22

- Improve Dino sound playback and audio resource handling.
- Refine VU meter rendering and Retro TV stream handling.
- Improve HID script parsing and input cleanup.
- Refine BLE task handling, settings display, and SD file list layout.
- Consolidate embedded system assets under src/system/assets.
