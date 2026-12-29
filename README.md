# Pebble

Pebble is a cute little desk robot. It has a face, a voice and one touch sensor. It reminds you to drink water, cheers you on, tells you the time and weather, helps you focus and wakes you up in the morning.

![Pebble on its breadboard, wearing its Santa hat, with the touch sensor, amplifier and speaker](images/pebble.jpg)

**New here?** Read the [touch guide](TOUCH_GUIDE.md) to see what each tap does.

## What Pebble can do

- **Moods:** seven faces, each with its own sound: normal, happy, love, surprised, sleepy, sad and wink
- **Clock and weather:** shown on screen and spoken out loud, including "feels like"
- **Resting clock:** shows just the time in big, colourful, swaying numbers while Pebble is asleep. They hop every hour, and stay dim and calm during quiet hours
- **Water reminders:** counts your cups and starts again at midnight
- **Uplifting quotes:** 51 built in, plus up to 20 of your own
- **Focus timer:** 25 minutes of work, then a 5-minute break
- **Coin flip and dice:** for quick decisions
- **Alarm:** starts softly, gets louder, and has a snooze
- **Idle moments:** looks around, yawns, sneezes, hums or watches a butterfly
- **Special days:** Santa hat in December, New Year fireworks, a Halloween pumpkin, Eid moon and stars, and a birthday cake
- **Weather looks:** sunglasses when it's sunny, falling snow, a rain cloud, and "Ohhh, it's cold" at 0 °C or below
- **Quiet hours:** no reminders or quotes, and softer sounds, from midnight to 8 am
- **Phone settings:** scan a QR code to change almost everything

## Parts

| Part | Details |
|---|---|
| Board | Seeed Studio XIAO ESP32-S3 (the plain one, not the Sense) |
| Screen | 1.44" ST7735 colour screen, 128 x 128 |
| Touch sensor | TTP223 |
| Amplifier | MAX98357A |
| Speaker | 4 Ω, 3 W |
| Power | USB-C cable |
| Optional | 0.1 µF ceramic capacitor, if the touch sensor reacts by itself |

## Wiring

Unplug the USB cable before changing any wires.

**Screen**

| Screen pin | XIAO pin |
|---|---|
| VCC | 3V3 |
| GND | GND |
| LED / BLK | 3V3 |
| SCK / SCL | D8 |
| SDA / MOSI | D10 |
| DC / A0 | D3 |
| CS | D1 |
| RST | D2 |

**Touch sensor**

| TTP223 pin | XIAO pin |
|---|---|
| VCC | 3V3 |
| GND | GND |
| OUT / I/O | D0 |

**Amplifier and speaker**

| MAX98357A pin | Goes to |
|---|---|
| VIN | VBUS (the 5V pin) |
| GND | GND |
| BCLK | D6 |
| LRC | D7 |
| DIN | D9 |
| GAIN, SD | leave unconnected |
| + and − | the two speaker wires |

> **Careful:** only the amplifier goes to VBUS (5V). The screen and touch sensor use 3V3, and 5V could damage them.

Solder the speaker wires and the amplifier's pins. Wires that only touch will crackle or cut out.

## Installing

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. In **Boards Manager**, install **esp32** by Espressif (built with version 3.3.12).
3. In **Library Manager**, install **LovyanGFX** (built with version 1.2.32).
4. Open the main file, `PEBBLE.ino`. Its folder must have the same name as the file.
5. Choose the board **XIAO_ESP32S3** and its USB port, then click **Upload**.

The standard board options are fine. The sketch fills about 72% of the program space.

## First start

1. Pebble says hello and introduces itself. Tap to go to the next page.
2. If no WiFi is saved, Pebble shows a network called **Pebble-Setup** and its password.
3. Join that network on your phone. A setup page opens, where you pick your home WiFi and type its password.
4. Pebble connects, then gets the time and weather.

Pebble only works with **2.4 GHz** WiFi. You can tap to skip setup, but the clock, weather, alarm and special days need it.

## Changing settings

**On your phone (easiest):** hold Pebble for 3 seconds, then scan the QR code with a phone on the same WiFi. You can change the alarm, volume, talking, reminders, focus timer, quiet hours, birthday, holiday looks and your own quotes. The page closes when you tap **Done**, or after 5 minutes without use.

**In the code:** these are at the top of `pebble.ino`:

| Setting | What it does |
|---|---|
| `TIMEZONE` | Your time zone, including daylight saving |
| `WEATHER_LAT`, `WEATHER_LON` | Your location for the weather |
| `CLOCK_12H` | `false` for a 24-hour clock |
| `TEMP_FAHRENHEIT` | `true` for °F |
| `ALARM_SNOOZE_MIN` | How long a snooze lasts |
| `IDLE_MOMENTS` | `false` to turn idle moments off |
| `DEMO_MODE` | `true` makes everything happen quickly, for testing |
| `HOLIDAY_TEST` | Try a special day now (set it back to 0 afterwards) |

A setting saved on your phone wins over the same setting in the code. To go back to the code's values, tap **Back to standard settings** on the settings page.

## Changing the voice

The spoken phrases are recorded clips, made on a Mac with the built-in Samantha voice. If you change the phrases or the built-in quotes, make the clips again from the `pebble` folder, then upload:

```bash
python3 tools/make_voice.py
```

Quotes added on your phone are shown but not spoken.

## If something goes wrong

| Problem | Try this |
|---|---|
| Sound crackles, cuts out or is very faint | Check the speaker's solder joints, and that + and − aren't touching each other |
| No sound at all | Check VIN to VBUS, GND, and the volume on the settings page |
| Touch does nothing, or seems stuck | Check the sensor's three wires. Touches are also ignored for a few seconds while Pebble checks WiFi |
| Pebble reacts without being touched | Move the WiFi antenna away from the sensor, or add the 0.1 µF capacitor between the sensor's VCC and GND |
| Speckles on the screen | Change `cfg.freq_write` to `4000000` in `pebble.ino` |
| Picture is upside down | Change `lcd.setRotation(1)` to `3` |
| Reminders come every minute | Turn off demo mode on the settings page, or set `DEMO_MODE` to `false` |
| Pebble-Setup appears again | Pebble has no saved WiFi, or couldn't reach it when you opened the settings. Move closer to the router, or choose your WiFi again |
| The alarm didn't ring | After a power cut, Pebble needs WiFi to learn the time before it can ring |

## What's in each file

| File | What it does |
|---|---|
| `pebble.ino` | Settings, faces, quotes, touch and the main loop |
| `clock.ino` | Internet time, clock screen, quiet hours |
| `weather.ino` | Weather download, weather screen and weather looks |
| `alarm.ino` | Alarm and snooze |
| `focus.ino` | Focus timer |
| `coin_dice.ino` | Coin flip and dice |
| `idle.ino` | Idle moments |
| `holiday.ino` | Special days |
| `sound.ino` | Chirps, tunes and talking |
| `wifi.ino` | WiFi and the Pebble-Setup network |
| `wifi_settings.ino` | Phone settings page |
| `src/settings_page.h` | Style and script for the settings page |
| `src/voice_data.h` | Voice clips (made by the tool below, don't edit) |
| `tools/make_voice.py` | Makes the voice clips |

## Good to know

- WiFi is only on briefly: every 30 minutes for the weather and every 6 hours for the time. This keeps the touch sensor reliable.
- Your WiFi password is stored on the board, not in these files. Before giving Pebble away, use **Forget WiFi** on the settings page.
- The Eid dates are calculated up to 2036, and may be a day off from moon sighting. You can change them in `holiday.ino`.

## Thanks to

- [LovyanGFX](https://github.com/lovyan03/LovyanGFX) for the graphics
- [Open-Meteo](https://open-meteo.com/) for the weather data
