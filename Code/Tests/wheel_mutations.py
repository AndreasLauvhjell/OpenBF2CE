"""[TEMP] Arithmetic regressions for the listing-derived wheel fixture.

Each replacement alters one arithmetic contract in a separate translation unit.
A passing fixture means the mutation escaped.
"""
CASES = {
    "rpm_nan_rules": ("Physics/ResponsePhysics.cpp", "", ""),
    "gravity_division": ("Physics/ResponsePhysics.cpp",
        "mul(gravity, 0.033333335f)", "div(gravity, 30.0f)"),
    "feedback_order": ("Physics/ResponsePhysics.cpp",
        "add(add(mul(scaledFriction.y, forward.y),\n                                         mul(scaledFriction.x, forward.x)), mul(scaledFriction.z, forward.z))",
        "add(add(mul(scaledFriction.z, forward.z), mul(scaledFriction.y, forward.y)), mul(scaledFriction.x, forward.x))"),
    "drive_order": ("Physics/ResponsePhysics.cpp",
        "mul(mul(mul(bf2x87::engineRegister(engine->getCurrentTorque()), gearRatio),\n                                                   engineTemplate->m_differential), 1.75f)",
        "mul(mul(bf2x87::engineRegister(engine->getCurrentTorque()), store(mul(mul(3.5f, engineTemplate->m_differential), gearRatio))), 0.5f)"),
    "feedback_chain": ("Physics/ResponsePhysics.cpp",
        "add(add(mul(mul(mul(mul(feedbackDot, feedbackRadius),\n            engineTemplate->m_newCar2EngineFeedbackMod), massTerm), -30.0f), slopeTorque), driveTorque)",
        "add(store(add(mul(feedbackRadius, store(mul(mul(mul(-wide(engineTemplate->m_newCar2EngineFeedbackMod), feedbackDot), 30.0f), massTerm))), slopeTorque)), driveTorque)"),
    "rpm_order": ("Physics/ResponsePhysics.cpp",
        "mul(mul(mul(gearRatio2, engineTemplate->m_differential), 3.5f), 9.5492964f)",
        "mul(mul(mul(3.5f, engineTemplate->m_differential), gearRatio2), 9.5492964f)"),
    "rpm_sign": ("Physics/ResponsePhysics.cpp",
        "spin2 > 0.0f ? 1.0f : spin2 < 0.0f ? -1.0f : 0.0f",
        "spin2 <= 0.0f ? (spin2 >= 0.0f ? 0.0f : -1.0f) : 1.0f"),
    "rpm_magnitude": ("Physics/ResponsePhysics.cpp",
        "if (maxSpin < magnitude)", "if (!(magnitude <= maxSpin))"),
    "rpm_agreement": ("Physics/ResponsePhysics.cpp",
        "engine->m_gear <= 0 ? !(rpm > wide(0.0f)) : !(rpm < wide(0.0f))",
        "engine->m_gear <= 0 ? rpm <= wide(0.0f) : rpm >= wide(0.0f)"),
    "first_wheel_return": ("Physics/ResponsePhysics.cpp",
        "const bf2x87::Real spin1 = wheelSpeedValue(spin, torque, resist, inertia, 0.033333335f);",
        "const bf2x87::Real spin1 = wide(store(wheelSpeedValue(spin, torque, resist, inertia, 0.033333335f)));"),
    "scaled_friction_spills": ("Physics/ResponsePhysics.cpp",
        "friction = scaledFriction.stored();", "friction = scaledFriction.stored(); scaledFriction = {wide(friction.x),wide(friction.y),wide(friction.z)};"),
    "spring_order": ("Physics/ResponsePhysics.cpp",
        "add(add(mul(m_positionalAdjusts.y, dir[1]), mul(m_positionalAdjusts.z, dir[2])),\n                           mul(m_positionalAdjusts.x, dir[0]))",
        "add(add(mul(m_positionalAdjusts.y, dir[1]),mul(m_positionalAdjusts.x,dir[0])),mul(m_positionalAdjusts.z,dir[2]))"),
    "spring_nan": ("Physics/ResponsePhysics.cpp",
        "if (!(abs(unitDifference) < wide(FLT_EPSILON)))",
        "if (abs(unitDifference) >= wide(FLT_EPSILON))"),
    "spring_precision": ("Physics/ResponsePhysics.cpp",
        "Real t = sub(p, r);", "Real t = wide(store(sub(p, r)));"),
    "torque_return": ("Game/Objects/Game/CarEngine.cpp",
        "return bf2x87::mul(bf2x87::engineRegister(m_template->getTorque(m_input)), factor);",
        "return bf2x87::wide(bf2x87::store(bf2x87::mul(bf2x87::engineRegister(m_template->getTorque(m_input)), factor)));"),
    "pe_torque_return": ("Game/Objects/Game/CarEngine.cpp",
        "return bf2x87::mul(bf2x87::mul(torque, clutch), throttle);",
        "return bf2x87::wide(bf2x87::store(bf2x87::mul(bf2x87::mul(torque, clutch), throttle)));"),
    "template_torque_return": ("Game/Objects/EngineTemplate.cpp",
        "return mul(add(mul(sub(1.0f, frac), m_distributionA.m_samples[index]),\n                   mul(frac, m_distributionA.m_samples[index + 1])), m_torque);",
        "return wide(store(mul(add(mul(sub(1.0f, frac), m_distributionA.m_samples[index]), mul(frac, m_distributionA.m_samples[index + 1])), m_torque)));"),
    "gear_ratio_return": ("Game/Objects/EngineTemplate.cpp",
        "return add(mul(sub(1.0f, frac), m_distributionB.m_samples[index]),\n               mul(frac, m_distributionB.m_samples[index + 1]));",
        "return wide(store(add(mul(sub(1.0f, frac), m_distributionB.m_samples[index]), mul(frac, m_distributionB.m_samples[index + 1]))));"),
    "reverse_ratio_return": ("Game/Objects/Game/CarEngine.cpp",
        "return bf2x87::mul(bf2x87::engineRegister(m_template->getGearRatio(1)), 1.2f);",
        "return bf2x87::wide(bf2x87::store(bf2x87::mul(bf2x87::engineRegister(m_template->getGearRatio(1)),1.2f)));"),
    "upshift_order": ("Game/Objects/Game/CarEngine.cpp",
        "return bf2x87::add(bf2x87::add(bf2x87::mul(a.z,b.z),bf2x87::mul(a.y,b.y)),bf2x87::mul(a.x,b.x));",
        "return bf2x87::add(bf2x87::add(bf2x87::mul(a.x,b.x),bf2x87::mul(a.y,b.y)),bf2x87::mul(a.z,b.z));"),
    "upshift_nan": ("Game/Objects/Game/CarEngine.cpp",
        "shift = velocity <= wide(0.0f);", "shift = !(velocity > wide(0.0f));"),
    "light_product": ("Game/Objects/Game/CarEngine.cpp",
        "store(add(mul(std::fabs(m_soundRpm),0.9f),0.1f))",
        "store(add(store(mul(std::fabs(m_soundRpm),0.9f)),0.1f))"),
    "sprint_divisor": ("Game/Objects/Game/CarEngine.cpp",
        "Real sprintScale = gearDampen > 0.0f ? bf2x87::div(12.0f,gearDampen) : wide(0.0f);",
        "Real sprintScale = wide(store(gearDampen > 0.0f ? bf2x87::div(12.0f,gearDampen) : wide(0.0f)));"),
    "sprint_factor": ("Game/Objects/Game/CarEngine.cpp",
        "const Real factor = sub(1.0f,input);", "const Real factor = wide(store(sub(1.0f,input)));"),
    "sprint_nan": ("Game/Objects/Game/CarEngine.cpp",
        "float input=m_input;", "float input=m_input; if (bf2x87::isNaN(input)) input=0.0f;"),
    "sprint_height": ("Game/Objects/Game/CarEngine.cpp",
        "sub(add(box->m_min.y,rootPosition.y),1.0f)",
        "wide(store(sub(wide(store(add(box->m_min.y,rootPosition.y))),1.0f)))"),
    "torque_nan": ("Game/Objects/EngineTemplate.cpp",
        "if (!(f < 1.0f))", "if (f >= 1.0f)"),
    "differential_return": ("Game/Objects/Game/EngineBase.cpp",
        "return rpm;", "return bf2x87::wide(bf2x87::store(rpm));"),
    "clutch_step": ("Game/Objects/Game/CarEngine.cpp",
        "const Real clutchStep = bf2x87::div(add(dt, dt), m_template->m_gearChangeTime);",
        "const Real clutchStep = wide(store(bf2x87::div(add(dt, dt), m_template->m_gearChangeTime)));"),
    "spring_rpm_return": ("Physics/PhysicsSpring.cpp",
        "const bf2x87::Real rpm = bf2x87::engineRegister(engine->getCurrentDifferentialRPM(getRelativePosition().x));",
        "const float rpm = bf2x87::store(bf2x87::engineRegister(engine->getCurrentDifferentialRPM(getRelativePosition().x)));"),
    "spring_gear_return": ("Physics/PhysicsSpring.cpp",
        "const bf2x87::Real ratio = bf2x87::wide(bf2x87::store(\n            bf2x87::div(numerator, bf2x87::engineRegister(engine->getGearRatio(engine->m_gear)))));",
        "const bf2x87::Real ratio = bf2x87::wide(bf2x87::store(bf2x87::div(numerator, bf2x87::store(bf2x87::engineRegister(engine->getGearRatio(engine->m_gear))))));"),
    "head_y_store": ("Physics/ResponsePhysics.cpp",
        "WheelVector{wide(speed.x), speedY, wide(speed.z)}",
        "WheelVector{wide(speed.x), wide(speed.y), wide(speed.z)}"),
    "projection_nan": ("Physics/ResponsePhysics.cpp",
        "if (test <= wide(FLT_EPSILON))", "if (!(test > wide(FLT_EPSILON)))"),
    "lateral_nan": ("Physics/ResponsePhysics.cpp",
        "if (!(abs(wide(store(ll))) <= wide(FLT_EPSILON)))",
        "if (abs(wide(store(ll))) > wide(FLT_EPSILON))"),
    "drive_force_store": ("Physics/ResponsePhysics.cpp",
        "longForce = mul(longForce, engineTemplate->m_newCar2WheelLongDriveFrictionMod);",
        "longForce = wide(store(mul(longForce, engineTemplate->m_newCar2WheelLongDriveFrictionMod)));"),
    "contact_weight_order": ("Physics/ResponsePhysics.cpp",
        "const Real s = wide(store(mul(mul(w, inv), c.normalSpeed)));",
        "const Real s = wide(store(mul(mul(w, c.normalSpeed), inv)));"),
    "contact_tangent_store": ("Physics/ResponsePhysics.cpp",
        "tangent.y = store(mul(ty, it));\n                    tangent.z = store(mul(it, tz));",
        "tangent.y = store(mul(store(ty), it));\n                    tangent.z = store(mul(it, store(tz)));"),
    "current_ratio_return": ("Game/Objects/Game/Engine.cpp",
        "return bf2x87::div(numerator, bf2x87::engineRegister(m_template->getGearRatio(m_gear)));",
        "return bf2x87::wide(bf2x87::store(bf2x87::div(numerator, bf2x87::store(bf2x87::engineRegister(m_template->getGearRatio(m_gear))))));"),
    "engine_feedback_returns": ("Game/Objects/Game/Engine.cpp",
        "const float product = store(mul(engineRegister(getCurrentRatio()), along));\n    float ratio = store(bf2x87::div(product, engineRegister(getCurrentTorque())));",
        "const float product = store(mul(store(engineRegister(getCurrentRatio())), along));\n    float ratio = store(bf2x87::div(product, store(engineRegister(getCurrentTorque()))));"),
    "engine_drive_scale": ("Game/Objects/Game/Engine.cpp",
        "const bf2x87::Real driveScale = bf2x87::mul(\n                    bf2x87::engineRegister(getCurrentRatio()), scalar);",
        "const bf2x87::Real driveScale = bf2x87::wide(bf2x87::store(bf2x87::mul(\n                    bf2x87::engineRegister(getCurrentRatio()), scalar)));"),
}

# Each mutation is selected for an image whose observable value can change.
# A float-store mutation is an identity under binary32 and is never run there.
CLIENT_PE = {"gravity_division", "drive_order", "feedback_chain", "rpm_order", "spring_order", "upshift_order", "rpm_sign"}
NATIVE = {"scaled_friction_spills", "torque_return", "clutch_step", "sprint_divisor", "sprint_factor",
          "sprint_nan", "spring_rpm_return", "spring_gear_return", "head_y_store", "lateral_nan"}
DEDICATED = {"first_wheel_return", "spring_precision", "template_torque_return", "gear_ratio_return",
             "reverse_ratio_return", "differential_return", "light_product", "sprint_height",
             "current_ratio_return", "engine_feedback_returns", "engine_drive_scale"}
PE = {"pe_torque_return", "drive_force_store", "contact_weight_order", "contact_tangent_store"}
ARMS = {name: ({"client", "pe"} if name in CLIENT_PE else {"native"} if name in NATIVE
               else {"native", "pe"} if name in DEDICATED else {"pe"} if name in PE
               else {"client", "native", "pe"}) for name in CASES}
# With the retained NaN magnitude, changing only its sign still returns NaN.
# This replacement is a component of rpm_nan_rules, not an observable standalone mutation.
ARMS["rpm_sign"] = set()
# Before the final common multiply, both PE associations of two binary32
# operands and exact 3.5 need at most 51 significand bits. PC53 retains both
# exactly, so changing their association cannot alter a PE value.
ARMS["rpm_order"] = {"client"}

# These generator witnesses use synthetic calls, rather than committed golden rows.
# Detection still requires a failing assertion in the C++ fixture.
SYNTHETIC_PROOFS = {
    "projection_nan", "spring_nan", "upshift_nan", "upshift_order", "torque_nan",
}


def applicability(name, arm):
    if arm in ARMS[name]:
        return None
    if name == "rpm_sign":
        return "component of rpm_nan_rules; a NaN sign alone leaves the result NaN"
    if name == "rpm_order" and arm == "pe":
        return "both associations are exact at PC53 (at most 51 significand bits)"
    return "observable in " + ", ".join(sorted(ARMS[name])) + " only (instruction path or register width)"


def mutate(text, name):
    if name == "rpm_nan_rules":
        # The sign of a quiet NaN is observable here only together with the
        # old magnitude selection; revert the three interacting rules as a unit.
        for rule in ("rpm_sign", "rpm_magnitude", "rpm_agreement"):
            text = mutate(text, rule)
        return text
    _, before, after = CASES[name]
    if text.count(before) != 1:
        raise ValueError("mutation must identify exactly one expression: " + name)
    return text.replace(before, after, 1)


def pe_fixture(build, source, name=None):
    """Build and run an isolated Windows check, using its existing CMake setup."""
    from pathlib import Path
    import subprocess
    stem = Path(source).stem
    target = ('bf2_wheel_mutation_' + name if name else
              'bf2_' + stem.removeprefix('client_').removesuffix('_runtime') + '_pe_check')
    output = build / (stem + '_pe' + ('_' + name if name else ''))
    output.mkdir(parents=True, exist_ok=True)
    log = output / 'run.log'
    if log.exists():
        log.unlink()
    command = ['cmake', '--build', str(build), '--target', target, '-j2']
    with (output / 'build.log').open('w') as compile_log:
        result = subprocess.run(command, stdout=compile_log, stderr=compile_log)
    if result.returncode:
        return result, log
    executables = list(build.rglob(target + '.exe'))
    if len(executables) != 1:
        return subprocess.CompletedProcess(command, 2, stdout='', stderr='expected exactly one ' + target + '.exe'), log
    try:
        result = subprocess.run([str(executables[0].resolve()), '+noSound', '1'],
                                capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        log.write_text('fixture timed out before an assertion result\n')
        return subprocess.CompletedProcess(command,124,stdout='',stderr=''),log
    if result.returncode < 0 or result.returncode >= 0x80000000:
        result.stderr += f'FAIL fixture terminated with status {result.returncode:#x}\n'
        result.returncode = 1
    log.write_text(result.stdout + result.stderr)
    return result, log


def main(argv=None):
    import argparse
    from pathlib import Path
    import subprocess
    import sys
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arm", choices=("client", "native", "pe"))
    parser.add_argument("--build", type=Path, help="run applicable mutations after passing both baseline fixtures")
    parser.add_argument("--manifest", action="store_true", help="emit PE mutation names and source paths for CMake")
    parser.add_argument("--emit", choices=sorted(CASES), help="write one isolated mutation TU for CMake")
    parser.add_argument("--output", type=Path, help="destination of --emit")
    args = parser.parse_args(argv)
    if args.manifest:
        import json
        print(json.dumps([{'name':n,'source':CASES[n][0]} for n in CASES if 'pe' in ARMS[n]]))
        return 0
    if args.emit:
        import re
        if args.output is None:
            parser.error('--emit requires --output')
        original = Path(__file__).resolve().parents[1] / 'BF2' / CASES[args.emit][0]
        body = mutate(original.read_text(), args.emit)
        body = re.sub(r'(#\s*include\s*)"([^"]+)"',
                      lambda m:m[1]+'"'+(original.parent/m[2]).resolve().as_posix()+'"',body)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(body)
        return 0
    names = list(CASES)
    if not args.build:
        for n in names:
            reason = applicability(n, args.arm) if args.arm else None
            print(n + ": " + ("not applicable to this arm: " + reason if reason else
                  ", ".join(sorted(ARMS[n])) if ARMS[n] else "component of rpm_nan_rules"))
        return 0
    if args.arm is None:
        parser.error('--build requires --arm')
    if args.arm == 'pe' and sys.platform != 'win32':
        parser.error('--arm pe requires Windows and the PE check targets')
    driver = Path(__file__).with_name("client_check_runtime.py")
    base = [sys.executable, str(driver), str(args.build)]
    extra = ["--dedicated"] if args.arm == "native" else []
    # Validate both the saved header and the distinguishing-vector proofs before
    # compiling anything. A stale header or a missing witness is a failed baseline.
    subprocess.run([sys.executable, str(Path(__file__).with_name("wheel_goldens.py")), "--check"], check=True)
    for source in ("client_wheel_contact_runtime.cpp", "client_spring_physics_runtime.cpp"):
        if args.arm == 'pe':
            result,log = pe_fixture(args.build,source)
            if result.returncode:
                raise SystemExit('baseline failed; see ' + str(log.parent))
        else:
            subprocess.run(base + [source] + extra, check=True)
    if args.arm == 'pe':
        for source in sorted({CASES[n][0] for n in names if 'pe' in ARMS[n]}):
            fixture = 'client_spring_physics_runtime.cpp' if source=='Physics/PhysicsSpring.cpp' else 'client_wheel_contact_runtime.cpp'
            result,log = pe_fixture(args.build,fixture,'baseline_'+Path(source).stem)
            if result.returncode:
                raise SystemExit('unmutated PE direct-object baseline failed; see '+str(log.parent))
    missed = []
    for name in names:
        reason = applicability(name, args.arm)
        if reason:
            print(f"{name}: not applicable to this arm: {reason}", flush=True)
            continue
        source = "client_spring_physics_runtime.cpp" if name in {"spring_rpm_return", "spring_gear_return"} else "client_wheel_contact_runtime.cpp"
        if args.arm == 'pe':
            result,log = pe_fixture(args.build,source,name)
        else:
            result = subprocess.run(base + [source] + extra + ["--mutation", name], capture_output=True, text=True)
            stem = Path(source).stem + ("_dedicated" if args.arm == "native" else "") + "_" + name
            log = args.build / stem / "run.log"
        if result.returncode == 1 and log.exists() and "FAIL " in log.read_text():
            proof = "; generator proof: synthetic call" if name in SYNTHETIC_PROOFS else ""
            print(f"{name}: detected ({args.arm}){proof}", flush=True)
        else:
            missed.append(name)
            print(f"{name}: NOT detected ({args.arm}); expected assertion failure (1), received {result.returncode}; see {log.parent}", flush=True)
            (log.parent / "mutation-driver.log").write_text((result.stdout or '') + (result.stderr or ''))
    print(f"{args.arm}: {sum(args.arm in ARMS[n] for n in names)-len(missed)} detected, {len(missed)} NOT detected", flush=True)
    return int(bool(missed))


if __name__ == "__main__":
    raise SystemExit(main())
