"""ShaderCompare: offline pixel-shader output test, ps_1_x (retail, d3dx9_31) vs ps_2_0 (corrected, d3dx9_43).

Draws the same screen quad with the same test data through both versions of every effect pass on the real GPU, reads
both render targets back and compares them per channel. It does not start the game. See README.md.
"""
import argparse, ctypes as C, json, os, random, re, shutil, subprocess, sys, zipfile, zlib
from ctypes import wintypes as W

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 128
HR = C.c_long
VP = C.c_void_p
UINT = C.c_uint


class Macro(C.Structure):
    _fields_ = [("Name", C.c_char_p), ("Definition", C.c_char_p)]


class PresentParams(C.Structure):
    _fields_ = [("BackBufferWidth", UINT), ("BackBufferHeight", UINT), ("BackBufferFormat", UINT),
                ("BackBufferCount", UINT), ("MultiSampleType", UINT), ("MultiSampleQuality", W.DWORD),
                ("SwapEffect", UINT), ("hDeviceWindow", W.HWND), ("Windowed", W.BOOL),
                ("EnableAutoDepthStencil", W.BOOL), ("AutoDepthStencilFormat", UINT), ("Flags", W.DWORD),
                ("FullScreen_RefreshRateInHz", UINT), ("PresentationInterval", UINT)]


class EffectDesc(C.Structure):
    _fields_ = [("Creator", C.c_char_p), ("Parameters", UINT), ("Techniques", UINT), ("Functions", UINT)]


class ParamDesc(C.Structure):
    _fields_ = [("Name", C.c_char_p), ("Semantic", C.c_char_p), ("Class", UINT), ("Type", UINT), ("Rows", UINT),
                ("Columns", UINT), ("Elements", UINT), ("Annotations", UINT), ("StructMembers", UINT),
                ("Flags", W.DWORD), ("Bytes", UINT)]


class TechDesc(C.Structure):
    _fields_ = [("Name", C.c_char_p), ("Passes", UINT), ("Annotations", UINT)]


class PassDesc(C.Structure):
    _fields_ = [("Name", C.c_char_p), ("Annotations", UINT), ("VS", VP), ("PS", VP)]


class TableDesc(C.Structure):
    _fields_ = [("Creator", C.c_char_p), ("Version", W.DWORD), ("Constants", UINT)]


class ConstantDesc(C.Structure):
    _fields_ = [("Name", C.c_char_p), ("RegisterSet", UINT), ("RegisterIndex", UINT), ("RegisterCount", UINT),
                ("Class", UINT), ("Type", UINT), ("Rows", UINT), ("Columns", UINT), ("Elements", UINT),
                ("StructMembers", UINT), ("Bytes", UINT), ("DefaultValue", VP)]


class LockedRect(C.Structure):
    _fields_ = [("Pitch", C.c_int), ("pBits", VP)]


def call(obj, index, restype, argtypes, *args):
    vtbl = C.cast(obj, C.POINTER(C.POINTER(VP)))[0]
    return C.WINFUNCTYPE(restype, VP, *argtypes)(vtbl[index])(obj, *args)


def check(hr, what):
    if hr < 0:
        raise RuntimeError("%s failed 0x%08X" % (what, hr & 0xFFFFFFFF))


# ---------------------------------------------------------------------------------------------- ID3DXInclude
class Include:
    """ID3DXInclude that resolves against the including file's folder and the stage root."""

    def __init__(self, root, first_dir):
        self.root, self.first = root, first_dir
        self.buffers = {}
        self.dirs = {}
        open_t = C.WINFUNCTYPE(HR, VP, C.c_int, C.c_char_p, VP, C.POINTER(VP), C.POINTER(UINT))
        close_t = C.WINFUNCTYPE(HR, VP, VP)

        def _open(this, kind, name, parent, data, size):
            rel = name.decode("latin-1").replace("\\", "/")
            for base in (self.dirs.get(parent, self.first), self.first, self.root):
                path = os.path.join(base, rel)
                if os.path.isfile(path):
                    blob = open(path, "rb").read()
                    buf = C.create_string_buffer(blob, len(blob) + 1)
                    addr = C.addressof(buf)
                    self.buffers[addr] = buf
                    self.dirs[addr] = os.path.dirname(path)
                    data[0] = addr
                    size[0] = len(blob)
                    return 0
            return -2147467259

        def _close(this, data):
            return 0

        self._fns = (open_t(_open), close_t(_close))
        self.vtbl = (VP * 2)(*[C.cast(f, VP) for f in self._fns])
        self.obj = (VP * 1)(C.addressof(self.vtbl))

    def pointer(self):
        return C.addressof(self.obj)


# ---------------------------------------------------------------------------------------------- device
class Gpu:
    def __init__(self):
        d3d9 = C.WinDLL("d3d9")
        d3d9.Direct3DCreate9.restype = VP
        self.d3d = d3d9.Direct3DCreate9(32)
        user = C.WinDLL("user32")
        user.CreateWindowExA.restype = W.HWND
        self.hwnd = user.CreateWindowExA(0, b"STATIC", b"shadercompare", 0, 0, 0, 64, 64, None, None, None, None)
        pp = PresentParams(BackBufferWidth=64, BackBufferHeight=64, BackBufferFormat=21, SwapEffect=1,
                           hDeviceWindow=self.hwnd, Windowed=True)
        dev = VP()
        check(call(self.d3d, 16, HR, [UINT, UINT, W.HWND, W.DWORD, C.POINTER(PresentParams), C.POINTER(VP)],
                   0, 1, self.hwnd, 0x40 | 0x02, C.byref(pp), C.byref(dev)), "CreateDevice(HAL)")
        self.dev = dev
        self.rt, self.sys = VP(), VP()
        check(call(dev, 28, HR, [UINT, UINT, UINT, UINT, W.DWORD, W.BOOL, C.POINTER(VP), VP],
                   SIZE, SIZE, 21, 0, 0, False, C.byref(self.rt), None), "CreateRenderTarget")
        check(call(dev, 36, HR, [UINT, UINT, UINT, UINT, C.POINTER(VP), VP],
                   SIZE, SIZE, 21, 2, C.byref(self.sys), None), "CreateOffscreenPlainSurface")
        check(call(dev, 37, HR, [W.DWORD, VP], 0, self.rt), "SetRenderTarget")
        call(dev, 39, HR, [VP], None)
        self.textures = {}

    def texture(self, name, cube, seed, variant):
        key = (name, cube, seed, variant)
        if key in self.textures:
            return self.textures[key]
        rng = random.Random(zlib.crc32(("%s|%d|%d" % (name, seed, variant)).encode()))
        n = 64
        corners = [[rng.randrange(256) for _ in range(4)] for _ in range(4)]

        def pixels(shift):
            out = bytearray(n * n * 4)
            for y in range(n):
                for x in range(n):
                    fx, fy = x / (n - 1), y / (n - 1)
                    for c in range(4):
                        v = (corners[0][c] * (1 - fx) * (1 - fy) + corners[1][c] * fx * (1 - fy) +
                             corners[2][c] * (1 - fx) * fy + corners[3][c] * fx * fy)
                        v += ((x * 37 + y * 91 + c * 53 + shift) % 64) - 32
                        # hard 0 and 255 blocks: the edge values ps_1_x arithmetic is sensitive to
                        if (x // 8 + y // 8 + c) % 11 == 0:
                            v = 255 if (x // 8) % 2 else 0
                        out[(y * n + x) * 4 + c] = int(min(255, max(0, v)))
            return bytes(out)

        tex = VP()
        if cube:
            check(call(self.dev, 25, HR, [UINT, UINT, W.DWORD, UINT, UINT, C.POINTER(VP), VP],
                       n, 1, 0, 21, 1, C.byref(tex), None), "CreateCubeTexture")
        else:
            check(call(self.dev, 23, HR, [UINT, UINT, UINT, W.DWORD, UINT, UINT, C.POINTER(VP), VP],
                       n, n, 1, 0, 21, 1, C.byref(tex), None), "CreateTexture")
        for face in range(6 if cube else 1):
            lr = LockedRect()
            if cube:
                check(call(tex, 19, HR, [UINT, UINT, C.POINTER(LockedRect), VP, W.DWORD], face, 0, C.byref(lr), None, 0),
                      "LockRect")
            else:
                check(call(tex, 19, HR, [UINT, C.POINTER(LockedRect), VP, W.DWORD], 0, C.byref(lr), None, 0), "LockRect")
            data = pixels(face * 17)
            for y in range(n):
                C.memmove(lr.pBits + y * lr.Pitch, data[y * n * 4:(y + 1) * n * 4], n * 4)
            if cube:
                call(tex, 20, HR, [UINT, UINT], face, 0)
            else:
                call(tex, 20, HR, [UINT], 0)
        self.textures[key] = tex
        return tex

    def read(self):
        check(call(self.dev, 32, HR, [VP, VP], self.rt, self.sys), "GetRenderTargetData")
        lr = LockedRect()
        check(call(self.sys, 13, HR, [C.POINTER(LockedRect), VP, W.DWORD], C.byref(lr), None, 16), "LockRect")
        data = b"".join(C.string_at(lr.pBits + y * lr.Pitch, SIZE * 4) for y in range(SIZE))
        call(self.sys, 14, HR, [])
        return data


# ---------------------------------------------------------------------------------------------- test data
DATASETS = {
    # name: (constant range, texcoord range). "over" goes past what ps_1_x can hold (constants clamp to -1..1).
    "unit": ((0.0, 1.0), (0.0, 1.0)),
    "signed": ((-1.0, 1.0), (-1.0, 2.0)),
    "over": ((-2.0, 4.0), (-4.0, 4.0)),
    # one cause at a time: only engine constants out of range, or only interpolated texture coordinates
    "const": ((-2.0, 4.0), (0.0, 1.0)),
    "uv": ((0.0, 1.0), (-4.0, 4.0)),
}
SEEDS = (1, 2, 3)


def quad(uv_range, seed):
    lo, hi = uv_range
    rng = random.Random(seed * 7919)
    colors = [[rng.getrandbits(32) for _ in range(2)] for _ in range(4)]
    colors[0][0], colors[3][0] = 0x00000000, 0xFFFFFFFF
    sets = []
    for i in range(8):
        ends = [[rng.uniform(lo, hi) for _ in range(4)] for _ in range(4)]
        ends[0][0], ends[0][1] = lo, lo
        ends[1][0], ends[1][1] = hi, lo
        ends[2][0], ends[2][1] = lo, hi
        ends[3][0], ends[3][1] = hi, hi
        sets.append(ends)
    blob = b""
    corners = [(0, 0), (SIZE, 0), (0, SIZE), (SIZE, SIZE)]
    import struct
    for v, (x, y) in enumerate(corners):
        blob += struct.pack("<4f2I", x - 0.5, y - 0.5, 0.5, 1.0, colors[v][0], colors[v][1])
        for i in range(8):
            blob += struct.pack("<4f", *sets[i][v])
    return C.create_string_buffer(blob, len(blob)), len(blob) // 4


FVF = 0x004 | 0x040 | 0x080 | 0x800
for _i in range(8):
    FVF |= 2 << (16 + _i * 2)


# ---------------------------------------------------------------------------------------------- effects
class Effect:
    def __init__(self, gpu, dll, root, path, defines):
        self.gpu = gpu
        self.dll = dll
        macros = (Macro * (len(defines) + 1))()
        for i, (k, v) in enumerate(defines.items()):
            macros[i] = Macro(k.encode(), v.encode())
        inc = Include(root, os.path.dirname(path))
        source = open(path, "rb").read()
        fx, errors = VP(), VP()
        hr = dll.D3DXCreateEffect(gpu.dev, source, len(source), macros, inc.pointer(), 0, None, C.byref(fx),
                                  C.byref(errors))
        text = ""
        if errors:
            text = C.string_at(call(errors, 3, VP, []), call(errors, 4, W.DWORD, [])).decode("latin-1")
            call(errors, 2, W.ULONG, [])
        if hr < 0:
            lines = [l for l in text.splitlines() if "error" in l] or text.splitlines() or ["0x%08X" % (hr & 0xFFFFFFFF)]
            raise RuntimeError(re.sub(r"^.*?(\(\d+)", r"\1", lines[0])[:200])
        self.fx = fx

    def release(self):
        call(self.fx, 2, W.ULONG, [])

    def disassemble(self, pd):
        buf = VP()
        if self.dll.D3DXDisassembleShader(pd.PS, False, None, C.byref(buf)) < 0:
            return "(disassembly failed)"
        text = C.string_at(call(buf, 3, VP, []), call(buf, 4, W.DWORD, [])).rstrip(b"\0").decode("latin-1")
        call(buf, 2, W.ULONG, [])
        return text

    def techniques(self):
        desc = EffectDesc()
        check(call(self.fx, 3, HR, [C.POINTER(EffectDesc)], C.byref(desc)), "GetDesc")
        out = []
        for i in range(desc.Techniques):
            tech = call(self.fx, 12, VP, [UINT], i)
            td = TechDesc()
            check(call(self.fx, 5, HR, [VP, C.POINTER(TechDesc)], tech, C.byref(td)), "GetTechniqueDesc")
            passes = []
            for p in range(td.Passes):
                pd = PassDesc()
                check(call(self.fx, 6, HR, [VP, C.POINTER(PassDesc)], call(self.fx, 14, VP, [VP, UINT], tech, p),
                           C.byref(pd)), "GetPassDesc")
                passes.append(pd)
            out.append((tech, (td.Name or b"").decode("latin-1"), passes))
        return desc.Parameters, out

    def fill_constants(self, count, rng_range, seed):
        lo, hi = rng_range
        for i in range(count):
            h = call(self.fx, 8, VP, [VP, UINT], None, i)
            d = ParamDesc()
            if call(self.fx, 4, HR, [VP, C.POINTER(ParamDesc)], h, C.byref(d)) < 0:
                continue
            # scalar/vector/matrix (class 0..3) and float/int/bool (type 3/2/1); strings, textures, structs stay
            if d.Class > 3 or d.Type not in (1, 2, 3) or not d.Bytes:
                continue
            rng = random.Random(zlib.crc32(d.Name + b"|%d" % seed))
            n = d.Bytes // 4
            if d.Type == 3:
                buf = (C.c_float * n)(*[rng.uniform(lo, hi) for _ in range(n)])
            elif d.Type == 2:
                buf = (C.c_int * n)(*[rng.randrange(0, 3) for _ in range(n)])
            else:
                buf = (C.c_int * n)(*[rng.randrange(0, 2) for _ in range(n)])
            call(self.fx, 20, HR, [VP, VP, UINT], h, buf, d.Bytes)

    def constants(self, pd):
        """Names of the float constants the pixel shader reads."""
        table = VP()
        if self.dll.D3DXGetShaderConstantTable(pd.PS, C.byref(table)) < 0:
            return []
        td = TableDesc()
        call(table, 5, HR, [C.POINTER(TableDesc)], C.byref(td))
        out = []
        for i in range(td.Constants):
            cd, n = ConstantDesc(), UINT(1)
            call(table, 6, HR, [VP, C.POINTER(ConstantDesc), C.POINTER(UINT)], call(table, 8, VP, [VP, UINT], None, i),
                 C.byref(cd), C.byref(n))
            if cd.RegisterSet != 3:
                out.append((cd.Name or b"").decode("latin-1"))
        call(table, 2, W.ULONG, [])
        return out

    def samplers(self, pd):
        """(register, name, is_cube, is_volume) of the pixel shader's samplers, from its constant table."""
        table = VP()
        if self.dll.D3DXGetShaderConstantTable(pd.PS, C.byref(table)) < 0:
            return None
        td = TableDesc()
        call(table, 5, HR, [C.POINTER(TableDesc)], C.byref(td))
        out = []
        for i in range(td.Constants):
            h = call(table, 8, VP, [VP, UINT], None, i)
            cd, n = ConstantDesc(), UINT(1)
            call(table, 6, HR, [VP, C.POINTER(ConstantDesc), C.POINTER(UINT)], h, C.byref(cd), C.byref(n))
            if cd.RegisterSet == 3:
                for r in range(cd.RegisterCount):
                    out.append((cd.RegisterIndex + r, (cd.Name or b"").decode("latin-1"), cd.Type == 14, cd.Type == 13))
        call(table, 2, W.ULONG, [])
        return out

    def draw(self, tech, index, pd, params, data, seed, cubes=()):
        gpu, dev = self.gpu, self.gpu.dev
        crange, uvrange = DATASETS[data]
        self.fill_constants(params, crange, seed)
        check(call(self.fx, 58, HR, [VP], tech), "SetTechnique")
        passes = UINT()
        check(call(self.fx, 63, HR, [C.POINTER(UINT), W.DWORD], C.byref(passes), 0), "Begin")
        hr = call(self.fx, 64, HR, [UINT], index)
        if hr < 0:
            call(self.fx, 67, HR, [])
            check(hr, "BeginPass")
        try:
            call(self.fx, 65, HR, [])
            for state, value in ((7, 0), (15, 0), (22, 1), (27, 0), (28, 0), (52, 0), (168, 15), (174, 0), (194, 0),
                                 (137, 0), (8, 3), (9, 2)):
                call(dev, 57, HR, [UINT, W.DWORD], state, value)
            call(dev, 92, HR, [VP], None)
            check(call(dev, 89, HR, [W.DWORD], FVF), "SetFVF")
            for stage in range(8):
                call(dev, 65, HR, [W.DWORD, VP], stage, gpu.texture("stage%d" % stage, False, seed, 0))
                # the same sampling as the reflected samplers below, also for asm shaders without a constant table
                for st, val in ((1, 1), (2, 1), (5, 2), (6, 2), (7, 0), (11, 0)):
                    call(dev, 69, HR, [W.DWORD, UINT, W.DWORD], stage, st, val)
                call(dev, 67, HR, [W.DWORD, UINT, W.DWORD], stage, 24, 0)  # no projected texture coordinates
            for reg, name, cube, volume in self.samplers(pd) or []:
                call(dev, 65, HR, [W.DWORD, VP], reg, gpu.texture(name, cube or name in cubes, seed, 0))
                for st, val in ((1, 1), (2, 1), (5, 2), (6, 2), (7, 0), (11, 0)):
                    call(dev, 69, HR, [W.DWORD, UINT, W.DWORD], reg, st, val)
            verts, stride = quad(uvrange, seed)
            stride = len(verts.raw) // 4
            call(dev, 43, HR, [W.DWORD, VP, W.DWORD, W.DWORD, C.c_float, W.DWORD], 0, None, 1, 0x00808080, 1.0, 0)
            check(call(dev, 41, HR, []), "BeginScene")
            hr = call(dev, 83, HR, [UINT, UINT, VP, UINT], 5, 2, verts, stride)
            call(dev, 42, HR, [])
            check(hr, "DrawPrimitiveUP")
            # read inside the pass: End() restores the constants the pass states set
            gpu.ps_constants = (C.c_float * 32)()
            call(dev, 110, HR, [UINT, VP, UINT], 0, gpu.ps_constants, 8)
        finally:
            call(self.fx, 66, HR, [])
            call(self.fx, 67, HR, [])
        return gpu.read()


def load_dll(n):
    dll = C.WinDLL("d3dx9_%d" % n)
    dll.D3DXCreateEffect.argtypes = [VP, VP, UINT, VP, VP, W.DWORD, VP, C.POINTER(VP), C.POINTER(VP)]
    dll.D3DXCreateEffect.restype = HR
    dll.D3DXGetShaderConstantTable.argtypes = [VP, C.POINTER(VP)]
    dll.D3DXGetShaderConstantTable.restype = HR
    dll.D3DXDisassembleShader.argtypes = [VP, W.BOOL, VP, C.POINTER(VP)]
    dll.D3DXDisassembleShader.restype = HR
    return dll


def version(ptr):
    if not ptr:
        return None
    v = C.cast(ptr, C.POINTER(W.DWORD))[0]
    return "ps_%d_%d" % ((v >> 8) & 0xFF, v & 0xFF)


def bytecode(ptr):
    out, p = [], C.cast(ptr, C.POINTER(W.DWORD))
    i = 1
    while True:
        t = p[i]
        if t == 0x0000FFFF:
            return tuple(out)
        if t & 0xFFFF == 0xFFFE:
            i += 1 + ((t >> 16) & 0x7FFF)
            continue
        out.append(t)
        i += 1


def defines(profile, ver):
    d = {}
    for line in open(os.path.join(HERE, "defines.txt")):
        if "=" in line:
            k, v = line.strip().split("=", 1)
            d[k] = v
    d.update({"VSMODEL": "vs_1_1", "PSMODEL": profile, "PSVERSION": ver,
              "PS2_EXT": profile if profile != "ps_1_4" else "ps_2_0", "_FORCE_1_4_SHADERS_": "0",
              "_FORCE_1_3_SHADERS_": "0", "LOWPSMODEL": "ps_1_4" if profile == "ps_1_4" else "ps_2_0"})
    # sampler-filter and light-count macros the engine adds; most Ra effects do not parse without them
    for k in ("FILTER_STM_DIFF_MIN", "FILTER_STM_DIFF_MAG", "FILTER_STM_NORM_MIP", "FILTER_BM_DIFF_MIN",
              "FILTER_BM_DIFF_MAG", "FILTER_BM_NORM_MIP"):
        d.setdefault(k, "Linear")
    for k, v in (("FILTER_STM_DIFF_MAX_ANISOTROPY", "1"), ("FILTER_BM_DIFF_MAX_ANISOTROPY", "1"), ("NUM_LIGHTS", "1"),
                 ("RAPATH", "1")):
        d.setdefault(k, v)
    return d


# Ra shaders only compile with the permutation defines the engine adds. A few common ones per file.
def _stm(*features, sets=("Base",)):
    d = {"NUM_TEXSETS": str(len(sets)), "NUM_LIGHTS": "1", "RAPATH": "1",
         "FILTER_STM_DIFF_MIN": "Linear", "FILTER_STM_DIFF_MAG": "Linear", "FILTER_STM_NORM_MIP": "Linear",
         "FILTER_STM_DIFF_MAX_ANISOTROPY": "1"}
    for name in ("BASE", "DETAIL", "DIRT", "CRACK", "NBASE", "NDETAIL", "NCRACK", "PARALLAXDETAIL", "LIGHTMAP",
                 "POINTLIGHT", "SHADOW", "ENVMAP"):
        if name not in ("DIRT",):
            d["_%s_" % name] = "0"
    for i, name in enumerate(sets):
        d["Tex%sPackedInd" % name] = str(i)
    for f in features:
        d["_%s_" % f] = "1"
    return d


PERMUTATIONS = {
    "RaShaderSTM.fx": {
        "base": _stm("BASE"),
        "base-detail": _stm("BASE", "DETAIL", sets=("Base", "Detail")),
        "base-detail-dirt": _stm("BASE", "DETAIL", "DIRT", sets=("Base", "Detail", "Dirt")),
        "base-detail-lightmap": _stm("BASE", "DETAIL", "LIGHTMAP", sets=("Base", "Detail", "LightMap")),
        "base-detail-nbase": _stm("BASE", "DETAIL", "NBASE", sets=("Base", "Detail")),
        "base-detail-pointlight": _stm("BASE", "DETAIL", "POINTLIGHT", sets=("Base", "Detail")),
    },
}


def load_permutation(file, label):
    return PERMUTATIONS.get(os.path.basename(file), {}).get(label, {})


# ---------------------------------------------------------------------------------------------- staging
def stage(args):
    """Builds <out>/stage-retail and <out>/stage-new from the game zips plus the corrected loose files."""
    mods = os.path.join(args.game, "mods")
    trees = {}
    for label in ("retail", "new"):
        root = os.path.join(args.out, "stage-" + label)
        shutil.rmtree(root, ignore_errors=True)
        for sub, zips in (("shaders", [os.path.join(mods, "bf2", "Shaders_client.zip")]),
                          ("mods/bf2/shaders", [os.path.join(mods, "bf2", "Shaders_client.zip")]),
                          ("mods/xpack/shaders", [os.path.join(mods, "xpack", "Shaders_client.zip")])):
            dest = os.path.join(root, sub)
            os.makedirs(dest)
            for z in zips:
                zipfile.ZipFile(z).extractall(dest)
        for z in ("openbf2_sdffonts_shaders_client.zip", "suppressioneffect_shader_client.zip",
                  "openbf2_nametag_shader_client.zip"):
            p = os.path.join(mods, args.mod, z)
            if os.path.isfile(p):
                zipfile.ZipFile(p).extractall(os.path.join(root, "shaders"))
        trees[label] = root
    for src, subs in (("bf2/shaders_client", ("shaders", "mods/bf2/shaders")),
                      ("xpack/shaders_client", ("mods/xpack/shaders",))):
        folder = os.path.join(args.corrected, src)
        for name in os.listdir(folder):
            for sub in subs:
                shutil.copyfile(os.path.join(folder, name), os.path.join(trees["new"], sub, name))
    return trees


def targets(args):
    out = []
    for src, sub in (("bf2/shaders_client", "shaders"), ("xpack/shaders_client", "mods/xpack/shaders")):
        for name in sorted(os.listdir(os.path.join(args.corrected, src))):
            if name.lower().endswith((".fx", ".dfx")):
                out.append(sub + "/" + name)
    # Ra effects that were not edited themselves but include an edited common file
    for sub in ("shaders", "mods/xpack/shaders"):
        for name in sorted(os.listdir(os.path.join(args.out, "stage-new", sub))):
            if name.startswith("RaShader") and name.endswith(".fx") and "Common" not in name:
                if "%s/%s" % (sub, name) not in out:
                    out.append("%s/%s" % (sub, name))
        for name, perms in PERMUTATIONS.items():
            out += ["%s/%s#%s" % (sub, name, label) for label in perms]
    return out


# ---------------------------------------------------------------------------------------------- worker: one file
def compare(a, b):
    import numpy as np
    x = np.frombuffer(a, np.uint8).astype(np.int16)
    y = np.frombuffer(b, np.uint8).astype(np.int16)
    d = np.abs(x - y).reshape(SIZE, SIZE, 4)
    worst = d.max(axis=2)
    return {"max": int(d.max()), "mean": float(d.mean()), "over1": int((worst > 1).sum()),
            "over4": int((worst > 4).sum()), "max_bgra": [int(v) for v in d.reshape(-1, 4).max(axis=0)]}


def save_images(folder, stem, a, b):
    import numpy as np
    from PIL import Image
    os.makedirs(folder, exist_ok=True)
    x = np.frombuffer(a, np.uint8).reshape(SIZE, SIZE, 4)
    y = np.frombuffer(b, np.uint8).reshape(SIZE, SIZE, 4)

    def panel(img):
        rgb = img[:, :, [2, 1, 0]]
        alpha = np.repeat(img[:, :, 3:4], 3, axis=2)
        return np.concatenate([rgb, alpha], axis=0)

    diff = np.clip(np.abs(x.astype(np.int16) - y.astype(np.int16)) * 8, 0, 255).astype(np.uint8)
    gap = np.full((SIZE * 2, 4, 3), 255, np.uint8)
    sheet = np.concatenate([panel(x), gap, panel(y), gap, panel(diff)], axis=1)
    Image.fromarray(sheet).resize((sheet.shape[1] * 2, sheet.shape[0] * 2), Image.NEAREST).save(
        os.path.join(folder, stem + ".png"))


def worker(args):
    results = []
    args.file, _, label = args.file.partition("#")
    extra = load_permutation(args.file, label)
    gpu = Gpu()
    old_dll, new_dll = load_dll(args.dll_a), load_dll(args.dll_b)
    path_a = os.path.join(args.out, "stage-retail", args.file)
    path_b = os.path.join(args.out, "stage-new", args.file)
    fail = lambda why, **kw: results.append(dict(file=args.file, status="NOT TESTED", reason=why, **kw))
    a = b = None
    # Ra permutations: the engine tries profiles in this order and keeps the first that compiles (EffectManager.cpp,
    # kPsModel). Side A does the same with d3dx9_31; side B does it with d3dx9_43, which refuses ps_1_x.
    ra = os.path.basename(args.file).startswith("RaShader")
    order_a = [("ps_1_3", "13"), ("ps_1_4", "14"), ("ps_2_a", "21"), ("ps_2_0", "20")] if ra else [("ps_1_4", "14")]
    order_b = [("ps_2_a", "21"), ("ps_2_b", "22"), ("ps_2_0", "20")] if ra else [("ps_2_0", "20")]

    def first(dll, tree, path, order):
        for n, (profile, ver) in enumerate(order):
            try:
                return Effect(gpu, dll, tree, path, dict(defines(profile, ver), **extra))
            except Exception:
                if n == len(order) - 1:
                    raise

    try:
        a = first(old_dll, os.path.join(args.out, "stage-retail"), path_a, order_a)
    except Exception as e:
        fail("original does not compile standalone (d3dx9_%d): %s" % (args.dll_a, e))
    if a:
        try:
            b = first(new_dll, os.path.join(args.out, "stage-new"), path_b, order_b)
        except Exception as e:
            fail("corrected does not compile (d3dx9_%d): %s" % (args.dll_b, e))
    if a and b:
        na, ta = a.techniques()
        nb, tb = b.techniques()
        if len(ta) != len(tb):
            fail("technique count differs %d/%d" % (len(ta), len(tb)))
        for t, ((ha, name, pa), (hb, _, pb)) in enumerate(zip(ta, tb)):
            if len(pa) != len(pb):
                fail("pass count differs", technique=name)
            for i, (da, db) in enumerate(zip(pa, pb)):
                key = dict(file=args.file, technique=name, index=t, pass_=i, profile_a=version(da.PS),
                           profile_b=version(db.PS))
                if not da.PS and not db.PS:
                    results.append(dict(key, status="NO PS", reason="fixed-function pass, no pixel shader"))
                    continue
                if not da.PS or not db.PS:
                    results.append(dict(key, status="NOT TESTED", reason="only one side has a pixel shader"))
                    continue
                if bytecode(da.PS) == bytecode(db.PS):
                    results.append(dict(key, status="SAME CODE"))
                    continue
                if any(s[3] for s in (a.samplers(da) or []) + (b.samplers(db) or [])):
                    results.append(dict(key, status="NOT TESTED", reason="volume texture sampler"))
                    continue
                # ps_1_x constant tables call every sampler 2D, so take "cube" from whichever side knows it
                cubes = {s[1] for s in (a.samplers(da) or []) + (b.samplers(db) or []) if s[2]}
                try:
                    sets = {}
                    for data in DATASETS:
                        worst, images, varies = None, None, False
                        for seed in SEEDS:
                            try:
                                side = "original"
                                x = a.draw(ha, i, da, na, data, seed, cubes)
                                side = "corrected"
                                y = b.draw(hb, i, db, nb, data, seed, cubes)
                            except RuntimeError as e:
                                raise RuntimeError("%s side: %s" % (side, e))
                            varies = varies or len(set(x[j:j + 4] for j in range(0, len(x), 404))) > 1
                            m = compare(x, y)
                            if worst is None or (m["over4"], m["max"]) > (worst["over4"], worst["max"]):
                                worst, images = m, (x, y)
                        worst["varies"] = varies
                        sets[data] = worst
                        if worst["over4"]:
                            stem = "%s%s_t%d_p%d_%s" % (os.path.splitext(args.file.replace("/", "_"))[0],
                                                       "_" + label if label else "", t, i, data)
                            save_images(os.path.join(args.out, "images"), stem, *images)
                            worst["image"] = stem + ".png"
                            for side, fx, pd in (("A", a, da), ("B", b, db)):
                                with open(os.path.join(args.out, "images", "%s_%s.asm" % (stem, side)), "w") as f:
                                    f.write(fx.disassemble(pd))
                    wider = max(sets[n]["max"] for n in sets if n != "unit")
                    status = "FAIL" if sets["unit"]["max"] > 4 else ("RANGE" if wider > 4 else "PASS")
                    results.append(dict(key, status=status, sets=sets, constants=b.constants(db)))
                except Exception as e:
                    results.append(dict(key, status="NOT TESTED", reason="draw: %s" % e))
    if label:
        for r in results:
            r["file"] = "%s#%s" % (r["file"], label)
    print("@@" + json.dumps(results))


# ---------------------------------------------------------------------------------------------- report
def report(args, results):
    import csv
    with open(os.path.join(args.out, "results.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["file", "technique", "tech_index", "pass", "status", "profile_a", "profile_b", "dataset",
                    "max", "mean", "pixels_over_1", "pixels_over_4", "image", "reason"])
        for r in results:
            base = [r.get("file"), r.get("technique"), r.get("index"), r.get("pass_"), r["status"],
                    r.get("profile_a"), r.get("profile_b")]
            if "sets" in r:
                for name, m in r["sets"].items():
                    w.writerow(base + [name, m["max"], "%.4f" % m["mean"], m["over1"], m["over4"],
                                       m.get("image", ""), ""])
            else:
                w.writerow(base + ["", "", "", "", "", "", r.get("reason", "")])
    count = {}
    for r in results:
        count[r["status"]] = count.get(r["status"], 0) + 1
    lines = ["# ShaderCompare raw result", "", "Counts: " + ", ".join("%s %d" % kv for kv in sorted(count.items())), "",
             "| File | Technique | Pass | A -> B | Status | unit max/px>4 | signed max/px>4 | over max/px>4 |",
             "|---|---|---|---|---|---|---|---|"]
    tested = [r for r in results if "sets" in r]
    tested.sort(key=lambda r: (-r["sets"]["unit"]["max"], -r["sets"]["signed"]["max"]))
    for r in tested:
        cells = ["%d / %d" % (r["sets"][n]["max"], r["sets"][n]["over4"]) for n in DATASETS]
        lines.append("| %s | %s | %d | %s -> %s | %s | %s |" % (
            r["file"], r["technique"], r["pass_"], r["profile_a"], r["profile_b"], r["status"], " | ".join(cells)))
    lines += ["", "## Not tested", "", "| File | Technique | Pass | Reason |", "|---|---|---|---|"]
    for r in results:
        if r["status"] == "NOT TESTED":
            lines.append("| %s | %s | %s | %s |" % (r.get("file"), r.get("technique", ""), r.get("pass_", ""),
                                                    r.get("reason", "").replace("|", "/")))
    open(os.path.join(args.out, "results.md"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
    print("Counts:", count)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", default=r"D:\OpenBF2\Battlefield 2 Testing versions\OpenBF2CE")
    ap.add_argument("--mod", default="lauvhjells")
    ap.add_argument("--corrected", default=r"D:\OpenBF2\META\resources\shaders-pure-43")
    ap.add_argument("--out", default=r"D:\OpenBF2\out\dx9-pure-43\shadercompare")
    ap.add_argument("--only", default="", help="test only files whose name contains this text")
    ap.add_argument("--dll-a", type=int, default=31)
    ap.add_argument("--dll-b", type=int, default=43)
    ap.add_argument("--file", help=argparse.SUPPRESS)
    args = ap.parse_args()
    if args.file:
        return worker(args)
    os.makedirs(args.out, exist_ok=True)
    shutil.rmtree(os.path.join(args.out, "images"), ignore_errors=True)
    stage(args)
    results = []
    files = [f for f in targets(args) if args.only.lower() in f.lower()]
    for n, name in enumerate(files):
        cmd = [sys.executable, "-B", os.path.abspath(__file__), "--file", name, "--out", args.out,
               "--dll-a", str(args.dll_a), "--dll-b", str(args.dll_b)]
        try:
            p = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
            line = [l for l in p.stdout.splitlines() if l.startswith("@@")]
            if line:
                part = json.loads(line[0][2:])
            else:
                tail = (p.stderr.strip().splitlines() or ["no output"])[-1]
                part = [dict(file=name, status="NOT TESTED", reason="test process ended %d: %s" % (p.returncode, tail))]
        except subprocess.TimeoutExpired:
            part = [dict(file=name, status="NOT TESTED", reason="timeout")]
        results += part
        print("[%d/%d] %s: %s" % (n + 1, len(files), name, ", ".join(
            "%s %d" % (s, sum(r["status"] == s for r in part)) for s in sorted({r["status"] for r in part})) or "no passes"),
            flush=True)
    json.dump(results, open(os.path.join(args.out, "results.json"), "w"), indent=1)
    report(args, results)


if __name__ == "__main__":
    main()
