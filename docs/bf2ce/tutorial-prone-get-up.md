# Tutorial: prone get-up fix

Getting up from prone no longer flashes the new pose for the first 0.1 s. In retail the stand or crouch pose shows through, so in third person the upper body jumps up, drops back, and then plays the get-up animation.

## Steps

You need to do nothing. The fix is on by default in the client.

## Settings and defaults

| Command | Default | Meaning |
| --- | --- | --- |
| `openbf2.anim.proneTransitionFix 0\|1` | 1 (client) | 1 = fixed, 0 = retail. |
| `openbf2.sv.anim.proneTransitionFix 0\|1` | 0 (dedicated server) | The server keeps the retail pose for hit tests. 1 = fixed there too. |

Put a line in `openbf2-clientsettings.con` to keep a choice.

## Turn it off

`openbf2.anim.proneTransitionFix 0` in the client console.

## Verify that it works

1. Join a game, go prone, and look at yourself in third person (or watch another soldier).
2. Stand up. With the fix, the soldier rises without a jump. Then set `openbf2.anim.proneTransitionFix 0`, go prone, stand up again, and compare: the pose jump returns.

The pose difference lasts 0.1 s, so record the screen if you cannot see it.

## Known issues

- Not run against a retail client **(unverified)**. No packet or file change is involved.
- No game file (.con, .tweak, zip) is edited by this fix.
