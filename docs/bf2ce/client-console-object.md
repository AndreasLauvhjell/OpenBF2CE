# Console object in the client image

Branch: `rf/improvement/client-console-object`. Built on kr4uzi `f8cd6928e`.

Retail registers the `openbf2` console object only in the dedicated server image (it holds `addModDll`). This small change registers the same object in the client image too, so a client feature can add `openbf2.<name>` switches. The object has no members of its own; each feature adds its own lines. It changes no behaviour by itself. Nothing is sent over the network and no file is read.

**Who needs it:** `rf/feature/hit-registration` and `rf/improvement/openal-soft-hrtf` each carry this commit as their first commit, so they build alone. When you merge both, git sees the same commit and takes it once.

**Files:** `Code/BF2/Game/Main/OpenBF2Console.cpp`, `Code/BF2/Core/ModuleRegistry.cpp`.
