# LilyGo T-Deck / T-Deck Plus — LVGL UI

The NodakMesh touch UI from the Wio Tracker L2 Pro, on the T-Deck's 320x240
screen. Upstream's `lilygo_tdeck` variant (the scaled classic UI) is unchanged
and still builds alongside this one.

| Env | What it is |
|---|---|
| `LilyGo_TDeck_standalone_lvgl` | Touch + keyboard UI, USB CLI, no Bluetooth (same as the L2 standalone build) |

## What works how

- **Touch:** GT911 on I2C 0x5D, through LovyanGFX like the L2.
- **Keyboard:** the physical keyboard is the only keyboard; on-screen ones
  never pop up. Keys type into the field being edited; with no field active,
  typing jumps into the screen's text field (e.g. start typing in a chat).
  Enter submits a field (same as the ✓ key) or, outside a field, selects the
  focused item. Backspace deletes. With the screen off, any key wakes it
  (that key isn't typed).
- **Trackball:** rolling moves the focus (outlined) through whatever is on
  screen; left/right move the cursor in a text field and adjust sliders, and
  up/down pick in an open dropdown. Short click selects (or submits the
  field when the field itself is focused). Hold ~0.7 s to lock the screen;
  any click wakes it. Tune with `-D TRACKBALL_PULSES_PER_STEP=n` (ball
  pulses per focus step, default 3), `-D TRACKBALL_MIN_STEP_MS=n` (fastest
  step rate, default 40) and `-D TRACKBALL_LONG_PRESS_MS=n` (default 700).
- **Power saving (IoTThinks PowerSaving 18, on by default):** the SX1262
  listens in short duty-cycled windows sized so any sender's preamble still
  lands in one (RXPS "balanced", level 6), and the main loop lets the CPU
  idle when there's nothing to do. Toggle it in Settings → Power saving. Not
  ported: PowerSaving's CPU frequency lock (the UI manages CPU speed itself)
  and its GPS on/off cycling (GPS stays under the Settings switch / Map).
- **Auto CPU speed (Settings, on by default):** with the screen on, the CPU
  drops from 240 to 80 MHz after 3 s without input and jumps back to 240 on
  the next trackball move, key or touch, before that frame is drawn. Both
  speeds run off the PLL, so the switch is instant.
- **CPU, screen off (Settings picker, 80 MHz by default):** the CPU drops
  from 240 to 80 MHz when the screen blanks; the picker can take it to 40,
  20 or 10 MHz instead. Nothing sleeps, so LoRa, the trackball and keyboard
  keep working (DMs tested at 10 MHz: delivered, a little slower). Below
  80 MHz the clock comes from the crystal, so the octal PSRAM bus is switched
  to its low-speed timing first (without that it crashed). The S3's USB
  serial needs 80 MHz, so it stays at 80 while a computer is attached; if you
  plug into a computer while the screen is off, wake the screen once so USB
  (and flashing) can connect.
- **Drawing speed:** this build is compiled for speed (`-O2`) instead of
  size, and with `UI_FAST_FLUSH` LVGL draws into two 40-line buffers in
  internal RAM and sends each one to the screen by DMA while it draws the
  next. The screen shares its SPI bus with the radio and SD card, so the bus
  is handed back at the end of every refresh and before LVGL reads a map tile.
  Measured full-screen redraw: 58 → 37 ms at 240 MHz, 77 → 51 ms at 80 MHz
  (`-D UI_PERF_BENCH` prints these timings on USB serial after boot).
- **GPS (T-Deck Plus):** L76K on GPIO44 (RX) / 43 (TX) at 38400, detected at
  boot by waiting up to 5 s for NMEA; plain T-Decks just don't offer GPS.
- **Speaker:** alert tones through the MAX98357A I2S amp.
- **SD card:** map tiles, backups and the GPS log, over the SPI bus it shares
  with the screen and radio.
- **GPS:** T-Deck Plus only, found automatically at boot (38400 baud on 43/44).

## Not tested on hardware yet — check first

1. **Touch lines up with the screen.** If taps land rotated or mirrored, change
   `TDECK_TOUCH_ROTATION` (0-7) in `TDeckLvglDisplay.h`. If touch is dead, try
   GT911 address 0x14 instead of 0x5D.
2. **Screen and radio share the SPI bus cleanly.** Watch for garbled pixels or
   radio init failures while the UI redraws.
3. **Backlight steps** — brightness uses LilyGo's 16-step pulse scheme on GPIO42.
4. **Battery reading** against a meter.
