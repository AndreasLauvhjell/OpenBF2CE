"""Add `ObjectTemplate.createComponent DefaultRecoilDeviationComp` to a mod's weapon tweaks.

Usage:
    python add_deviation_comp.py <mod folder>                   list what would change (writes nothing)
    python add_deviation_comp.py <mod folder> --apply           write it, after a backup copy of each zip

A weapon tweak gets the line when it has a SoldierDeviationComp (the weapon has a deviation cone) and does
not have the line yet. The block goes in front of the DefaultSwayComp line when the tweak has one (the
sway feature), otherwise in front of the next component after the SoldierDeviationComp block, so the
deviation property lines stay with their component. Running it again changes nothing.
For every weapon the effective copy is the one in the first openbf2_*.zip that ServerArchives.con mounts
for Objects. The backup goes to <mod folder>/backup-recoil-deviation-<time>/.
"""
import re
import shutil
import sys
import time
import zipfile
from pathlib import Path

COMPONENT = "DefaultRecoilDeviationComp"
SWAY = re.compile(rb"^[ \t]*ObjectTemplate\.createComponent[ \t]+DefaultSwayComp\b[^\r\n]*\r?\n", re.I | re.M)
SOLDIER = re.compile(rb"^[ \t]*ObjectTemplate\.createComponent[ \t]+SoldierDeviationComp\b[^\r\n]*\r?\n", re.I | re.M)


# The next "rem ---BeginComp:X ---" or createComponent line: where the next component starts.
NEXT_COMPONENT = re.compile(rb"^[ \t]*(?:rem[ \t]+---BeginComp:|ObjectTemplate\.createComponent\b)", re.I | re.M)


def mounted_zips(mod):
    text = (mod / "ServerArchives.con").read_text(encoding="latin-1")
    found = re.findall(r"^\s*fileManager\.mountArchive\s+(\S+\.zip)\s+Objects\b", text, re.I | re.M)
    return [mod / name for name in found if (mod / name).is_file()]


def add_line(data):
    newline = b"\r\n" if b"\r\n" in data else b"\n"
    block = (b"rem ---BeginComp:" + COMPONENT.encode() + b" ---" + newline
             + b"ObjectTemplate.createComponent " + COMPONENT.encode() + newline
             + b"rem ---EndComp ---" + newline)
    sway = SWAY.search(data)
    if sway:
        return data[:sway.start()] + block + data[sway.start():]
    soldier = SOLDIER.search(data)
    following = NEXT_COMPONENT.search(data, soldier.end())
    if following:
        return data[:following.start()] + block + data[following.start():]
    return data + (b"" if data.endswith(b"\n") else newline) + block


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return
    mod = Path(sys.argv[1])
    apply = "--apply" in sys.argv[2:]
    seen = set()
    changes = {}
    for archive in mounted_zips(mod):
        with zipfile.ZipFile(archive) as source:
            for info in source.infolist():
                key = info.filename.lower()
                if not key.startswith("weapons/handheld/") or not key.endswith(".tweak") or key in seen:
                    continue
                seen.add(key)
                data = source.read(info)
                if SOLDIER.search(data) and COMPONENT.encode() not in data:
                    changes.setdefault(archive, {})[info.filename] = add_line(data)

    for archive, files in changes.items():
        print(f"{archive.name}: {len(files)} tweaks")
        for name in sorted(files):
            print("   ", name)
    if not changes:
        print("nothing to change")
    if not apply or not changes:
        return

    backup = mod / time.strftime("backup-recoil-deviation-%Y%m%d-%H%M%S")
    backup.mkdir(parents=True)
    for archive, files in changes.items():
        shutil.copy2(archive, backup / archive.name)
        temporary = archive.with_name(archive.name + ".new")
        with zipfile.ZipFile(backup / archive.name) as source, \
                zipfile.ZipFile(temporary, "w", zipfile.ZIP_DEFLATED) as target:
            for info in source.infolist():
                target.writestr(info, files.get(info.filename, source.read(info)))
        temporary.replace(archive)
    print("written; backup:", backup)


if __name__ == "__main__":
    main()
