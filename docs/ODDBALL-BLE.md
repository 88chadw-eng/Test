# Oddball BLE-MIDI integration notes

This document records what is confirmed from the physical FM-1/Hortator and FM1Studio experiments. Do not treat proposed gesture assignments as verified mappings.

## Device and transport

- The Oddball pairs and connects directly to the FM-1 over Bluetooth MIDI.
- The FM-1 Bluetooth device list displays it as `ODD`.
- Hortator produces sound from the Oddball over this connection.
- The working MIDI channel observed in Hortator is channel 1.
- The FM-1 app build enables Bluetooth central mode (`ble = true`, `ble_stack = "own"`, `ble_central = true`, `ble_pairing = true`) and the device menu (`APP_BTDEV`).
- The app receives platform MIDI packets through `plat_midi_in()`; the platform identifies the input port. BLE device input is `PORT_BLE`.

## Confirmed MIDI observations

- Note 0 on channel 1 is the confirmed tap trigger used in the Hortator NOTE routing experiment.
- Notes 1 and 2 were also observed as note events, but their physical gesture meanings should not be assumed without checking the original monitor experiment.
- Six continuous controller streams, CC0 through CC5, were observed in FM1Studio.
- Example values recorded in the monitor: CC3 = 125, CC4 = 60, CC5 = 78.
- The six monitor bars responded differently to movement. The observations included shake, twist, throw, forward/back tilt, sideways rotation and vertical orientation.
- The exact CC-number-to-gesture mapping is not yet confirmed. Do not assign CC0–CC5 to named gestures by guesswork.

## MIDI Learn limitation

Hortator MIDI Learn latches onto the first usable CC and is not suitable for assigning the separate Oddball streams. EASEL-1 should parse the incoming status, channel, controller number and value directly.

## H1/LISSA implementation status

- `app/app.c` currently drains `plat_midi_in()` and forwards messages to `h1_midi()`.
- `core/ui.c` currently treats standard note messages as ordinary MIDI notes. CC1 is the mod wheel; CC20–23 operate the four instrument knobs. CC0 and CC2–CC5 are not currently assigned to LISSA.
- LISSA's four existing controls are RATIO, CROSS, FOLD and LPG.
- The next implementation step is a BLE-only Oddball diagnostic/dispatch path that preserves ordinary USB/TRS MIDI behaviour, verifies note 0 and all six CC streams on channel 1, and exposes raw values before any gesture-to-parameter mapping is committed.
- Once the CC mapping is verified, map four selected streams to LISSA's four parameters and make note 0 trigger the agreed tap action without double-stepping the sequencer.

## Design constraints

- Do not rely on MIDI Learn.
- Do not infer gesture mappings from CC numbers.
- Keep the original H1 animations on the `h1-lissa` development branch.
- The Oddball is intended to become the primary expressive controller, not an optional accessory.
