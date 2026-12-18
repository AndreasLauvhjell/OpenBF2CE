"""[CHOSEN, not recovered] Exact metadata in handwritten console binding classes.

Follow explicit constructor parameters, base initializers and inherited
constructors. Unsupported expressions and ambiguous class declarations abstain.
This locates source definitions, not behavioural equivalence.
"""
import re

import console_bindings as c


def classes(raw, definitions):
    code, _ = c.be.srv.bl.blank_code(raw)
    # This macro closes the constructor. Preserve every character position so
    # the original line numbers and string tokens remain authoritative.
    for m in re.finditer(r"\bBF2_CC_TAIL\s*\([^)]*\)", code):
        code = code[:m.start()] + "}" + " " * (m.end() - m.start() - 1) + code[m.end():]
    result, ambiguous = {}, set()
    for m in re.finditer(r"\bclass\s+(\w+)\s*(?:final\s*)?:\s*public\s+([\w:]+)\s*\{", code):
        start = code.find("{", m.start())
        end = c.be.srv.bl.find_matching(code, start, "{", "}")
        if m[1] in result:
            result.pop(m[1])
            ambiguous.add(m[1])
        if end < 0 or m[1] in ambiguous:
            continue
        body, masked = raw[start + 1:end], code[start + 1:end]
        methods = {x[1] for x in re.finditer(r"\b(\w+)\s*\([^;{}]*\)\s*(?:const\s*)?(?:override\s*)?\{", masked)
                   if x[1] in c.SLOTS}
        for name, definition in definitions.items():
            if re.search(r"\b" + re.escape(name) + r"\b", masked):
                methods |= c.be.macro_members(name, definitions) & set(c.SLOTS)
        ctor = re.search(r"\b" + re.escape(m[1]) + r"\s*\(([^()]*)\)", masked)
        params, defaults, base_args, fields = [], {}, None, {}
        if ctor:
            for arg in c.split_args(body[ctor.start(1):ctor.end(1)]):
                declaration, _, default = arg.partition("=")
                words = re.findall(r"\w+", declaration)
                if words:
                    params.append(words[-1])
                    if default:
                        defaults[words[-1]] = default.strip()
            tail = masked[ctor.end():]
            base = re.search(r"^\s*:\s*" + re.escape(m[2]) + r"\s*\(", tail)
            if base:
                a = ctor.end() + base.end() - 1
                z = c.be.srv.bl.find_matching(masked, a, "(", ")")
                if z >= 0:
                    base_args = c.split_args(body[a + 1:z])
            opening = masked.find("{", ctor.end())
            closing = c.be.srv.bl.find_matching(masked, opening, "{", "}") if opening >= 0 else -1
            if closing >= 0:
                constructor = body[opening + 1:closing]
                # Expand only the simple chained assignment a = b = constant.
                for assignment in re.finditer(r"\b(m_\w+)\s*=\s*((?:m_\w+\s*=\s*)*)([^;]+);", constructor):
                    names = [assignment[1], *re.findall(r"m_\w+", assignment[2])]
                    for name in names:
                        fields[name] = assignment[3].strip()
        inherited = bool(re.search(r"\busing\s+" + re.escape(m[2]) + r"::" + re.escape(m[2]) + r"\s*;", masked))
        result[m[1]] = dict(base=m[2], methods=methods, params=params, defaults=defaults, args=base_args,
                            fields=fields, inherited=inherited, start=m.start(), end=end)
    return result


def metadata(models, cls, args, seen=()):
    if cls in seen or cls not in models:
        return None
    model = models[cls]
    if model["inherited"]:
        return metadata(models, model["base"], args, (*seen, cls))
    if any(p not in model["defaults"] for p in model["params"][len(args):]):
        return None
    env = dict(model["defaults"], **dict(zip(model["params"], args)))
    def value(expr):
        return env.get(expr.strip(), expr.strip())
    result = {}
    if model["args"] is not None:
        parent = metadata(models, model["base"], [value(a) for a in model["args"]], (*seen, cls))
        if parent is None:
            return None
        result.update(parent)
    result.update({name: value(expr) for name, expr in model["fields"].items()})
    return result


def members(models, cls, seen=()):
    if cls not in models or cls in seen:
        return set()
    model = models[cls]
    return model["methods"] | members(models, model["base"], (*seen, cls))


def sites(raw, path, definitions):
    models = classes(raw, definitions)
    if not models:
        return []
    code, _ = c.be.srv.bl.blank_code(raw)
    defaults = []
    for m in re.finditer(r"\b(?:BF2_CONSOLE_OBJECT\s*\(|SetConsoleClassDefaults\s+\w+\s*\()", code):
        start = code.find("(", m.start())
        end = c.be.srv.bl.find_matching(code, start, "(", ")")
        if end >= 0:
            args = c.split_args(raw[start + 1:end])
            if args and re.fullmatch(r'"[\w.]+"', args[0]):
                defaults.append((m.start(), args[0][1:-1]))
    found = []
    names = "|".join(map(re.escape, sorted(models, key=len, reverse=True)))
    for m in re.finditer(r"\b(" + names + r")\s*(?:<[^;{}]+>)?\s+(\w+)\s*\(", code):
        if any(v["start"] <= m.start() <= v["end"] for v in models.values()):
            continue
        start = code.find("(", m.start())
        end = c.be.srv.bl.find_matching(code, start, "(", ")")
        if end < 0 or not re.match(r"\s*;", code[end + 1:]):
            continue
        data = metadata(models, m[1], c.split_args(raw[start + 1:end]))
        if data:
            found.append((m.start(), m[1], data))
    # Default-constructed classes have metadata directly in their constructor.
    for cls, model in models.items():
        if model["params"]:
            continue
        for m in re.finditer(r"\b" + re.escape(cls) + r"\s+\w+\s*;", code[model["end"] + 1:]):
            data = metadata(models, cls, [])
            if data:
                found.append((model["end"] + 1 + m.start(), cls, data))
    out = []
    for pos, cls, data in found:
        name = data.get("m_functionName", "")
        if not re.fullmatch(r'"[\w.]+"', name):
            continue
        shape = tuple(data.get(k, "") for k in ("m_type", "m_minNoArgs", "m_maxNoArgs"))
        if not all(re.fullmatch(r"\d+", x) for x in shape):
            continue
        before = [name for p, name in defaults if p < pos]
        object_name = data.get("m_objectName", "")
        if object_name == "consoleDefaultName()" and before:
            prefix = before[-1][:1].lower() + before[-1][1:]
        elif re.fullmatch(r'"[\w.]+"', object_name):
            prefix = object_name[1:-1]
        else:
            continue
        out.append(dict(file=path, line=raw.count("\n", 0, pos) + 1, macro="class:" + cls,
                        name=name[1:-1], args=[], prefix=prefix, members=members(models, cls), shape=shape))
    return out
