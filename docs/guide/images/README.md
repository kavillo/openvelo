# Screenshots used by the guides

Taken from the **simulator** (`sim/app/guide_shots.py`), not from a device: made-up rides and position, OpenStreetMap map data (© OpenStreetMap contributors). English, day theme unless the name says night. Each file is 240x320.

**When a screen below changes, retake the pictures** (`sh sim/app/build.sh && sim/app/run.sh`, stop the server, then `python3 -B -I sim/app/guide_shots.py`; 3 to 4 minutes) and look at every file before you commit. The clock and battery in the status bar are the simulator's. Also record the change in `docs/STATO.md`.

| File | Screen | Used in |
|---|---|---|
| `first-start-language.png` | first start: language | install.md |
| `first-start-storage.png` | first start: prepare the storage (card without `openvelo/`) | install.md |
| `home.png` | Home | README.md (twice), user-guide.md |
| `history.png` | History | user-guide.md |
| `settings.png` | Settings, top of the list | user-guide.md |
| `settings-map.png`, `settings-map-end.png` | Settings > Map | maps.md |
| `ride-turn-card.png` | data page with the turn card | README.md, user-guide.md |
| `ride-map-day.png`, `ride-map-night.png` | map with route, day and night | README.md, user-guide.md, maps.md |
| `climb.png` | climb page | README.md, user-guide.md |
| `fork-activities.png` | list of activities, from a long press on Home | README.md |
| `fork-buttons.png` | Settings > Buttons, choices of a button | README.md |
| `fork-elevation-route.png`, `fork-elevation-1km.png` | elevation field, whole route and next 1 km | README.md |
| `fork-notifications.png`, `fork-notification.png`, `fork-notification-apps.png` | last 24 hours, one notification, chosen apps | README.md |
| `fork-radar.png` | data page with three cars of a radar | README.md |
| `fork-ride-menu.png` | menu during a ride | README.md |
| `fork-sensors.png`, `fork-sensor.png`, `fork-sensor-found.png` | sensors, one sensor, question at power-on | README.md |
| `fork-whole-route.png` | map with the whole route | README.md |

The `fork-*` pictures come from `sim/app/readme_shots.py` (about a minute; it can also retake only some of them).
