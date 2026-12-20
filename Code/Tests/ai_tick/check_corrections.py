#!/usr/bin/env python3
"""Replace one production body at a time and require its production check to fail.

[TEMP] [CHOSEN, not recovered] All copies, objects and executables are temporary
files inside the supplied existing build tree. Sources and the Git index stay
untouched. A compile/link failure is an error, never a detected regression.
"""
import argparse
from contextlib import contextmanager
import csv
import json
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile


CASES = {
    # 13 shots: age 4.6153846 lies between float(60/13) and double(60/13).
    # The single-shot strength corpus does not distinguish updateFireObjects
    # compiled against the current extended FireObject return declaration.
    "0019c460": 62, "001a3aa0": 77, "001a4060": 78, "001aed50": 52,
    "001afaa0": 60, "001afd30": 64, "001b0610": 53, "001b07f0": 54,
    "001b0b00": 55, "001b1a70": 56, "001b1d10": 58, "001b3810": 59,
    "001b3e20": 66, "001b5120": 57, "001b5380": 65, "001b97e0": 57,
    "00214800": 67, "0021e190": 81, "002d86b0": 61, "002ff610": 80,
    "002ffc40": 73, "002ffda0": 69, "002ffe20": 69, "00300060": 68,
    "003004b0": 68, "00314f30": 70, "00320f30": 70, "00321060": 70,
    "00323770": 71, "0036d800": None, "0036e7b0": None, "003df7f0": 79,
    "001a6930": 74, "001c53f0": 75, "001c5458": 75, "00202e20": 76,
    "0021e4cb": 81,
    "00334320": None,
    "001ab470": 83,
    "001aae70": 84, "001aafc0": 85, "001ac550": 86,
    "002d5e30": 87, "00329610": 88, "00203610": 89,
    "0032af10": 90,
    "002032e0": 92,
    "001bbd30": 93,
    "001bc1a0": 94, "001bca90": 95, "001bc7e0": 96,
    "002e04d0": 97,
    "00338ff0": 98, "00339890": 99,
    "00357d10": 100, "00357e70": 101,
    "001be250": 102,
    "0019df50": 103,
    "001a79c0": 104,
    "001b3ac0": 105,
    "001fcdf0": 106,
    "0032c520": 107,
    "00349ed0": 108,
    "00329e60": 109,
    "001a56a0": 110,
    "001be31f": 102,
    "001c7b80": None,
}


def arguments(text):
    if not text.strip() or text.strip() == "void":
        return 0
    depth = 0
    count = 1
    for c in text:
        if c in "<([":
            depth += 1
        elif c in ">)]":
            depth -= 1
        elif c == "," and not depth:
            count += 1
    return count


def body(source, name, arity):
    matches = []
    for match in re.finditer(r"\b" + re.escape(name) + r"\s*\(", source):
        begin = match.end()
        end = source.find(")", begin)
        if end < 0 or arguments(source[begin:end]) != arity:
            continue
        suffix = re.match(r"\s*(?:const\s*)?\{", source[end + 1:])
        if not suffix:
            continue
        start = end + 1 + suffix.end() - 1
        cursor = start + 1
        depth = 1
        # Strip comments/strings from the scan while retaining source offsets.
        masked = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"',
                        lambda m: " " * len(m[0]), source, flags=re.S)
        while depth and cursor < len(source):
            depth += (masked[cursor] == "{") - (masked[cursor] == "}")
            cursor += 1
        if depth:
            raise ValueError("Unbalanced body: " + name)
        matches.append((start, cursor))
    if len(matches) != 1:
        raise ValueError(f"Expected one definition of {name}/{arity}, got {len(matches)}")
    return matches[0]


class BuildFailure(RuntimeError):
    pass


def run(command, cwd, log):
    result = subprocess.run(command, cwd=cwd, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    log.write_text(result.stdout)
    if result.returncode:
        print(result.stdout[-12000:])
        raise BuildFailure("Compile/link failed: " + shlex.join(command))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--baseline", required=True,
                        help="Git revision containing the bodies to substitute")
    parser.add_argument("--address", action="append", help="ELF address; repeat to select cases")
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--numeric-only", action="store_true",
                        help="Run standalone numeric checks, without server fixtures")
    parser.add_argument("--sandbox-profile", type=Path)
    parser.add_argument("--reference", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[3]
    build = args.build.resolve()
    if not (build / "CMakeCache.txt").is_file():
        parser.error("Use an already configured build directory")
    addresses = args.address or list(CASES)
    if args.numeric_only and any(CASES[a.lower().removeprefix("0x")] is not None for a in addresses):
        parser.error("--numeric-only accepts only standalone numeric cases")
    if not args.build_only and not args.numeric_only and (not args.sandbox_profile or not args.reference):
        parser.error("Execution requires --sandbox-profile and --reference")
    compile_commands = json.loads((build / "compile_commands.json").read_text())
    rows = {r["address"][2:].lower(): r for r in csv.DictReader(
        (root / "docs/tracks/bf2/server-arithmetic-remaining.csv").open())}
    detected = 0
    failures = []
    checked_controls = set()
    @contextmanager
    def case_result(address):
        try:
            yield
        except BuildFailure as error:
            failures.append(address)
            print(f"{address}: did not build ({error})", flush=True)
        except Exception as error:
            failures.append(address)
            print(f"{address}: NOT detected ({error})", flush=True)
    def execute(executable, block):
        invocation = [str(executable)] if args.numeric_only else [
            "sandbox-exec", "-D", f"REFERENCE={args.reference.resolve()}",
            "-f", str(args.sandbox_profile.resolve()), str(executable)]
        if block is not None:
            invocation.extend(["--block", str(block)])
        result = subprocess.run(invocation, cwd=root, capture_output=True, text=True)
        output = result.stdout + result.stderr
        if result.returncode == 71 or "sandbox_apply:" in output:
            raise RuntimeError("Offline sandbox refused execution; no mutation result")
        return result.returncode, output
    def check_case(address, scratch):
        nonlocal detected
        block = CASES[address]
        row = rows["0021e190" if address == "0021e4cb" else
                   "001c53f0" if address == "001c5458" else
                   "001be250" if address == "001be31f" else address]
        symbol = row["function"].split("::ai::", 1)[1]
        name = symbol.split("(", 1)[0]
        old_name = name
        # The native companion is the production implementation of the
        # image's raw return; the public float wrapper stores that return.
        if address == "0036d800":
            name = "CustomCurve::calculateExtended"
        arity = arguments(symbol[symbol.index("(") + 1:symbol.rindex(")")])
        if address=="001be31f":
            name=old_name="randomBetween"
            arity=2
        source = root / row["file"]
        current = source.read_text()
        start, end = body(current, name, arity)
        if address == "0021e4cb":
            header = root / "Code/BF2/AI/AIDLL/AI/AIUtils/CoverTickArithmetic.h"
            text = header.read_text()
            old_delta = "wide(threat.x)-wide(self.x),y=wide(threat.y)-wide(self.y),z=wide(threat.z)-wide(self.z)"
            if text.count(old_delta) != 1:
                raise ValueError("Expected one threat-minus-self quadrant expression")
            altered = scratch / "CoverTickArithmetic.h"
            altered.write_text(text.replace(old_delta,
                "wide(self.x)-wide(threat.x),y=wide(self.y)-wide(threat.y),z=wide(self.z)-wide(threat.z)"))
            overlay = scratch / "headers.json"
            overlay.write_text(json.dumps({"version": 0, "roots": [{
                "type": "file", "name": str(header), "external-contents": str(altered)}]}))
            source = root / "Code/Tests/ai_tick/cover_observer.cpp"
            mutated = source.read_text()
            name = "cover_tick_arithmetic::quadrants"
        elif address == "001c5458":
            original = "setInput(io::PIFire, false)"
            replacement = "setInput(io::PIFire, 0.0f)"
            if current[start:end].count(original) != 1:
                raise ValueError("Expected one bool horn input call")
            mutated = current[:start] + current[start:end].replace(original, replacement) + current[end:]
        else:
            old = subprocess.check_output(["git", "show", f"{args.baseline}:{row['file']}"],
                                          cwd=root, text=True)
            old_start, old_end = body(old, old_name, arity)
            if current[start:end] == old[old_start:old_end]:
                raise ValueError(f"{address}: baseline body is identical; select an earlier baseline")
            mutated = current[:start] + old[old_start:old_end] + current[end:]
        if address == "0021e190":
            # Use exactly the observation boundaries of cover_production.cpp.
            # Leaving these off would make a current, correct body fail too.
            observer = json.dumps(str(root / "Code/Tests/ai_tick/cover_observer.h"))
            mutated = (f"#include {observer}\n"
                "#define cover_tick_arithmetic observed_cover_tick_arithmetic\n"
                "#define SCurve ObservedSCurve\n" + mutated)
        if row['file'].endswith('SquadFormation.cpp'):
            observer = json.dumps(str(root / "Code/Tests/ai_tick/formation_observer.h"))
            mutated = (f"#include {observer}\n"
                "#define libAcosfStored observedFormationAcos\n" + mutated)
        copy = scratch / "mutated.cpp"
        copy.write_text(mutated)
        command = next(c for c in compile_commands if Path(c["file"]) == source
                       and ("bf2_ai_tick_fixture_check.dir" if address == "0021e4cb"
                            else "bf2_ai_decision_seam.dir") in c["command"])
        compile_args = shlex.split(command["command"])
        compile_args[compile_args.index(str(source))] = str(copy)
        obj = scratch / "mutated.o"
        compile_args[compile_args.index("-o") + 1] = str(obj)
        compile_args.extend(["-iquote", str(source.parent)])
        if address == "0021e4cb":
            compile_args.extend(["-ivfsoverlay", str(overlay)])
        run(compile_args, command["directory"], scratch / "compile.log")
        target = "bf2_ai_aimer_event_check" if address == "001c7b80" else \
            "bf2_ai_strategy_tick_check" if address == "00334320" else \
            "bf2_ai_squad_tick_check" if block is None else "bf2_ai_tick_fixture_check"
        target_dir = build / ("Code/Tests/ai_aimer" if address == "001c7b80" else "Code/Tests/ai_tick")
        link = shlex.split((target_dir / f"CMakeFiles/{target}.dir/link.txt").read_text())
        if address == "00334320":
            link = [a for a in link if not a.endswith("StrategyCondition.cpp.o")]
        elif block is None:
            link = [a for a in link if not a.endswith("CustomCurve.cpp.o")]
        elif address == "0021e190":
            link = [a for a in link if not a.endswith("cover_production.cpp.o")]
        elif address == "0021e4cb":
            link = [a for a in link if not a.endswith("cover_observer.cpp.o")]
        if row['file'].endswith('SquadFormation.cpp'):
            link = [a for a in link if not a.endswith("formation_production.cpp.o")]
        executable = scratch / "mutated-check"
        link[link.index("-o") + 1] = str(executable)
        link.insert(1, str(obj))
        run(link, target_dir, scratch / "link.log")
        if args.build_only:
            print(f"{address} {name}: substituted production body compiles and links", flush=True)
            return
        control = (target, block)
        if control not in checked_controls:
            status, output = execute(target_dir / target, block)
            if status:
                print(output)
                raise RuntimeError(f"{address}: unmodified production control failed")
            checked_controls.add(control)
        status, output = execute(executable, block)
        # Require an assertion in the intended block, rather than accepting
        # an unrelated crash, usage error or unavailable process as evidence.
        assertion = "Aimer event at ELF" if address == "001c7b80" else \
            "strategy instruction mismatch" if address == "00334320" else \
            "squad instruction mismatch" if block is None else "AI tick fixture assertion"
        if status == 0 or assertion not in output:
            print(output)
            raise RuntimeError(f"{address}: production check did not detect substitution by assertion")
        detected += 1
        print(f"{address} {name}: detected (production assertion)", flush=True)

    with tempfile.TemporaryDirectory(prefix="ai-mutations-", dir=build) as directory:
        scratch = Path(directory)
        for value in addresses:
            if shutil.disk_usage(build).free < 10 * 1024**3:
                raise RuntimeError("Less than 10 GiB free; stopping before compilation")
            address = value.lower().removeprefix("0x")
            with case_result(address):
                check_case(address, scratch)

    print(f"AI production mutations: {len(addresses)} compile/link checks; {len(failures)} failures" if args.build_only
          else f"AI production mutations: {detected}/{len(addresses)} detected; {len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
