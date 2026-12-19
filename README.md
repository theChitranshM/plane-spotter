<div align="center">

# plane spotter

gift 5 of the 24 i'm building for myself

**a tiny airport radar for my desk, so i know which plane i'm ignoring my work for.**

<img src="media/stand-hero.png" width="420" alt="render of a small blue stand with a red frame around a green screen and a red radar dish on top">

*render. it's 4 cm tall.*

</div>

## what it does

it shows the real planes over wherever you put it, live, every 6 seconds. free data from adsb.lol, no account, no api key.

| you | it |
|---|---|
| plug it in | a radar ping, it works out where it is, then the closest plane: callsign, airline, type, altitude, speed, how far, and an arrow to it |
| wait 5 seconds | a green radar sweep, every plane a blip, the closest one boxed |
| tap BOOT | **closest plane alert.** follows the closest plane full screen and tells you which way to look. the led breathes cyan |
| a plane comes within 5 km | the screen says `LOOK UP` and the led flashes green |
| hold BOOT 1.5 s | demo mode: realistic airliner traffic around you, no wifi needed. hold again to go back to live |
| no wifi, or the internet is down | it says so in the corner and plays demo traffic until it's back |

## the kit

| part | exactly what |
|---|---|
| board | Waveshare ESP32-C6-LCD-1.47. the screen, the led and the BOOT button are all on it |
| cable | usb-c that carries **data**. some only charge |
| stand | PLA, blue and red. [files here](case/). optional, it works lying flat |

no wiring. no soldering. no breadboard.

## what's actually tested

- **tested:** the stand in the model. every part is one watertight piece, nothing overlaps, the board clears the body, the bezel slides in from the open end with nothing in the way, the lips stop it falling out the front, and it doesn't tip. `case/source/stand.py` runs all of it.
- **not tested yet:** the firmware has not been compiled or run on a board, and the stand has never been printed. the board's thickness and where its screen sits are estimates. these lines change when that does.

## build it

### 1. start the print (2 minutes, then it prints while you do the rest)

blue in, open `case/plane-spotter_plate_1_blue.3mf` in Creality Print, print. then red, `case/plane-spotter_plate_2_red.3mf`. settings are in the files. details in [`case/`](case/).

### 2. put it on the board (10 minutes the first time)

1. Arduino IDE 2. Boards Manager: install **esp32** by Espressif (3.x).
2. Library Manager: install **GFX Library for Arduino** (moononournation), **ArduinoJson** (7.x) and **Adafruit NeoPixel**.
3. Tools > Board: **ESP32C6 Dev Module**. Tools > USB CDC On Boot: **Enabled**.
4. open `firmware/plane_spotter/`. copy `config.example.h` to `config.h` in the same folder and put your wifi name and password in it. `config.h` never gets committed.
5. plug the board in, pick its port, Upload. if it won't take it: hold BOOT, tap RESET, let go of BOOT, Upload again.

first time with a new board? flash `firmware/hwtest/` first: the screen goes red, green, blue, white and the led follows.

### 3. put it in the stand (1 minute)

board into the back of the red bezel, screen first, usb-c to the open side. slide the bezel into the blue body from the open end. dish into the hole on top. plug in. look up.

## make it yours

- **where the radar points:** the board has no GPS, so at boot it finds itself from its internet connection (city level, usually within a few km) and remembers the last fix for when wifi is down. for an exact spot, uncomment `FIXED_LAT`, `FIXED_LON` and `FIXED_NAME` in `config.h`. `RANGE_NM` sets the radius
- **how close counts as overhead:** `LOCK_KM` at the top of `plane_spotter.ino`. 5 km now
- **airline names:** the `airline()` table. 30 airlines that fly into YVR, by the first three letters of the callsign
- **demo planes:** the `DP[]` list. callsign, type, start point, heading, speed, altitude

## when it doesn't

- **no port shows up** · different cable. it's the cable
- **upload fails** · hold BOOT, tap RESET, let go of BOOT, upload again
- **black screen** · flash `firmware/hwtest/`. if that's black too, the board's backlight or screen isn't starting
- **says NO WIFI: DEMO** · the wifi name or password in `config.h`. the C6 only does 2.4 GHz wifi
- **says OFFLINE: DEMO** · it has wifi but both plane feeds failed. it keeps trying every 6 seconds
- **the radar header says the wrong city** · your internet provider's location is off. pin it with `FIXED_LAT` and `FIXED_LON` in `config.h`
- **CLEAR SKIES** · no planes in range right now. it happens at night. hold BOOT for demo
- **the radar stutters every few seconds** · that's it fetching. it waits for the answer

---

by [chitransh](https://github.com/theChitranshM). code is MIT. flight data from [adsb.lol](https://adsb.lol) (ODbL), fallback from the OpenSky Network. location from ip-api.com, fallback ipapi.co.
