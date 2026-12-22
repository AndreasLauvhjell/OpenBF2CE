# Bipod: what the content needs

- Client and server must run the same build (the synced switch list has 72 values; a mismatch is not supported).
- Weapon tweak files carry the `ObjectTemplate.bipod.*` block (see `USLMG_M249SAW.tweak.example`). The server archive holds the text files (`.tweak`, `.con`), so a mod changes them in its server zip.
- `openbf2.sv.bipod.experimental` (default 1) turns the experimental behaviour on. `openbf2.sv.bipod.lockModel` (default 0) is the planted-legs model: 1 makes the bipod the master (foot fixed on the sill, gun turns on the hinge, camera follows the gun).
- Foot and pivot values per weapon come from `tools/bipod-geometry/bipodgeo.py`; `bipodview.py` draws the mesh side and front views to check them.
- Full reference: [bipod-deploy.md](../../bipod-deploy.md).
