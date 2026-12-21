Z-10 (China): ahe_z10
Vehicle files live in Objects_server.zip (or a mod's own server object archive) under Vehicles/Air/ahe_z10/.

1. ahe_z10.tweak: insert the one line in tweak.insert directly after the line
     ObjectTemplate.create GenericFireArm ahe_z10_HJ8Launcher_TV
   (it becomes the first property of that template).
2. ai/Weapons.ai: append the contents of Weapons.ai.append at the end of the file (keep a blank
   line in between). ai/Objects.ai needs no change.
