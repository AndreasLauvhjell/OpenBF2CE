"""[CHOSEN, not recovered] Inspect typed Clang casts, including explicit casts.

Warnings intentionally suppress explicit casts. The AST represents their actual
floating conversion as well, including casts inside macros and templates.
"""
from pathlib import Path
import re

LOCATION = re.compile(r"<(?:(/[^:>]+):(\d+):\d+|line:(\d+):\d+|col:\d+)")
NODE = re.compile(r"^([| `-]*)([A-Za-z][A-Za-z0-9]*) 0x[0-9a-f]+")
TYPE = re.compile(r"'([^']+)'(?::'([^']+)')?")
RANGE_END = re.compile(r", (?:/[^:>]+:|line:)(\d+):\d+>")
DECLARATION_FILE = re.compile(r"(/[^:>,]+):(\d+):\d+")


def template_instantiation_sites(stderr, root):
    """Associate system-header conversions with Clang's requested-here sites.

    Keep the definition location too. If Clang emits no instantiation chain,
    the AST finding still fails at its translation unit rather than disappearing.
    """
    diagnostic = re.compile(r"^(/[^:\n]+):(\d+):\d+: (warning|note): ([^\n]+)", re.M)
    result, current = {}, None
    for match in diagnostic.finditer(stderr):
        path, line, kind, message = match[1], int(match[2]), match[3], match[4]
        if kind == "warning":
            current = (str(Path(path).resolve()), line) if (
                "implicit conversion" in message and "long double" in message and
                re.search(r"to '(?:const )?(?:float|double)'", message)) else None
        elif current and "instantiation" in message and "requested here" in message:
            try:
                relative = Path(path).resolve().relative_to(root).as_posix()
            except ValueError:
                continue
            if relative.startswith("Code/BF2/") and "/External/" not in relative:
                result[current] = dict(file=relative, line=line, end_line=line)
    return result


def conversions(lines, root, translation_unit=None):
    """Yield binary80 -> binary32/64 casts, including instantiated library bodies.

    There is no site allowlist. Only the named store implementations in the
    helper header are exempt. Callers of extended interfaces are included.
    """
    current_file, current_line, pending = None, None, None
    locations = []
    peers = {}
    ignored_function = None
    project_files = {}
    store_scope = None
    function_scope = None

    def project_file(path):
        if path not in project_files:
            try:
                relative = Path(path).resolve().relative_to(root).as_posix() if path else ''
            except ValueError:
                relative = ''
            project_files[path] = relative.startswith('Code/BF2/') and '/External/' not in relative
        return project_files[path]

    def location_row(path, number, end, source, target, kind, scopes):
        if not path:
            return None
        path = str(Path(path).resolve())
        if path.endswith("/Code/BF2/Platform/X87Compat.h") and any(
                node_kind == "FunctionDecl" and re.search(r"\b(?:store|storeDouble) '", text)
                for node_kind, text in scopes):
            return None
        try:
            relative = Path(path).resolve().relative_to(root).as_posix()
        except ValueError:
            relative = None
        row = dict(file=relative, line=number, end_line=end, source_type=source,
                   target_type=target, kind=kind)
        if relative and relative.startswith("Code/BF2/") and "/External/" not in relative:
            return row
        # Merely including <complex>, for example, defines unused narrowing
        # overloads. Only used/referenced external functions can be a source
        # site's instantiated conversion; project bodies are checked even when
        # unused. This is a scope check, not an allowlist of library names.
        if function_scope and not re.search(r"\b(?:used|referenced)\b", function_scope[1]):
            return None
        # Clang places instantiated conversions at their template definition,
        # including system headers. Retain that evidence and identify the TU
        # which instantiated it rather than dropping an out-of-tree location.
        if translation_unit:
            row.update(file=Path(translation_unit).resolve().relative_to(root).as_posix(),
                       line=0, end_line=0, definition_file=path, definition_line=number)
            return row
        return None

    for line in lines:
        node = NODE.match(line)
        if not node:
            continue
        depth = len(node[1])
        if ignored_function is not None and depth > ignored_function:
            # Unused external overload bodies cannot be instantiated
            # conversions. Retain the dumper's running line for the next
            # sibling, but avoid building source frames for their expressions.
            location = LOCATION.search(line)
            if location and (location[2] or location[3]):
                current_line = int(location[2] or location[3])
            continue
        ignored_function = None
        while locations and depth <= locations[-1][0]:
            locations.pop()
        if locations and locations[-1][1]:
            current_file = locations[-1][1]
        elif depth in peers:
            current_file = peers[depth][0]
        location = LOCATION.search(line)
        if location:
            if location[1]:
                current_file, current_line = location[1], int(location[2])
            elif location[3]:
                current_line = int(location[3])
        if node[2] in ("FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl",
                       "CXXConversionDecl", "CXXDestructorDecl"):
            # An attribute macro can start the range in a system header while
            # its end and declaration-name location belong to project code.
            # Do not classify that unused project body as an external overload.
            prefix = line.split("'", 1)[0]
            files = list(DECLARATION_FILE.finditer(prefix))
            if files:
                current_file, current_line = files[-1][1], int(files[-1][2])
                following = prefix[files[-1].end():]
                named_line = re.search(r"\bline:(\d+):\d+", following)
                if named_line:
                    current_line = int(named_line[1])
        # Child attribute locations can name a macro's definition header.
        # A following body/sibling inherits its enclosing declaration's file,
        # not the attribute's file. Line abbreviations retain the dumper's
        # running line number, including across sibling expressions.
        locations.append((depth, current_file, current_line))
        peers[depth] = current_file, current_line
        named_store = "FunctionDecl" in line and re.search(r"\b(?:store|storeDouble) '", line)
        function = any(kind in line for kind in ("FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl",
                                                  "CXXConversionDecl", "CXXDestructorDecl"))
        compound = "CompoundAssignOperator" in line and "ComputeResultTy='long double'" in line
        if pending is None and "<FloatingCast>" not in line and not compound and not function and store_scope is None and function_scope is None:
            continue
        if store_scope and depth <= store_scope[0]:
            store_scope = None
        if function_scope and depth <= function_scope[0]:
            function_scope = None
        if function and node[2] in ("FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl",
                                    "CXXConversionDecl", "CXXDestructorDecl"):
            function_scope = (depth, line)
            if not project_file(current_file) and not re.search(r"\b(?:used|referenced)\b", line):
                ignored_function = depth
        if named_store:
            store_scope = (depth, line)
        scopes = [("FunctionDecl", store_scope[1])] if store_scope else []
        if compound:
            types = TYPE.search(line)
            if types and (types[2] or types[1]).removeprefix("const ") in ("float", "double"):
                row = location_row(current_file, current_line, current_line, "long double",
                                   types[2] or types[1], "implicit", scopes)
                if row:
                    yield row
        if pending is None and "<FloatingCast>" not in line:
            continue
        # The first child of FloatingCast is the converted expression, whose
        # canonical type distinguishes a widening cast from a narrowing cast.
        types = TYPE.search(line[node.end():])
        if pending:
            before, target, path, number, end, explicit, cast_scopes = pending
            if depth > before and types and "long double" in (types[2] or types[1]):
                row = location_row(path, number, end, types[1], target,
                                   "explicit" if explicit else "implicit", cast_scopes)
                if row:
                    yield row
            pending = None
        if "<FloatingCast>" in line and types and (types[2] or types[1]).removeprefix("const ") in ("float", "double"):
            end = RANGE_END.search(line)
            pending = (depth, types[2] or types[1], current_file, current_line,
                       int(end[1]) if end else current_line, "part_of_explicit_cast" in line,
                       scopes)


def warnings(stderr, root):
    """Compiler cross-check, including implicit compound-assignment narrowing."""
    pattern = re.compile(r"^(/[^:\n]+):(\d+):\d+: warning: implicit conversion[^\n]*?'([^']+)'"
                         r"(?: \(aka '([^']+)'\))? to '([^']+)'", re.M)
    for match in pattern.finditer(stderr):
        if "long double" not in (match[4] or match[3]) or match[5].removeprefix("const ") not in ("float", "double"):
            continue
        try:
            relative = Path(match[1]).resolve().relative_to(root).as_posix()
        except ValueError:
            continue
        # External-header diagnostics also cover unused definitions. Their
        # instantiated conversions are retained by the scoped AST scan above.
        if relative.startswith("Code/BF2/") and "/External/" not in relative and relative != "Code/BF2/Platform/X87Compat.h":
            yield dict(file=relative, line=int(match[2]), source_type=match[3], target_type=match[5], kind="implicit")
