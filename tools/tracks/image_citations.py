"""Shared image tags and directory ownership for original-image citations."""
import re

ATLAS = "Code/BF2/RendDX9/TextureAtlas/TextureAtlasBuilder"
TAG_RE = re.compile(r"\b(?:BF2Audio\.dll|BF2VoipServer(?:_w32ded)?\.(?:dll|exe)|"
                    r"TextureAtlasBuilder\.dll|Memory\.dll|BF2ServerLauncher\.exe|"
                    r"RendDX9(?:_r)?(?:\.dll)?|SwiffPlayer\.dll|BF2\.exe|bf2_w32ded(?:\.exe)?|"
                    r"ELF|fh2|E9|editor|TAB|PE|Linux|amd64|x64|ia-32|w32ded|client|"
                    r"[\w.-]+\.(?:dll|exe|so|dylib))\b", re.I)


def default_image(rel):
    if rel.startswith("Code/BF2/Memory/"):
        return "Memory.dll"
    if rel.startswith("Code/BF2/Sound/SoundEngine/"):
        return "BF2Audio.dll"
    if rel.startswith(ATLAS + "/"):
        return "TextureAtlasBuilder.dll"
    if rel == "Code/BF2/VoipServer/BF2VoipServerShell.cpp":
        return "BF2VoipServer.exe"
    if rel.startswith("Code/BF2/VoipServer/"):
        return "BF2VoipServer.dll"
    return None


def image_tag(before):
    """Nearest explicit tag, including tags on earlier comment lines."""
    tags = list(TAG_RE.finditer(before))
    tag = tags[-1][0].lower() if tags else "pe"
    # A slash-separated IDA PE label is a second image citation, as in
    # "ELF 0x08... / sub_100...". The function pool and path still choose its image.
    if tag == "elf" and re.search(r"/\s*sub_$", before):
        return "pe"
    return "renddx9.dll" if tag == "renddx9" else tag
