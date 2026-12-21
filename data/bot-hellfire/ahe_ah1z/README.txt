AH-1Z Super Cobra (US): ahe_ah1z
Vehicle files live in Objects_server.zip (or a mod's own server object archive) under Vehicles/Air/ahe_ah1z/.

1. ahe_ah1z.tweak: insert the one line in tweak.insert directly after the line
     ObjectTemplate.create GenericFireArm AHE_AH1Z_CoGunner_HellFireLauncherTV
   (it becomes the first property of that template).
2. ai/Weapons.ai: append the contents of Weapons.ai.append at the end of the file (keep a blank
   line in between). ai/Objects.ai needs no change.
