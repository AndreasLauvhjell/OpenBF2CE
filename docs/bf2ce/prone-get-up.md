# Prone get-up fix

Branch: `base/rf/fix/prone-get-up`. Built on kr4uzi `f8cd6928e`.

Retail stops every animation player when a soldier leaves prone and starts the get-up bundle at its fade-in weight of zero. For the first 0.1 s the stand or crouch pose shows through, so in third person the upper body jumps up, drops back and then plays the get-up animation. This branch starts the get-up players at full weight, so the flash is gone. It is client-side only by default: the animation code is shared with the dedicated server, but there the switch is off, so the server's hit-test pose stays as retail. No game file (.con, .tweak, zip, data) is edited, nothing is sent over the network and no file format changes. The evidence and the retail addresses are in `docs/retail-fixes.md`. Not run against a retail client.

**Switch.** `openbf2.anim.proneTransitionFix 0|1` in the client (default 1, 0 = retail). `openbf2.sv.anim.proneTransitionFix 0|1` in the dedicated server (default 0).

**What you must do.** Nothing. To compare with retail, type `openbf2.anim.proneTransitionFix 0` in the client console.
