# Tutorial: alpha test fix for skinned meshes

You need to do nothing. There is no setting. Build the client from this branch; `BF2.exe` and `RendDX9.dll` must come from the same build.

## Verify that it works

1. Start a map with flag poles, for example Strike at Karkand.
2. Stand near a flag and look at its edge. There must be no black outline.
3. Look at a soldier close by, in light from the side. Folds and straps have a clear shape.

## Take the fix into another branch

`git cherry-pick` the commit "Skinned mesh materials: set the five flags that the reader worked out and dropped". It changes one file, `Code/BF2/Geom/SkinnedMeshTemplate.cpp`.
