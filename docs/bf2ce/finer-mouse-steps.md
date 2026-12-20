# Finer mouse steps

Branch: `rf/improvement/finer-mouse-steps`. Built on kr4uzi `f8cd6928e`.

Retail sends each mouse axis as a whole number of 1/100 steps, so slow mouse movement is quantised. This branch lets a client and a server that are both OpenBF2 use steps of 1/2048 instead. The two ends agree through the channel 7 handshake (capability bit 21), and message 21 names the first input index that uses the new step size. A retail peer keeps 100 steps and the wire layout of player actions is unchanged. Both ends must have it on: `openbf2.fineMouse` (client) and `openbf2.sv.fineMouse` (server), both default 1. `openbf2.fineMouse 0` forces the retail steps. Not run against a retail client.

**What you must do.** Nothing for the default. To turn it off, set `openbf2.fineMouse 0` in the client (or in `openbf2-clientsettings.con`, see `rf/feature/client-settings-file`) and `openbf2.sv.fineMouse 0` on the server.

**Merge notes.** It adds `Game/Common/OpenBF2Channel.*` (the channel 7 handshake). `rf/feature/hit-registration` and `rf/improvement/tickrate` add the same files, so merge them by hand in the order tickrate, hit registration, finer mouse steps.
