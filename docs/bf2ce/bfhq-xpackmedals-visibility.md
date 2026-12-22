# BFHQ award filter: xpack medals visible in any mod

Branch: `core/ce/fix/bfhq-xpackmedals-visibility`. Built on kr4uzi `f8cd6928e`. Client only.

The BFHQ awards screen has a mod filter. Retail fills it with `bf2`, and adds `xpack` only when the running mod directory is exactly `mods/xpack`. A custom mod therefore never lists the Special Forces awards, even when its `awards.con` defines them. This fix lists `bf2` first and then every other mod tag found in the award catalogue (`PlayerAwards::getAllAwards`, filled from `awards.con`), in the order they first appear. The row id stays the tag that the award matching compares against. The title of a row is the localised `MODDESC_<TAG>_TITLE` line. `bf2` and `xpack` keep their retail keys. If the localisation has no line for another tag, the tag itself is the title. The code is in `listModFilter` in `Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp`. It is marked `[CHOSEN, not recovered]` because retail does not do this.

## How to check it

1. Start the client with a mod that has xpack awards in its `awards.con`.
2. Open BFHQ, then the awards screen.
3. Open the mod filter. It lists `bf2`, `xpack` and any other tag from the catalogue.
4. Choose `xpack`. The expansion medals show.

## Settings

There is no switch. The fix is always on in this build. It changes no game file, no zip and no network message. A mod that has no xpack awards in its catalogue sees only `bf2`, as before.

## Limits

- Client only. The server is not affected.
- Not tested with a mod that uses a tag other than `bf2` and `xpack` (unverified).
