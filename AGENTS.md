# Pulse Ride: notes for AI agents

The exercise bike app of the Pulse family: one small native exe (C++17, Win32, Direct2D, Win32 Bluetooth LE) for a
Windows 8.1 touch tablet with a slow 32-bit Atom. Ported from [Echelon Console](https://github.com/jackxuhong/echelon_win)
with its history. See [README.md](README.md) for what it does. It has the Pulse Hub link (people, rides); live data
over MQTT isn't built yet.

## Shared documents

This repo is one of the `pulse-*` apps. Documents that more than one of them depends on live in
[pulse-home](https://github.com/jackxuhong/pulse-home), normally cloned beside this repo at `../pulse-home`. Read them
there before changing anything that crosses repos:

- `architecture/overview.md`: how the apps fit together; `decisions.md`: why
- `architecture/api.md`: every hub API call
- `architecture/workout-record.md`: the `pulse.workout/1` format
- `architecture/device-integration.md`: people, outbox, clock correction, MQTT topics
- `requirements/`: what each app must do, and `open-items.md` for known gaps
- `operations/`: install, upgrade, back up, release

Keep it that way:

- **Don't add shared documents or copies of them here.** Put them in pulse-home and link to them. Only what this app
  alone needs belongs in this repo.
- A change to the API, the workout record or live data goes into pulse-home first, then the hub, then the device apps.
- This repo is public: no real names, workout data, passwords or home-network addresses, in tests and examples too.

## Layout

- `src/workout.h`: rides, presets, heart-rate steering, power, speed and calories; no Windows calls.
- `src/bike.cpp`: the bike and the heart-rate strap over Bluetooth LE, and the `--sim` bike.
- `src/route.cpp`: GPX routes. `src/store.cpp`: profiles and rides in `Data\`, as text files, and linking people to
  the hub's list.
- `src/record.cpp`: a saved ride as a `pulse.workout/1` record. `src/json.h`: JSON. Neither calls Windows.
- `src/hub.cpp`: the hub link: settings, people, outbox, a background thread, and `--hub-sync`.
- `src/main.cpp`: screens and touch. `src/update.cpp`: updates from this repo's GitHub Releases.
- `src/selftest.cpp`: the checks. `installer/`, `package.cmd`, `bump.cmd`: see [docs/RELEASING.md](docs/RELEASING.md).

## Commands

It builds only on Windows, with VS 2022 Build Tools:

```
build.cmd      builds build\pulseride.exe and runs the self-checks
package.cmd    the same, then makes the zip in dist\
```

On another system, push to `main` or open a pull request: CI builds it, runs the checks, draws every screen with a
simulated bike, syncs with a stand-in hub and checks each record with Pulse Hub's own code, tries the installer over a
made-up Echelon Console, and attaches the zip and the pictures as **pulse-ride**. Look at the pictures after changing a
screen. A change to the record must still pass `.github/scripts/check-records.mjs`.

## Rules for changes

- It must run on Windows 8.1, 32-bit, using only what comes with Windows. No runtime, framework or new dependency.
- It must work fully offline. Save on the tablet first; the hub comes after, and never holds up a ride.
- Never lose data, and keep reading every older format of `Data\`: it holds rides from Echelon Console too.
- Resistance changes go only through `bikeSetResistance`. Nothing outside the app may control the bike.
- Keep each file's line endings: the `.cmd` files are CRLF.
- Say clearly when something hasn't been tried on the real tablet. CI can't test Bluetooth, the bike or touch.
