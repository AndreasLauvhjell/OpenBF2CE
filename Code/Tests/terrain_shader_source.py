#!/usr/bin/env python3
"""[TEMP] Device-free terrain-pair checks using read-only shipped shader archives.

Build bf2_terrain_shader_source_check, then pass its build directory and both archives.
Decoded scratch files stay in that build directory and are removed on completion.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--executable", type=Path)
    parser.add_argument("--base-shaders", default="")
    parser.add_argument("--special-forces-shaders", default="")
    args = parser.parse_args()
    if not args.base_shaders or not args.special_forces_shaders:
        print("terrain shader archives SKIP: configure both shader archive paths")
        return 77
    build = args.build.resolve()
    executable = args.executable or build / "bf2_terrain_shader_source_check"
    if not executable.is_file():
        executable = build / "bf2_terrain_shader_source_check.exe"

    # Decode using the production decoder's constants; never edit or extract into the install.
    source = (Path(__file__).resolve().parents[1] / "BF2/RendDX9/ShaderSource.h").read_text()
    magic_body = re.search(r"kObfuscationMagic\[10\]\s*=\s*\{([^}]+)\}", source)[1]
    magic = bytes(int(value, 16) for value in re.findall(r"0x[0-9A-Fa-f]+", magic_body))
    key = re.search(r'kObfuscationKey\[33\]\s*=\s*"([^"]+)"', source)[1].encode("ascii")
    if len(magic) != 10 or len(key) != 32:
        raise ValueError("production shader decoder constants changed")

    with tempfile.TemporaryDirectory(prefix="terrain-shaders-", dir=build) as scratch:
        paths = []
        for archive_path in (args.base_shaders, args.special_forces_shaders):
            with zipfile.ZipFile(archive_path) as archive:
                for filename in ("TerrainShader_Hi.fx", "TerrainShader_Shared.fx", "TerrainShader.fx"):
                    matches = [name for name in archive.namelist()
                               if name.replace("\\", "/").split("/")[-1].lower() == filename.lower()]
                    if len(matches) != 1:
                        raise ValueError(f"expected one {filename} in {archive_path}")
                    data = archive.read(matches[0])
                    if data.startswith(magic):
                        data = bytes((((i & 255) ^ value ^ key[i & 31]) - 17) & 255
                                     for i, value in enumerate(data))
                    path = Path(scratch) / str(len(paths))
                    path.write_bytes(data)
                    paths.append(str(path))
        return subprocess.run([str(executable), *paths], check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
