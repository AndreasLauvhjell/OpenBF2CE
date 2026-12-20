"""[CHOSEN, not recovered] Independently typed PE32 data records.

MSVC RTTI and exception metadata supply identities and format bounds. Neither a
ledger pairing, equal bytes, adjacent references nor a single user supplies them.
Unrecognized records remain subject to the ordinary conservative operand rules.
"""
from bisect import bisect_left
import re

import pe_flow


class Evidence:
    def __init__(self, ops, side):
        self.ops, self.side = ops, side
        self.pe = ops.images[side]
        self.relocations = set(self.pe.relocations)
        self.relocation_addresses = sorted(self.relocations)
        self.descriptors = {}
        self.tables = {}
        self.locator_candidates = set()
        self.constants = {}

    def read(self, address, size):
        return self.ops.read(self.side, address, size)

    def word(self, address):
        return int.from_bytes(self.read(address, 4), 'little')

    def pointer(self, address, sections):
        value = self.word(address)
        if address not in self.relocations or self.pe.section(value) not in sections:
            raise ValueError('unproved metadata pointer')
        return value

    def descriptor(self, address):
        if self.pe.section(address) not in ('.data', '.rdata') or address % 4:
            raise ValueError('unproved type descriptor')
        vptr = self.pointer(address, ('.rdata',))
        # pVFTable and spare are the PE32 TypeDescriptor header. The name is
        # the complete NUL-terminated decorated identifier, not nearby padding.
        if self.word(address + 4):
            raise ValueError('nonzero type descriptor spare')
        name = bytearray()
        for i in range(512):
            byte = self.read(address + 8 + i, 1)[0]
            if not byte:
                break
            if not 0x21 <= byte <= 0x7e:
                raise ValueError('invalid decorated type name')
            name.append(byte)
        else:
            raise ValueError('unterminated decorated type name')
        if not (name.startswith((b'.?AV', b'.?AU')) and name.endswith(b'@@')):
            raise ValueError('invalid decorated type name')
        size = 8 + len(name) + 1
        left = bisect_left(self.relocation_addresses, address)
        right = bisect_left(self.relocation_addresses, address + size)
        if self.relocation_addresses[left:right] != [address]:
            raise ValueError('unexpected type descriptor relocation')
        return dict(name=name.decode('ascii'), size=size, vptr=vptr)

    def locator(self, head):
        col = self.pointer(head - 4, ('.rdata',))
        if self.word(col) != 0:
            raise ValueError('invalid PE32 complete object locator')
        offset, construction = self.word(col + 4), self.word(col + 8)
        td = self.pointer(col + 12, ('.data', '.rdata'))
        descriptor = self.descriptor(td)
        hierarchy = self.pointer(col + 16, ('.rdata',))
        if self.word(hierarchy) != 0 or self.word(hierarchy + 4) & ~7:
            raise ValueError('invalid class hierarchy')
        count = self.word(hierarchy + 8)
        if not 1 <= count <= 512:
            raise ValueError('invalid base class count')
        array = self.pointer(hierarchy + 12, ('.rdata',))
        bases = []
        for i in range(count):
            base = self.pointer(array + i * 4, ('.rdata',))
            base_td = self.pointer(base, ('.data', '.rdata'))
            name = self.descriptor(base_td)['name']
            fields = tuple(self.word(base + j * 4) for j in range(1, 6))
            if fields[0] >= count or fields[4] & ~0x7f:
                raise ValueError('invalid base class descriptor')
            bases.append((name, fields))
        if bases[0][0] != descriptor['name']:
            raise ValueError('class hierarchy root differs')
        return dict(col=col, descriptor=td, name=descriptor['name'], offset=offset,
                    construction=construction, hierarchy=(self.word(hierarchy + 4), tuple(bases)))

    def rtti_tables(self):
        # Inspect every relocated locator position independently of vptr stores.
        self.tables = {}
        self.locator_candidates = set()
        for slot in sorted(self.relocations):
            if self.pe.section(slot) != '.rdata':
                continue
            try:
                col = self.word(slot)
                if (self.pe.section(col) == '.rdata' and self.word(col) == 0 and
                        col + 12 in self.relocations and col + 16 in self.relocations):
                    self.locator_candidates.add(slot + 4)
                record = self.locator(slot + 4)
            except ValueError:
                continue
            self.tables[slot + 4] = record
        for head, record in list(self.tables.items()):
            try:
                pc = head
                while True:
                    if pc != head and pc + 4 in self.tables:
                        break
                    target = self.word(pc)
                    if self.pe.section(target) != '.text':
                        break
                    if pc not in self.relocations:
                        raise ValueError('unproved vtable code relocation')
                    pc += 4
                if pc == head:
                    raise ValueError('empty vtable')
                record['size'] = pc - head
            except ValueError:
                del self.tables[head]
        return self.tables

    def throw_info(self, address):
        if self.pe.section(address) != '.rdata' or address % 4:
            raise ValueError('unproved throw info')
        if self.word(address) & ~7 or self.word(address + 8):
            raise ValueError('unsupported throw info attributes/forwarder')
        if self.word(address + 4):
            self.pointer(address + 4, ('.text',))
        array = self.pointer(address + 12, ('.rdata',))
        count = self.word(array)
        if not 1 <= count <= 64:
            raise ValueError('invalid catchable type count')
        result = {}
        for i in range(count):
            ct = self.pointer(array + 4 + i * 4, ('.rdata',))
            if self.word(ct) & ~0x1f:
                raise ValueError('unsupported catchable type properties')
            td = self.pointer(ct + 4, ('.data', '.rdata'))
            # Validate all PMD, size and copy fields without borrowing a size
            # from the next record. CatchableType is seven PE32 words.
            self.read(ct, 28)
            if not 1 <= self.word(ct + 20) <= 0x100000:
                raise ValueError('invalid catchable object size')
            if self.word(ct + 24):
                self.pointer(ct + 24, ('.text',))
            record = self.descriptor(td)
            result[td] = dict(record, throw_info=address, array=array, catchable=ct)
        return result

    def exception_descriptors(self, instructions):
        self.descriptors = {}
        slots = {a for a, name in self.pe.imports.items() if name.split('!', 1)[-1] == '_CxxThrowException'}
        thunks = {pc for pc, raw in instructions.items() if raw[:2] == b'\xff\x25'
                  and pe_flow.import_slot(raw) in slots}
        sites = sorted(instructions)
        for index, pc in enumerate(sites):
            raw = instructions[pc]
            if not ((raw[:1] == b'\xe8' and pe_flow.relative(raw, pc) in thunks) or
                    (raw[:2] == b'\xff\x15' and pe_flow.import_slot(raw) in slots)):
                continue
            for begin in range(max(0, index - 5), index - 1):
                window = sites[begin:index]
                first = instructions[window[0]]
                if len(first) != 5 or first[0] != 0x68 or window[0] + 1 not in self.relocations:
                    continue
                # The TI argument is followed by exactly one register push.
                # Only local LEA and a local vptr MOV may be interleaved. No
                # control transfer, ESP change, extra call or hidden push.
                middle = [instructions[x] for x in window[1:]]
                texts = getattr(instructions, 'texts', {})
                pushes = sum(len(code) == 1 and 0x50 <= code[0] <= 0x57 and code[0] != 0x54 for code in middle)
                if pushes != 1 or any(
                        not ((len(code) == 1 and 0x50 <= code[0] <= 0x57 and code[0] != 0x54) or
                             re.fullmatch(r'lea e(?:ax|bx|cx|dx|si|di), \[ebp(?: [+-] 0x[0-9a-f]+)?\]', texts.get(x, '')) or
                             re.fullmatch(r'mov dword ptr \[ebp(?: [+-] 0x[0-9a-f]+)?\], 0x[0-9a-f]+', texts.get(x, '')))
                        for x, code in zip(window[1:], middle)):
                    continue
                if any(x + len(instructions[x]) != y for x, y in zip(window, [*window[1:], pc])):
                    continue
                ti = int.from_bytes(first[1:], 'little')
                try:
                    records = self.throw_info(ti)
                except ValueError:
                    continue
                self.descriptors.update({td: dict(r, call=pc) for td, r in records.items()})
        return self.descriptors

    def zlib_tables(self, source, instructions):
        """Recognize zlib's entire checked-in eight-by-256 CRC constant array.

        The complete upstream initializer fixes every word and the array bound;
        a complete relocated MOV EAX,base / RET getter independently identifies
        its base. No indexed access, neighbouring object or ledger name is used
        to guess a length. One matching copy is required in this image.
        """
        self.constants = {}
        if 'crc_table[TBLS][256]' not in source:
            return {}
        values = re.findall(r'0x([0-9a-fA-F]{8})UL\b', source)
        if len(values) != 8 * 256:
            return {}
        raw = b''.join(int(v, 16).to_bytes(4, 'little') for v in values)
        start, size, offset, raw_size = self.pe.extents['.rdata']
        data = self.pe.data[offset:offset + min(size, raw_size)]
        position = data.find(raw)
        if position < 0 or data.find(raw, position + 1) >= 0:
            return {}
        address = start + position
        left = bisect_left(self.relocation_addresses, address)
        right = bisect_left(self.relocation_addresses, address + len(raw))
        if left != right:
            return {}
        getters = [pc for pc, code in instructions.items() if
                   code == b'\xb8' + address.to_bytes(4, 'little') and
                   self.pe.section(pc) == '.text' and pc in self.ops.ranges[self.side] and
                   pc + 1 in self.relocations and instructions.get(pc + 5) == b'\xc3' and
                   self.read(pc, 6) == code + b'\xc3']
        if not getters:
            return {}
        self.constants = {address + i * 1024: dict(kind='zlib-crc-table', index=i,
            size=1024, base=address, getter=min(getters)) for i in range(8)}
        return self.constants
