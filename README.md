# T5 ePaper Weather Station (Runtime Config + Web UI)

Firmware for the LilyGO T5 4.7 S3 e-paper board using PlatformIO + Arduino.

![T5 Weather Station](T5.jpg)

## Features
- Multi-city weather dashboard (runtime list up to 20 cities)
- Touch navigation (`< Prev`, `Next >`) between cities
- Runtime configuration from SD card (no reflashing for Wi-Fi/cities/API key/units)
- Local web UI for editing config (`/`, `/api/status`, `/api/config`)
- Default city selection at boot (`default_city_index`)
- Temperature unit switch in UI (`metric`/`imperial`, display conversion)
- AP fallback setup mode when config is missing/invalid or Wi-Fi connect fails
- Cached city snapshots stored in SPIFFS

## Hardware / Software
- Board: LilyGO T5 4.7 S3 (`esp32s3box` profile)
- Framework: Arduino (PlatformIO)
- API provider: OpenWeatherMap (Geocoding + One Call)

## Runtime Config on SD
Path: `/config/weather_config.json`

Example:

```json
{
  "version": 1,
  "wifi": { "ssid": "YourWiFi", "password": "YourPassword" },
  "owm": { "api_key": "YOUR_OPENWEATHERMAP_API_KEY" },
  "weather": { "units": "metric" },
  "cities": ["Redmond,US", "Seoul,KR"],
  "default_city_index": 0
}
```

Validation rules:
- `cities`: 1..20 entries
- `weather.units`: `metric` or `imperial`
- `default_city_index`: must point to an existing city
- required fields must be non-empty

## Boot Behavior
- Valid SD config + Wi-Fi OK: normal weather flow + web UI served during interaction window.
- Missing/invalid SD config: device starts setup AP mode and serves web UI.
- Wi-Fi connect failure: device switches to setup AP mode and serves web UI.
- Saving config from web UI schedules reboot so changes apply cleanly.

## Quick Start
1. Install [PlatformIO](https://platformio.org/).
2. Build and upload firmware:
   - `pio run`
   - `pio run -t upload`
3. First setup:
   - If SD config is missing/invalid, connect to AP `T5-Weather-Setup-XXXX`.
   - Open `http://192.168.4.1` and save config.
4. Optional serial monitor:
   - `pio device monitor --baud 115200`

## Setup Privacy
- Setup starts with blank fields when config is missing/invalid.
- Firmware does not prefill Wi-Fi/API/city data from previous compile-time files.

## Security Notes
- Setup AP/UI is currently unauthenticated in this phase.
- SD config stores Wi-Fi password and API key in plain text.
- Keep backups of your SD config if needed.

## Publishing Notes
- `include/secrets.h` remains gitignored.
- Before publishing, verify no real secrets are committed in source or docs.

