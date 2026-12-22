# Pulse Ride: notes for AI agents

The exercise bike app of the Pulse family, planned as a native app for a Windows 8.1 touch tablet. **There is no
code yet**, only the scope in [README.md](README.md). Don't start writing the app until the user asks for it.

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

## Before writing code

- Settle the Ride and Timer items in `requirements/open-items.md` with the user first, above all which language and
  toolkit run on Windows 8.1.
- Pulse Run is the working example of a device app: people cache, outbox, uploads and live data.
- Once there is code, add its layout, build and test commands here.
