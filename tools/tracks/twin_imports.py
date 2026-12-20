"""[CHOSEN, not recovered] Strict PE32 import certificates for offline inspection.

An import descriptor names a provider, not the implementation of that provider.
In particular, identical decorated names in different DLLs are not identities.
These certificates are diagnostic input and do not add an admission route.
"""
import struct

import pe_flow


class Directory:
    def __init__(self, pe):
        self.pe = pe
        header = struct.unpack_from('<I', pe.data, 0x3c)[0]
        optional = header + 24
        if (struct.unpack_from('<H', pe.data, header + 4)[0] != 0x14c or
                struct.unpack_from('<H', pe.data, optional)[0] != 0x10b):
            raise ValueError('expected x86 PE32 imports')
        count = struct.unpack_from('<I', pe.data, optional + 92)[0]
        self.directories = [struct.unpack_from('<II', pe.data, optional + 96 + i * 8)
                            for i in range(min(count, 16))]
        self.slots = {}
        self.parse(1, 20, False)
        self.parse(13, 32, True)

    def directory(self, index):
        return self.directories[index] if index < len(self.directories) else (0, 0)

    def read(self, address, size):
        offset = self.pe.off(address)
        if (offset is None or size <= 0 or self.pe.off(address + size - 1) != offset + size - 1 or
                offset + size > len(self.pe.data)):
            raise ValueError('truncated import directory')
        return self.pe.data[offset:offset + size]

    def string(self, address):
        result = bytearray()
        for i in range(4096):
            byte = self.read(address + i, 1)[0]
            if not byte:
                if not result:
                    raise ValueError('empty import name')
                return result.decode('ascii')
            if not 0x21 <= byte <= 0x7e:
                raise ValueError('invalid import name')
            result.append(byte)
        raise ValueError('unterminated import name')

    def parse(self, index, size, delay):
        rva, length = self.directory(index)
        if not rva and not length:
            return
        if not rva or length < size:
            raise ValueError('truncated import descriptor')
        for offset in range(0, length - size + 1, size):
            descriptor = self.pe.base + rva + offset
            words = struct.unpack('<' + 'I' * (size // 4), self.read(descriptor, size))
            if not any(words):
                return
            if delay:
                attributes, name, _, iat, lookup, bound, unload, timestamp = words
                if attributes & ~1:
                    raise ValueError('unsupported delay import attributes')
                base = self.pe.base if attributes & 1 else 0
            else:
                lookup, timestamp, forwarder_chain, name, iat = words
                base = self.pe.base
                # An absent ILT can contain bound addresses instead of names.
                if not lookup and timestamp:
                    raise ValueError('bound import has no independent name table')
                lookup = lookup or iat
            if not name or not lookup or not iat or iat % 4 or lookup % 4:
                raise ValueError('invalid import descriptor')
            module = self.string(base + name)
            for i in range(65536):
                slot, name_slot = base + iat + 4 * i, base + lookup + 4 * i
                value = struct.unpack('<I', self.read(name_slot, 4))[0]
                self.read(slot, 4)
                if not value:
                    break
                symbol = ('#' + str(value & 0xffff) if value & 0x80000000
                          else self.string(base + value + 2))
                if value & 0x80000000 and value & 0x7fff0000:
                    raise ValueError('invalid import ordinal')
                if slot in self.slots:
                    raise ValueError('overlapping import tables')
                self.slots[slot] = dict(module=module, symbol=symbol, descriptor=descriptor,
                    lookup_slot=name_slot, delay=delay)
            else:
                raise ValueError('unterminated import table')
        raise ValueError('unterminated import descriptors')

    def identity(self, slot):
        record = self.slots.get(slot)
        if record is None or slot % 4:
            raise ValueError('slot outside declared import address table')
        if not record['delay']:
            rva, length = self.directory(12)
            if not rva or not self.pe.base + rva <= slot <= self.pe.base + rva + length - 4:
                raise ValueError('slot outside declared import address table')
        return record['module'].lower(), record['symbol']


def terminal_pair(directories, bodies):
    """Require complete terminal thunks and the same independently named import.

    Wrappers with calls, branches, other side effects or additional data operands
    need the ordinary complete body/reference proof and cannot use this shortcut.
    """
    slots = [pe_flow.import_thunk(body) for body in bodies]
    if any(slot is None for slot in slots):
        raise ValueError('body is not a complete terminal import thunk')
    identities = [directory.identity(slot) for directory, slot in zip(directories, slots)]
    if identities[0] != identities[1]:
        raise ValueError('different import module or name')
    return identities[0]
