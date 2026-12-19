"""compare11: offline pixel-shader output test, D3D9 (d3dx9_43, ps_2_x) vs D3D11 (shader model 5).

Both sides compile the same corrected effect source with the same defines. The same test data is drawn on the real
GPU through both and compared per channel. It does not start the game. Build fxsm5.exe first (build.cmd) and run
ShaderCompare once so that its stage-new tree exists. See README.md.
"""
import argparse, ctypes as C, json, os, shutil, struct, subprocess, sys, tempfile
from ctypes import wintypes as W

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "ShaderCompare"))
import shadercompare as sc  # noqa: E402

VP, UINT, HR = C.c_void_p, C.c_uint, C.c_long
SIZE = sc.SIZE
call, check = sc.call, sc.check


# ------------------------------------------------------------------------------------------------ D3D structures
class Fields(C.Structure):
    pass


def struct_of(name, *fields):
    return type(name, (C.Structure,), {"_fields_": list(fields)})


U = lambda *names: [(n, UINT) for n in names]
ShaderDesc = struct_of("ShaderDesc", ("Version", UINT), ("Creator", C.c_char_p),
                       *U("Flags", "ConstantBuffers", "BoundResources", "InputParameters"), ("pad", UINT * 48))
SigDesc = struct_of("SigDesc", ("SemanticName", C.c_char_p),
                    *U("SemanticIndex", "Register", "SystemValueType", "ComponentType"),
                    ("Mask", C.c_ubyte), ("ReadWriteMask", C.c_ubyte), ("Stream", UINT), ("MinPrecision", UINT))
BindDesc = struct_of("BindDesc", ("Name", C.c_char_p), *U("Type", "BindPoint", "BindCount", "uFlags", "ReturnType",
                                                          "Dimension", "NumSamples"), ("pad", UINT * 4))
CbDesc = struct_of("CbDesc", ("Name", C.c_char_p), *U("Type", "Variables", "Size", "uFlags"))
VarDesc = struct_of("VarDesc", ("Name", C.c_char_p), *U("StartOffset", "Size", "uFlags"), ("DefaultValue", VP),
                    *U("a", "b", "c", "d"))
TypeDesc = struct_of("TypeDesc", *U("Class", "Type", "Rows", "Columns", "Elements", "Members", "Offset"),
                     ("Name", C.c_char_p), ("pad", UINT * 4))
BufferDesc = struct_of("BufferDesc", *U("ByteWidth", "Usage", "BindFlags", "CPUAccessFlags", "MiscFlags", "Stride"))
SubData = struct_of("SubData", ("pSysMem", VP), ("SysMemPitch", UINT), ("SysMemSlicePitch", UINT))
Tex2DDesc = struct_of("Tex2DDesc", *U("Width", "Height", "MipLevels", "ArraySize", "Format", "SampleCount",
                                      "SampleQuality", "Usage", "BindFlags", "CPUAccessFlags", "MiscFlags"))
SamplerDesc = struct_of("SamplerDesc", *U("Filter", "AddressU", "AddressV", "AddressW"), ("MipLODBias", C.c_float),
                        ("MaxAnisotropy", UINT), ("ComparisonFunc", UINT), ("BorderColor", C.c_float * 4),
                        ("MinLOD", C.c_float), ("MaxLOD", C.c_float))
RasterDesc = struct_of("RasterDesc", *U("FillMode", "CullMode", "FrontCounterClockwise"), ("DepthBias", C.c_int),
                       ("DepthBiasClamp", C.c_float), ("SlopeScaledDepthBias", C.c_float),
                       *U("DepthClipEnable", "ScissorEnable", "MultisampleEnable", "AntialiasedLineEnable"))
InputElement = struct_of("InputElement", ("SemanticName", C.c_char_p),
                         *U("SemanticIndex", "Format", "InputSlot", "AlignedByteOffset", "InputSlotClass",
                            "InstanceDataStepRate"))
Viewport = struct_of("Viewport", *[(n, C.c_float) for n in ("x", "y", "w", "h", "zmin", "zmax")])
Mapped = struct_of("Mapped", ("pData", VP), ("RowPitch", UINT), ("DepthPitch", UINT))
GUID = C.c_ubyte * 16


def guid(text):
    import uuid
    return GUID(*uuid.UUID(text).bytes_le)


IID_REFLECTION = guid("8d536ca1-0cca-4956-a837-786963755584")
compiler = C.WinDLL("d3dcompiler_47")


def blob_bytes(blob):
    data = C.string_at(call(blob, 3, VP, []), call(blob, 4, C.c_size_t, []))
    call(blob, 2, W.ULONG, [])
    return data


def compile_hlsl(source, profile):
    code, log = VP(), VP()
    src = source.encode()
    compiler.D3DCompile.argtypes = [VP, C.c_size_t, C.c_char_p, VP, VP, C.c_char_p, C.c_char_p, UINT, UINT,
                                    C.POINTER(VP), C.POINTER(VP)]
    hr = compiler.D3DCompile(src, len(src), None, None, None, b"main", profile.encode(), 0, 0, C.byref(code),
                             C.byref(log))
    if hr < 0:
        raise RuntimeError("test vertex shader: " + blob_bytes(log).decode("latin-1")[:200])
    return blob_bytes(code)


class Reflection:
    """Input signature, constant buffers and resource bindings of one SM5 blob."""

    def __init__(self, code):
        refl = VP()
        compiler.D3DReflect.argtypes = [C.c_char_p, C.c_size_t, C.POINTER(GUID), C.POINTER(VP)]
        check(compiler.D3DReflect(code, len(code), C.byref(IID_REFLECTION), C.byref(refl)), "D3DReflect")
        desc = ShaderDesc()
        check(call(refl, 3, HR, [VP], C.byref(desc)), "reflection GetDesc")
        self.inputs = []
        for i in range(desc.InputParameters):
            p = SigDesc()
            check(call(refl, 7, HR, [UINT, VP], i, C.byref(p)), "input desc")
            self.inputs.append((p.SemanticName.decode().upper(), p.SemanticIndex, p.Register, p.SystemValueType,
                                p.ComponentType, p.Mask))
        self.binds = []
        for i in range(desc.BoundResources):
            b = BindDesc()
            check(call(refl, 6, HR, [UINT, VP], i, C.byref(b)), "bind desc")
            self.binds.append((b.Name.decode("latin-1"), b.Type, b.BindPoint, b.Dimension))
        slots = {name: slot for name, kind, slot, _ in self.binds if kind == 0}
        self.buffers = []
        for i in range(desc.ConstantBuffers):
            cb = call(refl, 4, VP, [UINT], i)
            cd = CbDesc()
            check(call(cb, 0, HR, [VP], C.byref(cd)), "cbuffer desc")
            variables = []
            for v in range(cd.Variables):
                var = call(cb, 1, VP, [UINT], v)
                vd = VarDesc()
                check(call(var, 0, HR, [VP], C.byref(vd)), "variable desc")
                td = TypeDesc()
                check(call(call(var, 1, VP, []), 0, HR, [VP], C.byref(td)), "type desc")
                variables.append((vd.Name.decode("latin-1"), vd.StartOffset, vd.Size, td.Class, td.Type,
                                  td.Rows, td.Columns, td.Elements))
            self.buffers.append((slots.get(cd.Name.decode("latin-1"), 0), cd.Size, variables))
        call(refl, 2, W.ULONG, [])


def quad_vs(inputs):
    """A vertex shader whose outputs match the pixel shader's input signature, fed by the test quad."""
    outs, body = [], []
    has_position = False
    for n, (name, index, register, system, ctype, mask) in enumerate(sorted(inputs, key=lambda p: (p[2], p[5]))):
        width = bin(mask).count("1")
        swizzle = "xyzw"[:width]
        if system == 1 or name in ("SV_POSITION", "POSITION", "VPOS"):
            outs.append("float4 o%d : SV_Position;" % n)
            body.append("o.o%d = v.pos;" % n)
            has_position = True
            continue
        if name == "SV_ISFRONTFACE":
            continue
        if name == "TEXCOORD" and index < 8:
            value = "v.t%d" % index
        elif name == "COLOR" and index < 2:
            value = "v.c%d" % index
        elif name == "FOG":
            value = "float4(1,1,1,1)"
        else:
            value = "float4(0,0,0,0)"
        outs.append("float%d o%d : %s%d;" % (width, n, name, index))
        body.append("o.o%d = %s.%s;" % (n, value, swizzle))
    if not has_position:
        outs.append("float4 pos : SV_Position;")
        body.append("o.pos = v.pos;")
    return ("struct I { float4 pos : POSITION; float4 c0 : COLOR0; float4 c1 : COLOR1;"
            + "".join(" float4 t%d : TEXCOORD%d;" % (i, i) for i in range(8)) + " };\n"
            + "struct O { " + " ".join(outs) + " };\n"
            + "O main(I v) { O o; " + " ".join(body) + " return o; }\n")


# ------------------------------------------------------------------------------------------------ D3D11 device
class Gpu11:
    def __init__(self):
        d3d11 = C.WinDLL("d3d11")
        level = UINT(0xB000)
        self.dev, self.ctx, got = VP(), VP(), UINT()
        d3d11.D3D11CreateDevice.argtypes = [VP, UINT, VP, UINT, VP, UINT, UINT, C.POINTER(VP), C.POINTER(UINT),
                                            C.POINTER(VP)]
        check(d3d11.D3D11CreateDevice(None, 1, None, 0, C.byref(level), 1, 7, C.byref(self.dev), C.byref(got),
                                      C.byref(self.ctx)), "D3D11CreateDevice")
        self.rt = self.texture2d(Tex2DDesc(SIZE, SIZE, 1, 1, 87, 1, 0, 0, 0x20, 0, 0))
        self.staging = self.texture2d(Tex2DDesc(SIZE, SIZE, 1, 1, 87, 1, 0, 3, 0, 0x20000, 0))
        self.rtv = VP()
        check(call(self.dev, 9, HR, [VP, VP, C.POINTER(VP)], self.rt, None, C.byref(self.rtv)), "CreateRTV")
        self.raster = VP()
        rd = RasterDesc(3, 1, 0, 0, 0.0, 0.0, 1, 0, 0, 0)
        check(call(self.dev, 22, HR, [VP, C.POINTER(VP)], C.byref(rd), C.byref(self.raster)), "rasterizer")
        self.sampler = VP()
        sd = SamplerDesc(0x14, 1, 1, 1, 0.0, 1, 1, (C.c_float * 4)(), 0.0, 0.0)  # linear, point mip, wrap
        check(call(self.dev, 23, HR, [VP, C.POINTER(VP)], C.byref(sd), C.byref(self.sampler)), "sampler")
        self.textures = {}

    def texture2d(self, desc, data=None):
        tex = VP()
        check(call(self.dev, 5, HR, [VP, VP, C.POINTER(VP)], C.byref(desc), data, C.byref(tex)), "CreateTexture2D")
        return tex

    def view(self, gpu9, name, cube):
        """The D3D9 side's test texture, copied into a D3D11 shader resource view."""
        key = (name, cube)
        if key not in self.textures:
            src = gpu9.texture(name, cube, self.seed, 0)
            faces = 6 if cube else 1
            keep, subs = [], (SubData * faces)()
            for face in range(faces):
                lr = sc.LockedRect()
                if cube:
                    check(call(src, 19, HR, [UINT, UINT, VP, VP, W.DWORD], face, 0, C.byref(lr), None, 16), "LockRect")
                else:
                    check(call(src, 19, HR, [UINT, VP, VP, W.DWORD], 0, C.byref(lr), None, 16), "LockRect")
                buf = C.create_string_buffer(C.string_at(lr.pBits, lr.Pitch * 64), lr.Pitch * 64)
                call(src, 20, HR, [UINT, UINT] if cube else [UINT], *((face, 0) if cube else (0,)))
                keep.append(buf)
                subs[face] = SubData(C.cast(buf, VP), lr.Pitch, 0)
            tex = self.texture2d(Tex2DDesc(64, 64, 1, faces, 87, 1, 0, 0, 8, 0, 4 if cube else 0), subs)
            view = VP()
            check(call(self.dev, 7, HR, [VP, VP, C.POINTER(VP)], tex, None, C.byref(view)), "CreateSRV")
            self.textures[key] = (view, tex)
        return self.textures[key][0]

    def buffer(self, data, bind):
        desc = BufferDesc(len(data), 0, bind, 0, 0, 0)
        raw = C.create_string_buffer(data, len(data))
        sub = SubData(C.cast(raw, VP), 0, 0)
        buf = VP()
        check(call(self.dev, 3, HR, [VP, VP, C.POINTER(VP)], C.byref(desc), C.byref(sub), C.byref(buf)),
              "CreateBuffer")
        return buf

    def draw(self, gpu9, shader, fx9, data, seed, cubes):
        """shader = (ps blob, Reflection); constant values come from the D3D9 effect's current parameters."""
        code, refl = shader
        ctx, dev = self.ctx, self.dev
        self.seed = seed
        if seed != getattr(self, "texture_seed", None):
            self.textures.clear()
            self.texture_seed = seed
        ps, vs, layout = VP(), VP(), VP()
        check(call(dev, 15, HR, [C.c_char_p, C.c_size_t, VP, C.POINTER(VP)], code, len(code), None, C.byref(ps)),
              "CreatePixelShader")
        vcode = compile_hlsl(quad_vs(refl.inputs), "vs_5_0")
        check(call(dev, 12, HR, [C.c_char_p, C.c_size_t, VP, C.POINTER(VP)], vcode, len(vcode), None, C.byref(vs)),
              "CreateVertexShader")
        names = [(b"POSITION", 0), (b"COLOR", 0), (b"COLOR", 1)] + [(b"TEXCOORD", i) for i in range(8)]
        elements = (InputElement * len(names))()
        for i, (name, index) in enumerate(names):
            elements[i] = InputElement(name, index, 2, 0, i * 16, 0, 0)
        check(call(dev, 11, HR, [VP, UINT, C.c_char_p, C.c_size_t, C.POINTER(VP)], elements, len(names), vcode,
                   len(vcode), C.byref(layout)), "CreateInputLayout")

        raw, _ = sc.quad(sc.DATASETS[data][1], seed)
        stride9 = len(raw.raw) // 4
        verts = b""
        corners = [(-1, 1), (1, 1), (-1, -1), (1, -1)]
        for v, (x, y) in enumerate(corners):
            record = raw.raw[v * stride9:(v + 1) * stride9]
            c0, c1 = struct.unpack_from("<2I", record, 16)
            colour = lambda c: struct.pack("<4f", *[((c >> s) & 255) / 255.0 for s in (16, 8, 0, 24)])
            verts += struct.pack("<4f", x, y, 0.5, 1.0) + colour(c0) + colour(c1) + record[24:]
        vb = self.buffer(verts, 1)

        constants = []
        if any(v[0] == "bf2_c" for _, _, variables in refl.buffers for v in variables):
            registers = gpu9.ps_constants
            constants.append((0, self.buffer(bytes(registers), 4)))
        for slot, size, variables in refl.buffers:
            if variables and variables[0][0] == "bf2_c":
                continue
            block = bytearray((size + 15) & ~15)
            for name, offset, length, klass, vtype, rows, cols, elements_n in variables:
                packed = pack_value(fx9, name, klass, vtype, rows, cols, elements_n)
                block[offset:offset + length] = packed[:length].ljust(length, b"\0")
            constants.append((slot, self.buffer(bytes(block), 4)))

        clear = (C.c_float * 4)(128 / 255.0, 128 / 255.0, 128 / 255.0, 0.0)
        call(ctx, 110, None, [])  # ClearState
        call(ctx, 33, None, [UINT, C.POINTER(VP), VP], 1, C.byref(self.rtv), None)
        call(ctx, 50, None, [VP, VP], self.rtv, clear)
        vp = Viewport(0, 0, SIZE, SIZE, 0, 1)
        call(ctx, 44, None, [UINT, VP], 1, C.byref(vp))
        call(ctx, 43, None, [VP], self.raster)
        call(ctx, 17, None, [VP], layout)
        stride, offset = UINT(11 * 16), UINT(0)
        call(ctx, 18, None, [UINT, UINT, C.POINTER(VP), C.POINTER(UINT), C.POINTER(UINT)], 0, 1, C.byref(vb),
             C.byref(stride), C.byref(offset))
        call(ctx, 24, None, [UINT], 5)  # triangle strip
        call(ctx, 11, None, [VP, VP, UINT], vs, None, 0)
        call(ctx, 9, None, [VP, VP, UINT], ps, None, 0)
        for slot, buf in constants:
            call(ctx, 16, None, [UINT, UINT, C.POINTER(VP)], slot, 1, C.byref(buf))
        for name, kind, slot, dimension in refl.binds:
            if name.startswith("bf2_t") and kind == 2:
                view = self.view(gpu9, "stage%d" % slot, False)
                call(ctx, 8, None, [UINT, UINT, C.POINTER(VP)], slot, 1, C.byref(view))
            elif kind == 2:  # texture
                view = self.view(gpu9, name, dimension == 9 or name in cubes)
                call(ctx, 8, None, [UINT, UINT, C.POINTER(VP)], slot, 1, C.byref(view))
            elif kind == 3:  # sampler
                call(ctx, 10, None, [UINT, UINT, C.POINTER(VP)], slot, 1, C.byref(self.sampler))
        call(ctx, 13, None, [UINT, UINT], 4, 0)
        call(ctx, 47, None, [VP, VP], self.staging, self.rt)
        mapped = Mapped()
        check(call(ctx, 14, HR, [VP, UINT, UINT, UINT, VP], self.staging, 0, 1, 0, C.byref(mapped)), "Map")
        out = b"".join(C.string_at(mapped.pData + y * mapped.RowPitch, SIZE * 4) for y in range(SIZE))
        call(ctx, 15, None, [VP, UINT], self.staging, 0)
        for obj in [ps, vs, layout, vb] + [b for _, b in constants]:
            call(obj, 2, W.ULONG, [])
        return out


def pack_value(fx9, name, klass, vtype, rows, cols, elements):
    """The D3D9 effect parameter `name`, laid out as the SM5 constant buffer expects it."""
    handle = call(fx9, 9, VP, [VP, C.c_char_p], None, name.encode())
    if not handle:
        return b""
    d = sc.ParamDesc()
    if call(fx9, 4, HR, [VP, VP], handle, C.byref(d)) < 0 or d.Class > 3 or not d.Bytes:
        return b""
    buf = (C.c_uint * (d.Bytes // 4))()
    check(call(fx9, 21, HR, [VP, VP, UINT], handle, buf, d.Bytes), "GetValue " + name)
    words = list(buf)
    if d.Type == 3 and vtype in (1, 2):  # float parameter feeding an int/bool variable
        words = [int(struct.unpack("<f", struct.pack("<I", w))[0]) & 0xFFFFFFFF for w in words]
    elif d.Type in (1, 2) and vtype == 3:
        words = [struct.unpack("<I", struct.pack("<f", float(C.c_int(w).value)))[0] for w in words]
    step = max(d.Rows, 1) * max(d.Columns, 1)
    out = []
    for e in range(max(elements, 1)):
        item = words[e * step:(e + 1) * step]
        if len(item) < step:
            break
        at = lambda r, c: item[r * d.Columns + c] if r < d.Rows and c < d.Columns else 0
        if klass == 3:  # column-major matrix: one register per column
            registers = [[at(r, c) for r in range(rows)] for c in range(cols)]
        elif klass == 2:  # row-major matrix
            registers = [[at(r, c) for c in range(cols)] for r in range(rows)]
        else:
            registers = [[item[i] if i < len(item) else 0 for i in range(cols)]]
        for reg in registers:
            out += (reg + [0, 0, 0, 0])[:4]
    return struct.pack("<%dI" % len(out), *out)


# ------------------------------------------------------------------------------------------------ worker
def worker(args):
    results = []
    file, _, label = args.file.partition("#")
    extra = sc.load_permutation(file, label)
    root = os.path.join(args.stage, "stage-new")
    path = os.path.join(root, file)
    gpu9, gpu11 = sc.Gpu(), Gpu11()
    dll = sc.load_dll(43)
    ra = os.path.basename(file).startswith("RaShader")
    order = [("ps_2_a", "21"), ("ps_2_b", "22"), ("ps_2_0", "20")] if ra else [("ps_2_0", "20")]
    fx = None
    reason = ""
    for profile, version in order:
        macros = dict(sc.defines(profile, version), **extra)
        try:
            fx = sc.Effect(gpu9, dll, root, path, macros)
            break
        except Exception as e:
            reason = str(e)
    if not fx:
        print("@@" + json.dumps([dict(file=args.file, status="NOT TESTED", reason="D3D9 side: " + reason)]))
        return
    folder = tempfile.mkdtemp(prefix="fxsm5-")
    try:
        with open(os.path.join(folder, "defines.txt"), "w") as f:
            f.write("".join("%s=%s\n" % kv for kv in macros.items()))
        p = subprocess.run([args.tool, root, file, os.path.join(folder, "defines.txt"), folder], capture_output=True,
                           text=True, errors="replace", timeout=600)
        try:
            built = json.loads(p.stdout)
        except ValueError:
            built = {"error": "fxsm5 ended %d: %s" % (p.returncode, p.stderr[-200:])}
        if "error" in built:
            print("@@" + json.dumps([dict(file=args.file, status="BUILD FAIL", reason=built["error"][:300])]))
            return
        count, techniques = fx.techniques()
        for t, (handle, name, passes) in enumerate(techniques):
            for i, pd in enumerate(passes):
                key = dict(file=args.file, technique=name, index=t, pass_=i, profile=sc.version(pd.PS))
                entry = None
                if t < len(built["techniques"]) and i < len(built["techniques"][t]["passes"]):
                    entry = built["techniques"][t]["passes"][i]
                if not pd.PS:
                    results.append(dict(key, status="NO PS"))
                    continue
                if not entry or not entry["ps"]:
                    results.append(dict(key, status="BUILD FAIL",
                                        reason=(built["failures"] or ["no SM5 pixel shader"])[0][:300]))
                    continue
                samplers = fx.samplers(pd) or []
                if any(s[3] for s in samplers):
                    results.append(dict(key, status="NOT TESTED", reason="volume texture sampler"))
                    continue
                cubes = {s[1] for s in samplers if s[2]}
                try:
                    with open(os.path.join(folder, entry.get("linked") or entry["ps"]), "rb") as f:
                        code = f.read()
                    shader = (code, Reflection(code))
                    sets = {}
                    for data in sc.DATASETS:
                        worst, images, varies = None, None, False
                        for seed in sc.SEEDS:
                            gpu9.textures.clear()
                            x = fx.draw(handle, i, pd, count, data, seed, cubes)
                            y = gpu11.draw(gpu9, shader, fx.fx, data, seed, cubes)
                            varies = varies or len(set(x[j:j + 4] for j in range(0, len(x), 404))) > 1
                            m = sc.compare(x, y)
                            if worst is None or (m["over4"], m["max"]) > (worst["over4"], worst["max"]):
                                worst, images = m, (x, y)
                        worst["varies"] = varies
                        sets[data] = worst
                        if worst["over4"]:
                            stem = "%s_t%d_p%d_%s" % (os.path.splitext(args.file.replace("/", "_").replace("#", "_"))[0],
                                                      t, i, data)
                            sc.save_images(os.path.join(args.out, "images"), stem, *images)
                    wider = max(sets[n]["max"] for n in sets if n != "unit")
                    status = "FAIL" if sets["unit"]["max"] > 4 else ("RANGE" if wider > 4 else "PASS")
                    results.append(dict(key, status=status, sets=sets))
                except Exception as e:
                    results.append(dict(key, status="NOT TESTED", reason="draw: %s" % e))
    finally:
        shutil.rmtree(folder, ignore_errors=True)
    print("@@" + json.dumps(results))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", default=r"D:\OpenBF2\out\dx9-pure-43\shadercompare", help="folder holding stage-new")
    ap.add_argument("--corrected", default=r"D:\OpenBF2\META\resources\shaders-pure-43")
    ap.add_argument("--tool", default=r"D:\OpenBF2\out\dx11\tools\fxsm5.exe")
    ap.add_argument("--out", default=r"D:\OpenBF2\out\dx11\compare11")
    ap.add_argument("--only", default="")
    ap.add_argument("--file", help=argparse.SUPPRESS)
    args = ap.parse_args()
    if args.file:
        return worker(args)
    os.makedirs(args.out, exist_ok=True)
    shutil.rmtree(os.path.join(args.out, "images"), ignore_errors=True)
    stage_args = argparse.Namespace(corrected=args.corrected, out=args.stage)
    files = [f for f in sc.targets(stage_args) if args.only.lower() in f.lower()]
    results = []
    for n, name in enumerate(files):
        cmd = [sys.executable, "-B", os.path.abspath(__file__), "--file", name, "--stage", args.stage,
               "--out", args.out, "--tool", args.tool]
        try:
            p = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
            line = [l for l in p.stdout.splitlines() if l.startswith("@@")]
            part = json.loads(line[0][2:]) if line else [dict(
                file=name, status="NOT TESTED",
                reason="test process ended %d: %s" % (p.returncode, (p.stderr.strip().splitlines() or [""])[-1]))]
        except subprocess.TimeoutExpired:
            part = [dict(file=name, status="NOT TESTED", reason="timeout")]
        results += part
        print("[%d/%d] %s: %s" % (n + 1, len(files), name, ", ".join(
            "%s %d" % (s, sum(r["status"] == s for r in part)) for s in sorted({r["status"] for r in part}))),
            flush=True)
    json.dump(results, open(os.path.join(args.out, "results.json"), "w"), indent=1)
    count = {}
    for r in results:
        count[r["status"]] = count.get(r["status"], 0) + 1
    print("Counts:", count)
    flat = sum(1 for r in results if "sets" in r and not any(m["varies"] for m in r["sets"].values()))
    print("Passes whose picture is one flat colour on every data set (weak test):", flat)


if __name__ == "__main__":
    main()
