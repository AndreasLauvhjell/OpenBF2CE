# Toggled crouch and stance switch timings

This is the guide for the experimental branch
[`experimental/ce/feature/toggled-crouch-and-stanceswitch-timings`](https://github.com/AndreasLauvhjell/OpenBF2CE/tree/experimental/ce/feature/toggled-crouch-and-stanceswitch-timings).
It is based on kr4uzi's fork at `f8cd6928e`.

The branch changes how a soldier goes to and from crouch and prone, in first person and in the
animation. It adds five things. Each one has its own switch.

| Feature | Where | Default |
|---|---|---|
| Crouch toggle | client only | off (retail: hold) |
| Timed first-person eye for stand, crouch and prone | client and server | on |
| Prone dive follows the head of the animation | client and server | on |
| Get-up follows the head, as one change to standing | client and server | on |
| No firing while going prone and until the view is up after getting up | client and server | on |
| Get-up animation without the one-frame flash of the new pose | client and server | on |

**The branch is not built or played on this base.** It was written and tested on an older base. All the code
here is rebased by hand. Read [Known limits](#known-limits) before you trust a result.

## How to set a switch

This base has no client settings file loader. There are two ways.

- **Client:** type the command in the in-game console. It lasts until you quit the game. Type it
  again at the next start.
- **Dedicated server:** put the command in the settings file you pass with `+config`, one command
  per line, or send it at run time as an admin:

  ```
  rcon login <admin password>
  rcon exec openbf2.sv.camera.proneHeadCurve 0
  ```

  The `+config` route is the normal Battlefield 2 way of running console commands at start. It
  was not tried for these commands.

Client and server **must match** for the pose camera and the fire block. The server uses the same
camera for the origin of your shots. When the client uses another value than the server, the
client shows one thing and the server hits another.

## 1. Crouch toggle

Retail crouch works only while you hold the key. With the toggle on, one press of the crouch key
crouches and the next press stands up.

| Command | Values |
|---|---|
| `openbf2.controls.crouchToggle` | `0` hold (default), `1` toggle |

This is a client setting. The latch is part of the input that is sent to the server, so the
server needs no change and a retail server works.

The latch resets when you respawn, die, enter a vehicle, press the prone key, press jump or turn
the setting off.

Test it:

1. Type `openbf2.controls.crouchToggle 1`.
2. Spawn, press crouch once and release it. You stay crouched.
3. Press crouch again. You stand up.
4. Crouch, then press the prone key. You go prone (the latch is gone).
5. Crouch, then jump. You stand and jump.
6. Type `openbf2.controls.crouchToggle 0`. The key works as hold again.

## 2. Timed first-person eye

In retail the eye eases towards the new pose a bit every frame. A dive to prone is over in a few
frames, while the body needs half a second. With this feature the eye moves over a fixed time.

| Command (server: `openbf2.sv.camera.…`) | Default | What it does |
|---|---|---|
| `openbf2.camera.poseTransitionTime` | `1` | `0` brings back the retail ease |
| `openbf2.camera.crouchTransitionSeconds` | `0.30` | stand to crouch and back (0 to 3) |
| `openbf2.camera.proneTransitionSeconds` | `0.47` | prone with the head curve off (0 to 3) |
| `openbf2.camera.proneHeadCurve` | `1` | go prone along the head height of the animation |
| `openbf2.camera.proneGetUpHeadCurve` | `1` | with `proneHeadCurve`: get up along the same curve |

The camera only follows this on foot. In a vehicle the retail ease stays.

### Prone dive and get-up

With `proneHeadCurve 1` the time to go prone is not one number. It follows the head of the
third-person animation, which depends on how you move: about 0.33 s from standing still, up to
about 0.6 s on the move. The head is measured from the M16 clips. Other weapons use other clips
and can differ a little.

Getting up from prone plays the stand-to-prone clip backwards. The head stays low for about
0.4 s and then rises. With `proneGetUpHeadCurve 1` the eye does the same. The whole get-up is
0.67 s. It is **one** change, also when the game goes prone → crouch → stand (two steps) or when
client prediction flips the pose back and forth. The eye does not jump when the target pose
changes.

Test it (two players are not needed; third person in the console helps to see your shadow):

1. Stand still. Go prone. The view reaches the ground in about 0.33 s, together with the body.
2. Walk forward and go prone. It takes longer, about 0.5 s.
3. Get up. Look at your shadow. The view stays low at first and then rises with the body, and the
   whole get-up takes about 0.67 s.
4. Go prone → crouch → stand with two presses. The view does not stop between the two steps.
5. `openbf2.camera.proneGetUpHeadCurve 0`, get up. The view rises at once in about 0.47 s (the old
   behaviour). Set it back to `1`.
6. `openbf2.camera.poseTransitionTime 0`. The view eases as in retail.

## 3. Fire blocks

| Command | Default | What it does |
|---|---|---|
| `openbf2.pose.blockFireWhileGoingProne` (server: `openbf2.sv.pose.blockFireWhileGoingProne`) | `1` | no firing from the moment you press prone until the body is down |

The block lasts as long as the eye takes to go down, so the shot always starts from the place you
see. Pressing to get up ends it. When you get up, retail already blocks firing for
`fire-delay-from-prone` (0.6 s). With the get-up curve on, the block is as long as the get-up
(0.67 s).

This fixes the "dolphin dive": running, diving, shooting and getting up again many times a second.

Test it:

1. Run, hold fire, press prone. The shots stop until you are down.
2. Go prone, hold fire, press to get up. The weapon does not fire until the view is up.
3. Turn the block off on both sides (client: `openbf2.pose.blockFireWhileGoingProne 0`, server:
   `rcon exec openbf2.sv.pose.blockFireWhileGoingProne 0`). You can shoot while going down again.

## 4. Get-up animation without the flash

In retail the `fromProne` trigger starts the get-up bundle at weight zero for 0.1 s. The pose
you get up *to* (stand or crouch) shows through. In third person the upper body jumps up, falls
back and then plays the get-up. The same pose is used for hit tests on the server.

| Command | Default | What it does |
|---|---|---|
| `openbf2.anim.proneTransitionFix` (server: `openbf2.sv.anim.proneTransitionFix`) | `1` | `0` brings back retail behaviour |

It is listed in [Retail fixes](retail-fixes.md). Test it in third person: get up from prone
several times. The body does not flash.

## Turn everything off

```
openbf2.controls.crouchToggle 0
openbf2.camera.poseTransitionTime 0
openbf2.pose.blockFireWhileGoingProne 0
openbf2.anim.proneTransitionFix 0
```

Do the same with the `openbf2.sv.…` names on the server (`rcon exec …`). With all four at these
values the soldier behaves as in retail.

## Known limits

- **Not built, not played on this base.** The code was tested on an older base (kr4uzi's fork
  before `f8cd6928e`). The last change, the single get-up curve through prone → crouch → stand, was
  written after the last test run. Its client and server timing has not been measured yet.
- **Server and client must have the same values.** There is no sync of these settings.
- The head curves are measured from the M16 animation clips at 24 frames per second.
- A retail client on a server with these features still works. It does not know the fire block, so
  it shows a shot that the server drops while the block runs.
- The crouch toggle and the get-up fire delay are not retail behaviour. The prone flash fix is.
