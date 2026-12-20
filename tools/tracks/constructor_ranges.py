"""Hand-inspected bounds for fixed fills in the original BF2 1.50 x86 ELF.

[CHOSEN, not recovered] audit metadata. Bounds describe possible destination
bytes, never individual element values. Strided fills retain their holes.
"""

import hashlib

ELF_SHA256 = "375142257fd35ccef948701755ec133015251664eb8bdf8b5c1ef0b95379d675"

# Camera saves this at EBP-3c. Local list-allocation output buffers make the
# general extractor discard that alias; the instructions reload it into ECX
# (081DA64A) and form EAX = this+2b4 / this+2dc (081DA664 / 081DA6C5).
# The following stores are read directly. None is a loop. EBX/EDI are cleared
# at 081DA62D/081DA62F and EDX at 081DA653; the remaining values are immediate
# zeros. No source default supplies these values.
# instruction: (object offset, width, proven literal or None).
ATTRIBUTED_STORES = {
    0x81da3f0: {
        0x81da673: (0x2b4, 4, 0), 0x81da67d: (0x2b8, 4, 0),
        0x81da684: (0x2bc, 4, 0), 0x81da69a: (0x2c0, 1, 0),
        0x81da692: (0x2cc, 4, 0), 0x81da6a1: (0x2c4, 4, 0),
        0x81da6ab: (0x2c8, 4, 0), 0x81da6b5: (0x2d4, 4, 0),
        0x81da6bc: (0x2d8, 4, 0), 0x81da6ca: (0x2d0, 4, 0),
        0x81da6d5: (0x2e0, 4, 0), 0x81da6dc: (0x2e4, 4, 0),
        0x81da6e3: (0x2dc, 4, 0), 0x81da6e9: (0x2e8, 4, 0),
        0x81da6f3: (0x2ec, 4, 0),
        0x81da6fd: (0x2f4, 1, 0), 0x81da704: (0x2f8, 4, 0),
        0x81da70e: (0x2fc, 4, 0),
    },
}

# constructor: (store instructions, first destination, iterations, stride).
# Each instruction in a group writes the next four-byte lane unless a width is
# supplied explicitly. Bounds use original object-relative offsets only.
FILLS = {
    # C1 08227410: EDX counts 2 through -1, advancing EAX by four.
    # Each group constructs three SGI string representations, not the next field.
    0x8227410: [((0x8227468,), 0x10, 3, 4), ((0x8227488,), 0x1c, 3, 4)],
    # Six plane normals at +30 + n*10; ECX counts 5 through -1.
    # The fourth word of each Plane3 is untouched by this constructor fill.
    0x831d0e0: [((0x831d110, 0x831d113, 0x831d116), 0x30, 6, 16)],
    0x831d1c0: [((0x831d1f0, 0x831d1f3, 0x831d1f6), 0x30, 6, 16)],
    # Three weapon vectors (counter 2 through -1) and three active slots
    # (index 0 through 2). Both constructor variants have the same bounds.
    0x81a6340: [((0x81a642f, 0x81a6436, 0x81a643d), 0x16c, 3, 12),
                ((0x81a67bc,), 0x190, 3, 4)],
    0x81a68c0: [((0x81a69a2, 0x81a69a9, 0x81a69b0), 0x16c, 3, 12),
                ((0x81a6d2c,), 0x190, 3, 4)],
    # Four Vec3s; two string records; four rows of the identity matrix.
    0x81b84b0: [((0x81b8560, 0x81b8567, 0x81b856e), 0x1a8, 4, 12),
                ((0x81b8635,), 0x220, 2, 12),
                ((0x81b8660, 0x81b8663, 0x81b8666, 0x81b8669), 0x234, 4, 16)],
    # Two Vec3s and three strings. The loop counters start at 1 and 2 and
    # decrement through zero, respectively (0816F820 / 0816F89E).
    0x816f770: [((0x816f874, 0x816f87b, 0x816f882), 0x1c4, 2, 12),
                ((0x816f8b8,), 0x1f0, 3, 4)],
    # Three slot vectors, 64 input axes and three active-weapon pointers.
    0x81962e0: [((0x81964c5, 0x81964cc, 0x81964d3), 0x1a0, 3, 12),
                ((0x81966a0,), 0x2a4, 64, 4), ((0x81966f5,), 0x1c4, 3, 4)],
    # Matrix loops decrement 3 through zero (081E1987 / 081E1A3D).
    0x81e17b0: [((0x81e19a0, 0x81e19a7, 0x81e19ae, 0x81e19b5), 0x1ac, 4, 16),
                ((0x81e1a50, 0x81e1a53, 0x81e1a56, 0x81e1a59), 0x210, 4, 16)],
    0x81e7ce0: [((0x81e7e70, 0x81e7e77, 0x81e7e7e, 0x81e7e85), 0x19c, 4, 16)],
    # Both identity matrices decrement 3 through -1 (08262C73..08262CD2).
    0x8262b90: [((0x8262c80, 0x8262c83, 0x8262c86, 0x8262c89), 0x90, 4, 16),
                ((0x8262cc0, 0x8262cc3, 0x8262cc6, 0x8262cc9), 0xd0, 4, 16)],
    # C2 081F3A5A/081F3AAD..081F3AE2: four rows starting at +160.
    0x81f39f0: [((0x81f3ac0, 0x81f3ac7, 0x81f3ace, 0x81f3ad5), 0x160, 4, 16)],
    # Nested indices are 0..2 in both dimensions (08175B48..08175B99).
    0x8175a60: [((0x8175b86,), 0x19c, 9, 4)],
    # EAX starts at zero and is compared with 127 (0833F16F..0833F190).
    0x833ee20: [((0x833f185,), 0x90, 128, 4)],
    # Four authored words and 102 samples per distribution. EAX starts at
    # zero and each loop compares it with 3 or 101 (082095D2..08209698).
    0x8209420: [((0x82095ee,), 0x2b4, 4, 4), ((0x8209600,), 0x11c, 102, 4),
                ((0x820961e,), 0x460, 4, 4), ((0x8209630,), 0x2c8, 102, 4),
                ((0x820964e,), 0x60c, 4, 4), ((0x8209660,), 0x474, 102, 4),
                ((0x820967e,), 0x7b8, 4, 4), ((0x8209690,), 0x620, 102, 4)],
    # C1 repeats the four authored-mask loops, each EAX = 0..3. These bounds
    # establish no sample bytes or following member. PE curve constructors
    # 0055F1F0 (client) / 004F6970 (dedicated) clear the same four mask words.
    0x8209950: [((0x8209b1e,), 0x2b4, 4, 4), ((0x8209b4e,), 0x460, 4, 4),
                ((0x8209b7e,), 0x60c, 4, 4), ((0x8209bae,), 0x7b8, 4, 4)],
    # Emitter's authored mask uses EAX = 0..3; its separate cache loop uses
    # EAX = 0..4. The intervening fields are outside both fills.
    0x81ff3d0: [((0x81ff4b6,), 0x350, 4, 4), ((0x81ff6f6,), 0x378, 5, 4)],
    0x81ff710: [((0x81ff7f6,), 0x350, 4, 4), ((0x81ffa36,), 0x378, 5, 4)],
    # Three {resolved pointer, SGI string} slots. EDX counts 2 through -1,
    # EAX advances by eight, and the next delay at +188 is not included.
    0x8190ec0: [((0x8190f20, 0x8190f2e), 0x170, 3, 8)],
    0x8191000: [((0x8191060, 0x819106e), 0x170, 3, 8)],
    # Six Vec2s, then six groups of six Vec2s, followed by the six flags.
    # 081FD921/961/972 initialize descending counters to 5; the second pass
    # at 081FD9A0 uses ascending 0..5 indices over the same 36 pairs.
    0x81fd920: [((0x81fd950, 0x81fd953), 4, 6, 8),
                ((0x81fd980, 0x81fd983), 0x34, 36, 8),
                ((0x81fd9b0, 0x81fd9b4), 0x34, 36, 8),
                ((0x81fd9c4,), 0x154, 6, 1, 1)],
    # Three {pointer, byte} records, eight bytes each. EDX starts at 2.
    0x818dae0: [((0x818db30,), 0x140, 3, 8), ((0x818db37,), 0x144, 3, 8, 1)],
    # EAX starts at zero; the active-action bytes cover indices 0..2.
    0x826b760: [((0x826b7e2,), 0x135, 3, 1, 1)],
    0x826b800: [((0x826b882,), 0x135, 3, 1, 1)],
    # Eleven sound pointers: EAX starts at zero and jle repeats through ten.
    # Both variants zero each slot before any component method can run.
    0x8270e90: [((0x8270ef2,), 0x20, 11, 4)],
    0x8270f00: [((0x8270f62,), 0x20, 11, 4)],
}


def apply_bounds(events, fills):
    proofs = {}
    for instructions, start, count, stride, *width in fills:
        width = width[0] if width else 4
        for lane, address in enumerate(instructions):
            lo = start + lane * width
            proofs[address] = (lo, lo + (count - 1)*stride + width, stride, width)
    result = []
    for event in events:
        proof = proofs.get(event["address"])
        if proof is not None:
            lo, hi, stride, width = proof
            if event["kind"] not in ("store", "unattributed store") or event.get("width") != width:
                raise ValueError("bounded fill instruction no longer matches its inspected store")
            event = dict(event, kind="store", range_start=lo, range_end=hi, range_stride=stride)
        result.append(event)
    return result


def bounded_events(image, address, events):
    if (address not in FILLS and address not in ATTRIBUTED_STORES) or not hasattr(image, "data"):
        return events
    if not hasattr(image, "constructor_ranges_match"):
        image.constructor_ranges_match = hashlib.sha256(image.data).hexdigest() == ELF_SHA256
    if not image.constructor_ranges_match:
        return events
    return apply_attributions(apply_bounds(events, FILLS.get(address, [])), ATTRIBUTED_STORES.get(address, {}))


def apply_attributions(events, proofs):
    if set(proofs) - {event["address"] for event in events}:
        raise ValueError("an inspected store is missing from the extracted constructor")
    result = []
    for event in events:
        proof = proofs.get(event["address"])
        if proof is not None:
            offset, width, value = proof
            if (event["kind"] not in ("store", "unattributed store") or event.get("width") != width
                    or (event.get("offset") is not None and event["offset"] != offset)):
                raise ValueError("attributed store no longer matches its inspected instruction")
            event = dict(event, kind="store", offset=offset, offset_hex=hex(offset), value=value,
                         value_kind="attested constant" if value is not None else "computed")
            if value is not None:
                event["bits"] = "0x%0*x" % (2*width, value)
        result.append(event)
    return result
