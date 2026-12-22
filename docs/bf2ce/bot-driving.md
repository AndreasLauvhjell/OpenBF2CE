# Bot driving and flying

Branch: `experimental/rf/feature/bot-driving`. Built on kr4uzi `02cc5ac81` (2026-11-15). Server (AI library) only. This branch does not contain the test logging; the logging variant is the local branch `experimental/rf/feature/bot-driving-test`.

Retail bots drive ground vehicles slowly and flap between drive, turn and avoid. They also fly helicopters and jets cautiously. This branch changes both. Each change has its own switch so you can compare it with retail in one run. The switches are read once from the environment of the server process. Unset, or any value other than `0`, turns the change on. `0` gives the retail behaviour.

## Ground vehicles (BotDriveTuning.h)

| Switch | Change |
|---|---|
| `BF2_BOTDRIVE_APPROACH` | A: the car slows down towards the goal of the move, not towards each path point. |
| `BF2_BOTDRIVE_SPACE` | B: the speed limit grows smoothly with the free space ahead, instead of the retail band. |
| `BF2_BOTDRIVE_HOLD` | E: seconds a driving vehicle must keep its status before it may start a manoeuvre. Default 0.7, `0` = retail. Real blockages still switch at once. |
| `BF2_BOTDRIVE_PURSUIT` | F: steer at a look-ahead point on the path (at least 8 m) to cut the zig-zag of the navmesh path. |
| `BF2_BOTDRIVE_PATHFRONT` | G: the free space ahead counts at least the distance to the steering point when it is within about 20 degrees of the facing. |
| `BF2_BOTDRIVE_TANKTURN` | Tank status 11 needs room ahead before it drives on. |

Tanks also back up until there is room.

## Helicopters and jets (BotAirTuning.h, BotStrafeRun.h)

| Switch | Change |
|---|---|
| `BF2_BOTAIR_HELISPEED` | Helicopter cruise uses the template top speed, not the retail cap of 35 m/s. |
| `BF2_BOTAIR_HELIALT` | Off gives the retail altitude brake. |
| `BF2_BOTAIR_ALTSCALE` | Cruise clearance scale for idle, roam, waypoint and return flights. Default 1.5, `1` = retail. |
| `BF2_BOTAIR_DIVE` | Off gives the retail dive limits. |
| `BF2_BOTAIR_BURNER` | On: afterburner for 7 s after a strafe run and while missile-locked. |
| `BF2_BOTAIR_SPEEDTURN` | Off gives the retail helicopter turns. |
| `BF2_BOTAIR_CENTRE` | Jets return to the real map centre. |
| `BF2_BOTAIR_TAKEOFF` | Jets take off with wings level. |
| `BF2_BOTAIR_TAKEOFFCLIMB` | Steeper take-off with a 5 s ground feeler. |
| `BF2_BOTAIR_FEELER` | Ground feeler: a straight climb when the path ahead is under 15 m. |
| `BF2_BOTAIR_STRAFE` | Strafe runs for attack helicopters and jets: ground targets count more, fire desire is doubled, bursts are longer. A jet approaches ground targets at 120 m. |

## Limits

- Only the server process reads the switches. A client needs nothing.
- The values come from the commit messages and the header comments. How well each change works has not been measured on this branch.
- Not rebased onto kr4uzi `f8cd6928e`. Rebase before you merge it into a newer base.
