#!/usr/bin/env python3
"""[CHOSEN, not recovered] Class identity, lifetime and receiver-call evidence.

The production name-map driver measures each rule with its original hold-outs.
No rule in this module admits itself, and no cached full-data identity can enter
a hold-out run. All cross-image choices use exact symbols, slots or call edges.
"""
import collections
import re
from copy import copy
from dataclasses import replace

import receiver_calls as rc

RULES = ("slots", "shared", "inheritance", "lifetime", "members")


def scope(symbol):
    """Return an exact declaring scope, excluding ambiguous aliases/templates."""
    if " | " in symbol:
        return ""
    text = symbol.replace("(anonymous namespace)", "{anonymous}").split("(", 1)[0]
    depth, split = 0, -1
    for n, ch in enumerate(text):
        depth += (ch == "<") - (ch == ">")
        if depth == 0 and text[n:n + 2] == "::":
            split = n
    owner = text[:split] if split >= 0 else ""
    # A return type before a template member is not a class identity.
    return owner.replace("{anonymous}", "(anonymous namespace)") if " " not in owner else ""


def bases(elf, demangle):
    """Read ABI typeinfo, limited to public, nonvirtual primary bases at +0."""
    syms = [(n, a, size) for n, a, size, _, section in elf.symbols if section and n.startswith("_ZTI")]
    labels = {a: label.removeprefix("typeinfo for ")
              for (_, a, _), label in zip(syms, demangle([n for n, _, _ in syms]))
              if label.startswith("typeinfo for ")}
    runtime = {n.split("@@")[0]: a + 8 for n, a, _, _, section in elf.symbols if section and n.startswith("_ZTV")}
    single = runtime.get("_ZTVN10__cxxabiv120__si_class_type_infoE")
    multiple = runtime.get("_ZTVN10__cxxabiv121__vmi_class_type_infoE")
    out = collections.defaultdict(set)
    for _, a, size in syms:
        if a not in labels:
            continue
        if single is not None and elf.word(a) == single and size == 12:
            parent = elf.word(a + 8)
            if parent in labels:
                out[labels[a]].add(labels[parent])
        elif multiple is not None and elf.word(a) == multiple and size >= 16:
            count = elf.word(a + 12)
            if count is None or size != 16 + count * 8:
                continue
            for p in range(a + 16, a + size, 8):
                parent, flags = elf.word(p), elf.word(p + 4)
                if parent in labels and flags == 2:  # public, nonvirtual, offset zero
                    out[labels[a]].add(labels[parent])
    return dict(out)


def identities(elf, keys):
    """Distinguish classes by typeinfo, or the containing attested _ZTV symbol."""
    ranges = [(a, a + size) for name, a, size, _, section in elf.symbols
              if section and name.startswith("_ZTV")]
    out = {}
    for key in keys:
        ti = elf.word(key[1] + 4)
        if ti:
            out[key] = ti
            continue
        owners = {a for a, end in ranges if a <= key[1] < end}
        if len(owners) != 1:
            raise ValueError("class address point has no unique ELF table owner")
        out[key] = next(iter(owners))
    return out


class Evidence:
    def __init__(self, matcher, names, registry, receiver, parents=None, symbols=(), class_ids=None):
        self.matcher, self.names, self.registry = matcher, names, registry
        self.receiver = receiver
        self.class_ids = class_ids or {key: key[0] for key in matcher.tables}
        labels = collections.defaultdict(set)
        for key, identity in self.class_ids.items():
            labels[key[0]].add(identity)
        self.ambiguous = {label for label, ids in labels.items() if len(ids) > 1}
        # GCC anonymous-namespace pretty names can collide across translation
        # units. Only the slot rule has exact address-point identities for those
        # classes; name-scoped receiver/lifetime rules must abstain.
        self.parents = {cls: ps for cls, ps in (parents or {}).items()
                        if cls not in self.ambiguous and not ps.intersection(self.ambiguous)}
        self.slot_matcher = copy(matcher)
        self.slot_matcher.strict = True
        self.slot_matcher.registry_only = False
        self.slot_matcher.registry = {}
        self.slot_matcher.identity_hints = matcher.registry
        self.slot_matcher.excluded = set(matcher.excluded)
        self.shared = set()
        for im, tables in matcher.windows.items():
            counts = collections.Counter(p for _, ps, _ in tables for p in set(ps))
            self.shared.update((im, p) for p, n in counts.items() if n > 1)
        # Shared code can be inheritance or ICF. Without independent ownership
        # evidence this reader cannot distinguish them, so neither seeds growth.
        self.slot_matcher.excluded.update(self.shared)
        self.virtual = {p for ts in matcher.tables.values() for p, _, _ in ts}
        self.scopes = {a: scope(s) if scope(s) not in self.ambiguous else "" for a, s in names.items()}
        self.ctors, self.dtors = collections.defaultdict(set), collections.defaultdict(set)
        self.all_ctors = collections.defaultdict(set)
        # Same-address C1/C2 and D1/D2 aliases are one physical choice. Deleting
        # destructors D0 are a different ABI and never name an MSVC flag wrapper.
        for mangled, a, _, _, section in symbols:
            cls = self.scopes.get(a, "")
            if not section or not cls:
                continue
            label = names[a][len(cls) + 2:].split("(", 1)[0]
            leaf = cls.rsplit("::", 1)[-1]
            if label == leaf and re.search(r"C[12]E", mangled):
                self.all_ctors[cls].add(a)
            if not names[a].endswith("()"):
                continue
            if label == leaf and re.search(r"C[12]Ev$", mangled):
                self.ctors[cls].add(a)
            if label == "~" + leaf and re.search(r"D[12]Ev$", mangled):
                self.dtors[cls].add(a)
        self.tied, self.rules, self.member_reach = [], {}, set()
        self.disagreements, self.rejected, self.unnamed = [], [], {}
        self.consensus_vetoes = {}

    def eligible(self, im, p):
        m = self.slot_matcher
        return (im, p) not in m.excluded and m.sizes.get((im, p), 0) >= m.minimum

    def cached_pairs(self, known, enabled, forbidden, cache):
        """Reuse exact fits within one inference, never across hold-out trials.

        Retiring a proof can rebuild from identical remaining anchors. The
        caller owns this bounded cache; identities and mutable result views are
        restored together, while proof bans are applied after this method.
        """
        key = (frozenset(known.items()), frozenset(enabled), frozenset(forbidden),
               frozenset(self.consensus_vetoes.items()))
        fields = ("tied", "rules", "member_reach", "disagreements", "rejected", "unnamed")
        slot_fields = ("tied", "rejected", "disagreements", "unnamed", "excluded", "consensus")
        if key not in cache:
            ps = self.pairs(known, enabled, forbidden)
            cache[key] = (ps, tuple(getattr(self, f) for f in fields),
                          tuple(getattr(self.slot_matcher, f) for f in slot_fields))
            if len(cache) > 8:
                cache.popitem(last=False)
        else:
            cache.move_to_end(key)
        ps, state, slots = cache[key]
        for f, value in zip(fields, state):
            setattr(self, f, value)
        for f, value in zip(slot_fields, slots):
            setattr(self.slot_matcher, f, value)
        self.slot_matcher.vetoes = self.consensus_vetoes
        return ps

    def pairs(self, known, enabled, forbidden=()):
        import name_map as nm
        out, identities, rules = set(), {}, {}
        # Registry identities do not contain slot answers. Keep them even when
        # a platform's table shape prevents cross-ABI slot naming.
        for (im, va), key in self.matcher.registry.items():
            if (im, va, key[1]) in forbidden:
                continue
            identities[im, va] = key
            rules[im, va] = "registry"
        shared = "shared" in enabled
        self.slot_matcher.consensus = shared
        self.slot_matcher.vetoes = self.consensus_vetoes
        self.slot_matcher.excluded = (set(self.matcher.excluded) | self.slot_matcher.folded | self.consensus_vetoes.keys() |
                                      (set() if shared else self.shared))
        if "slots" in enabled or shared:
            ps = self.slot_matcher.pairs(known, forbidden)
            out |= {replace(p, evidence="shared" if shared and p.key in self.shared else "slots") for p in ps}
            for im, va, key, _, _ in self.slot_matcher.tied:
                if (im, va) not in identities:
                    identities[im, va], rules[im, va] = key, "slots"
        self.disagreements = list(self.slot_matcher.disagreements) if shared else []
        self.rejected = list(self.slot_matcher.rejected)
        self.unnamed = dict(self.slot_matcher.unnamed) if shared else {}
        if shared:
            for im, va, key, reason, _ in self.rejected:
                if reason == "shared-slot" and identities.get((im, va)) == key:
                    identities.pop((im, va))
                    rules.pop((im, va))

        # A default constructor is independently established by its registered
        # allocation -> receiver -> table chain, or by an already named C1/C2.
        ctors = {}
        factory_shapes = collections.defaultdict(set)
        for r in self.registry:
            if r["image"] != "bf2" and r["class"] not in self.ambiguous:
                ctors[r["image"], int(r["constructor"], 16)] = r["class"]
                if "elf_constructor" in r:
                    factory_shapes[r["image"], int(r["constructor"], 16)].add(int(r["elf_constructor"], 16))
        for (im, p), pair in known.items():
            cls = self.scopes.get(pair.elf, "")
            if pair.elf in self.all_ctors.get(cls, ()) and im in self.receiver:
                va = self.receiver[im][1].get(p)
                if identities.get((im, va), (None,))[0] == cls:
                    ctors[im, p] = cls
        if "inheritance" in enabled:
            while True:
                restrictions, derived_ctors = {}, {}
                base_layouts = collections.defaultdict(list)
                for (image, bva), bkey in identities.items():
                    if bkey in self.matcher.tables:
                        for btable, bslots, _ in self.matcher.windows.get(image, ()):
                            if btable == bva:
                                base_layouts[image, bkey[0]].append((bslots, self.matcher.tables[bkey]))
                for im, tables in self.matcher.windows.items():
                    if im not in self.receiver:
                        continue
                    _, installs, order, cleanup = self.receiver[im][:4]
                    for va, slots, writers in tables:
                        if (im, va) in identities:
                            continue
                        parent_classes, proven_writers = set(), set()
                        for ctor in writers:
                            if installs.get(ctor) != va:
                                continue
                            edges, stores = order[ctor]
                            for site, base in edges:
                                cls = ctors.get((im, base))
                                if cls and any(s > site and t == va for s, t in stores):
                                    parent_classes.add(cls)
                                    proven_writers.add(ctor)
                        if not parent_classes:
                            continue
                        # This is a structural relation from RTTI, not a class-
                        # name-prefix or function-name-similarity comparison.
                        candidates = {key for key, ts in self.matcher.tables.items()
                                      if parent_classes <= self.parents.get(key[0], set())
                                      and len(ts) == len(slots)}
                        for pos, p in enumerate(slots):
                            if (im, p) in known and self.eligible(im, p):
                                candidates &= (self.slot_matcher.index.get((len(slots), pos, known[im, p].elf), set()) |
                                               self.slot_matcher.special.get((len(slots), pos), set()))
                        fits = []
                        for key in sorted(candidates):
                            layout = self.matcher.tables[key]
                            prefix = True
                            for parent in parent_classes:
                                bases_ = base_layouts[im, parent]
                                if not any(len(bs) == len(es) <= len(slots) and
                                           all(p != bp or kind != "function" or ekind != "function" or e == be
                                               for p, bp, (e, _, kind), (be, _, ekind) in
                                               zip(slots, bs, layout, es)) for bs, es in bases_):
                                    prefix = False
                                    break
                            if not prefix:
                                continue
                            check = copy(self.slot_matcher)
                            check.windows = {im: [(va, slots, writers)]}
                            check.restrictions = {(im, va): {key}}
                            check.pairs(known, forbidden)
                            if check.tied:
                                fits.append((key, check))
                                if len(fits) == 2:
                                    break
                        if len(fits) == 1:
                            key, check = fits[0]
                            restrictions[im, va] = {key}
                            for ctor in proven_writers:
                                derived_ctors[im, ctor] = key[0]
                if not restrictions:
                    break
                check = copy(self.slot_matcher)
                check.windows = {im: [t for t in ts if (im, t[0]) in restrictions]
                                 for im, ts in self.matcher.windows.items()}
                check.restrictions = restrictions
                ps = check.pairs(known, forbidden)
                added = False
                for im, va, key, _, _ in check.tied:
                    identities[im, va], rules[im, va] = key, "inheritance"
                    added = True
                out |= {replace(p, evidence="inheritance") for p in ps}
                ctors.update({k: cls for k, cls in derived_ctors.items()
                              if self.receiver[k[0]][1].get(k[1]) is not None and
                              identities.get((k[0], self.receiver[k[0]][1][k[1]]), (None,))[0] == cls})
                if not added:
                    break

        if "lifetime" in enabled:
            for (im, p), cls in sorted(ctors.items()):
                if im not in self.receiver or not self.eligible(im, p):
                    continue
                _, installs, _, cleanup = self.receiver[im][:4]
                va = installs.get(p)
                choices = factory_shapes.get((im, p), self.ctors.get(cls, set()))
                if ((im, va) in identities and identities[im, va][0] == cls and
                        cleanup.get(p) == 0 and len(choices) == 1):
                    e = next(iter(choices))
                    if e not in self.ctors.get(cls, ()):
                        continue
                    out.add(nm.Pair(im, p, e, "lifetime", f"{cls};{nm.hx(va)};default-constructor"))
            # Slot 0/1 is only a destructor when the corresponding ELF slot
            # proves it. Name a distinct nondeleting body called on this by the
            # wrapper, never equate the wrapper's flags with an ELF D0 body.
            for im, tables in self.matcher.windows.items():
                if im not in self.receiver:
                    continue
                calls, installs, _, cleanup = self.receiver[im][:4]
                for va, slots, _ in tables:
                    key = identities.get((im, va))
                    if not key or key not in self.matcher.tables or len(self.dtors.get(key[0], ())) != 1:
                        continue
                    for p, (_, _, kind) in zip(slots[:2], self.matcher.tables[key][:2]):
                        if kind != "destructor":
                            continue
                        for target in calls.get(p, ()):
                            if installs.get(target) == va and cleanup.get(target) == 0 and self.eligible(im, target):
                                e = next(iter(self.dtors[key[0]]))
                                out.add(nm.Pair(im, target, e, "lifetime", f"{key[0]};{nm.hx(va)};nondeleting-destructor"))
        self.tied = sorted((im, va, key, rules[im, va]) for (im, va), key in identities.items())
        self.rules = rules
        self.member_reach = set()
        if "members" in enabled:
            out |= self.members(known, identities)
        return out

    def bridge_exclusions(self, rows):
        """Veto disjoint member slots in independently established class tables.

        This supplies no positive name and never changes a ledger pair. Both
        sides must have an alternative peer, as with the console-slot veto.
        """
        import name_map as nm
        identities = {(im, va): key for im, va, key, _ in self.tied}
        owners, peers = collections.defaultdict(set), collections.defaultdict(set)
        for im, tables in self.matcher.windows.items():
            for va, slots, _ in tables:
                key = identities.get((im, va))
                layout = self.matcher.tables.get(key, ())
                if len(layout) != len(slots):
                    continue
                for p, (e, _, kind) in zip(slots, layout):
                    if kind == "function" and self.eligible(im, p):
                        owners[im, p].add(e)
                        peers[im, e].add(p)
        excluded, audit = set(), []
        for r in rows:
            if not r["server"] or r["kind"] not in ("same", "layout", "minor"):
                continue
            p, s = int(r["address"], 16), int(r["server"], 16)
            left, right = owners[nm.CLIENT, p], owners[nm.DED, s]
            if left and right and left.isdisjoint(right) and all(peers[nm.DED, e] for e in left) and all(peers[nm.CLIENT, e] for e in right):
                excluded.add(p)
                audit.append((p, s, sorted(left), sorted(right)))
        return excluded, audit

    def slot_audit(self, known, enabled=RULES):
        """Retain diagnostic fits and the admitted filters for each unnamed slot."""
        identities = {(im, va): key for im, va, key, _ in self.tied}
        reconciled = {(im, va, key) for im, va, key, _, _ in
                      [*self.matcher.tied, *self.slot_matcher.tied]}
        # The diagnostic registry fitter can retain a fit from a hold-out even
        # when its rule was quarantined. It does not prove an admitted layout.
        admitted = {(im, va, key) for im, va, key, _, _ in
                    [*(self.matcher.tied if "vtable" in enabled else ()),
                     *(self.slot_matcher.tied if {"slots", "shared"}.intersection(enabled) else ())]}
        votes = collections.defaultdict(list)
        for im, tables in self.matcher.windows.items():
            for va, ps, _ in tables:
                key = identities.get((im, va))
                if key is None:
                    continue
                layout = self.matcher.tables.get(key, ())
                for pos, p in enumerate(ps):
                    slot = (layout[pos] if len(layout) == len(ps) and (im, va, key) in reconciled
                            else (0, "", "unreconciled"))
                    votes[im, p].append((va, key, pos, slot))
        result = []
        for (im, p), slots in sorted(votes.items()):
            if (im, p) in known:
                continue
            kinds = {s[3][2] for s in slots}
            targets = {s[3][0] for s in slots}
            m = self.slot_matcher
            reason = self.unnamed.get((im, p), self.consensus_vetoes.get((im, p), ""))
            if m.sizes.get((im, p), 0) < m.minimum:
                reason = "tiny body"
            elif (im, p) in m.folded:
                reason = "folded"
            elif (im, p) in self.matcher.excluded:
                reason = "excluded setter"
            elif not reason:
                reason = ("table layout not reconciled" if "unreconciled" in kinds else
                          "Linux slot is pure virtual" if "pure" in kinds else
                          "Linux slot is a thunk" if "thunk" in kinds else
                          "destructor ABI" if "destructor" in kinds else
                          "disagreement" if len(targets) > 1 else
                          "Linux function is weak or has no symbol" if targets & m.weak or
                          any(not s[3][1] for s in slots) else "eligible omission")
            result.extend(dict(image=im, address=p, table=va, elf_class=key[0], elf_table=key[1],
                               slot=pos, elf=e, kind=kind, reason=reason,
                               admitted_layout=(im, va, key) in admitted,
                               shared_excluded=(im, p) in self.shared and
                               (im, p) in self.slot_matcher.excluded and "vtable" not in enabled)
                          for va, key, pos, (e, _, kind) in slots)
        return result

    def members(self, known, identities):
        import name_map as nm
        out = set()
        elf_calls = self.receiver.get("bf2", ({},))[0]
        elf_reverse = rc.reverse(elf_calls)
        elf_all = rc.reverse(self.receiver.get("bf2", ({}, {}, {}, {}, {}))[4])
        for im in self.matcher.windows:
            classes = {key[0] for (image, _), key in identities.items() if image == im}
            calls = self.receiver.get(im, ({},))[0]
            reverse = rc.reverse(calls)
            all_callers = rc.reverse(self.receiver.get(im, ({}, {}, {}, {}, {}))[4])
            virtual = {p for _, ps, _ in self.matcher.windows[im] for p in ps}
            members = {p: pair.elf for (image, p), pair in known.items()
                       if image == im and self.scopes.get(pair.elf) in classes}
            # A shared address with several class scopes has no unique receiver
            # owner. Virtuals, constructors and destructors are separate rules.
            for p, callers in sorted(reverse.items()):
                named = callers & members.keys()
                owners = {self.scopes[members[a]] for a in named}
                if len(owners) != 1 or not self.eligible(im, p):
                    continue
                self.member_reach.add((im, p))
                if p in virtual:
                    continue
                cls = next(iter(owners))
                expected = {members[a] for a in named}
                candidates = {e for a in expected for e in elf_calls.get(a, ())
                              if self.scopes.get(e) == cls and e not in self.virtual and
                              e not in self.ctors.get(cls, ()) and e not in self.dtors.get(cls, ()) and
                              elf_reverse[e] == expected and elf_all[e] == expected}
                # "From no others" includes unnamed PE callers, not just the
                # subset whose identities happen to be known in this trial.
                if len(candidates) == 1 and callers == named and all_callers[p] == named:
                    e = next(iter(candidates))
                    out.add(nm.Pair(im, p, e, "members", ";".join(map(nm.hx, sorted(named)))))
        return out


def load(matcher, names, registry, export, subdirs, elf, demangle):
    receiver = {}
    for im, sub in subdirs.items():
        path = export / sub / "console-instructions.tsv"
        if path.exists():
            receiver[im] = rc.read(path, im == "bf2")
    keys = matcher.tables.keys() | set(matcher.registry.values())
    return Evidence(matcher, names, registry, receiver, bases(elf, demangle), elf.symbols, identities(elf, keys))
