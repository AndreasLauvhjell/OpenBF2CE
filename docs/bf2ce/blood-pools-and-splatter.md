# Blood pools and splatter

Branch: `core/rf/feature/blood-pools-and-splatter`. Built on kr4uzi `f8cd6928e`. Client only.

Retail has bullet-hole decals but no blood on the ground. This branch draws blood with the same decal system that bullet holes use. A hit on a soldier on foot leaves a stain on the terrain behind the hit (a head hit leaves a larger stain, further behind). A body that has come to rest gets a pool that grows for about 12 seconds. The pool stops growing if the body is revived or despawns. Blood fades with the decal lifetime (20 s). It uses the retail blood textures with a dark red tint and needs an Effects quality that shows bullet holes. Nothing is sent over the network, so it works on any server.

**What you must do.** Nothing, it is on by default. To change it, use the console commands in the [tutorial](tutorial-blood-pools-and-splatter.md).

## Limits

- Only terrain gets blood. Floors, bridges and walls get none, because a decal on an object needs the collision face.
- All decals share a pool of 2048 records, so the number of live blood decals is capped (192 hit stains, 256 pool decals at most).
- Not built or run on this base. It was tested on an earlier base (the 003 test build).
