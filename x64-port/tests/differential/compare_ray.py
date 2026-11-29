"""Compare the two ray/triangle outputs with a tolerance: the reference is x87, the port is SSE.

The hit flag must match exactly. Floats are compared with an absolute tolerance, because the reference's extended
precision temporaries can change the last bits of u, v, t and the hit point.
"""

import sys
from pathlib import Path

TOLERANCE = 1e-4


def read_text(path):
    data = Path(path).read_bytes()
    return data.decode("utf-16" if data[:2] == b"\xff\xfe" else "utf-8-sig")


def rows(path):
    for index, line in enumerate(read_text(path).splitlines(), 1):
        parts = line.split()
        if not parts:
            continue
        yield index, int(parts[0]), [float(p) for p in parts[1:]]


def main(argv):
    reference = list(rows(argv[1]))
    port = list(rows(argv[2]))
    if len(reference) != len(port):
        print("row count differs: %d vs %d" % (len(reference), len(port)))
        return 1

    bad_flags = 0
    bad_values = 0
    worst = 0.0
    examples = []
    for (line, ref_hit, ref_values), (_, port_hit, port_values) in zip(reference, port):
        if ref_hit != port_hit:
            bad_flags += 1
            if len(examples) < 10:
                examples.append("line %d: hit %d vs %d" % (line, ref_hit, port_hit))
            continue
        # hit is only written on a hit; the reference leaves the caller's NiPoint3 untouched, so those bytes are\r\n        # indeterminate there and must not be compared.\r\n        count = len(ref_values) if ref_hit else 3\r\n        for index, (a, b) in enumerate(zip(ref_values[:count], port_values[:count])):
            error = abs(a - b)
            scale = max(1.0, abs(a))
            worst = max(worst, error / scale)
            if error / scale > TOLERANCE:
                bad_values += 1
                if len(examples) < 10:
                    examples.append("line %d: value %d %.9g vs %.9g" % (line, index, a, b))
                break

    print("rows %d, hit mismatches %d, value mismatches %d, worst relative error %.3g"
          % (len(reference), bad_flags, bad_values, worst))
    for example in examples:
        print("  " + example)
    return 0 if bad_flags == 0 and bad_values == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
