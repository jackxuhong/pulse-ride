# <img src="docs/icon.svg" width="48" height="48" alt="" align="top"> Pulse Ride

The exercise-bike app of the Pulse family: a full-screen workout console for an Echelon Connect bike (built for the
EX-5), talking to it over Bluetooth LE. It grew out of [Echelon Console](https://github.com/jackxuhong/echelon_win)
1.2.2, whose history is part of this repo's.

| App | What it runs on |
|---|---|
| [Pulse Run](https://github.com/jackxuhong/pulse-run) | Treadmill console (Android) |
| **Pulse Ride** | Exercise bike tablet (Windows) |
| [Pulse Timer](https://github.com/jackxuhong/pulse-timer) | Gym timer (Windows) |
| [Pulse Hub](https://github.com/jackxuhong/pulse-hub) | Home server: profiles, history, reports, live data |

**State:** everything Echelon Console does works here, and its data is copied when you install. **The link to Pulse Hub
isn't built yet;** see [Next](#next-pulse-hub).

It was built for an old Windows 8.1 tablet (Samsung ATIV Smart PC 500T, Atom Z2760, 32-bit), but it should run on any
Windows 8.1, 10 or 11 PC with Bluetooth 4.0 (LE), 32-bit or 64-bit. It's a single small exe that only uses what comes
with Windows: Direct2D for drawing, the Win32 Bluetooth LE API for the bike, WinHTTP for updates. It needs no runtime,
framework or app store. The screen scales to any resolution, and it's designed for touch, a mouse or both.

Echelon Console has been used with the bike on the 8.1 tablet. CI builds Pulse Ride, runs its self-checks, draws its
screens with a simulated bike and tries the installer on Windows Server 2022. Pulse Ride itself hasn't been tried on
the tablet yet. Same stack as [Pulse Timer](https://github.com/jackxuhong/pulse-timer).

## Screenshots

| | |
|---|---|
| ![Home: pick who's riding and a workout](docs/screenshots/home-profiles.png) | ![Free ride](docs/screenshots/main.png) |
| **Home:** pick who's riding and how | **Free ride:** big numbers, you set the resistance |
| ![Hills preset program](docs/screenshots/preset-hills.png) | ![Route ride from a GPX file](docs/screenshots/route.png) |
| **Presets:** the program sets the resistance | **Routes:** resistance follows the GPX route's terrain |
| ![Workout summary](docs/screenshots/summary-saved.png) | ![Workout history](docs/screenshots/history.png) |
| **Summary:** saved to the rider's profile as CSV | **History:** every past ride, with power and heart rate |

(Drawn by the app itself with `--shot`, using a simulated bike.)

## What it does

- **The bike** over Bluetooth LE: cadence and resistance read, resistance set (1 to 32). Speed and power are worked
  out from them, power from the bike's own power table. It reconnects by itself after a dropout.
- **Heart rate** from any paired Bluetooth strap (standard Heart Rate service), with five zones from the rider's age.
- **Free ride:** you set the resistance.
- **Presets** of 20 to 45 minutes: **Hills**, **Intervals** and **Pyramid** set the resistance; **Fat burn** and
  **Cardio** steer it to hold your heart rate in a band.
- **Routes** from GPX files with elevation: the resistance follows the road ahead, for the rider's weight.
- **Warm-up and cool-down** of a minute each around every ride (a preset's or route's length counts only the main
  part); auto-pause when you stop pedalling.
- **People:** "Who's riding?" tiles on the home screen, Guest built in; name, age, weight and email per person.
- **History** per person: every ride, with a chart of power, heart rate and, for routes, elevation.
- **Updates** from this repo's GitHub Releases, checked against their SHA-256.

## Why

Old tablets and laptops usually end up in a drawer or in landfill. They still work, but they can't keep up with
today's apps. A bike console doesn't need much: big numbers, a Bluetooth connection and a screen. This project gives
a 2012 tablet a second life as a dedicated, always-ready console, so nobody has to buy new hardware. Every device
reused is one less piece of e-waste and one less new gadget to make, ship and eventually throw away. 🌍♻️

If you have an old Windows tablet or laptop collecting dust, try it before you recycle it.

## Files

- `docs/spec.html`: the original feature spec and screen mockups
- `check-ble.cmd`: run on the tablet after pairing; checks Windows sees the bike's data service
- `echelon_test.cpp`: console test that reads cadence/resistance and sets resistance (Win32 Bluetooth LE API)
- `src/`: the app (`main.cpp` screens, `bike.cpp` Bluetooth, `workout.h` workout logic, `store.cpp` profiles and saved
  workouts, `route.cpp` GPX routes, `update.cpp` auto-update from GitHub Releases, `selftest.cpp` checks)
- `console-setup.cmd`: run once on the tablet, next to the exe, to make it a console (app starts at sign-in, straight to
  the desktop); `console-setup.cmd remove` undoes it
- `build.cmd`: builds 32-bit x86 exes with the static runtime into `build\` using VS 2022 Build Tools, and runs the
  self-checks
- `make-icon.ps1`: redraws `src\pulseride.ico`, the exe's icon, from the shapes in `docs\icon.svg`
- `VERSION`: the app's version; `build.cmd` stamps it into the exe's file properties and the home screen
- `bump.cmd patch|minor|major`: raises `VERSION`, commits and tags it (`v1.2.3`); then `git push --follow-tags`
- `package.cmd`: builds and makes `dist\PulseRide-<version>.zip` with `installer\install.cmd` and `uninstall.cmd`
- `docs/sample-routes/`: a made-up GPX loop, used for the route screenshots in CI
- `.github/workflows/build.yml`: builds, self-checks, draws the screens and tries the installer on every push to `main`
  and every pull request; on a `v*` tag, publishes the zip as a GitHub Release
- `.github/workflows/release.yml`: run from the Actions tab to cut a release (bump, tag, build, publish)

## Installing and releasing

See [docs/RELEASING.md](docs/RELEASING.md). In short: download `PulseRide-<version>.zip` from Releases, or from the
newest build on the Actions tab (**pulse-ride**), unzip it on the tablet and run `install.cmd`. The first time, it
copies Echelon Console's profiles, workouts and routes if Echelon Console is installed, and leaves Echelon Console as it
was.

Profiles and workouts are kept in `Data` in the install folder (one folder per profile, one CSV per workout), and GPX
routes in `Routes`, in the same formats as Echelon Console.

The bike must be paired in Windows first: on 8.1, PC settings → PC and devices → Bluetooth; on 10 and 11,
Settings → Bluetooth & devices. The app doesn't pair devices itself. Only one app can use the bike at a time, so close
Echelon Console and the phone app.

## Development

- `build\pulseride.exe --sim` fakes a pedalling bike and heart rate (space toggles pedalling); `--window` runs in a
  1366x768 window; `--data DIR` keeps data elsewhere.
- `--shot NAME FILE.png` draws one screen to a PNG without the tablet. The names are listed at the top of `main.cpp`.
- Run it from a writable folder, not Program Files, because `Data` and `Routes` sit next to the exe.

## Next: Pulse Hub

Planned, not built. The shared rules are in Pulse Home:
[the workout record](https://github.com/jackxuhong/pulse-home/blob/main/architecture/workout-record.md),
[how a device works with the hub](https://github.com/jackxuhong/pulse-home/blob/main/architecture/device-integration.md)
and the [API](https://github.com/jackxuhong/pulse-home/blob/main/architecture/api.md).

- People come from the hub (`GET /api/v1/profiles`) and are cached here, so the bike works offline. Guests, and people
  kept on the tablet only, never sync on their own.
- Finished rides are saved here first, then sent to the hub (`POST /api/v1/workouts`) as `pulse.workout/1` records from
  an outbox, with `"app": "pulse-ride"`, `"activity": "bike"`, a `bike` block, and per-second samples with
  `cadence_rpm`, `power_w` and `resistance`. The CSVs already on the tablet can go up the same way.
- Live data over MQTT for Home Assistant.

Not in scope yet: coaching, riding against other people, any cloud service.

## Licence

MIT. See [LICENSE](LICENSE).
