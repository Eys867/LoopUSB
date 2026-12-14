# USB Looper MK II — DeathCore Edition (Android, Oboe, USB OTG)

Low-latency guitar looper prototype for Android. Built for the Enya Nova Go Sonic use case: USB-C OTG audio in from the guitar, loop/overdub in the app, audio out back to a USB device.

## Version 2 additions
- Input gain and output volume sliders (0–200%), applied in the native audio callback.
- Settings are persisted between launches.
- Bluetooth/HID footswitch support: arm `BT PEDAL` and use a paired media/HID button as TAP.
- DeathCore UI: black/red metal theme, angular panels, monospace telemetry.
- `versionCode = 2`, `versionName = 0.2.0`.

## What it does
- Native audio engine in C++ using Google Oboe (low latency, full duplex).
- Loop states: Empty -> Recording (first loop sets length) -> Playing -> Overdubbing -> Playing.
- One-button REC/PLAY/OVERDUB flow (Ditto-style).
- STOP, UNDO/REDO (last overdub layer), CLEAR.
- USB device selection for input and output (auto-prefers USB).
- Small edge fades on loop boundaries to reduce clicks.
- Soft clipping on mix to avoid harsh digital clipping when overdubbing.

## Important limitations (MVP)
- No metronome / quantization yet.
- No MIDI control yet.
- No persistent save/export of loops.
- Undo is single-level (last overdub).
- Real round-trip latency depends on the phone and USB audio path. For best results use USB input AND USB output to the same USB audio device (the guitar) at 48 kHz.
- Some phones force shared audio paths; exclusive low-latency mode may not be available.

## Project layout
- `app/src/main/cpp/LoopBuffer.h` - ring/loop buffer and looper state machine.
- `app/src/main/cpp/AudioEngine.cpp` - Oboe full-duplex streams, device selection, callback.
- `app/src/main/cpp/native-lib.cpp` - JNI bridge.
- `app/src/main/java/com/example/looper/MainActivity.kt` - UI + USB device picker + permissions + gain/volume + Bluetooth pedal handling.
- `res/drawable/dc_*` and `res/values/themes.xml` - DeathCore visual theme.

## Build
Requirements:
- Android Studio (Koala+), Android SDK 35, NDK 27+ (or the version installed), CMake 3.22.1.
- A phone with USB OTG and USB audio class support.

Steps:
1. Open this folder in Android Studio.
2. Let Gradle sync (downloads Oboe prefab automatically).
3. Connect phone, enable USB debugging.
4. Run the `app` configuration.

## How to use with Enya Nova Go Sonic
1. Connect guitar to phone with USB-C cable (OTG). The guitar should appear as a USB audio device.
2. Open the app, grant microphone permission.
3. Pick the guitar as input and output (or leave Auto if it selects USB).
4. Press REC to start the first loop, press again on the downbeat to set loop length and start playback.
5. Press OVERDUB to add layers, press again to return to PLAY.
6. UNDO removes/restores the last overdub. STOP pauses, CLEAR resets.
7. Use `INPUT GAIN` / `OUTPUT VOLUME` sliders to set levels (100% = unity).
8. Pair a Bluetooth footswitch that acts as a HID keyboard or media button, press `BT PEDAL // OFF` to arm it, then its button becomes TAP. Supported keys: headset hook, media play/pause/next/previous, gamepad A/1, camera, enter, space, F1. A 160 ms debounce prevents double triggers.

## Next improvements (recommended)
- Add metronome (sample-accurate click rendered in callback).
- Add quantized loop end to bars/beats.
- Add native MIDI over BLE mapping (current v2 supports Bluetooth HID/media buttons, not BLE MIDI note messages).
- Add multi-level undo and loop save to WAV.
- Add latency measurement mode and buffer-size tuning UI.
- Handle sample-rate/device changes with a proper restart strategy and UI state.
