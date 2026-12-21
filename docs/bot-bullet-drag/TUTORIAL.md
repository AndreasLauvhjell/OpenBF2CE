# Bot bullet drag tutorial

**The files in `examples/` were added by this branch.** They are example and companion files, not part
of retail data, so that you can see what the data should look like. Each one says so at the top of
its folder README. Copy the idea, not the files, if your weapon data looks different.

This guide covers the `delta/ce/fix/bot-bullet-velocity` branch (based on kr4uzi's fork, commit
`f8cd6928e`). It is a change for a personal mod: there is no upstream issue, and the behaviour is not
retail. Retail bots go silent with a high-drag fast bullet; here they fire. Labels: **recovered** means
read from the original binaries, **chosen** means a decision of this branch (`[CHOSEN, not recovered]`
in the source).

## 1. What goes wrong in retail (recovered)

The engine and the AI aimer use different drag formulas.

| Who | Formula | Where |
| --- | --- | --- |
| Engine | speed loss in proportion to speed: `a = -pi * r^2 * drag / mass * v`, with `r = 0.1` | `PointPhysicsNode::updatePositionalDragSimple` |
| AI aimer, exit velocity up to 200 m/s | the same linear loss | `Aimer::getImpactTime`, `Aimer::getPredictedImpactPosition` |
| AI aimer, exit velocity above 200 m/s | loss with the **square** of the speed | the same two functions |

Above 200 m/s the AI drag is about `v` times too strong (about 1000 times for a 1000 m/s bullet).
`getImpactTime` then answers 1000 ("cannot reach"), `getFiringDirection` fails, and the bot does not fire.
Computed from the code, not measured in game (1000 m/s, mass 1):

| `ObjectTemplate.drag` | Solver reach in retail | Flight time to 100 m: AI / engine |
| --- | --- | --- |
| 0.1 | 1765 m | 0.120 s / 0.100 s |
| 0.5 | 423 m | 0.383 s / 0.100 s |
| 1 or more | about 17 m | fails / 0.100 s |

So small drag already gives wrong aim, and drag 1 silences the bot.

## 2. What the branch changes (chosen)

- `WeaponInfo::getDrag` returns 0 when the weapon's drag is not 0 and its exit velocity is above
  200 m/s. The bot aims without drag, as Project Reality's AI module does for every weapon (its only
  aim change is `WeaponInfo::getDrag` returning 0). The Aimer's drag formulas are not changed. Gravity and target
  lead still work.
- Slower weapons keep retail's drag: C4, bombs, missiles. The solver's failure is the right answer for
  them (for example C4 with drag 15).
- `Aimer::getPredictedImpactPosition` answers the drag-free displacement when the time step is zero,
  negative or NaN. Retail loops forever or returns NaN there.

Only the AI module changes. Binaries and functions: `WeaponInfo::getDrag` (libaidll ia32 0x2ECF80,
`AIDLL.dll` 0x100DF960, `AIDLL_w32ded.dll` 0x1017E190), `Aimer::getImpactTime` (0x1D74C0, `AIDLL.dll`
0x1011E420), `Aimer::getPredictedImpactPosition` (0x1D75D0, 0x1011E520).

## 3. Give a projectile drag

Put `ObjectTemplate.drag <value>` into the projectile's template, after the line that sets its
`physicsType` (for example after `include ../common_Bullet_small_arms.tweak`):

```
ObjectTemplate.drag 1
```

The engine uses `drag` and `mass` of the projectile directly. The AI converts them in
`WeaponObject::init` (recovered; ELF 0x08422080 of the retail server):

| `physicsType` of the projectile | AI drag |
| --- | --- |
| 1 (`Point`) or 2 (`RotationalPoint`) | `drag / mass * 0.031415928` (mass defaults to 1) |
| 3 (`Mesh`) or 4 (`Platform`) | 0.3 if `drag` is not 0 |
| 0 (none) | the value as it is |

Example: a `Point` bullet with `drag 1`, mass 1: engine loss factor 0.0314 per second, AI drag 0.0314. A
1000 m/s bullet lives 0.5 s and flies about 496 m instead of 500 m. Without this branch the bot does not
fire such a bullet beyond 17 m.

Text files such as `.con` and `.tweak` belong in a **server** archive. Do not repack a retail zip (the
server content check rejects it); put your changed files into your mod's own archive, mounted before the
retail archive.

## 4. The shared AI template gotcha

An AI weapon template (`ObjectTemplate.aiTemplate <name>` on the firearm) is shared by every firearm that
names it. `WeaponTemplate::init` runs once per template, for the **first firearm that is created**
outside precaching, and keeps that firearm's drag, gravity modifier, projectile material and exit
velocity for all the others. If the first one has no drag, every firearm in the group has AI drag 0,
whatever their own bullets say.

Found in a raw server log (all four maps of a 138-minute run): the G36E was measured first for the
template `usrif_m16a2`, and the FN SCAR-L was measured first for `usrif_m4AI`. Both have bullets without
drag, so the M4, M16A2 and M203 (bullets with `drag 1`) were read as drag 0. Firearms sharing a template
in the vanilla 1.50 data (Objects and Booster archives):

| AI template | Firearms |
| --- | --- |
| `usrif_m16a2` | `usrif_m16a2`, `usrif_m203`, `sasrif_g36e` |
| `usrif_m4AI` | `usrif_m4`, `usrif_fnscarl`, `chrif_type95`, `eurif_famas` (and `sasrif_g36k` in the base data) |
| `RuRif_GP30` | `rurif_gp30`, `gbrif_sa80a2_l85`, `sasrif_fn2000` |
| `usrif_mp5AI` | `usrif_mp5_a3`, `eurif_fnp90`, `eurif_hk53a3`, `sasrif_mp7` |
| `uslmg_m249sawAI` | `uslmg_m249saw`, `eurif_hk21` |

There are two ways out:

1. **Put the same drag line on the bullet of every firearm in the group.** Which firearm is first can
   change from map to map, so a partly dragged group is not reliable. This is the way the examples use.
2. **Give each firearm its own AI template** (`ObjectTemplate.aiTemplate <own name>` plus a
   `weaponTemplate` block). See `examples/own-ai-template/`. This route was not tested.

With the fix of this branch the bullet drag then has no effect on the bot's aim above 200 m/s, but it
still slows the real bullet in the engine, and it is what makes the old retail bug show.

## 5. Test it with bots (no log)

This branch has no console switch and no log. Test by playing:

1. Put `ObjectTemplate.drag 1` on every bullet of the weapon group you test (the examples show the
   `usrif_m4` and `usrif_m16a2` groups).
2. Start a co-op game with bots, or a dedicated server with bots, using the AI module of this branch.
3. Stay in sight of bots 50 to 150 m away, on a team whose bots carry one of those weapons.
4. Expected: the bots fire at you at those distances. For comparison, the same data with the unchanged
   AI module of the base: bots with those weapons fire only closer than about 17 m, or not at all.

If a bot of the group stays silent, check that every firearm of its template group has the line (section 4).

## Not verified

The branch was not built and not played after it was moved to this base. The same change was built and
run on an older base. The older run did not exercise the change itself, because of the shared template
described above. Linux: the Linux AI module has the same functions (checked earlier in the ELF); no Linux
build was made.
