"""[CHOSEN, not recovered] Closed PE32 provider equality modulo relocation.

Code and writable sections retain their offsets. Immutable objects may move or
be pooled, but every proposed address mapping must agree with previous uses and
with interior addresses of already compared objects. No executable bytes, initial
writable bytes, or relocated references are omitted from the certificate.
"""
from bisect import bisect_right
import collections
import hashlib
from pathlib import Path
import struct

from twin_imports import Directory


def headers(pe):
    """Read the bounded PE32 loader header before following any image pointer."""
    def word(offset, fmt='<I'):
        if offset < 0 or offset+struct.calcsize(fmt) > len(pe.data):
            raise ValueError('truncated PE header')
        return struct.unpack_from(fmt, pe.data, offset)[0]
    header = word(0x3c)
    opt = header+24
    optional_size = word(header+20, '<H')
    count = word(opt+92)
    if optional_size < 96 or count > 16 or 96+count*8 > optional_size:
        raise ValueError('unsupported or truncated data directory table')
    fields = dict(DOSSignature=word(0, '<H'), PESignature=word(header),
                  Machine=word(header+4, '<H'), Characteristics=word(header+22, '<H'),
                  NumberOfSections=word(header+6, '<H'), SizeOfOptionalHeader=optional_size)
    # Only timestamps may differ without a separate contract. Keeping the
    # remaining optional fields also covers loader policy beyond today's pair.
    for name, offset, fmt in (
            ('Magic', 0, '<H'), ('LinkerVersion', 2, '<H'),
            ('SizeOfCode', 4, '<I'), ('SizeOfInitializedData', 8, '<I'),
            ('SizeOfUninitializedData', 12, '<I'), ('AddressOfEntryPoint', 16, '<I'),
            ('BaseOfCode', 20, '<I'), ('BaseOfData', 24, '<I'), ('ImageBase', 28, '<I'),
            ('SectionAlignment', 32, '<I'), ('FileAlignment', 36, '<I'),
            ('OperatingSystemVersion', 40, '<I'), ('ImageVersion', 44, '<I'),
            ('SubsystemVersion', 48, '<I'), ('Win32VersionValue', 52, '<I'),
            ('SizeOfImage', 56, '<I'), ('SizeOfHeaders', 60, '<I'), ('CheckSum', 64, '<I'),
            ('Subsystem', 68, '<H'), ('DllCharacteristics', 70, '<H'),
            ('SizeOfStackReserve', 72, '<I'), ('SizeOfStackCommit', 76, '<I'),
            ('SizeOfHeapReserve', 80, '<I'), ('SizeOfHeapCommit', 84, '<I'),
            ('LoaderFlags', 88, '<I'), ('NumberOfRvaAndSizes', 92, '<I')):
        fields[name] = word(opt+offset, fmt)
    if fields['Machine'] != 0x14c or fields['Magic'] != 0x10b:
        raise ValueError('expected x86 PE32 provider')
    return fields, word(header+8)


class AddressMap:
    def __init__(self):
        self.values = {}
        self.spans = []

    def add(self, a, b):
        if a in self.values and self.values[a] != b:
            raise ValueError('conflicting address map')
        if any(start <= a < start+size and b != peer+a-start
               for start, peer, size in self.spans):
            raise ValueError('conflicting interior address map')
        self.values[a] = b

    def span(self, a, b, size):
        for start, peer, length in self.spans:
            lo, hi = max(a, start), min(a+size, start+length)
            if lo < hi and b+lo-a != peer+lo-start:
                raise ValueError('conflicting overlapping address map')
        if any(a <= x < a+size and y != b+x-a for x, y in self.values.items()):
            raise ValueError('conflicting interior address map')
        self.spans.append((a, b, size))
        self.add(a, b)


class Certificate:
    def __init__(self, images, export_reader, *, cstring_contracts=(), extent_contracts=(), auxiliary_spans=(),
                 readonly_size_pairs=None):
        self.images = images
        self.header_fields, self.timestamps = zip(*(headers(pe) for pe in images))
        for name in self.header_fields[0]:
            if self.header_fields[0][name] != self.header_fields[1][name]:
                raise ValueError('different PE header field: '+name)
        self.readonly_size_pairs = readonly_size_pairs or {}
        self.directories = [Directory(pe) for pe in images]
        self.exports = [export_reader(pe) for pe in images]
        self.sections = []
        self.relocations = []
        self.entries = []
        self.address_map = AddressMap()
        self.pending = []
        self.done = set()
        self.objects = []
        self.cstring_contracts = list(cstring_contracts) or [{}, {}]
        self.extent_contracts = list(extent_contracts) or [{}, {}]
        if len(self.cstring_contracts) != 2 or len(self.extent_contracts) != 2:
            raise ValueError('expected two object consumer censuses')
        self.sites = set()
        self.auxiliary_spans = list(auxiliary_spans)
        for pe, directory in zip(images, self.directories):
            header = struct.unpack_from('<I', pe.data, 0x3c)[0]
            opt = header+24
            self.entries.append(pe.base+struct.unpack_from('<I', pe.data, opt+16)[0])
            section_start = opt+struct.unpack_from('<H', pe.data, header+20)[0]
            sections = {}
            for i in range(struct.unpack_from('<H', pe.data, header+6)[0]):
                offset = section_start+i*40
                name = pe.data[offset:offset+8].rstrip(b'\0').decode('ascii')
                size, rva, raw_size, raw = struct.unpack_from('<IIII', pe.data, offset+8)
                flags = struct.unpack_from('<I', pe.data, offset+36)[0]
                if name in sections or not size or raw+raw_size > len(pe.data):
                    raise ValueError('invalid or duplicate section')
                sections[name] = (pe.base+rva, size, raw, raw_size, flags)
            self.sections.append(sections)
            relocations = {}
            rva, size = directory.directory(5)
            if not rva or not size:
                raise ValueError('missing base relocations')
            block = pe.base+rva
            end = block+size
            while block < end:
                page, length = struct.unpack('<II', directory.read(block, 8))
                if length < 8 or length % 2 or block+length > end:
                    raise ValueError('invalid relocation block')
                for j in range(8, length, 2):
                    value = struct.unpack('<H', directory.read(block+j, 2))[0]
                    kind, displacement = value >> 12, value & 0xfff
                    if not kind:
                        continue
                    address = pe.base+page+displacement
                    if kind != 3 or address in relocations:
                        raise ValueError('unsupported or duplicate relocation')
                    directory.read(address, 4)
                    relocations[address] = kind
                block += length
            if any(a+4 > b for a, b in zip(sorted(relocations), sorted(relocations)[1:])):
                raise ValueError('overlapping relocations')
            self.relocations.append(relocations)
        # A loader directory is an independently bounded object, even when no
        # relocated operand points at its start (imports use RVAs).
        self.targets = [sorted({pe.dword(slot) for slot in relocations} | {
            pe.base+rva for index in (0, 1, 3, 9, 10, 12)
            for rva, size in (directory.directory(index),) if rva and size})
            for pe, relocations, directory in zip(images, self.relocations, self.directories)]

    def section(self, side, address):
        if not isinstance(address, int):
            raise ValueError('missing provider address')
        for name, (start, size, *_) in self.sections[side].items():
            if start <= address < start+size:
                return name
        raise ValueError('relocated target outside image')

    def loader_headers(self):
        sections = []
        for name in self.sections[0]:
            left, right = [s[name] for s in self.sections]
            for index, label in ((0, 'virtual address'), (2, 'raw pointer'),
                                 (3, 'raw size'), (4, 'protection')):
                if left[index] != right[index]:
                    raise ValueError('different section '+label+': '+name)
            exception = ''
            if left[1] != right[1]:
                if (self.readonly_size_pairs.get(name) != (left[1], right[1]) or
                        left[4] & (0x20000000 | 0x80000000) or
                        max(left[1], right[1]) > left[3]):
                    raise ValueError('different section virtual size: '+name)
                exception = 'explicit readonly size pair; consumed objects and all relocations compared'
            sections.append(dict(section=name, virtual_address=hex(left[0]),
                virtual_sizes=[left[1], right[1]], raw_size=left[3], raw_pointer=left[2],
                characteristics=left[4], exception=exception))
        directories = []
        for index in range(self.header_fields[0]['NumberOfRvaAndSizes']):
            pairs = [d.directory(index) for d in self.directories]
            present = [bool(rva or size) for rva, size in pairs]
            if index != 6 and present[0] != present[1]:
                raise ValueError('different loader directory presence: '+str(index))
            if index not in (0, 1, 3, 5, 6, 9, 10, 12) and any(present):
                raise ValueError('loader directory needs schema: '+str(index))
            directories.append(dict(index=index, values=[list(p) for p in pairs],
                                    exception='unreferenced debug metadata' if index == 6 else ''))
        return dict(fields=self.header_fields[0], timestamps=list(self.timestamps),
                    sections=sections, directories=directories, debug=self.debug_metadata())

    def debug_metadata(self):
        """Exempt debug records only after checking all relocated and absolute users."""
        result = []
        for side, (pe, directory) in enumerate(zip(self.images, self.directories)):
            rva, size = directory.directory(6)
            spans, records = [], []
            if rva or size:
                if not rva or not size or size % 28:
                    raise ValueError('invalid debug directory')
                start = pe.base+rva
                spans.append((start, size))
                for offset in range(0, size, 28):
                    raw = directory.read(start+offset, 28)
                    length, address, file_offset = struct.unpack_from('<III', raw, 16)
                    if not length or file_offset+length > len(pe.data):
                        raise ValueError('invalid debug record extent')
                    data = pe.data[file_offset:file_offset+length]
                    if address:
                        if directory.read(pe.base+address, length) != data:
                            raise ValueError('debug RVA and file pointer disagree')
                        spans.append((pe.base+address, length))
                    records.append(dict(directory_bytes=bytes(raw).hex(), extent=length,
                                        sha256=hashlib.sha256(data).hexdigest()))
            def inside(address):
                return any(start <= address < start+length for start, length in spans)
            if any(inside(slot) or inside(pe.dword(slot)) for slot in self.relocations[side]):
                raise ValueError('referenced debug metadata')
            # Scan unaligned words too: .text operands need not be aligned.
            # References within debug records themselves are their schema.
            for start, length, raw, raw_size, _ in self.sections[side].values():
                for offset in range(max(0, raw_size-3)) if spans else ():
                    if not inside(start+offset) and inside(struct.unpack_from('<I', pe.data, raw+offset)[0]):
                        raise ValueError('absolute reference to debug metadata')
            result.append(dict(directory=[rva, size], mapped_spans=[list(p) for p in spans],
                               records=records, referenced=False))
        return dict(exemption='unreferenced debug directory and record bytes only',
                    different=result[0] != result[1], images=result)

    def read(self, side, address, size):
        name = self.section(side, address)
        start, length, raw, raw_size, _ = self.sections[side][name]
        offset = address-start
        if size <= 0 or offset+size > length:
            raise ValueError('object outside virtual section')
        initialized = min(size, max(0, raw_size-offset))
        data = self.images[side].data[raw+offset:raw+offset+initialized]
        return data+bytes(size-initialized)

    def propose(self, a, b):
        self.address_map.add(a, b)
        if (a, b) not in self.done:
            self.pending.append((a, b))

    def compare_span(self, a, b, size, role):
        self.address_map.span(a, b, size)
        raw = [bytearray(self.read(side, x, size)) for side, x in enumerate((a, b))]
        slots = [{slot-x: kind for slot, kind in self.relocations[side].items()
                  if slot < x+size and slot+4 > x} for side, x in enumerate((a, b))]
        if slots[0] != slots[1] or any(o < 0 or o+4 > size for o in slots[0]):
            raise ValueError('different relocation position or type: '+role)
        for offset in sorted(slots[0]):
            self.propose(*(int.from_bytes(data[offset:offset+4], 'little') for data in raw))
            self.sites.add((a+offset, b+offset))
            for data in raw:
                data[offset:offset+4] = bytes(4)
        if raw[0] != raw[1]:
            raise ValueError('different bytes outside relocation: '+role)
        self.objects.append(dict(role=role, client_address=hex(a), dedicated_address=hex(b),
                                 extent=size, masked_sha256=hashlib.sha256(raw[0]).hexdigest(),
                                 differing_bytes=sum(x != y for x, y in zip(self.read(0, a, size), self.read(1, b, size))),
                                 relocations=len(slots[0])))

    def string(self, side, address):
        # This decoder supplies bytes only after an independent narrow-string
        # consumer contract has established the object kind.
        start, length, *_ = self.sections[side][self.section(side, address)]
        data = self.read(side, address, start+length-address)
        end = data.find(b'\0')
        if end < 0 or any(not (32 <= v < 127 or v in (9, 10, 13)) for v in data[:end]):
            return None
        if any(slot < address+end+1 and slot+4 > address for slot in self.relocations[side]):
            return None
        return data[:end+1]

    def object(self, a, b):
        sections = [self.section(side, x) for side, x in enumerate((a, b))]
        if sections[0] != sections[1]:
            raise ValueError('different relocated target sections')
        name = sections[0]
        attrs = [s[name] for s in self.sections]
        if attrs[0][4] & (0x20000000 | 0x80000000):
            if a-attrs[0][0] != b-attrs[1][0]:
                raise ValueError('code or writable target offset differs')
            return
        imports = [d.slots.get(x) for d, x in zip(self.directories, (a, b))]
        if any(imports):
            if not all(imports) or self.directories[0].identity(a) != self.directories[1].identity(b):
                raise ValueError('different relocated import identity')
            # The loader replaces each IAT RVA with the resolved address. Its
            # on-disk lookup RVA may move with import names and is not a VA
            # relocation. Compare the independently parsed symbol contract.
            if any(x in rel for x, rel in zip((a, b), self.relocations)):
                raise ValueError('relocated import lookup')
            self.address_map.span(a, b, 4)
            self.objects.append(dict(role='import identity', client_address=hex(a),
                                     dedicated_address=hex(b), extent=4,
                                     identity=self.directories[0].identity(a)))
            return
        contracts = [self.cstring_contracts[side].get(x) for side, x in enumerate((a, b))]
        if all(size is not None for size in contracts):
            strings = [self.string(side, x) for side, x in enumerate((a, b))]
            if (strings[0] is None or strings[0] != strings[1] or
                    any(len(value) != size for value, size in zip(strings, contracts))):
                raise ValueError('different terminated string target')
            self.compare_span(a, b, len(strings[0]), 'terminated string')
            return
        contracts = [self.extent_contracts[side].get(x) for side, x in enumerate((a, b))]
        if any(contracts):
            if not all(contracts) or any(contracts[0].get(k) != contracts[1].get(k)
                                       for k in ('extent', 'kind', 'prefix')):
                raise ValueError('different bounded object contracts')
            prefix = contracts[0].get('prefix', 0)
            self.compare_span(a-prefix, b-prefix, contracts[0]['extent']+prefix, contracts[0]['kind'])
            self.objects[-1]['consumer_evidence'] = [c['evidence'] for c in contracts]
            return
        sizes = []
        for side, x in enumerate((a, b)):
            index = bisect_right(self.targets[side], x)
            end = attrs[side][0]+attrs[side][1]
            if index < len(self.targets[side]):
                end = min(end, self.targets[side][index])
            sizes.append(end-x)
        if sizes[0] != sizes[1]:
            raise ValueError(f'different readonly object extents {a:#x}/{b:#x}: {sizes}')
        self.compare_span(a, b, sizes[0], 'readonly next-target object')

    def run(self, *, audit=False):
        failures = []
        def attempt(role, action):
            try:
                action()
            except ValueError as error:
                if not audit:
                    raise
                failures.append(dict(role=role, reason=str(error)))
        if self.sections[0].keys() != self.sections[1].keys():
            raise ValueError('different section names')
        loader_headers = self.loader_headers()
        imports = [{d.identity(slot) for slot in d.slots} for d in self.directories]
        if imports[0] != imports[1]:
            raise ValueError('different import sets')
        if not self.exports[0] or len(self.exports[0]) != len(self.exports[1]):
            raise ValueError('different export count')
        for left, right in zip(self.exports[0], self.exports[1]):
            if any(left[k] != right[k] for k in ('symbol', 'ordinal', 'forwarder')) or left['forwarder']:
                raise ValueError('different exports or unproved forwarder')
            if any(self.section(side, row['address']) != '.text' for side, row in enumerate((left, right))):
                raise ValueError('provider function export outside code')
            self.propose(left['address'], right['address'])
        self.propose(*self.entries)
        for a, b, size, role in self.auxiliary_spans:
            attempt(role, lambda: self.compare_span(a, b, size, role))
        file_padding = []
        for name in self.sections[0]:
            left, right = [s[name] for s in self.sections]
            if left[4] != right[4]:
                raise ValueError('different section protection')
            if left[4] & (0x20000000 | 0x80000000):
                if left[1] != right[1]:
                    raise ValueError('different code or writable extent')
                attempt(name, lambda: self.compare_span(left[0], right[0], left[1], name))
                # File alignment can leave bytes after VirtualSize. Include
                # those bytes in the code/initializer census as well; they
                # cannot hide an unmasked difference merely by being padding.
                tails = [pe.data[raw+min(size, raw_size):raw+raw_size]
                         for pe, (_, size, raw, raw_size, _) in zip(self.images, (left, right))]
                if any(start+size <= slot < start+raw_size
                       for (start, size, _, raw_size, _), relocations in
                       zip((left, right), self.relocations) for slot in relocations):
                    raise ValueError('relocation outside virtual extent: '+name)
                if tails[0] != tails[1]:
                    raise ValueError('different bytes outside relocation: '+name+' file padding')
                file_padding.append(dict(section=name, extent=len(tails[0]),
                    sha256=hashlib.sha256(tails[0]).hexdigest()))
        loader = []
        # PE32 TLS and load-config contain relocated VAs. x86 exception tables
        # are absent in these providers; refuse unhandled RVA-based formats.
        for index, label in ((3, 'exception'), (9, 'TLS'), (10, 'load-config')):
            pairs = [d.directory(index) for d in self.directories]
            if pairs[0][1] != pairs[1][1] or any(bool(a) != bool(b) for a, b in zip(*pairs)):
                raise ValueError('different loader directory presence or size')
            if pairs[0][0]:
                if index == 3:
                    raise ValueError('exception directory needs RVA schema')
                attempt(label, lambda: self.compare_span(
                    *(p.base+rva for p, (rva, _) in zip(self.images, pairs)), pairs[0][1], label))
            loader.append(dict(directory=label, size=pairs[0][1]))
        while self.pending:
            pair = self.pending.pop()
            if pair in self.done:
                continue
            self.done.add(pair)
            attempt(f'object {pair[0]:#x}/{pair[1]:#x}', lambda: self.object(*pair))
        # Even a non-root readonly pointer must have an established object
        # owner. There is no zip-by-order fallback for remaining relocation sites.
        if ({a for a, _ in self.sites} != set(self.relocations[0]) or
                {b for _, b in self.sites} != set(self.relocations[1]) or
                len(self.sites) != len(self.relocations[0]) or len(self.sites) != len(self.relocations[1])):
            missing = [[hex(x) for x in sorted(set(rel)-{p[side] for p in self.sites})]
                       for side, rel in enumerate(self.relocations)]
            attempt('relocation closure', lambda: (_ for _ in ()).throw(
                ValueError('unmapped relocation sites: '+repr(missing))))
        return dict(result='not established' if failures else 'equal', failures=failures,
                    image_sha256=[hashlib.sha256(pe.data).hexdigest() for pe in self.images],
                    checker_sha256={name: hashlib.sha256(Path(__file__).with_name(name).read_bytes()).hexdigest()
                                    for name in ('memory_image_certificate.py', 'memory_library_pair.py',
                                                 'twin_imports.py', 'pe_ledger.py', 'pe_evidence.py')},
                    exports=len(self.exports[0]), imports=len(imports[0]), section_file_padding=file_padding,
                    entry_points=list(map(hex, self.entries)), loader_directories=loader,
                    relocation_counts=[dict(collections.Counter(self.section(side, x) for x in rel))
                                       for side, rel in enumerate(self.relocations)],
                    relocation_pairs=len(self.sites), address_pairs=len(self.address_map.values),
                    sections=list(self.sections[0]), loader_headers=loader_headers, objects=self.objects,
                    auxiliary_roots=[dict(client_address=hex(a), dedicated_address=hex(b), extent=size, role=role)
                                     for a, b, size, role in self.auxiliary_spans],
                    address_map={hex(a): hex(b) for a, b in sorted(self.address_map.values.items())},
                    relocation_map={hex(a): hex(b) for a, b in sorted(self.sites)})


def certify(images, export_reader, *, cstring_contracts=(), extent_contracts=()):
    return Certificate(images, export_reader, cstring_contracts=cstring_contracts,
                       extent_contracts=extent_contracts).run()
