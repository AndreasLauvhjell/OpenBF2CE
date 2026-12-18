#!/usr/bin/env python3
"""List lifetime candidates under Code; this is a search aid, not a C++ safety proof.

Default mode: an inventory of release definitions and thunks, refcount decrements,
explicit self frees, and removal/destructor calls receiving this. All preprocessor
arms are searched. Inspect caller and owner semantics: an erase of a raw-pointer
registry need not destroy its pointee. Third-party code is inventoried without
reconstructing it.

--post-delete mode: for every function body, find the statements that may end an
object's lifetime and report the ones whose reachable remainder still names that
object. Recognised deletions: `delete X`, `delete[] X`, engineFree/free/bf_free/
operator delete of X (also through a cast), a call through a vtable slot with
(X, 1) (the MSVC scalar deleting destructor), an explicit `X->~T()`, a last
`X->release()`/`Release()`/`drop_ref()`, `[X->]destroy(1)`/`deletingDestructor(flags)`,
`this->release()` and argument-less self-destroying helpers (destroy(), removeSelf(),
...). For `this`/`self` every non-trivial remainder is reported: unqualified member names cannot be told apart
from locals lexically, so only a bare `return <local|literal>;` counts as clean.
Calls that hand `this` to an owner (remove/erase/unregister/destroy(this)) are
reported only when the remainder names an `m_` member or `this`. The remainder
follows the enclosing blocks outward, stops at return/break/continue/throw/goto,
skips `else` arms of the enclosing `if`, and for a deletion inside a loop adds the
loop's own text (the next iteration). Macro bodies are searched like functions.
An alias of `this` taken before the deletion is reported through the conservative
`this` rule; an alias of any other object is not followed. Not recognised either:
deletion hidden in an arbitrary callee that takes no `this` argument, and lifetime
ended by another thread.
"""
import argparse
import json
from pathlib import Path
import re

LITERALS = re.compile(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'')
DECREMENT = re.compile(
    r'--\s*(?:m_\w+|\w*(?:ref|Ref|count|Count)\w*)|'
    r'(?:m_\w+|\w*(?:ref|Ref|count|Count)\w*)\s*--|'
    r'\b(?:InterlockedDecrement|fetch_sub)\s*\(|\b\w*[rR]ef\w*\s*-=\s*1\b')
SELF = re.compile(
    r'\bdelete\s+(?:this|self)\b|'
    r'\b(?:engineFree|free|bf_free|delete)\s*\(\s*(?:this|self)\b|'
    r'\b\w*(?:[dD]estroy|[dD]estruct|[rR]emove|[eE]rase|[uU]nregister)\w*\s*\([^;{}]*\bthis\b|'
    r'\breinterpret_cast<[^;{}]*\([^;{}]*\)\s*\(\s*(?:this|self)\b')
RELEASE = re.compile(r'release|drop_ref|remove_ref|dec_ref|unref|decref', re.I)
SUFFIXES = ('.cpp', '.h', '.inl', '.c', '.mm', '.hpp', '.cc', '.cxx', '.hxx', '.ipp', '.inc', '.m')

# Post-deletion analysis. Each pattern captures the object whose lifetime may end.
TARGET = (r'(?:\(\s*)?(?:(?:static|reinterpret|const)_cast\s*<[^<>;]*>\s*\(\s*|\(\s*[\w:]+\s*\*\s*\)\s*)?'
          r'(this|\w+(?:(?:->|\.)\w+|\[[^\[\];]*\])*)')
DELETIONS = (
    ('delete', re.compile(r'\bdelete\s*(?:\[\s*\]\s*)?' + TARGET)),
    ('free', re.compile(r'(?<![\w.>])(?:::\s*)?(?:\w+\s*::\s*)*(?:engineFree|free|bf_free|'
                        r'operator\s+delete)\s*\(\s*' + TARGET)),
    ('vtable deleting destructor', re.compile(
        r'\[[^\];]*\]\s*(?:\)\s*)*\(\s*' + TARGET + r'\s*,\s*(?:1|true)\s*\)')),
    ('explicit destructor', re.compile(TARGET + r'\s*->\s*~\w+\s*\(\s*\)')),
    ('deleting call', re.compile(TARGET + r'\s*->\s*(?:\w*[dD]estroy\w*|\w*[dD]eletingDestructor)\s*\(\s*'
                                 r'(?:1u?|true|flags)\s*\)')),
    ('self deleting call', re.compile(r'(?<![\w.>:])(?:\w*[dD]estroy\w*|\w*[dD]eletingDestructor)\s*\(\s*'
                                      r'(?:1u?|true|flags)\s*\)')),
    ('release', re.compile(TARGET + r'\s*->\s*(?:release|Release|drop_ref)\s*\(\s*\)')),
    ('self helper', re.compile(r'(?<![\w.>:])(?:this\s*->\s*)?'
                               r'(?:release|destroy|destroySelf|deleteSelf|deleteThis|removeSelf|'
                               r'selfDestruct|suicide|drop_ref)\s*\(\s*\)')),
    ('owner call', re.compile(r'(?<![\w.])(?:\w+\s*(?:->|\.|::)\s*)*\w*(?:[dD]estroy|[dD]elete|[rR]emove|'
                              r'[eE]rase|[uU]nregister|[dD]etach)\w*\s*\([^;{}]*?\b(this)\b')),
)
KEYWORDS = set('''return if else for while do switch case default break continue goto throw try catch
new delete sizeof true false nullptr NULL this const static_cast reinterpret_cast const_cast
dynamic_cast int unsigned signed long short char bool float double void auto struct class typename
template using namespace std operator volatile static inline'''.split())
DECLARED = re.compile(
    r'(?:^|[;{}(,])\s*(?:const\s+|volatile\s+|static\s+|register\s+)*(?:unsigned\s+|signed\s+)?'
    r'[A-Za-z_][\w:]*(?:\s*<[^;{}()]*?>)?(?:\s*(?:\*|&|const\b))*\s+\**&?\s*([A-Za-z_]\w*)\s*(?=[=;,)\[{:]|$)',
    re.M)
JUMP = re.compile(r'\s*(?:return\b|break\s*;|continue\s*;|throw\b|goto\b|(?:std::)?abort\s*\()')
LOOP = re.compile(r'(?:\b(?:for|while)\s*\(.*\)|\bdo)\s*$', re.S)
TRIVIAL_TAIL = re.compile(r'^[\s}]*(?:return\s*(?:\(\s*)?([\w:.]+)?\s*(?:\)\s*)?;)?[\s}]*$')
CONTROL_HEAD = re.compile(r'\b(?:if|for|while|switch|catch)\s*\(.*\)\s*$|\b(?:else|do|try)\s*$', re.S)


PREPROCESSOR = re.compile(r'^[ \t]*#[ \t]*(?:if|ifdef|ifndef|elif|else|endif|pragma|include|error|warning|undef|line)\b.*$',
                          re.M)


def masked(source):
    return LITERALS.sub(lambda m: re.sub(r'[^\n]', ' ', m[0]), source)


def masked_flow(source):
    """Literals and comments blanked; conditional-compilation lines too, so both arms read on."""
    return PREPROCESSOR.sub(lambda m: ' ' * len(m[0]), masked(source))


def brace_pairs(code):
    pairs, stack = {}, []
    for i, char in enumerate(code):
        if char in '{(':
            stack.append(i)
        elif char in '})' and stack:
            pairs[stack.pop()] = i
    return pairs


def function_bodies(code, pairs):
    """Yield (name, name_start, paren_open, body_open, body_end) for brace-bodied functions."""
    for match in re.finditer(r'(?<![\w:~])([\w:~]+)\s*\(', code):
        name = match[1]
        if name in ('if', 'for', 'while', 'switch', 'catch'):
            continue
        paren = match.end() - 1
        if paren not in pairs:
            continue
        suffix = re.match(r'\s*(?:const\s*|noexcept\s*|override\s*|final\s*|\\\s*)*\{',
                          code[pairs[paren]+1:pairs[paren]+100])
        if not suffix:
            continue
        start = pairs[paren] + suffix.end()
        if start not in pairs:
            continue
        end = pairs[start] + 1
        # Alternative preprocessor arms can contain duplicate opening braces.
        # Out-of-line definitions still end at the first column-zero closing brace.
        close = re.search(r'^}', code[start:end], re.M)
        if close:
            end = start + close.end()
        yield name, match.start(), paren, start, end


def scan(root):
    for path in sorted(root.rglob('*')):
        if path.suffix not in SUFFIXES:
            continue
        source = path.read_text(errors='replace')
        if not re.search(r'release|ref|delete|\bthis\b|\bself\b|decrement|fetch_sub', source, re.I):
            continue
        code = masked(source)
        pairs = brace_pairs(code)
        covered = []
        for name, first, _, start, end in function_bodies(code, pairs):
            body = code[start:end]
            reasons = []
            if RELEASE.search(name): reasons.append('release')
            if DECREMENT.search(body): reasons.append('decrement')
            if SELF.search(body): reasons.append('self-lifetime')
            if reasons:
                covered.append((first, end))
                yield dict(file=path.as_posix(), line=source.count('\n', 0, first)+1,
                           name=name, reasons=reasons, body=source[first:end])
        # Do not lose macro bodies, constructor initializer lists, or unsupported declarators.
        for match in SELF.finditer(code):
            if not any(start <= match.start() < end for start, end in covered):
                line = source.count('\n', 0, match.start()) + 1
                yield dict(file=path.as_posix(), line=line, name='<site>',
                           reasons=['self-lifetime'], body=source.splitlines()[line-1].strip())


# ---- post-deletion analysis -------------------------------------------------------------

def statement_end(code, pos, limit):
    """Index just past the statement containing pos; a '{' or '}' at its level ends it too."""
    depth = 0
    for i in range(pos, limit):
        c = code[i]
        if c in '([':
            depth += 1
        elif c in ')]':
            depth -= 1
        elif depth <= 0 and c in '{}':
            return i
        elif depth <= 0 and c == ';':
            return i + 1
    return limit


def skip_statement(code, i, limit, pairs):
    """Index past one statement (a block, a control statement with its arms, or up to ';')."""
    while i < limit and code[i].isspace():
        i += 1
    if i < limit and code[i] == '{' and i in pairs:
        return pairs[i] + 1
    m = re.match(r'(?:if|while|for|switch)\s*\(', code[i:limit])
    if m and i + m.end() - 1 in pairs:
        j = skip_statement(code, pairs[i + m.end() - 1] + 1, limit, pairs)
        rest = re.match(r'\s*else\b', code[j:limit])
        return skip_statement(code, j + rest.end(), limit, pairs) if rest else j
    m = re.match(r'(?:do|else|try)\b', code[i:limit])
    if m:
        return skip_statement(code, i + m.end(), limit, pairs)
    end = statement_end(code, i, limit)
    if end < limit and code[end] == '{' and end in pairs:   # e.g. a lambda or initializer
        return skip_statement(code, pairs[end] + 1, limit, pairs)
    return max(end, i + 1)


def block_header(code, body_open, block, closers):
    """The control head in front of a block: `for (...)`, `if (...)`, `else`, `do`, or other text."""
    i = block - 1
    while i > body_open and code[i].isspace():
        i -= 1
    if code[i] == ')' and i in closers:
        m = re.search(r'\b(?:if|for|while|switch|catch)\s*$', code[body_open:closers[i]])
        if m:
            return code[body_open + m.start():block]
    cut = max(code.rfind(';', body_open, block), code.rfind('}', body_open, block),
              code.rfind('{', body_open, block))
    return code[max(cut, body_open) + 1:block]


def reachable_tail(code, pos, body_open, body_end, pairs, braces, closers):
    """Text reachable after position pos inside the function, and how that path ends."""
    parts = []
    ended = 'end'
    blocks = sorted((b for b in braces if body_open < b < pos <= pairs[b]), reverse=True)
    i = pos
    for block in blocks + [body_open]:
        close = pairs.get(block, body_end - 1)
        while i < close:
            j = i
            while j < close and code[j].isspace():
                j += 1
            if j >= close:
                break
            jump = JUMP.match(code[j:close])
            k = skip_statement(code, j, close, pairs)
            if re.match(r'else\b', code[j:k]) and not parts:
                i = k   # the other arm of the `if` whose arm held the deletion
                continue
            parts.append(code[j:k])
            if jump:
                return ' '.join(parts), 'return' if code[j:k].lstrip().startswith('return') else 'jump'
            i = k
        if block == body_open:
            break
        header = block_header(code, body_open, block, closers)
        if not CONTROL_HEAD.search(header) and not header.strip() == '':
            # A lambda, local class or initializer: its end is not a control-flow join.
            return ' '.join(parts), 'nested body'
        if LOOP.search(header):
            parts.append(header + code[block:close + 1])  # the next iteration
            ended = 'loop'
        i = close + 1
        rest = re.match(r'\s*else\b', code[i:body_end])
        if rest:
            i = skip_statement(code, i + rest.end(), body_end, pairs)
    return ' '.join(parts), ended


def names_declared(code, start, end):
    return {m[1] for m in DECLARED.finditer(code[start:end])} - KEYWORDS


def judge(kind, target, tail, local_names):
    """Return a reason string when the reachable remainder may touch the dead object."""
    tail = tail.replace('\\', ' ')    # macro line continuations
    if not tail.strip():
        return None
    if target in ('this', 'self'):
        # The storage release that completes an explicit destructor call is not a later access.
        tail = re.sub(r'(?:\bif\s*\([^;{}]*\)\s*)?(?:::\s*)?(?:\w+\s*::\s*)*(?:engineFree|free|operator\s+delete)'
                      r'\s*\(\s*' + target + r'\s*\)\s*;', ' ', tail) if kind == 'explicit destructor' else tail
        if kind == 'owner call':
            hit = re.search(r'\bm_\w+|\bthis\b', tail)
            return 'names %s after owner call' % hit[0] if hit else None
        trivial = TRIVIAL_TAIL.match(tail)
        if trivial:
            value = trivial[1]
            if (value is None or value in local_names
                    or re.fullmatch(r'[-\d.xXa-fA-FuUlL]+|true|false|nullptr|NULL|this|self|S_OK|D3D_OK',
                                    value)):
                return None
            return 'returns %s (not a local)' % value
        if target == 'self' and not re.search(
                r'\bself\b\s*(?:->|\.|\[|\)\s*->)|_cast\s*<[^>]*>\s*\(\s*self\s*\)|\bm_\w+|\bthis\b', tail):
            return None
        return 'non-trivial remainder'
    # A named object: report dereferences before it is reassigned.
    name = re.escape(target)
    reassigned = re.search(r'(?<![\w.>])' + name + r'\s*=(?!=)', tail)
    scope = tail[:reassigned.start()] if reassigned else tail
    hit = re.search(r'(?<![\w.>])' + name + r'\s*(?:->|\.\s*\w|\[)|\*\s*' + name + r'(?![\w\[])', scope)
    return 'dereferences %s after %s' % (target, kind) if hit else None


def post_delete(root):
    for path in sorted(root.rglob('*')):
        if path.suffix not in SUFFIXES:
            continue
        source = path.read_text(errors='replace')
        if not re.search(r'delete|free|release|Release|drop_ref|destroy|~\w+\s*\(|remove|erase|'
                         r'[uU]nregister|[dD]etach', source):
            continue
        code = masked_flow(source)
        pairs = brace_pairs(code)
        bodies = list(function_bodies(code, pairs))
        braces = [b for b in pairs if code[b] == '{']
        closers = {e: b for b, e in pairs.items() if code[b] == '('}
        seen = set()
        for name, first, paren, body_open, body_end in bodies:
            body = code[body_open:body_end]
            params = names_declared(code, paren, pairs[paren] + 1) | {'self'}
            for kind, pattern in DELETIONS:
                for m in pattern.finditer(body):
                    at = body_open + m.start()
                    # Report a site once, in its innermost function body.
                    if any(body_open < b < at < e for _, _, _, b, e in bodies if (b, e) != (body_open, body_end)):
                        continue
                    target = m.group(1) if m.lastindex else 'this'
                    if target in KEYWORDS - {'this'}:
                        continue
                    if kind == 'delete' and re.search(r'\boperator\s*$', code[max(0, at - 20):at]):
                        continue
                    if kind in ('release', 'deleting call') and target == 'this':
                        kind = 'self helper'
                    if kind == 'self deleting call':
                        kind, target = 'self helper', 'this'
                    if (at, target) in seen:
                        continue
                    seen.add((at, target))
                    end = statement_end(code, at, body_end)
                    if end < body_end and code[end] == '{' and end in pairs:
                        # Deletion inside a condition, e.g. `if (!x->release()) {`.
                        rest, ended = reachable_tail(code, pairs[end] + 1, body_open, body_end, pairs,
                                                      braces, closers)
                        tail = code[end:pairs[end] + 1] + ' ' + rest
                    else:
                        tail, ended = reachable_tail(code, end, body_open, body_end, pairs, braces, closers)
                    reason = judge(kind, target, tail, names_declared(code, body_open, at) | params)
                    if reason:
                        line = source.count('\n', 0, at) + 1
                        yield dict(file=path.as_posix(), line=line, function=name, kind=kind,
                                   target=target, reason=reason, path_end=ended,
                                   statement=' '.join(source[at:end].split())[:120],
                                   remainder=' '.join(tail.split())[:240])


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--root', type=Path, default=Path('Code'))
    parser.add_argument('--json', type=Path)
    parser.add_argument('--post-delete', action='store_true',
                        help='report deletions whose reachable remainder still names the object')
    args = parser.parse_args()
    rows = list(post_delete(args.root) if args.post_delete else scan(args.root))
    if args.json:
        args.json.write_text(json.dumps(rows, indent=2) + '\n')
    for row in rows:
        if args.post_delete:
            print(f"{row['file']}:{row['line']}\t{row['function']}\t{row['kind']}\t{row['target']}\t"
                  f"{row['reason']}\t{row['statement']}\t=> {row['remainder']}")
        else:
            print(f"{row['file']}:{row['line']}\t{row['name']}\t{','.join(row['reasons'])}")


if __name__ == '__main__':
    main()
