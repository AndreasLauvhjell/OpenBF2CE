#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Aborting unused methods of real shared bases."""
from pathlib import Path
import re
import sys

root, output = map(Path, sys.argv[1:])


def declarations(path, name):
    text = (root / path).read_text().split("class " + name + " :", 1)[1].split("\n};", 1)[0]
    text = re.sub(r"//[^\n]*", "", text)
    return [" ".join(m.split()) for m in re.findall(r"virtual\s+([^;{}]+?);", text, re.S)]


lines = ["// [TEMP] Generated aborting scaffolding; no production provider is replaced."]
for path, name, namespace in (
    ("RendMisc/IRenderer.h", "IRenderer", "dx9rend"),
    ("RendMisc/IRenderView.h", "IRenderView", "dx9rend"),
    ("Game/IGame.h", "IGame", ""),
):
    qualified = (namespace + "::" if namespace else "") + name
    lines.append("struct Unused" + name + " : " + qualified + " {")
    if name != "IGame":
        lines += ["void addRef() override { unexpected(); }",
                  "int getRef() override { unexpected(); }",
                  "int release() override { unexpected(); }",
                  "void* queryInterface(unsigned int) const override { unexpected(); }"]
    for declaration in declarations(path, name):
        declaration = re.sub(r"\s*=\s*0$", "", declaration)
        if "~" not in declaration:
            lines.append(declaration + " override { unexpected(); }")
    lines.append("};")

# Terrain is a concrete shared declaration. Supply test-only base construction and
# aborting definitions so its real RTTI/vtables exist, rather than a raw table copy.
lines += ["namespace dice { namespace hfe { namespace geom {",
          "Terrain::Terrain() {}", "Terrain::~Terrain() {}"]
for declaration in declarations("Geom/Terrain.h", "Terrain"):
    declaration = re.sub(r"(\w+)\s*\(", r"Terrain::\1(", declaration, count=1)
    lines.append(declaration + " { unexpected(); }")
lines.append("} } }")
output.write_text("\n".join(lines) + "\n")
