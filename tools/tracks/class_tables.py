#!/usr/bin/env python3
"""[CHOSEN, not recovered] Whole-class-table matching without RTTI.

Names and sizes never select a table. Names are used only for attested ABI
normalization (destructors, contiguous overload groups and constructor owners).
"""
import collections
import csv
import hashlib
import re


def instruction_signature(instructions):
    """Exact complete code, normalizing only attested internal branch targets.

    Data addresses, constants, registers, calls and external jumps stay exact.
    This supplies negative folding evidence only, never a cross-image name.
    """
    if not instructions or instructions[-1][1] not in ("RET", "JMP"):
        return None
    positions = {a: n for n, (a, _, _) in enumerate(instructions)}
    normalized = []
    for _, mn, operands in instructions:
        if mn.startswith(("J", "LOOP")) and re.fullmatch(r"0x[0-9a-fA-F]+", operands):
            target = int(operands, 16)
            if target in positions:
                operands = "instruction:" + str(positions[target])
        normalized.append((mn, operands))
    return hashlib.sha256(repr(normalized).encode("utf-8")).hexdigest()


def field_setter(ins):
    """A direct field assignment cannot distinguish unrelated folded methods."""
    if len(ins) != 6:
        return False
    expected = [("PUSH", ["EBP"]), ("MOV", ["EBP", "ESP"]),
                ("MOV", ["EAX", "dword ptr [EBP + 0x8]"])]
    return (ins[:3] == expected and ins[3][0] == "MOV" and len(ins[3][1]) == 2 and
            re.fullmatch(r"dword ptr \[ECX(?: \+ 0x[0-9a-fA-F]+)?\]", ins[3][1][0]) is not None and
            ins[3][1][1] == "EAX" and ins[4:] == [("POP", ["EBP"]), ("RET", ["0x4"])])


def normalize(slots, method):
    collapsed = []
    for s in slots:
        if s[2] == "destructor" and collapsed and collapsed[-1][2] == "destructor":
            continue
        collapsed.append(s)
    groups = []
    for s in collapsed:
        if (groups and s[2] == groups[-1][-1][2] == "function" and
                method(s[1]) == method(groups[-1][-1][1])):
            groups[-1].append(s)
        else:
            groups.append([s])
    return tuple(s for group in groups for s in reversed(group))


class Matcher:
    def __init__(self, windows, linux, owners, pure=(), thunks=None, registry=(), registry_only=False,
                 sizes=None, minimum=0, excluded=()):
        import name_map as nm
        self.nm, self.windows, self.owners = nm, windows, owners
        self.pure, self.thunks = set(pure), thunks or {}
        registered = collections.defaultdict(set)
        for r in registry:
            if r["image"] != "bf2":
                registered[r["image"], int(r["table"], 16)].add((r["class"], int(r["elf_table"], 16)))
        self.registry = {k: next(iter(v)) for k, v in registered.items() if len(v) == 1}
        self.registry_only = registry_only
        self.sizes, self.minimum = sizes or {}, minimum
        self.excluded = set(excluded)
        self.tables, self.index = {}, collections.defaultdict(set)
        self.special = collections.defaultdict(set)
        for cls, ts in sorted(linux.items()):
            for va, slots in ts:
                if any(kind == "function" and not label for _, label, kind in slots):
                    continue  # No declaration identity to normalize overloads.
                normalized = normalize(slots, nm.method_name)
                key = cls, va
                self.tables[key] = normalized
                for pos, (e, _, kind) in enumerate(normalized):
                    if kind == "function":
                        self.index[len(normalized), pos, e].add(key)
                    else:
                        self.special[len(normalized), pos].add(key)
        self.tied, self.rejected = [], []
        self.constraints = {}
        self.strict = False
        self.restrictions = {}
        self.identity_hints = {}
        self.consensus = False
        self.folded = set()
        self.weak = set()
        self.disagreements = []
        self.unnamed = {}
        self.vetoes = {}
        self.code = {}

    def pairs(self, known, forbidden=()):
        nm = self.nm
        proposals, rejected = [], []
        for image, tables in sorted(self.windows.items()):
            k = {a: p for (im, a), p in known.items() if im == image}
            def eligible(p):
                return ((image, p) not in self.excluded and (image, p) not in self.folded and
                        (image, p) not in self.vetoes and self.sizes.get((image, p), 0) >= self.minimum)
            for va, slots, writers in tables:
                registered = self.registry.get((image, va))
                restricted = self.restrictions.get((image, va))
                if self.registry_only and not registered:
                    continue
                soft = {"vtable", "slots", "shared", "inheritance"} if self.consensus else {"vtable"}
                hard = {p for p in slots if p in k and
                        ((self.strict and not self.consensus) or k[p].evidence not in soft) and eligible(p)}
                constraints = []
                for pos, p in enumerate(slots):
                    if p in k and eligible(p) and (not hard or p in hard):
                        ck = len(slots), pos, k[p].elf
                        if ck not in self.constraints:
                            ordinary = self.index.get(ck, set())
                            special = self.special.get((len(slots), pos), set())
                            self.constraints[ck] = ordinary | special if special else ordinary
                        constraints.append(self.constraints[ck])
                if not constraints and not registered and not restricted:
                    continue
                possible = (set(restricted) if restricted else {registered} if registered else
                            set.intersection(*sorted(constraints, key=len)))
                if (image, va) in self.identity_hints:
                    possible &= {self.identity_hints[image, va]}
                possible = {key for key in possible if key in self.tables and len(self.tables[key]) == len(slots)}
                fits = []
                for key in sorted(possible):
                    if (image, va, key[1]) in forbidden:
                        continue
                    normalized = self.tables[key]
                    agree, hard_agree, contradiction, soft_contradiction = set(), set(), [], []
                    valid = True
                    for pos, (p, (e, _, kind)) in enumerate(zip(slots, normalized)):
                        # Tiny folded leaves have several valid source names.
                        # Abstain from physical-function naming before inspecting
                        # an anchor's identity; length never selects a class.
                        if kind == "function" and not eligible(p):
                            continue
                        if kind == "pure":
                            # A pure slot must actually call the PE purecall
                            # runtime, not merely be unknown or an abort body.
                            if (image, p) not in self.pure:
                                valid = False
                            if p in k and k[p].elf != e:
                                contradiction.append((pos, p, e, k[p].elf))
                        elif kind == "thunk":
                            # Only directly decoded constant this-adjustments
                            # can check these slots. Never name a thunk by the
                            # unadjusted method or invent its ABI.
                            expected = self.thunks.get(("bf2", e))
                            actual = self.thunks.get((image, p))
                            if not expected or not actual or actual[0] != expected[0]:
                                valid = False
                            elif actual[1] not in k or k[actual[1]].elf != expected[1]:
                                valid = False
                            if p in k and k[p].elf != e:
                                contradiction.append((pos, p, e, k[p].elf))
                        elif p in k:
                            if kind == "destructor":
                                if key[0] not in self.owners.get(k[p].elf, set()):
                                    contradiction.append((pos, p, e, k[p].elf))
                            elif k[p].elf == e:
                                agree.add((p, e))
                                if p in hard:
                                    hard_agree.add((p, e))
                            else:
                                (contradiction if p in hard else soft_contradiction).append((pos, p, e, k[p].elf))
                    owner = any(key[0] in self.owners.get(k[w].elf, set()) for w in writers if w in k)
                    sufficient = (bool(registered or restricted) or len(agree) >= 2 or
                                  (not self.strict and len(agree) >= 1 and owner))
                    # A later, independently anchored table may disprove an
                    # earlier provisional table. Let shared-slot reconciliation
                    # compare them instead of allowing the old prediction to
                    # veto stronger evidence. Sparse propagated anchors alone
                    # cannot override a contradiction.
                    if soft_contradiction and not (len(hard_agree) >= 2 or (hard_agree and owner)):
                        contradiction.extend(soft_contradiction)
                    if sufficient and contradiction:
                        rejected.append((image, va, key, "established-slot", tuple(contradiction)))
                    if valid and sufficient and not contradiction:
                        fits.append((key, agree, hard_agree))
                        if len(fits) == 2:
                            break  # Two fits already prove non-uniqueness.
                if len(fits) != 1:
                    continue
                key, agree, hard_agree = fits[0]
                relations = {(p, e) for p, (e, _, kind) in zip(slots, self.tables[key])
                             if e and kind == "function" and eligible(p)}
                # Folding inside this table must not emit a guessed identity.
                identities = collections.defaultdict(set)
                for p, e in relations:
                    identities[p].add(e)
                relations = {(p, e) for p, e in relations if len(identities[p]) == 1}
                strength = (0 if registered or restricted else min(nm.CLASSES.index(k[p].evidence) for p, _ in agree),
                            -len(hard_agree), -len(agree))
                proposals.append((image, va, key, relations, strength))
        if self.consensus:
            return self.consensus_pairs(proposals, rejected, known)
        # An inherited physical function must agree in every tied table.
        # Remove whole weaker tables so none of their other slots seed names.
        owners = collections.defaultdict(list)
        for n, (image, va, key, relations, strength) in enumerate(proposals):
            for p, e in relations:
                owners[image, p].append((n, e, strength))
        revoked = set()
        for (image, p), entries in owners.items():
            if len({e for _, e, _ in entries}) <= 1:
                continue
            best = min(s for _, _, s in entries)
            winners = {e for _, e, s in entries if s == best}
            for n, e, strength in entries:
                if strength != best or len(winners) != 1:
                    revoked.add(n)
                    rejected.append((image, proposals[n][1], proposals[n][2], "shared-slot", ((p, e),)))
        self.tied = [r for n, r in enumerate(proposals) if n not in revoked]
        self.rejected = sorted(set(rejected))
        return {nm.Pair(im, p, e, "vtable", f"{cls};{nm.hx(va)};{nm.hx(eva)}")
                for im, va, (cls, eva), relations, _ in self.tied for p, e in relations}

    def consensus_pairs(self, proposals, rejected, known):
        """Reconcile every slot before emitting any physical-function identity.

        Repeated addresses within one table and independently observed console
        folds are negative evidence only. Unexplained inter-table contradictions
        revoke the table with fewer distinct agreeing named functions other
        than the disputed function; equal
        support revokes both. Special ABI slots never name an ordinary function.
        """
        nm = self.nm
        windows = {(im, va): ps for im, ts in self.windows.items() for va, ps, _ in ts}
        votes = collections.defaultdict(list)
        for n, (im, va, key, _, strength) in enumerate(proposals):
            for pos, (p, (e, _, kind)) in enumerate(zip(windows[im, va], self.tables[key])):
                agrees = (im, p) in known and known[im, p].elf == e and kind == "function"
                votes[im, p].append((n, pos, e, kind, -strength[2] - agrees))
        revoked, unnamed, disagreements = set(), {}, []
        for (im, p), entries in sorted(votes.items()):
            by_table = collections.defaultdict(set)
            for n, _, e, kind, _ in entries:
                if kind == "function":
                    by_table[n].add(e)
            targets = {e for _, _, e, _, _ in entries}
            kinds = {kind for _, _, _, kind, _ in entries}
            reason = self.vetoes.get((im, p), "")
            if self.sizes.get((im, p), 0) < self.minimum:
                reason = "tiny body"
            elif ((im, p) in self.folded or any(len(es) > 1 for es in by_table.values()) or
                  (len(targets) > 1 and kinds == {"function"} and
                   all(self.code.get(e) for e in targets) and len({self.code[e] for e in targets}) == 1)):
                reason = "folded"
            elif reason:
                pass
            elif (im, p) in self.excluded:
                reason = "excluded setter"
            elif kinds != {"function"}:
                reason = ("Linux slot is pure virtual" if "pure" in kinds else
                          "Linux slot is a thunk" if "thunk" in kinds else "destructor ABI")
            elif len(targets) > 1:
                reason = "disagreement"
                best = max(support for *_, support in entries)
                winners = {e for _, _, e, _, support in entries if support == best}
                for n, _, e, _, support in entries:
                    if support < best or len(winners) != 1:
                        revoked.add(n)
                        rejected.append((im, proposals[n][1], proposals[n][2], "shared-slot", ((p, e),)))
            elif targets & self.weak or not all(self.tables[proposals[n][2]][pos][1]
                                                for n, pos, _, _, _ in entries):
                reason = "Linux function is weak or has no symbol"
            if reason:
                unnamed[im, p] = reason
            if len(targets) > 1:
                disagreements.append(dict(image=im, address=p, reason=reason,
                    slots=[dict(table=proposals[n][1], elf_class=proposals[n][2][0],
                                elf_table=proposals[n][2][1], slot=pos, elf=e, kind=kind,
                                agreeing_named_functions=support, removed=n in revoked)
                           for n, pos, e, kind, support in entries]))
        # Keep the disagreeing function unnamed even after removing the weaker
        # tie. It cannot immediately seed a replacement for its own rejected tie.
        self.unnamed, self.disagreements = unnamed, disagreements
        self.tied = [(im, va, key, {(p, e) for p, e in relations if (im, p) not in unnamed}, strength)
                     for n, (im, va, key, relations, strength) in enumerate(proposals) if n not in revoked]
        self.rejected = sorted(set(rejected))
        return {nm.Pair(im, p, e, "vtable", f"{cls};{nm.hx(va)};{nm.hx(eva)}")
                for im, va, (cls, eva), relations, _ in self.tied for p, e in relations}


def load(export, linux, names, table, subdirs, elf=None, images=None, registry=(), registry_only=False, minimum=0, leaf_filter=False):
    windows, pure, thunks, sizes, excluded = {}, set(), {}, {}, set()
    for image, sub in subdirs.items():
        if image == "bf2":
            continue
        path = export / sub
        if not (path / "class-tables.tsv").exists():
            continue
        slots, writers = collections.defaultdict(list), collections.defaultdict(set)
        for r in table(path / "class-tables.tsv", ("table", "slot", "target"), "\t"):
            a = int(r["table"], 16)
            if int(r["slot"]) != len(slots[a]):
                raise ValueError("class-table slots must be consecutive")
            slots[a].append(int(r["target"], 16))
        for r in table(path / "class-stores.tsv", ("table", "function", "store", "operand"), "\t"):
            writers[int(r["table"], 16)].add(int(r["function"], 16))
        windows[image] = [(a, ps, writers[a]) for a, ps in sorted(slots.items()) if writers[a]]
        # Only Ghidra's identified runtime names qualify, not a guessed abort.
        for r in table(path / "functions.tsv", ("entry", "name"), "\t"):
            sizes[image, int(r["entry"], 16)] = int(r.get("size", 0))
            if r["name"] in ("_purecall", "__purecall"):
                pure.add((image, int(r["entry"], 16)))
        # Decode only complete, straight-line this-adjustor jump bodies. No
        # thunk identity follows merely from Ghidra's heuristic thunk flag.
        first, lengths = collections.defaultdict(list), collections.Counter()
        with (path / "console-instructions.tsv").open(newline="") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                if r["function"]:
                    a = int(r["function"], 16)
                    lengths[a] += 1
                    if len(first[a]) < 8:
                        first[a].append((r["mnemonic"], r["operands"].split(";")))
        for a, ins in first.items():
            if leaf_filter and lengths[a] == len(ins) and field_setter(ins):
                excluded.add((image, a))
            delta = 0
            if len(ins) == 2 and ins[0][0] in ("ADD", "SUB") and ins[0][1][0] == "ECX":
                try:
                    delta = int(ins[0][1][1], 0) * (1 if ins[0][0] == "ADD" else -1)
                except ValueError:
                    continue
                ins = ins[1:]
            if len(ins) != 1 or ins[0][0] != "JMP":
                continue
            op = ins[0][1][0]
            if re.fullmatch(r"0x[0-9a-fA-F]+", op):
                thunks[image, a] = delta, int(op, 16)
            elif images and image in images:
                m = re.fullmatch(r"dword ptr \[(0x[0-9a-fA-F]+)\]", op)
                if m and images[image].imports.get(int(m[1], 16), "").endswith("!_purecall"):
                    pure.add((image, a))
    if elf:
        addresses = {n: a for n, a, _, _, section in elf.symbols if section}
        for n, a, _, _, section in elf.symbols:
            m = re.fullmatch(r"_ZTh(n?)([0-9]+)_(.+)", n)
            if section and m and "_Z" + m[3] in addresses:
                thunks["bf2", a] = (-1 if m[1] else 1) * int(m[2]), addresses["_Z" + m[3]]
    owners = collections.defaultdict(set)
    for a, symbol in names.items():
        for alias in symbol.split(" | "):
            method = alias.split("(", 1)[0]
            if "::" not in method:
                continue
            cls, name = method.rsplit("::", 1)
            if name.lstrip("~") == cls.rsplit("::", 1)[-1]:
                owners[a].add(cls)
    matcher = Matcher(windows, linux, owners, pure, thunks, registry, registry_only, sizes, minimum, excluded)
    if elf:
        strong = {a for _, a, _, info, section in elf.symbols if section and info >> 4 == 1}
        matcher.weak = {a for _, a, _, info, section in elf.symbols if section and info >> 4 == 2} - strong
        targets = {e for ts in matcher.tables.values() for e, _, kind in ts if kind == "function"}
        instructions = collections.defaultdict(list)
        path = export / subdirs["bf2"] / "console-instructions.tsv"
        if path.exists():
            with path.open(newline="") as f:
                for r in csv.DictReader(f, delimiter="\t"):
                    if r["function"] and int(r["function"], 16) in targets:
                        instructions[int(r["function"], 16)].append((int(r["address"], 16), r["mnemonic"], r["operands"]))
        matcher.code = {e: instruction_signature(ins) for e, ins in instructions.items()}
    return matcher
