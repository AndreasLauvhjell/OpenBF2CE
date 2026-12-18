"""Exact, per-entry renderer classifications bound to the original PE SHA256.

The table contains no source identities. A classification describes compiler or
library machinery, never a recovered signature or an instruction comparison.
"""
import csv
import hashlib
from pathlib import Path
import re

IMAGE_SHA256 = "eba84194e6871109024a747831b7c4d8007787dd4c5257a1ba4bf88b83ea485c"
TABLE = Path(__file__).with_name("reviewed.csv")
FIELDS = ("address", "size", "kind", "family", "body_sha256", "ranges")


def read_table(path=TABLE):
    result = {}
    with path.open(newline="") as stream:
        reader = csv.DictReader(stream)
        if tuple(reader.fieldnames or ()) != FIELDS:
            raise ValueError("invalid renderer classification columns")
        for r in reader:
            a = int(r["address"], 16)
            if (a in result or r["kind"] not in ("library", "generated") or not r["family"] or
                    not re.fullmatch(r"[0-9a-f]{64}", r["body_sha256"])):
                raise ValueError("duplicate address or invalid renderer classification")
            ranges = [tuple(int(v, 16) for v in item.split(":")) for item in r["ranges"].split(";")]
            if (not ranges or ranges[0][0] != a or any(n <= 0 for _, n in ranges) or
                    any(b + n > c for (b, n), (c, _) in zip(ranges, ranges[1:])) or
                    sum(n for _, n in ranges) != int(r["size"])):
                raise ValueError("invalid renderer body ranges: " + r["address"])
            result[a] = dict(r, ranges=ranges)
    return result


def classifications(pe, functions, table=None):
    """Refuse stale sizes or bytes; another image supplies no classifications."""
    if hashlib.sha256(pe.data).hexdigest() != IMAGE_SHA256:
        return {}
    result = {}
    for a, r in (read_table() if table is None else table).items():
        if a not in functions:
            continue
        if int(functions[a]["size"]) != int(r["size"]):
            raise ValueError("renderer classification size mismatch: " + r["address"])
        body = bytearray()
        for start, size in r["ranges"]:
            off = pe.off(start)
            if off is None or not pe.in_sec(start, ".text") or not pe.in_sec(start + size - 1, ".text"):
                raise ValueError("renderer classification outside .text: " + r["address"])
            body.extend(pe.data[off:off + size])
        if hashlib.sha256(body).hexdigest() != r["body_sha256"]:
            raise ValueError("renderer classification byte mismatch: " + r["address"])
        result[a] = dict(classification="stl" if r["kind"] == "library" else "compiler",
                         confidence="high", our_definition="", evidence=[
                             "per-entry %s shape; %s bytes; body sha256:%s; image sha256:%s" %
                             (r["family"], r["size"], r["body_sha256"], IMAGE_SHA256)])
    return result
