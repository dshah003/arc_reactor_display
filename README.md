# Arc Reactor

A desk arc reactor built from scrap fan motors and a 3D printed stand, turned into a small status display. An ESP32 drives a round TFT at the centre and a 16-pixel NeoPixel ring around it. It runs on its own with power alone, and shows alerts when Home Assistant is reachable.

<p align="center"><img src="docs/reactor-clock.webp" alt="The reactor on a desk, showing the watch page: 11:44, Sat 24 Oct, inside a cyan ring of 16 lit pixels" width="480"></p>

**Status:** phase 1 is written: the core and watch pages, the ring, the state manager, settings, touch, the clock, night sleep and Home Assistant alerts. Both configs compile on ESPHome 2026.9.1 and run on the board: the display, the ring, Wi-Fi, the core and watch pages, and the alert pages are working, as the photos below show. Still to check on the hardware: the touch threshold (the value in the repo is a placeholder), the frame rate, an hour-long run without Wi-Fi, and the Home Assistant automations, which have not run against a live instance. The ring runs without the 74AHCT125 for now.

## What it does

Each connection level adds features. Losing a level removes only what it added.

| Connection | Adds |
| --- | --- |
| Power only | Core animation, dim solid ring, boot-up and power-down sequences, skins, touch, saved settings |
| Wi-Fi | Clock from network time, updates over Wi-Fi, night sleep from 23:00 to 07:30 |
| Home Assistant | Alerts on the display and ring |
| PC on | Claude Code alerts |

Planned and not in the firmware yet: data pages (weather, next meeting, workstation gauges, home status, notification counts), the front-door snapshot, the PIR and voice.

## Hardware

<table>
  <tr>
    <td><img src="docs/build-unlit.jpg" alt="The reactor unpowered: copper stator coils around the 16-pixel ring and the round display, on a black 3D printed stand" width="380"></td>
    <td><img src="docs/build-core.jpg" alt="The reactor powered, at an angle, showing the core page with its point-cloud sphere and the ring lit cyan" width="380"></td>
  </tr>
  <tr>
    <td align="center">Unpowered: the stator, ring and display on the printed stand</td>
    <td align="center">Running: the core page and the idle ring</td>
  </tr>
</table>

| Part | Role | Notes |
| --- | --- | --- |
| ESP32-DevKitC-32 | Controller | USB-C for power and flashing. No PSRAM |
| Round TFT, 1.28 in, 240x240, GC9A01A, SPI | Centre display | 7-pin module with no BL pin |
| NeoPixel ring, 16 x WS2812 (RGB) | Reactor light | |
| Metal housing (motor stator) | Touch button | One wire to GPIO 32. Must not touch ground |
| 74AHCT125 | Lifts the ring's data line from 3.3 V to 5 V | Optional. Try without it first |
| Resistor, 330 to 470 Ω | Series protection on the ring's data line | |
| Electrolytic capacitor, 470 to 1000 µF, 6.3 V or more | Smooths the ring's 5 V supply | Fit it close to the ring |
| Breadboard and jumper wires, then perfboard | Wiring | |

Use a 74AHCT125 or another HCT-family part for the level shifter. A plain 74HC125 at 5 V does not read 3.3 V as high, and the common BSS138 I2C shifter boards are too slow for WS2812 data.

## Wiring

![Phase 1 wiring schematic](docs/wiring.png)

An editable copy of the schematic is in [`docs/wiring.svg`](docs/wiring.svg).

### Pin map

| Function | GPIO | Connects to | Phase |
| --- | --- | --- | --- |
| Display clock | 18 | Display SCL | 1 |
| Display data | 23 | Display SDA | 1 |
| Display data/command | 21 | Display DC | 1 |
| Display chip select | 17 | Display CS | 1 |
| Display reset | 22 | Display RST | 1 |
| Ring data | 16 | 74AHCT125 pin 2 (1A); pin 3 (1Y) to 330 Ω to ring DIN | 1 |
| Touch | 32 | One short wire to the metal housing | 1 |
| Presence | 27 | PIR output | 2 |
| mmWave UART | 25 and 26 | LD2410C, if it replaces the PIR | Optional |

GPIO 4 is free. It was held for the display backlight, which this module does not expose.

### Power

- **5V pin:** ring 5V, 74AHCT125 pin 14 (VCC), and the capacitor's positive leg.
- **3V3 pin:** display VCC, unless the module's board says it takes 5 V.
- **GND:** every ground joined. That includes 74AHCT125 pin 7, pin 1 (1OE) and its unused inputs (pins 4, 5, 9, 10, 12, 13).

Wiring notes:

- Pin positions differ between DevKitC boards. Match pins by the silkscreen label, not by position.
- Leave these pins alone: 0, 2, 5, 12 and 15 (boot strapping), 6 to 11 (flash), 1 and 3 (USB serial), 34 to 39 (input only).
- Sixteen pixels at full white draw about 1 A. The firmware caps every pixel at 30%, which keeps the whole build within one USB port.
- Unplug USB before you change any wiring.

## First-time setup

This is the whole path from a bare board to a working reactor. Commands are for Pop!\_OS.

### 1. Install ESPHome

ESPHome is the tool that turns the YAML files in this repo into firmware and puts it on the board. It needs Python 3.12 or newer. Check yours:

```sh
python3 --version
```

If that prints 3.12 or newer:

```sh
sudo apt install pipx
pipx ensurepath
pipx install esphome
```

Open a new terminal, then check it works with `esphome version`.

If your Python is older, run ESPHome from Docker and skip the install. Use this in place of `esphome` in every command below:

```sh
docker run --rm -it --network host --device /dev/ttyUSB0 -v "$PWD":/config ghcr.io/esphome/esphome
```

Drop the `--device` part once you update over Wi-Fi.

### 2. Let your user open the serial port

The board shows up as a serial port, and Linux only lets members of the `dialout` group use it.

```sh
sudo usermod -aG dialout $USER
```

Log out and back in for that to take effect.

### 3. Create secrets.yaml

```sh
cp secrets.example.yaml secrets.yaml
openssl rand -base64 32
```

Open `secrets.yaml`, fill in your Wi-Fi name and password, and paste the `openssl` output as `api_key`. The ESP32 only joins 2.4 GHz networks.

### 4. Wire it up and plug it in

Wire the display, ring and touch wire on a breadboard as in the schematic, with USB unplugged. Then connect the board to the PC with a USB-C cable that carries data. Find its port:

```sh
ls /dev/ttyUSB* /dev/ttyACM*
```

You should see one entry, usually `/dev/ttyUSB0`. If you see nothing:

- Try another cable. Many USB-C cables only charge.
- Run `sudo dmesg | tail` right after plugging in to see whether the board was detected.
- On Ubuntu 22.04 based systems the `brltty` package can grab the board's serial chip. Remove it with `sudo apt remove brltty`, then replug.

### 5. Flash the wiring test

From the repo folder:

```sh
esphome run bringup.yaml
```

What happens:

1. The first build downloads the ESP32 compiler and builds everything. Allow 10 to 20 minutes and a few GB of disk. Later builds take a minute or two.
2. ESPHome asks where to upload. Pick the `/dev/ttyUSB0` entry.
3. It prints `Connecting....`. If it stays there, hold the **BOOT** button on the board until the upload starts.
4. After the upload it shows the board's log. Press Ctrl+C to leave it; the board keeps running.

What you should see:

| Part | Expected |
| --- | --- |
| Ring | All pixels step through red, green, blue, white, one second each |
| Display | "ARC REACTOR" and "wiring OK" inside a cyan circle |
| Log | A `Touch Pad 'Housing touch'` line with a number that changes when you touch the housing wire |

If something is off:

| Symptom | Likely cause |
| --- | --- |
| Display stays dark | No backlight means VCC or GND is wrong. Backlight on but blank means SCL, SDA, DC, CS or RST is swapped |
| Colours look like a photo negative | Change `invert_colors` to `false` in `packages/hardware.yaml` |
| Image is mirrored or rotated | Add `rotation: 90` (or 180, 270) under `lvgl:` |
| Ring is dark | Check ring 5V and GND, and that data goes to DIN, not DOUT |
| Ring shows wrong or flickering colours | Fit the 74AHCT125. If red and green are swapped, change `channel_colors` to `RGB` |
| Board keeps restarting | The ring is pulling too much from USB. Check the capacitor and the wiring for shorts |

### 6. Tune the touch threshold

With `bringup.yaml` running, watch the log (`esphome logs bringup.yaml`) and note the `Housing touch` number twice: hands off, and with a finger on the housing. On this ESP32 the number drops when you touch.

Set `threshold` in `packages/hardware.yaml` to a value halfway between the two. Do this again once the wire is on the real housing, because a bigger piece of metal changes both numbers.

### 7. Flash the real firmware

```sh
esphome run arc-reactor.yaml
```

This time pick the **Over The Air** entry (`arc-reactor.local`). The board is already on Wi-Fi from the wiring test, so USB is only needed for power from here on. If the OTA entry is missing, the board did not join Wi-Fi: check `secrets.yaml` and flash over USB again.

You should see the ring light up pixel by pixel, then fade from 30% to a dim, solid cyan, while the display draws the reactor core. Once the core's rings settle (about 20 s) it hands over to the watch: the time and date inside the core's dotted ring and tick band, with a seconds sweep, a slowly drifting pair of segments and a small turning point cloud. The watch stays until the next alert or sleep. Without Wi-Fi the time is unknown, so the core stays.

Watch the log any time with:

```sh
esphome logs arc-reactor.yaml
```

### 8. Add it to Home Assistant

1. In Home Assistant, open Settings, then Devices & services. "Arc Reactor" should appear under Discovered. Choose Add.
2. Paste the `api_key` from `secrets.yaml` when asked.
3. If it is not discovered, choose Add integration, pick ESPHome, and enter the board's IP address from the log.

You get these entities:

| Entity | Type | Purpose |
| --- | --- | --- |
| Reactor ring | Light | On, off and brightness |
| Skin | Select | Core and ring colour: Cyan, Ice white, Amber |
| Mute | Switch | Hides every alert |
| Sleep mode | Select | Auto follows the night schedule; Awake and Asleep override it |
| Page time | Number | Seconds per idle page. Unused until data pages are added; the watch is the only idle page after the core |
| Housing touch | Binary sensor | On while the housing is touched |

### 9. Send a test alert

In Home Assistant, open Developer tools, then Actions, and run:

```yaml
action: esphome.arc_reactor_set_state
data:
  name: attention
  timeout_s: 30
  label: ""
  value: 0
```

The ring should pulse amber and the display should show a bell, "CLAUDE" and "needs you", as in the `attention` photo under [States](#states). Tap the housing to clear it.

### 10. Connect Claude Code

1. Copy `homeassistant/arc_reactor.yaml` into your Home Assistant config folder and include it as a package (the file's header shows how), then restart Home Assistant.
2. Test it from the PC, with your Home Assistant address in place of `HA_HOST`:

   ```sh
   curl -X POST http://HA_HOST:8123/api/webhook/reactor-attention
   ```

3. Merge `pc/claude-code-hooks.json` into `~/.claude/settings.json`, again replacing `HA_HOST`.

The Home Assistant automations have not been run against a live instance yet.

## Using it

### Touch

| Gesture | Effect |
| --- | --- |
| Tap | Ends the top alert, if it is one that holds. While asleep, wakes the reactor for 10 minutes |
| Long press, 1 s or more | Toggles mute |

### States

The highest-priority active state wins on both the display and the ring. A `timeout_s` of 0 uses the default.

<table>
  <tr>
    <td><img src="docs/state-attention.webp" alt="The attention page: a bell, CLAUDE and needs you inside a yellow ring" width="250"></td>
    <td><img src="docs/state-done.webp" alt="The task done page: a tick and DONE inside a green ring, with the pixels lit green" width="250"></td>
    <td><img src="docs/state-idle-amber.webp" alt="The watch page in the Amber skin: 11:58, Sat 24 Oct" width="250"></td>
  </tr>
  <tr>
    <td align="center"><code>attention</code></td>
    <td align="center"><code>task_done</code></td>
    <td align="center"><code>idle</code>, watch page, Amber skin</td>
  </tr>
</table>

| Priority | State | Display | Ring | Ends when |
| --- | --- | --- | --- | --- |
| 1 | `attention` | Bell, "CLAUDE" | Amber pulse | A tap, `clear_state`, Claude finishing (the `reactor-done` webhook), or 5 s |
| 2 | `door` | House, "DOOR" | White double blink | 20 s, or a tap |
| 3 | `pipeline_failed` | Cross, the label | Red sweep, then one red pixel | A tap, `pipeline_passed`, `clear_state`, or 2 h |
| 4 | `task_done` | Tick, "DONE" | Green flash: full ring for 1 s, then fades | 3 s |
| 5 | `pipeline_passed` | Tick, the label | Green sweep | 3 s |
| 6 | `notify` | Bell, the label, count | Blue blip | 2 s |
| 7 | `worklog` | "WORK LOG", counts, progress arc, up to three titles; the open and done views swap every 8 s | Dim solid glow (10%) in the skin colour, as idle | A tap, `clear_state`, or 35 min |
| 8 | `pipeline_running` | Progress arc, percent | Fills with `value` | Pipeline ends, or 30 min |
| 9 | `load` | Gauge arc, percent | Spin speed follows `value` | 60 s after the last update |
| 10 | `idle` | Core for about 20 s after each wake, then the watch | Dim solid glow (10%) in the skin colour | 23:00, or sleep mode set to Asleep |
| 11 | `asleep` | Black | Off | 07:30, a tap, or sleep mode set to Awake |

When `label` is empty the title is the state's default, such as "PIPELINE". The `door` state shows a symbol for now; the camera snapshot comes later.

`worklog` has its own page and reads `label` and `value` differently:

- `label` is `open1|open2|open3~done1|done2|done3`: open titles, `~`, then done titles. Each section holds up to three titles (extras are dropped), either may be empty, and a label with no `~` is all open titles. Titles are cut to 22 characters with "...". The built-in fonts only cover plain ASCII, so other characters may not show.
- `value` is `done * 100 + open`, so 3 done and 2 open is `302`. Counts show up to 99.
- The edge arc shows done / (done + open). With no titles the page shows the counts only, or "No tasks logged" when both are 0.

Alerts outrank `asleep`, so an alert at night still lights the reactor. Turn on Mute if you do not want that.

### Actions

| Action | Arguments | Effect |
| --- | --- | --- |
| `esphome.arc_reactor_set_state` | `name`, `timeout_s`, `label`, `value` | Activates a state. `label` replaces the title, `value` is 0 to 100 for progress states, a count for `notify`, or `done * 100 + open` for `worklog` |
| `esphome.arc_reactor_clear_state` | `name` | Ends one state, or every alert when `name` is `all` |

### Things to change

| To change | Edit |
| --- | --- |
| Sleep hours, tap wake time, time zone, 12 or 24 hour clock | `substitutions` at the top of `arc-reactor.yaml` |
| State names, priorities, default timeouts, alert colours and text | The `DEFS` table in `reactor.h` |
| Skin colours | `SKINS` in `reactor.h`, and the option names in `packages/state.yaml` |
| Ring patterns | `packages/ring.yaml` |
| Page layouts | `packages/screens.yaml` |

## Firmware design

The firmware is [ESPHome](https://esphome.io) with LVGL for the display. It has three layers:

1. **Inputs** produce events. Local inputs (boot, timers, the clock, touch, later the PIR) are always present. The Home Assistant link is optional.
2. **The state manager** owns a state table: which states are active, their priority and expiry. Once a second, and on every event, it picks one winning state.
3. **Two renderers** draw the winning state: one LVGL page on the display and one effect on the ring. Renderers never read inputs.

Rules that keep it working alone:

1. **Alerts expire.** Every alert has a timeout, and every alert clears when Home Assistant has been gone for a minute.
2. **Settings live on the device.** Skin, brightness, mute, sleep mode and page time are saved to flash.
3. **No reboot when alone.** `reboot_timeout: 0s` is set on both `api` and `wifi`.
4. **Logic stays on the device.** Priority, timeouts, sleep and idle pages run in the firmware. Home Assistant only sends events.

## Repository layout

```text
arc-reactor/
  README.md
  arc-reactor.yaml          main firmware: device, Wi-Fi, API actions, packages
  bringup.yaml              wiring test, flash this first
  reactor.h                 state table: names, priorities, timeouts, colours
  secrets.example.yaml      copy to secrets.yaml
  packages/
    hardware.yaml           pins, display, ring, touch
    state.yaml              state manager, touch gestures, settings
    screens.yaml            LVGL pages and the script that shows them
    ring.yaml               ring effect
  homeassistant/
    arc_reactor.yaml        webhook automations
  pc/
    claude-code-hooks.json  hooks for ~/.claude/settings.json
  docs/
    wiring.png              schematic
    wiring.svg              editable schematic
    *.jpg, *.webp           photos of the build and its pages
```
