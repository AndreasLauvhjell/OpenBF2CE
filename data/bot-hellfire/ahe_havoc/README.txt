Mi-28 Havoc (MEC): ahe_havoc
Vehicle files live in Objects_server.zip (or a mod's own server object archive) under Vehicles/Air/ahe_havoc/.

1. ahe_havoc.tweak: insert the one line in tweak.insert directly after the line
     ObjectTemplate.create GenericFireArm AHE_HAVOC_AtakaLauncher_TV
   (it becomes the first property of that template).
2. ai/Weapons.ai: append the contents of Weapons.ai.append at the end of the file (keep a blank
   line in between). ai/Objects.ai needs no change.
