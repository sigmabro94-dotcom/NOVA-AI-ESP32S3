# NOVA AI — ESP32-S3 N16R8

NOVA voice-assistant base with a pinned Bruce upstream source reference for the YD ESP32-S3 N16R8. The current flashable application remains the NOVA SH1106 voice firmware while the Bruce UI/display port is being adapted.

## Current scope
- PlatformIO / Arduino firmware for the ESP32-S3.
- SH1106 status screen and Wi-Fi setup portal (SSID: `NOVA-Setup`).
- Push-button voice capture (4 seconds), WAV upload to the backend, and spoken WAV reply.
- Node.js backend for speech-to-text, conversational response, and text-to-speech.
- GitHub Actions firmware build workflow.

**Not yet implemented:** Android companion phone-control service, YouTube/Spotify app automation, internet-radio station browser, local music library UI, wake-word detection, and persistent backend URL setup UI. The current voice pipeline does not perform phone actions; it only speaks AI replies. Do not treat this source as a tested ready-to-flash binary.

## Hardware / pin map

| Part | Signal | ESP32-S3 |
|---|---|---:|
| SH1106 | SDA / SCL | GPIO8 / GPIO18 |
| Button | one side to GND | GPIO38 (INPUT_PULLUP) |
| MAX98357A | BCLK / LRC / DIN | GPIO4 / GPIO5 / GPIO6 |
| INMP441 | SCK / WS / SD | GPIO4 / GPIO5 / GPIO7 |

INMP441 L/R must be tied to GND for the left channel. Use 3.3V for the INMP441 VDD. Connect all grounds together. Connect the speaker only to MAX98357A SPK+ and SPK-; neither speaker terminal goes to GND. Power the amplifier from a suitable regulated supply and keep the ESP32 and amplifier grounds common.

The mic and amplifier are configured for shared BCLK/WS: the amplifier's I2S transmitter clock is master and the microphone receiver is configured as clock slave. This is a proposed wiring/driver arrangement, **not bench-verified on your particular board**. If capture is silent or distorted, stop and verify the actual module pin labels and I2S clock behavior before changing wiring.

## Build firmware
1. Install PlatformIO (VS Code or PlatformIO IDE).
2. Open this repository as a PlatformIO project.
3. Build with `pio run`.
4. For the YD ESP32-S3 N16R8, confirm the board's flash/PSRAM mode before flashing. The config selects 16 MB flash and OPI PSRAM; if your module uses a different memory mode, adjust `board_build.arduino.memory_type`.
5. Flash with `pio run -t upload`; open serial monitor at 115200.

The GitHub Actions workflow builds on pushes to `main` and `bruce-nova-clone`, and creates a merged full-flash image as well as component binaries. A green workflow is required before considering the firmware compile-verified.

## Run the AI backend
A backend is required; the ESP32 does not run the speech/LLM models locally.

```sh
cd backend
npm install
cp .env.example .env
# Put your own API key in backend/.env (never commit it)
npm start
```

Deploy the backend on a host reachable by the ESP32 and set the firmware's `backendUrl` to its full `/voice` endpoint. For local testing, use the computer's LAN IP, e.g. `http://192.168.1.10:3000/voice`. The current firmware has a placeholder backend URL and needs that value configured in `src/main.cpp` before the voice request can work. HTTPS currently uses certificate verification disabled for prototype compatibility; use a trusted CA certificate before exposing this to untrusted networks.

## First boot
- Join the Wi-Fi setup portal named `NOVA-Setup` if no saved network exists.
- Use the single button to record a four-second utterance.
- Backend returns synthesized speech to the MAX98357A.

## Important limitations
- A CI-generated merged full-flash image is provided when the build succeeds. This does not establish that the board has been physically tested.
- Phone control needs a separate Android companion app and explicit Android permissions; it is not included in this first commit.
- YouTube/Spotify protected audio cannot be extracted by the ESP32. The intended phone workflow is to open the official app/search screen, while playback remains in that app.
- Keep API keys on the backend only. Never put secrets in firmware or GitHub.
