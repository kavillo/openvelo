# OpenVelo (kavillo's fork)

> **This is an unofficial, modified fork of [OpenVelo](https://github.com/FAKKIUZ/openvelo) by [FAKKIUZ](https://github.com/FAKKIUZ).**
> It is a personal version and is not maintained or endorsed by the original project.
> For the official firmware, its releases and its support, go to the [original repository](https://github.com/FAKKIUZ/openvelo).

OpenVelo is an independent, open-source firmware for the **GEOID CC700 Pro** bike computer.

## About this fork

**Thank you** to FAKKIUZ, who created OpenVelo and shares it as free software, and to all its contributors. Nearly all of the code here is their work.
Thanks also to Vitalii Tomin (HighwayStar) and the contributors of [c606-oss](https://github.com/HighwayStar/c606-oss), on which OpenVelo is built. If you find this firmware useful, please support the original projects.

### What this fork changes

The changes are on the branch [`my-changes`](https://github.com/kavillo/openvelo/tree/my-changes). They were made from December 2026, starting from OpenVelo 0.4.0, and include the original code up to 30 December 2026 (0.5.1 and the changes just after it). This list has only what this fork adds: the work of the original project is in its own [README](https://github.com/FAKKIUZ/openvelo#readme) and history. *(simulator)* means: not yet confirmed on the device or on a real ride. The pictures are of the simulator, with made-up rides, sensors and messages; map data © OpenStreetMap contributors.

**Phone and notifications**

- **Last 24 hours**: the device keeps the newest 50 notifications for a day, with the full text up to about 1000 characters from an iPhone. Swipe down from the top bar to open the list, also during a ride.
- **Only chosen apps**: show and keep only the notifications of the apps you switch on, for example WhatsApp. Phone calls have their own switch.
- **Files over Bluetooth**: a paired phone can copy the rides from the device and send routes to it. It is used by the [iPhone app](#iphone-app-and-website).
- **The ride while it goes on**: a paired phone that asks for it is told when a ride starts, pauses and ends, and the position and the main numbers every few seconds. The iPhone app uses it for live tracking.
- **Phone transfer over Wi-Fi**: an option keeps the same password every time. The web page has a new look, day and night, and shows the names in use.

| Last 24 hours | One notification | Only chosen apps |
|:--:|:--:|:--:|
| ![List of notifications](docs/guide/images/fork-notifications.png) | ![The whole text of a notification](docs/guide/images/fork-notification.png) | ![A switch for each app](docs/guide/images/fork-notification-apps.png) |

**Navigation**

- **Straight on**: a card also at crossings where the route goes straight and there are roads on both sides *(simulator)*. The original stays silent there when the road keeps its name; this fork tells every crossing.
- **Turn cards and zoom at turns** can be switched off for each activity. The yellow card of the way back to the route then stays closed too.

**Map**

- **Direction on the route**: the line of the route is wider, with white arrows from side to side that show which way to go *(simulator)*. In the original the arrows are very small.
- **Whole route**: a button can show all of it during a ride, and the usual map again with a second press *(simulator)*. Choose the button in Settings > Buttons. Zoom out to 5 km on the scale bar.
- **Long routes**: choosing a route with thousands of points takes much less time: less than 2 seconds instead of more than 9 for a route with 7,000 points and no waypoints.
- **Way back to the route in cities**: the search reads the road file far less, so it takes less time *(not yet measured on the device)*.

| Whole route |
|:--:|
| ![Map with the whole route](docs/guide/images/fork-whole-route.png) |

**Ride and data pages**

- **Menu during a ride**: the right button opens a menu and the ride goes on. Pause is a button in the menu.
- **Settings during a ride**: change the data pages and most settings without ending the ride.
- **Elevation field**: the elevation of the route, or of the ride so far. Tap it to see all of it, 1 km or 150 m.

| Menu during a ride | Elevation: the route | Elevation: next 1 km |
|:--:|:--:|:--:|
| ![Menu, with the ride still recording](docs/guide/images/fork-ride-menu.png) | ![Elevation field with the whole route](docs/guide/images/fork-elevation-route.png) | ![Elevation field with the next kilometre](docs/guide/images/fork-elevation-1km.png) |

**Home, buttons and lists**

- **Home**: the whole screen shows the activity in use, in its colour. A long press opens the list to choose another.
- **Go to the ride**: a new choice for the buttons. It closes all the open pages at once and shows the ride again *(simulator)*.
- **Lists**: a touch that scrolls a list, or stops it, no longer opens a row by mistake.

| Home | Choose an activity | Go to the ride |
|:--:|:--:|:--:|
| ![Home in the colour of the activity](docs/guide/images/home.png) | ![List of the activities](docs/guide/images/fork-activities.png) | ![The choices for a button](docs/guide/images/fork-buttons.png) |

**Sensors**

- **Activity from the sensors**: a sensor can suggest an activity when the device is turned on, for example one for each bike. When you choose an activity on Home, the device warns you if the sensors of another one are connected.
- **Two sensors of the same kind**, such as the shifters of two bikes, can both be paired.
- **Bike radar**: an ANT+ radar shows the cars behind on the edge of the ride pages, with a tone *(simulator; do not rely on it for your safety)*.

| Sensors | Sensor settings | Sensor found | Bike radar |
|:--:|:--:|:--:|:--:|
| ![Two shifters, each with its activity](docs/guide/images/fork-sensors.png) | ![Settings of a sensor, with the suggested activity](docs/guide/images/fork-sensor.png) | ![Question: switch to Gravel?](docs/guide/images/fork-sensor-found.png) | ![Three cars on the right edge](docs/guide/images/fork-radar.png) |

**For developers**

- **Simulator**: a new page, with made-up sensors, cars and phone notifications.
- **[Firmware architecture](docs/architecture/firmware-architecture.md)**: a document with diagrams.

### iPhone app and website

Two companion projects work with this fork. Their code is not public for now. **The firmware does not need them.**

| | iPhone app | Website |
|---|---|---|
| **Rides** | copies them from the device over Bluetooth | shows the rides that the app sends: map, altitude profile, distance, time, climbing |
| **Routes** | sends GPX files to the device over Bluetooth | upload a GPX file here; the app takes it and sends it to the device |
| **Sharing** | sends a ride to Strava with your own Strava account; shares the FIT file | downloads the FIT and GPX files |
| **Live tracking** | off until you switch it on; sends your position and numbers during a ride, also with the iPhone locked | shows the ride on a map while it goes on, and for 24 hours after; a private link lets others follow that ride without an account |
| **App closed** | iOS wakes it when the device connects or a ride ends: it gets the new rides, and sends new routes | |
| **Runs on** | iPhone with iOS 17 or later | your own server, with Docker |
| **Users** | one phone paired with the device | several, each with a name and password and their own rides and routes |

The path is: device ↔ Bluetooth ↔ iPhone app ↔ Internet ↔ website. The device never talks to the website itself. Files are not copied during a ride. Live tracking needs the iPhone with you, with mobile data, and it is not a safety system.

### More details

See the [user guide](docs/guide/user-guide.md) for details, and the [full list of changes](https://github.com/FAKKIUZ/openvelo/compare/main...kavillo:openvelo:my-changes).

**Before you use it**

- Most of these changes have been tested mainly in the simulator, and on one device only.
- This fork has no releases of its own. The [install guide](docs/guide/install.md) downloads the original firmware; to use this version, [build it yourself](#build-and-test-host).
- **The update function on the device installs the original OpenVelo releases.** An update from there removes the changes of this fork.
- Please do not report problems of this fork to the original project, unless they also happen with the original firmware.

The rest of this page comes from the original project, with small changes where this fork differs.

> **Status: early release (0.4.x).** OpenVelo runs on a real CC700 Pro, but it is young software: expect rough edges.
> Installing it replaces the application slot of your device. **Make a verified backup first** ([guide](docs/guide/backup.md)) and know how to [go back](docs/guide/restore.md).
> The install procedure has been used on one unit only.
>
> **No warranty, no liability.** You install and use OpenVelo entirely at your own risk. The authors and contributors accept no responsibility or liability for any damage, data loss, malfunction, voided warranty or other harm to your device or to anything else, however it happens. See also the [licence](LICENSE) (GPL-3.0, sections 15 and 16: no warranty, limitation of liability).

| Home | Data page | Map | Climb |
|:--:|:--:|:--:|:--:|
| ![Home](docs/guide/images/home.png) | ![Data page with a turn card](docs/guide/images/ride-turn-card.png) | ![Map with a route](docs/guide/images/ride-map-day.png) | ![Climb page](docs/guide/images/climb.png) |

*Screenshots of the simulator, not of a device; made-up ride, map data © OpenStreetMap contributors.*

## What it does

- **Data pages**: per-activity pages on a grid of cells, with several layouts and a field per cell: values, graphs, zone bars, route and climb profiles, next turn. You edit them on the device.
- **Offline maps** in the Mapsforge format, with street and town names and points useful on a ride. Maps for Italy and other countries: [openvelo-maps](https://github.com/FAKKIUZ/openvelo-maps), also downloadable from the device over Wi-Fi.
- **Routes from GPX**, turn guidance, and a way back to the route when you leave it.
- **ClimbPro-style climbs**: profile, gradient and remaining ascent while you ride.
- **Recording** to standard FIT files, ride history with a map, statistics and laps, bikes, activities, ANT+ sensors, heart-rate and power zones.
- **Phone notifications** over Bluetooth: iPhone without any app, Android with the companion app [OpenVelo Notify](android/README.md) (APK in the [Releases](https://github.com/FAKKIUZ/openvelo/releases)).
- **Phone transfer** over Wi-Fi (routes in, rides out), day and night themes, Italian, English, Spanish, French, German, Czech and Russian.
- **Updates from the device**: signed releases from the [original repository](https://github.com/FAKKIUZ/openvelo/releases), not from this fork, checked and installed only when you ask.
- **Your data stays yours**: OpenVelo writes only inside the `openvelo/` folder on the device's eMMC, and the original firmware can be put back.

## Guides

| | |
|---|---|
| [Back up before installing](docs/guide/backup.md) | complete flash and eMMC copy, how to check it |
| [Install](docs/guide/install.md) | what to download, the commands, first start, updates |
| [Go back to the original software](docs/guide/restore.md) | restore, and what to do if something goes wrong |
| [User guide](docs/guide/user-guide.md) | keys, pages, maps, routes, climbs, sensors, settings |
| [Maps](docs/guide/maps.md) | where to get them and how to install them |

Only the **GEOID CC700 Pro** is supported. Other models are not.

## Non-negotiable safety requirement

The original GEOID firmware and all data on the device must always be fully recoverable.
No tool or procedure in this project may modify a device without a complete, verified backup,
a verified restore procedure and the owner's explicit authorisation.
See [docs/architecture/device-safety-and-recovery.md](docs/architecture/device-safety-and-recovery.md).

## Relationship to other projects

This repository is a fork of [FAKKIUZ/openvelo](https://github.com/FAKKIUZ/openvelo) (GPL-3.0-or-later); see [About this fork](#about-this-fork).

The application base and the hardware layer (display, touch, nRF link, GNSS, storage, ANT+, FIT, Mapsforge reader) build on the reverse-engineering work in
[HighwayStar/c606-oss](https://github.com/HighwayStar/c606-oss) (GPL-3.0-or-later). Please credit and support it.
Maps: [openvelo-maps](https://github.com/FAKKIUZ/openvelo-maps). On top of that this project adds maps with names and points of interest, GPX routes and rejoin, climb analysis, Wi-Fi and phone transfer, history, activities and self-update.
See [CREDITS.md](CREDITS.md), [UPSTREAM.md](UPSTREAM.md) and [NOTICE](NOTICE).

This project is **not affiliated with GEOID, Magene or Onelap**. Use of third-party names is only to identify compatible hardware.

## Repository layout

| Path | Purpose |
|---|---|
| `app/` | the firmware that runs on the device (c606-oss base plus OpenVelo code) |
| `firmware/` | clean modules: `core`, `nav`, `ui_engine`, `hal_esp32s3` |
| `android/` | OpenVelo Notify, the Android companion app for phone notifications |
| `sim/` | host simulators of the interface (`sim/app/`, `sim/preview/`) |
| `schemas/` | JSON Schemas for configuration, widgets, profiles, data manifests |
| `tools/` | Developer scripts (reference fetch, build, test) |
| `test/` | Host tests |
| `installer/`, `desktop/` | placeholders: no installer or desktop tool yet |
| `docs/guide/` | user guides |
| `docs/` | architecture, ADRs, hardware notes, licence audit |

## Known limits

OpenVelo 0.5.x is early software. Be aware of these before you install it:

- Tested on **one unit** and one install procedure. Other hardware revisions and original-firmware versions are untested ([compat](compat/compat.json) lists them as `untested`).
- Several features have been tried only in the simulator, or only briefly on a device. Do not rely on any of them for something important.
- Wi-Fi can be unstable: the device has little free internal RAM. The phone transfer page is in Italian or English only.
- English, Spanish, French, German, Czech and Russian texts are drafts and need review.
- Sensors, power calibration and sound are not fully verified on a device. The device itself does not connect to Strava; the [iPhone app](#iphone-app-and-website) can send rides there.
- Bluetooth is used for phone notifications and for the files of the iPhone app, not for sensors. It has been tried with one iPhone and one Android phone, not during a ride. The Android app is not in a store: Play Protect blocks its install until you turn it off for a moment.
- Much of what is new in 0.4.0 and 0.5.0 has been tried only on a computer or indoors, not on a ride. From 0.4.0: turn cards for close turns, the wrong way warning, route colours, the new cells of the data pages. From 0.5.0: roundabouts, the map that moves at every position (its battery use has not been measured), the new calorie estimate, the gradient recorded on slow climbs.
- Rejoin, the arrival popup and changing route during a ride have not been tried on the road yet.
- Climb thresholds are provisional.
- A power cut during a self-update has not been tested.
- Maps for many countries are built by the maintainer, not for every country on every release.
- Installing needs a PC with `esptool` and a manual backup; there is no installer yet.

Never apply a vendor (GEOID) firmware update after installing OpenVelo.

## Build and test (host)

You need `git`, `python3`, a C compiler and `podman` (the device build runs in the ESP-IDF container `docker.io/espressif/idf:v5.4.2`). The build itself runs without a network, so fetch the pinned sources first, in this order:

```sh
tools/fetch_lvgl.sh       # LVGL v9.2.2, commit checked
tools/fetch_tinyusb.sh    # esp_tinyusb 1.7.6~2 and tinyusb 0.21, hashes checked (uses the container)
make test                 # host unit tests
make check                # tests, policy checks and simulator reference images
tools/app_build/run.sh    # device application into build/ (container; it never flashes a device)
```

The interface simulator (`sim/app/run.sh`, http://127.0.0.1:8701/) also needs map files that are not in this repository; see [docs/guide/maps.md](docs/guide/maps.md).

## Reporting problems

If the problem also happens with the original firmware, open an issue in the [original repository](https://github.com/FAKKIUZ/openvelo/issues). Say which firmware version you run, what you did, and what you expected. **Never post a device backup, a vendor firmware image or personal ride data.** Security problems of the original firmware: use "Report a vulnerability" on the Security tab of the original repository; see [SECURITY.md](SECURITY.md).

## Licence

GPL-3.0-or-later, the same licence as the original project. See [LICENSE](LICENSE) and [NOTICE](NOTICE).

OpenVelo is Copyright (C) 2026 the openvelo contributors. The changes in this fork are Copyright (C) 2026 kavillo, under the same licence. All original copyright notices are kept.
