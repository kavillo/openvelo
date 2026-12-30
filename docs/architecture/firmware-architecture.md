# Firmware architecture

How the OpenVelo firmware for the GEOID CC700 Pro is built and how it works while it runs.

- Written from the code in `app/main/`, state of 2026-12-28 (version 0.4.0 plus the bike radar).
- [overview.md](overview.md) describes the layers planned at the start of the project. This page describes what the firmware does today. Where they differ, this page is the current one.
- The diagrams use Mermaid, a text format that GitHub and many editors draw as pictures.

Contents: [1. Overview](#1-overview) · [2. Hardware](#2-hardware) · [3. Software parts](#3-software-parts) · [4. Start-up](#4-start-up) · [5. Tasks](#5-tasks) · [6. From a sensor to the screen](#6-from-a-sensor-to-the-screen) · [7. A ride](#7-a-ride) · [8. Map and navigation](#8-map-and-navigation) · [9. Radios](#9-radios) · [10. Storage](#10-storage) · [11. Internal flash and updates](#11-internal-flash-and-updates) · [12. Memory](#12-memory) · [13. USB and power](#13-usb-and-power) · [14. Build, simulator and tests](#14-build-simulator-and-tests) · [15. Where to look in the code](#15-where-to-look-in-the-code)

## 1. Overview

The device has two processors.

- The **ESP32-S3** is the main one. OpenVelo runs here: screen, maps, rides, Wi-Fi and Bluetooth.
- The **nRF** is a second, smaller processor. It handles the keys, the power, the ANT+ radio (the radio used by bike sensors), the barometer, the clock and the buzzer. OpenVelo does **not** replace its firmware. It only exchanges messages with it.

```mermaid
flowchart LR
    rider([Rider])
    sensors([ANT+ sensors])
    sats([Satellites])
    phone([Phone])
    net([Wi-Fi network])
    pc([Computer])

    subgraph device[GEOID CC700 Pro]
        nrf[nRF co-processor]
        gnss[GPS receiver]
        esp[ESP32-S3<br/>OpenVelo]
        lcd[Screen and touch]
        emmc[(eMMC storage)]
    end

    rider -->|keys| nrf
    rider <-->|touch, picture| lcd
    sensors -->|ANT+| nrf
    sats --> gnss
    nrf <-->|messages| esp
    gnss -->|position| esp
    esp <--> lcd
    esp <--> emmc
    phone <-->|Bluetooth, Wi-Fi| esp
    net <-->|maps, updates, time| esp
    pc <-->|USB| esp
```

The basic rules of the design:

1. **The original firmware stays on the device.** OpenVelo uses one of the two application slots and never writes the other.
2. **All files written by OpenVelo are in one folder**, `openvelo/`, on the eMMC (the built-in storage).
3. **Only one task draws.** The others work in the background, so a slow operation does not block the screen.
4. **Logic is kept apart from hardware where possible**, so that it can be tested on a computer.

## 2. Hardware

```mermaid
flowchart TB
    subgraph S3[ESP32-S3, 2 cores, 240 MHz]
        ram[Internal RAM]
        psram[8 MB PSRAM]
        radio[Wi-Fi and Bluetooth LE]
    end
    flash[(16 MB flash<br/>programs)]
    emmc[(eMMC, 7.65 GB<br/>maps, rides, settings)]
    lcd[ST7789 screen<br/>240 x 320]
    touch[CST328 touch]
    bl[Backlight]
    gps[Airoha AG3352Q<br/>GPS receiver]
    nrf[nRF co-processor]
    parts[Keys, battery, power, ANT+ radio,<br/>barometer, thermometer, light sensor,<br/>clock, buzzer]
    usb[USB-C]

    S3 --- flash
    S3 ---|SDMMC, 4 bits| emmc
    S3 ---|8-bit parallel bus| lcd
    S3 ---|I2C| touch
    S3 ---|GPIO 45, PWM| bl
    S3 ---|UART0| gps
    S3 ---|UART2, 115200 baud| nrf
    S3 --- usb
    nrf --- parts
    nrf -.->|switches the power of| gps
```

| Part | Connection | Code |
|---|---|---|
| Screen | 8-bit parallel bus, data sent by DMA (a copy made without the processor) | `lcd.c` |
| Touch | I2C, a two-wire bus: GPIO 21 and 12 | `touch.c` |
| Backlight | GPIO 45. PWM: it is switched on and off very fast to set the brightness | `backlight.c`, `ov_autobl.c` |
| nRF | UART2, a serial line: GPIO 42 and 41 | `nrf_link.c` |
| GPS receiver | UART0: GPIO 1 and 0 | `gps.c` |
| eMMC | SDMMC, 40 MHz, or 20 MHz if the faster speed does not work | `sdcard.c` |

Pins are in `board.h`, `board_c606pro.h` and `board_cc700pro.h`. What was checked on a real device and what is only reported by others is in the [hardware notes](../hardware/README.md).

### Messages with the nRF

Every message is one frame:

| Byte | Content |
|---|---|
| 0 | `0xA5`, start |
| 1 | N = length of the data + 4 |
| 2 | `0x6F`, fixed |
| 3 | direction (`0xF1` from the ESP32-S3) |
| 4 | type: 1 = question, 2 = set |
| 5 | command |
| 6 … | data |
| last 2 | CRC16, a number that shows whether the frame arrived without errors |

A frame with a wrong CRC is discarded: the reader moves on by one byte and looks for the next start.

## 3. Software parts

The firmware is one program, built on ESP-IDF 5.4.2 (Espressif's development kit), FreeRTOS (which runs several tasks at once) and LVGL 9 (the library that draws the interface).

```mermaid
flowchart TB
    subgraph UI[Interface]
        ui[ui.c<br/>ride pages, warnings, messages]
        pages[ov_pages.c<br/>menus and settings]
        home[ov_home.c<br/>Home]
        dp[datapage.c<br/>data pages]
        bar[ov_radarbar.c<br/>cars on the edge]
    end
    subgraph LOGIC[Ride logic]
        ride[ride.c<br/>ride states]
        stats[stats.c, trip.c, health.c<br/>averages, laps, zones]
        fields[fields.c<br/>all values that can be shown]
        track[tracklog.c<br/>ride recording]
    end
    subgraph NAV[Map and navigation]
        map[mapview.c, mapfile.c]
        route[route.c]
        nav[ov_nav.c, ov_turns.c]
        back[ov_back.c, ov_router.c]
        climb[ov_climb.c]
    end
    subgraph CONN[Connections]
        ant[ant.c, ov_radar.c, shifting.c]
        wifi[ov_net.c, ov_mapnet.c,<br/>ov_upload.c, wifi_aid.c]
        ble[ov_ble.c, ov_notify.c]
        upd[ov_update.c]
    end
    subgraph DATA[Data]
        config[config.c]
        store[ov_store.c, ov_slot.c]
    end
    subgraph DRV[Drivers]
        drv[lcd.c, touch.c, nrf_link.c, gps.c,<br/>sdcard.c, usb_msc.c, backlight.c]
    end
    base[ESP-IDF, FreeRTOS, LVGL]

    UI --> LOGIC
    UI --> NAV
    UI --> CONN
    LOGIC --> DATA
    NAV --> DATA
    CONN --> DATA
    LOGIC --> DRV
    NAV --> DRV
    CONN --> DRV
    DATA --> DRV
    DRV --> base
```

`main.c` starts the parts and connects them. The groups above are a way to read the code: the source files are all in one folder, and the compiler does not enforce the borders. Some calls also go the other way, for example the ride logic tells the interface that the state has changed.

The names help to find the origin of a file:

- **no prefix** (`gps.c`, `mapview.c`): from the c606-oss project, in most cases modified. See [UPSTREAM.md](../../UPSTREAM.md);
- **`ov_` prefix**: written for OpenVelo;
- **`.inc`**: a part of a larger source file, or a table such as the translations in `ov_tr.inc`.

A few parts are in `firmware/components/`: style and icons (`ui_engine`), climb detection and GPX reading (`nav`).

## 4. Start-up

```mermaid
sequenceDiagram
    participant M as main.c
    participant S as eMMC
    participant U as Interface
    participant N as nRF
    participant G as GPS

    M->>M: prepare backlight (dark), screen, touch
    M->>S: open the storage
    S-->>M: settings
    M->>U: start LVGL and create the screens
    M->>N: open the serial line
    M->>G: open the serial line
    M->>N: "power on" and "why did we start?"
    par while the files are loading
        N-->>M: reason: key or cable
        M->>U: logo, or the "In carica" (charging) screen
    and
        M->>S: put downloaded maps in place
        M->>S: open maps and route
        M->>S: is there an interrupted ride?
    end
    M->>M: main loop, once a second
    Note over M,N: after about 8 s: connect the paired sensors
```

Three details:

- **The screen stays dark** until the nRF says why the device started. If the cable started it, the charging screen appears instead of the logo. If no answer comes within a set time, the screen lights anyway.
- **Sensors wait about 8 seconds.** After the power-on command the nRF closes its sensor channels. A connection made too early would be lost.
- **An interrupted ride** (for example after an empty battery) is found here, and the rider can recover or discard it.

## 5. Tasks

A task is a part of the program that runs at the same time as the others. A higher priority number runs first.

```mermaid
flowchart LR
    subgraph HIGH[Short work, must not wait]
        t1[nrf_link: 10<br/>frames from the nRF]
        t2[gps: 9<br/>position]
    end
    subgraph SCREEN[Screen]
        t3[lvgl: 5, on core 1<br/>draws, reads the touch]
    end
    subgraph BG[Background]
        t4[mapview: 2<br/>draws the map]
        t5[ov_nav: 2<br/>finds turns]
        t6[ov_back: 2<br/>way back to the route]
        t7[townsign: 2<br/>town names]
        t8[dbglog: 1<br/>technical log]
    end
    subgraph TEMP[Only when needed]
        t9[wifi_aid: 5]
        t10[mapnet, ov_scan: 4]
        t11[upload, netkeep, autosync]
        t12[install: highest]
    end
    mainl[main loop<br/>once a second]

    HIGH -->|values| SCREEN
    BG -->|finished results| SCREEN
    mainl --> SCREEN
```

The **main loop** does the regular work once a second: it feeds the automatic pause, writes one point of the ride, updates calories and zones, looks after the sensors and decides whether to use the Wi-Fi.

The Bluetooth and Wi-Fi libraries have their own tasks as well.

### Sharing data safely

- **The interface lock.** LVGL can be used by one task at a time. Any task that touches the screen must take this lock first (`ui_lock()`).
- **Short locks for values.** Data written by one task and read by another, such as the cars seen by the radar, is copied under a very short lock.
- **Results are handed over complete.** The map is drawn into a separate picture. The interface copies it only when it is finished.

## 6. From a sensor to the screen

Example: a heart rate strap.

```mermaid
sequenceDiagram
    participant H as Strap
    participant N as nRF
    participant L as nrf_link task
    participant A as ant.c
    participant S as stats.c
    participant P as Data page (LVGL)
    participant T as tracklog.c

    H->>N: ANT+ radio
    N->>L: frame with 8 raw bytes
    L->>L: check the CRC
    L->>A: decode the page
    A->>S: 142 bpm
    Note over S: current, minimum,<br/>maximum, average
    loop every 0.5 s
        P->>S: read the value through fields.c
        P->>P: draw it if it changed
    end
    loop every second while riding
        T->>A: read the value
        T->>T: write it in the FIT file
    end
```

Every value a page can show has a number in `fields.h`. A page stores only which field goes in which cell, so **a new value usually needs a new field and not a new screen**. The speed comes from the wheel sensor when it is connected, otherwise from the GPS.

### Bike radar

*Tried only with made-up cars in the simulator, not yet with a real radar.*

```mermaid
flowchart LR
    r([Radar]) -->|ANT+| n[nRF] --> a[ant.c]
    a --> d[ov_radar.c<br/>distance and speed<br/>of up to 8 cars]
    d --> b[ov_radarbar.c<br/>every 0.2 s]
    b --> dots[Dots on the right edge]
    b --> tone[Tone]
    d -->|no data for 2 s, or error| w["Red ! and warning"]
    a -->|once a second| log[Technical log]
```

## 7. A ride

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Riding: start
    Riding --> Paused: Pause in the ride menu
    Riding --> AutoPaused: standing still
    AutoPaused --> Riding: moving again
    AutoPaused --> Paused: Pause in the ride menu
    Paused --> Riding: resume key
    Riding --> Idle: end the ride
    Paused --> Idle: end the ride
    AutoPaused --> Idle: end the ride
    note right of Paused
        A pause made by hand
        never ends by itself
    end note
```

In the code there are three states (`RIDE_IDLE`, `RIDE_RIDING`, `RIDE_PAUSED`). The automatic pause is `RIDE_PAUSED` with a flag. The menu of the ride opens over a ride that goes on; opening it does not change the state.

While riding, `tracklog.c` writes one record a second to a FIT file, the standard format for sport activities. Every 10 records it forces the data onto the eMMC, so **a sudden power loss costs about 10 seconds of the ride**. The end of the ride adds the totals and the final check number.

## 8. Map and navigation

```mermaid
flowchart TB
    gps[Position] --> rt[route.c<br/>where am I on the route?]
    gpx[(GPX route)] --> rt
    gpx --> cl[ov_climb.c<br/>finds the climbs]
    maps[(.map<br/>drawing data)] --> mv[mapview task<br/>draws in the background]
    gps --> mv
    rt --> mv
    mv --> scr[Map page]
    rt --> nv[ov_nav task<br/>next turn, checked<br/>with the roads in the map]
    maps --> nv
    nv --> card[Turn card and tone]
    rt --> bk[ov_back task<br/>way back, when more than<br/>50 m away for 5 s]
    roads[(.ovroads<br/>road network)] --> bk
    bk --> mv
    bk --> card
    cl --> prof[Climb page and profiles]
    rt --> prof
    towns[(.ovtowns)] --> sign[Town sign]
    gps --> sign
```

- **Map.** Mapsforge files, an open format for offline vector maps. "Vector" means that the file holds lines and names, not pictures, so the map can be drawn at any zoom level. At most 4 map files are open at once.
- **Turns.** The firmware compares the bends of the route with the roads in the map. A bend in a road without a junction is not announced as a turn.
- **Way back.** When the rider leaves the route, the firmware searches the road network for the quickest way back to it. It does not calculate a complete route from A to B.
- **Climbs.** They are calculated on the device from the heights in the GPX file.

More: [map-distribution.md](map-distribution.md), [ovroute-format.md](ovroute-format.md), [climb-detection.md](climb-detection.md).

## 9. Radios

### Wi-Fi: one user at a time

Several functions need the Wi-Fi. Each one must reserve it first (`ov_net_claim()`), so that two functions never control it together.

```mermaid
flowchart TB
    subgraph users[Functions that reserve the Wi-Fi]
        a[Time and GPS help data]
        b[Search for networks]
        c[Maps and updates]
        d[Page for the phone]
        e[Idle link<br/>gives way to all the others]
    end
    users --> gate{ov_net.c<br/>is it free?}
    gate -->|yes| radio[Wi-Fi radio]
    gate -->|no| wait[Refused, or waits]
    radio --> home[Joins a saved network]
    radio --> own[Creates its own network<br/>only for the phone page]
```

The idle link closes when a ride starts. With this link the device can update the time, the GPS help data (it makes the first position faster) and check once a day for a new version. It never installs a version by itself.

### Bluetooth

It is used for phone notifications. An iPhone uses Apple's own notification service (ANCS). An Android phone uses an app that writes to a service offered by the device. The pairing key is saved in `openvelo/ble/`. The notifications of the last 24 hours (`ov_notelog.c`) are kept in PSRAM and in `openvelo/cache/notifications.bin`, the chosen apps in `openvelo/config/notify-apps.txt`; both are written about 10 seconds after a change, and before power off.

**The ride for the phone app** (`ov_live.c`, sent by `ov_blefile.c`). A paired phone can ask once per connection to be told how the ride goes: start, pause and end, and the position every few seconds if it wants. The main loop looks about once a second if there is something to tell. Nothing is sent to a phone that has not asked, and nothing is read from or written to the storage.

### ANT+

The radio is in the nRF. The ESP32-S3 asks for a channel for each kind of sensor, at most 8, and receives the raw data. All decoding is in OpenVelo.

## 10. Storage

```
eMMC
├── MAP/, CONFIG/, ...     folders of the original firmware: only read
└── openvelo/              the only folder OpenVelo writes
    ├── LAYOUT             marks the folder as ours
    ├── config/            settings, pages, sensors, Wi-Fi networks
    ├── rides/             recorded rides (FIT)
    ├── routes/            routes to follow (GPX)
    ├── maps/              .map, .ovroads, .ovtowns
    ├── logs/              technical log, 10 files at most
    ├── update/            downloaded firmware
    ├── cache/             data that can be made or downloaded again
    └── ble/               pairing key of the phone
```

If `openvelo/LAYOUT` is missing or wrong, OpenVelo writes nothing. It creates the folder only after the owner confirms it on the screen.

**Settings are kept in two copies**, for example `settings-a.bin` and `settings-b.bin`. A save always replaces the older copy, so the newest good one is never opened for writing:

```mermaid
sequenceDiagram
    participant C as config.c
    participant A as settings-a (no. 7)
    participant B as settings-b (no. 8)
    C->>A: write the new settings as no. 9
    C->>A: read back and check
    Note over C,B: If the power fails during the write, copy a is damaged<br/>and copy b (no. 8) is used
```

> The folders `config/` and `ble/` hold Wi-Fi passwords and the pairing key. Leave them out of copies you share.

Full rules: [emmc-file-policy.md](emmc-file-policy.md).

## 11. Internal flash and updates

The flash holds the programs. This is the layout **on the device**. The file `app/partitions.csv` has other addresses and is used only to check the size during the build.

| Partition | Address | Content | Written by OpenVelo |
|---|---|---|---|
| `nvs` | `0x9000` | settings of the original firmware | never |
| `otadata` | `0xD000` | which program starts | never |
| `phy_init` | `0xF000` | radio data | never |
| `coredump` | `0x10000` | crash data | never |
| **`ota_0`** | **`0x20000`** | **OpenVelo** | **only during an update** |
| `ota_1` | `0x7F0000` | original firmware | never |

An installation from a computer is a separate operation and can also change `otadata`, to select the program that starts. See [install.md](../guide/install.md).

```mermaid
flowchart TB
    check[Look for a new version] --> show[Show version and notes]
    show --> ok1{Rider agrees?}
    ok1 -->|no| stop([Nothing changes])
    ok1 -->|yes| down[Download to the eMMC]
    down --> verify{Signature, checksum,<br/>board and size correct?}
    verify -->|no| stop
    verify -->|yes| ok2{Rider confirms?<br/>Battery sufficient?}
    ok2 -->|no| stop
    ok2 -->|yes| erase[Erase the first block of ota_0]
    erase --> write[Write and read back all the others]
    write --> first[Write the first block last]
    first --> restart([Restart])
```

The first block contains the header that makes the program valid. It is written last, so a half-written program is never started. In that case the device is expected to start the original firmware. **This has not been tried on the device with a real power cut during the write.** Details: [ADR 010](../adr/010-self-update.md).

## 12. Memory

| Memory | Size | Used for |
|---|---|---|
| Internal RAM | 341,760 bytes for data, 198,819 of them reserved at build time | task stacks, screen buffers, radios |
| PSRAM | 8 MB, slower | interface objects, map picture, route points, network buffers |
| Program slot | 8,192,000 bytes, 2,577,376 used (31%) | the firmware |

**Internal RAM is the scarce resource**, mostly because of the Wi-Fi. For this reason:

- the interface objects are in PSRAM (`ov_lvmem.c`);
- requests above 64 bytes may go to PSRAM, and 64 KB of internal RAM is kept for the parts that need it;
- the screen is drawn in strips of 30 lines and not as a whole picture.

The code is compiled for small size, except the map drawing (`mapfile.c`, `mapview.c`, `mapnames.c`), which is compiled for speed. Budgets: [memory-performance-budget.md](memory-performance-budget.md).

## 13. USB and power

**USB has two uses, never at the same time.** Normally it is a serial console, also used to install from a computer. In "USB drive" mode the computer sees the eMMC as a disk.

```mermaid
stateDiagram-v2
    Normal: Normal use (serial console)
    Disk: USB drive
    Normal --> Closing: rider turns on USB drive
    Closing --> Disk: ride, maps and logs closed,<br/>storage released
    Disk --> Restart: rider leaves the mode
    Restart --> Normal
```

Only one side may write to the storage at a time. For this reason the device closes all its files first, and restarts at the end.

**Power.** The nRF switches the power on and off. To turn off, OpenVelo saves the pages, plays the tone, closes the ride and the log, and then sends the command to the nRF. The screen can turn off by itself after some time without touches, but not while riding. The device can turn off by itself only when there is no ride, not even a paused one.

## 14. Build, simulator and tests

```mermaid
flowchart LR
    src[Source code<br/>app/main]
    src --> x[GCC 14.2 for ESP32-S3<br/>ESP-IDF 5.4.2]
    src --> h[GCC for the computer]
    x --> bin[openvelo_cc700pro.bin] --> dev([Device])
    h --> sim[Simulator<br/>in the browser]
    h --> unit[Tests of single modules]
    shim[Replacements for<br/>the hardware<br/>sim/app/shim] --> sim
    fake[Simulated GPS, sensors,<br/>radar and cars<br/>sim_app.c] --> sim
    sim --> pt[Page tests<br/>sim/app/*_page_test.py]
```

The simulator compiles **the same interface and logic files** as the device. It replaces the drivers and the network.

| The simulator can show | It cannot show |
|---|---|
| screens, menus, translations | radio range and connection problems |
| map, turns, climbs | real speed and memory limits |
| values from made-up sensors | behaviour of the nRF and of the GPS receiver |

| Command | Result |
|---|---|
| `tools/app_build/run.sh` | the firmware, in `build/app/b/` |
| `sh sim/app/build.sh` | the simulator, in `build/appsim/` |
| `make check` | the main tests |
| `make radar-page-test` | one of the page tests, run separately |

## 15. Where to look in the code

| I want to change… | Start from |
|---|---|
| a value on the data pages | `fields.h`, `fields.c`, then `datapage.c` |
| a menu or a setting | `ov_pages.c`, `config.h` |
| a text or a translation | `ov_tr.inc` |
| what a key does | `ov_keyflow.c`, `ov_keys.c` |
| a new kind of sensor | `ant.c`, `ov_sensrun.c` |
| the look of the map | `mapview.c`, and `tools/maps/` for its content |
| turn directions | `ov_turns.c` (finds them), `ov_nav.c` (shows them) |
| the ride file | `tracklog.c`, `fit.c` |
| warnings at the top of the screen | `ui.c` |
| the page opened by the phone | `ov_upload.c` |
| pins and hardware | `board_cc700pro.h`, `board_c606pro.h`, `board.h` |
