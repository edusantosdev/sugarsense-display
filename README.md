# Sugar Sense Display

Your glucose at a glance, on a small screen of its own: a touchscreen that
costs about 25 dollars, or a pixel clock for about 50.

It is a free second screen for the readings you already have in the
[Sugar Sense](https://sugarsense.io) app. Two devices run it:

| | Touchscreen | Pixel clock |
|---|---|---|
| Device | Guition JC3248W535 | Ulanzi TC001 (model 2882) |
| What it shows | the number, the arrow, the change, the age and the graph | the number, the arrow and the change, or the time beside the number |
| Best at | a desk or a bedside table | reading from across the room |

**The touchscreen** wears the app's own look: the number in its zone color, the
trend arrow, the change, the age of the reading, and the graph (a smooth line
colored by zone over the target range). At night it turns into a black bedside
clock with the number under it. If you like it loud, one setting paints the
whole screen in the zone color; if you like it quiet, another hides the graph
and leaves the number alone. If you follow people in the app's Care Circle, the
screen can show them too, up to four at once.

![The touchscreen's screens](docs/screens.png)

**The pixel clock** is a finished clock with 32 x 8 lights: big digits in the
zone color, the arrow and the change. It dims itself in a dark room.

![The pixel clock's faces](docs/screens-pixel-clock.png)

> **Not a medical device.** The display shows readings that come from your
> sensor through the Sugar Sense app's servers. They can be delayed, missing or
> wrong, and the display never replaces the alerts on your phone. The
> touchscreen never alerts. The pixel clock has an extra sound, off until you
> turn it on ([what it does and what it does not](#its-sound)). Treatment
> decisions belong on your phone and your sensor's own app, never on this
> screen.

## What you need

- One of the two devices. Any USB-C charger powers them.
  - A **Guition JC3248W535** board: an ESP32-S3 with a 3.5 inch 320x480 touch
    screen, sold on AliExpress for about 20 to 30 dollars.
  - An **Ulanzi TC001** pixel clock (model 2882), about 50 dollars. The newer
    TC002 is a different device and does not work with this. The clock has a
    battery, but it is meant to stay on its cable.
- The **Sugar Sense app** on your phone (App Store or Google Play), signed in,
  with a glucose source connected (Libre, Dexcom, Nightscout). The display
  shows that account's glucose. The display itself is free: it needs no
  subscription.
- Wi-Fi at home (2.4 GHz, like most small devices).

## Install

Open **[app.sugarsense.io/install](https://app.sugarsense.io/install)** in
Chrome or Edge on a computer, choose your screen, plug it in with a USB-C cable
that carries data, and click Install. It takes a minute or two and needs no
software on your computer.

- The touchscreen's port is named "USB JTAG/serial debug unit".
- The pixel clock's port has "USB Serial" or "CH340" in its name. If the clock
  is dark, hold its two arrow buttons together for a few seconds to turn it on.
  What was on it before is erased: if you may want it back,
  [read it out first](#going-back-to-the-factory-firmware).

Updating a display that already runs Sugar Sense works the same way, and it
keeps its Wi-Fi and its pairing: on the touchscreen leave "Erase device"
unticked, on the pixel clock choose Update.

## Setting it up

### The touchscreen

1. The display lists the Wi-Fi networks around it. Pick yours and type the
   password on the screen.
2. It shows a QR code. Scan it with your phone, sign in with the same Google
   or Apple account you use in the Sugar Sense app, and tap **Connect
   display**. (No camera? Open `app.sugarsense.io/display` and type the
   6-character code.)
3. A few seconds later your glucose is on the display. The clock sets itself
   to your phone's time zone and follows daylight saving changes.

Paired it before you had the app? The display says "One more step" and shows
a QR code that takes your phone to the app. Sign in there with the account you
paired the display with, connect your sensor, and the readings start on the
display by themselves.

### The pixel clock

1. Stay in the window that installed it and click **Next**. Pick your Wi-Fi and
   type its password: it goes to the clock over the cable, nobody types on
   three buttons.
2. Click **Visit Device**. The page that opens already has the clock's
   6-character code. Sign in with the account you use in the Sugar Sense app and
   tap **Connect display**.
3. A few seconds later your glucose is on the clock, and the time sets itself.

Without a computer: a clock that knows no Wi-Fi opens a network of its own,
`SugarSense`, and shows its password, eight digits. Join it with your phone,
pick your home Wi-Fi on the page that opens, then open
`app.sugarsense.io/display` and type the code from the clock. For a new router,
start the same thing from the clock's menu (`WI-FI`). That network is up only
while you set the clock up.

### Both

From then on the display asks Sugar Sense for your latest reading once a
minute.

The display never sees your sensor password. It holds one session token that
can read your glucose snapshot and nothing else. On the network it talks to
`app.sugarsense.io`, over TLS with the certificate checked, and to the public
time servers `pool.ntp.org` and `time.google.com` for the clock; nothing else.
"Disconnect" in the touchscreen's Settings, `UNPAIR` in the clock's menu, ends
that session on the server as well.

## Using the touchscreen

- **The three dots** (top right) open Settings, short pages named as tabs
  along the top (tap any; a fifth, People, while the account follows someone):
  - **Display:** brightness, the scene, the graph's window (3, 6, 12 or 24
    hours, or Off), screen rotation, sound (with the small speaker plugged into
    the board's speaker socket: a soft tick on a tap, a chime when Wi-Fi joins
    and when the display is paired).
  - **Night:** when the night starts and ends, how dim the screen gets, and
    **Clock**: 24-hour (21:41, the default) or 12-hour (9:41 PM). It changes
    every time on the display: the clock in each scene, the hours under the
    graph and the two night hours on this page.
  - **Extras:** two optional numbers, both off until you turn them on (see
    below).
  - **System:** the time zone (Auto, or Manual with an offset you set), Wi-Fi,
    disconnect, and an Update row when a newer version is out.
- The home screen itself is for looking: a touch anywhere on it only brings the
  light up for a minute during the night hours. Nothing changes by accident.
- **Scene** picks the look. **Color**: the whole screen in the reading's zone
  color with white ink, like the app's full screen view, so the state reads
  from across the room. **Night**: black, a large clock over the number.
  **Dark**: the number, the change and the graph on a dark screen. **Auto**
  (the default) is Color by day and Night in the night hours you set.
- **Graph: Off** is for numbers only: the graph goes, the number grows and
  stands in the middle of the screen with the change and the age under it. It
  works in every scene.
- **Extras** adds one quiet line in the top left corner, where the words
  "Sugar Sense" stand. Both parts are off by default, and with both off the
  screen is exactly the number, the arrow and the graph:
  - **Time in range today:** the share of today's readings inside your own
    low and high limits, since midnight on the display's clock ("82% in
    range"). The same number the app's Home screen shows for today. It
    appears once the day has three readings.
  - **Sensor days left:** a countdown to the end of your sensor ("Sensor 5d
    left", hours in the last day, "Sensor ended" for a week after). It uses
    the sensor the app knows: a Libre sensor is picked up by itself; for
    Dexcom, mark the sensor's start once in the Sugar Sense app (Settings,
    the page of your glucose source). Until the app knows the sensor, this
    part stays empty and the page says "No sensor date".

  On the upright screen the line is shorter ("82% · 5d left"); in the Night
  scene the two parts sit beside the clock. The line shows for your own
  glucose shown alone, not on the split screen and not for a followed person.
- **People** (a fifth page, there when the account follows someone in the
  Care Circle): your own glucose and every person you follow, each On or Off.
  One person fills the screen as usual, with their name in the corner; two to
  four split it into tiles, each with the name, the number in its zone color,
  the arrow, the change and the age, in whichever scene is up. At least one
  stays on; a person who stops sharing shows "Not shared", a pause shows
  "Paused". The display only ever shows people who already share with that
  account in the app; nothing here grants anything.
- Past 15 minutes without a reading the screen says "No Data". It never keeps
  showing an old number as if it were current.
- **A small dot beside the three dots** means a newer version is out. The Update
  row in Settings, System says where to get it: the install page again, with
  "Erase device" left unticked so the display keeps its Wi-Fi and its pairing.

## Using the pixel clock

- **Left and right** make it darker and brighter. The first press shows the
  level, the next one changes it. The clock feels the light in the room and
  keeps two levels, one for a lit room and one for a dark one; you set the one
  in force.
- **Middle** switches between the two faces: the number with its arrow and
  change, or the time with the number beside it.
- **Middle, held for a second,** opens the menu. Left and right change what you
  see, a short press on the middle goes on, holding it closes the menu:

| In the menu | What |
|---|---|
| `24H` / `12H` | how the time is written |
| the speaker | the extra sound: `OFF`, `LO` or `LO+HI` (below) |
| `ME` or a name | whose glucose, when the account follows someone in the Care Circle |
| `WI-FI >` | right: set up another network with your phone |
| `UNPAIR >` | right, twice: end the pairing |
| `V0.2.1` | the version, or `UPDATE` and where to get the newer one |

- The clock shows **one person** and has no room for a name beside the number,
  so it never changes the person by itself. Somebody who stops sharing reads
  `NOT SHARED`, never somebody else's number.
- Past 15 minutes without a reading it says `NO DATA`, never the old number.
  Without Wi-Fi it says that too.
- In mmol/L from 10.0 up there is no room for the change: the number and the
  arrow stand alone.
- To turn it off or on, hold the two arrow buttons together for a few seconds.
  Unplugging it is not enough, it has a battery.

### Its sound

The clock has a buzzer. It is silent until you turn the sound on, and after
every new pairing it is silent again.

**It is an extra sound beside your phone, not an alarm to rely on.** It needs
power, Wi-Fi and our servers. When no alert reaches your phone, the clock does
not ring either. Keep the alerts on your phone turned on.

- It rings when **your phone was alerted**: for a very low glucose (`LO`), or
  for a very low and a very high one (`LO+HI`). It has no limits of its own.
  Your limits, your alert switches, your snooze and your quiet hours in the app
  decide, and while quiet hours ask the phone to be softer the clock is silent.
- Very low is three quick high notes every second, for up to a minute. Very high
  is calmer and lower, for up to 15 seconds. **Any button stops it**, and so does
  a glucose that has left that zone.
- With its sound on the clock asks twice a minute, so it rings within about half
  a minute of the phone.
- After 15 minutes without data it gives one short soft beep, once, so a clock
  that lost its Wi-Fi does not simply go quiet.
- To turn it on, open the menu, go to the speaker and press right. The first
  press shows a warning, the second turns the sound on for very low, the third
  for very high too. The same switch stands beside the clock on
  `app.sugarsense.io/display`.
- It is there for an account with a live sensor (Libre, Dexcom, Nightscout) and
  is always about that account's own glucose, never about a person it follows.

## Sold or lost a display?

Open `app.sugarsense.io/display`, sign in, and disconnect it under "Your
displays". An account can hold five displays.

## Build it from source

```sh
brew install arduino-cli esptool                 # or your platform's packages
arduino-cli core install esp32:esp32
arduino-cli lib install "GFX Library for Arduino" ArduinoJson
tools/flash.sh                                   # the touchscreen: compile and write over USB
tools/flash_pixel.sh --erase                     # the pixel clock, the first time
tools/flash_pixel.sh                             # the pixel clock, from then on
```

`--compile` builds without writing anything. The scripts hand the compiler
`firmware/SugarSenseShared` as a library; in the Arduino IDE copy that folder
into your `Arduino/libraries` first. The board settings are the `FQBN` line of
each script.

Two things that can cost time on a Mac:

- **Apple Silicon without Rosetta:** arduino-cli's bundled `ctags` is an Intel
  binary and the build stops with `bad CPU type in executable`. Build the same
  version from `github.com/arduino/ctags` (tag `5.8-arduino11`; rename the
  `__unused__` macro in its sources first, it collides with the macOS headers)
  and put it at
  `~/Library/Arduino15/packages/builtin/tools/ctags/5.8-arduino11/ctags`.
- **`brew install esptool` can pull a newer Python** and relink the unversioned
  `python3`. If your scripts then miss their packages, relink the Python you
  had.

The touchscreen hangs off the ESP32-S3's native USB port: only esptool's
`--after watchdog-reset` restarts it after a flash.

The pixel clock's flash chip sometimes does not answer when the clock enters its
download mode (about every second time on ours). It is harmless: the script asks
first and tries again until it does.

### Going back to the factory firmware

Read it out before your first flash, and write it back later:

```sh
# the touchscreen
esptool --chip esp32s3 --port <PORT> read-flash 0 0x1000000 factory.bin
esptool --chip esp32s3 --port <PORT> --after watchdog-reset write-flash 0x0 factory.bin

# the pixel clock (if the flash chip does not answer, run it again)
esptool --chip esp32 --port <PORT> --baud 115200 read-flash 0 ALL factory.bin
esptool --chip esp32 --port <PORT> --baud 115200 write-flash 0 factory.bin
```

That file holds everything on the device, a saved Wi-Fi password too: keep it to
yourself.

## For developers

Each device has an Arduino sketch of its own, and one copy of what they share.

`firmware/SugarSenseShared/src/`, for both:

| File | What |
|---|---|
| `ss_logic.h` | the display rules, pure C++: zones, the 15 minute rule, mmol/L, arrows, the change |
| `ss_net.h` | the calls, the clock, pairing, the shape of a reading |
| `ss_certs.h` | the trusted root certificates |

`firmware/sugarsense_display/`, the touchscreen:

| File | What |
|---|---|
| `sugarsense_display.ino` | the app: boot, the home loop, the Wi-Fi picker, pairing, settings |
| `gx.h` | a small anti-aliased renderer over the RGB565 framebuffer, rotation included |
| `ui.h` | every screen as a pure drawing function, plus the layouts the touch code shares |
| `hw.h` | the board: panel, touch, speaker, the USB console |
| `net.h` | the snapshot call, the QR code |
| `store.h` | settings in non-volatile storage |
| `assets.h` | GENERATED fonts, arrows, mark and icon (`tools/gen_assets.py`) |

`firmware/sugarsense_pixel/`, the pixel clock:

| File | What |
|---|---|
| `sugarsense_pixel.ino` | the app: boot, the home loop, the buttons, the menu, pairing |
| `px_ui.h` | every face as a pure drawing function over 32 x 8 lights, and the light at each level |
| `px_sound.h` | when it rings, when it stops, what it plays, pure |
| `improv.h` | Wi-Fi from the browser over the cable (Improv Wi-Fi), pure |
| `px_hw.h` | the board: lights, buttons, light sensor, buzzer |
| `px_net.h` | the snapshot call, in a task of its own |
| `px_setup.h` | the clock's own setup network and its page |
| `px_store.h` | settings in non-volatile storage |

The rules, the drawing and the sound do not depend on a board, so they compile
and run on a computer:

```sh
python3 tools/host_test.py                  # the rule tests and the change fixture
python3 tools/host_test.py --render out/    # plus every screen as a PNG (needs Pillow)
python3 tools/make_screens.py out/ docs/screens.png   # the touchscreen's picture above

python3 tools/pixel_test.py                        # the pixel clock's faces, light, sound and setup
python3 tools/pixel_test.py --render faces.png     # plus every face on one sheet (needs Pillow)
```

With a device on USB you can check a build without looking at the glass:

```sh
python3 tools/devtool.py shot now.png       # what the board is showing
python3 tools/devtool.py info               # one status line
python3 tools/devtool.py tap 440 24         # a tap, logical coordinates

python3 tools/pixeltool.py shot             # the pixel clock's lights, as text
python3 tools/pixeltool.py info
python3 tools/pixeltool.py press middle     # left, middle, right or hold
python3 tools/pixeltool.py play low         # its sounds, out loud
```

The console needs the cable in hand. Nothing on a display listens on your home
network, and there is no web page on it. (The pixel clock's setup page lives on
the clock's own network, with a password, and only during setup.)

### The four calls

The display is a read-only client of `https://app.sugarsense.io/api/v1`:

| Call | What |
|---|---|
| `POST /displayPairStart` | no session yet: answers a 6-character code, a poll secret and the address of the pairing page |
| `POST /displayPairPoll` | the poll secret: pending until you tap Connect, then ONE session token |
| `POST /getDisplaySnapshot` | the session token: the latest reading, your limits and unit, the graph's points, the clock offset, the newest firmware version; with `people` (the followed ids the screen shows) also each of their readings, and always `followed`, everyone the account follows; with `tir: true` also `tirToday` (a whole percent) and with `sensor: true` also `sensor` (when it ends), asked for only while those two settings are on; a display with a buzzer says `sound: true` and also gets `sound` (the setting), `alert` (an alert that went out to the phone and when) and `hush` (a snooze or quiet hours) |
| `POST /displayUnpair` | the session token: ends the session ("Disconnect") |

A session token reads the glucose snapshot of the one account that confirmed
the code, and of the people that account follows in the Care Circle, through
the same permission check the phone app uses. Nothing else.

### The display rules

Every Sugar Sense surface follows the same rules, and so does this one:

- glucose travels in mg/dL and becomes mmol/L only on the screen (x 0.0555)
- three zones: in range (green), warning (amber), alert (red); a reading ON a
  limit is already out of range; your own limits come from your account
- a reading older than 15 minutes is never shown as current
- the change compares the newest reading with the one about five minutes
  before it, and hides across a gap of more than 20 minutes

### What it deliberately does not do

- No alarms of its own. Your phone alerts you; this is a display. The
  touchscreen makes no sound for lows or highs. The pixel clock can ring along
  when your phone was alerted, if you turn that on, and decides nothing itself.
- No text beyond English yet: the fonts carry Latin letters only.
- No updates over Wi-Fi yet: the display tells you when a new version is out,
  and you install it from app.sugarsense.io/install, over USB.

The Wi-Fi password and the session token sit in plain flash, as on every hobby
board: whoever holds the device can read them out over USB. "Disconnect" (or
`UNPAIR`) ends the session and leaves the Wi-Fi password on the device. Before
you sell it or give it away, open the install page once more: tick "Erase device"
for the touchscreen, choose "Erase User Data" for the pixel clock.

## Questions

Something about the firmware or this repository: open an issue here. Anything
about your account, your readings or the app itself: support@sugarsense.io,
the same team. A security problem: please write to that address instead of
opening an issue, and you will hear back quickly.

## License

The code is MIT licensed (see `LICENSE`). The Inter typeface is under the SIL
Open Font License. "Sugar Sense", the logo and the app icon are trademarks of
Sugar Sense OÜ and are not covered by the MIT license: a fork that is not
Sugar Sense needs its own name and mark (see `NOTICE`).
