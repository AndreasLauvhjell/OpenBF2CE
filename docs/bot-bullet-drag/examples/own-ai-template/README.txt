ADDED EXAMPLE FILES of the delta/ce/fix/bot-bullet-velocity branch. Not retail data. Not tested.

Goal: give the G36E (sasrif_g36e) an AI weapon template of its own, so that it no longer shares
"usrif_m16a2" with the M16A2 and the M203 (see docs/bot-bullet-drag/TUTORIAL.md, section 4).

1. Weapons/Handheld/sasrif_g36e/sasrif_g36e.tweak: change the line
     ObjectTemplate.aiTemplate usrif_m16a2
   into the line in tweak.replace
     ObjectTemplate.aiTemplate sasrif_g36eAI
2. Weapons/Handheld/sasrif_g36e/ai/Weapons.ai: the retail G36E has no ai folder. Create the file
   with the contents of Weapons.ai.new. The block is the retail usrif_m16a2 block
   (Weapons/Handheld/usrif_m16a2/ai/Weapons.ai) with only the name changed. It is not known whether
   the game loads an ai/Weapons.ai that is new for a weapon folder; check it before you rely on it.
3. The G36E bullet still needs the drag line if you want the G36E bullet itself to have drag.

Both files go into the server object archive of your mod.
