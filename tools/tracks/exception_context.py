"""[CHOSEN, not recovered] Complete control-reference census for exception joins."""
import hashlib
import subprocess

import pe_flow


def control_users(flow, targets):
    """Return every direct transfer or relocated reference to the requested joins."""
    signature = hashlib.sha256(flow.pe.data).digest(), tuple(flow.pe.relocations)
    if getattr(flow, '_exception_control_signature', None) != signature:
        flow._exception_control_users = {}
        flow._exception_control_signature = signature
    missing = set(targets) - flow._exception_control_users.keys()
    if missing:
        # A window decoder cannot establish the absence of another parent.
        # Read the complete current image; metadata-only controls may mutate
        # .rdata in memory, but a changed .text requires a matching private file.
        pe = flow.pe
        _, _, raw, size = pe.extents['.text']
        with open(flow.path, 'rb') as stream:
            stream.seek(raw)
            current = stream.read(size)
        if current != pe.data[raw:raw+size]:
            raise ValueError('exception control census does not match current code')
        users = {target: set() for target in missing}
        with subprocess.Popen(['objdump', '-d', '-M', 'intel', str(flow.path)],
                              stdout=subprocess.PIPE, text=True) as process:
            for line in process.stdout:
                if match := pe_flow.LINE.match(line):
                    pc, code = int(match[1], 16), bytes.fromhex(match[2])
                    target = pe_flow.relative(code, pc)
                    if target in users:
                        users[target].add(pc)
            if process.wait():
                raise ValueError('exception control census disassembly failed')
        for slot in pe.relocations:
            value = pe.dword(slot)
            if value in users:
                users[value].add(slot)
        flow._exception_control_users.update(users)
    return {target: flow._exception_control_users.get(target, set()) for target in targets}


def require_owned_joins(flow, targets, instructions):
    owned = {cell for pc, (raw, _) in instructions.items() for cell in range(pc, pc+len(raw))}
    if any(site not in owned for users in control_users(flow, targets).values() for site in users):
        raise ValueError('exception continuation shared by different parents')
