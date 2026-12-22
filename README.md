# Pulse Ride

Pulse Ride will be the exercise-bike app in the Pulse family: a fresh rewrite of the bike app that runs on the bike's
Windows tablet today. **No code yet.** This page sets out the scope; work starts when it's asked for.

| App | What it runs on |
|---|---|
| [Pulse Run](https://github.com/jackxuhong/pulse-run) | Treadmill console (Android) |
| **Pulse Ride** | Exercise bike tablet (Windows) |
| [Pulse Timer](https://github.com/jackxuhong/pulse-timer) | Gym timer (Windows) |
| [Pulse Hub](https://github.com/jackxuhong/pulse-hub) | Home server: profiles, history, reports, live data |

## Scope

**Same platform.** A native Windows app for the existing tablet (Windows 8.1, touch screen). It stays a thin app
until the hardware is replaced: history, reports and coaching live on Pulse Hub.

**Replicate what the current bike app does**, written fresh:

- Connect to the bike over Bluetooth and read cadence, speed, power and resistance; set resistance.
- Free ride and the programs **Hills**, **Intervals**, **Pyramid** and **Long climb** (the same names as Pulse Run),
  with warm-up and cool-down left out of stats.
- Heart rate from a Bluetooth strap, with zones.
- A home screen with "Who's riding?" tiles, then the ride screen with tiles, a chart, and pause and end.
- Layouts worked out from the real screen size, so nothing stretches.
- The Pulse look: amber on dark slate, the same palette as Pulse Run and Pulse Timer.

**Built in from the start (the hub design):**

- People come from Pulse Hub (`GET /api/v1/profiles`) and are cached on the tablet, so it works offline. People kept
  on the tablet only, and guests, never sync on their own.
- Finished rides are saved locally and sent to the hub (`POST /api/v1/workouts`) as `pulse.workout/1` records, from
  an outbox that waits for the hub. Old rides on the tablet can go up the same way as a backfill.
- Live data to the hub's MQTT broker for Home Assistant.
- The [record](https://github.com/jackxuhong/pulse-home/blob/main/architecture/workout-record.md) and
  [API](https://github.com/jackxuhong/pulse-home/blob/main/architecture/api.md) are described in Pulse Home;
  a ride uses `"app": "pulse-ride"`, `"activity": "bike"`, a `bike` block in place of `treadmill`, and samples with
  `cadence_rpm`, `power_w` and `resistance`.

**Not in scope yet:** coaching, workouts against other riders, any cloud service.

## Licence

MIT. See [LICENSE](LICENSE).
