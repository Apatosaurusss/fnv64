"""Random and targeted ray/triangle cases: 15 floats then a cull flag per line."""

import random
import sys
from pathlib import Path

random.seed(20261129)


def fmt(values):
    return " ".join("%.9g" % v for v in values)


def cases():
    # Targeted: unit triangle, rays straight down, offset in x/y, both cull modes.
    tri = [0, 0, 0, 1, 0, 0, 0, 1, 0]
    for cull in (0, 1):
        for x, y in ((0.25, 0.25), (0.0, 0.0), (1.0, 0.0), (0.0, 1.0), (0.5, 0.5), (1.5, 0.5), (-0.1, 0.5)):
            for z in (1.0, 4.0, -1.0):
                yield [x, y, z, 0, 0, 1 if z < 0 else -1] + tri + [cull]

    # Targeted: degenerate and near-degenerate triangles.
    for eps in (0.0, 1e-7, 1e-5, 1e-3):
        yield [0.5, 0.5, 1, 0, 0, -1, 0, 0, 0, 1, 0, 0, 2, eps, 0, 0]

    # Random: mixed magnitudes, some rays parallel to the plane, some triangles tiny or large.
    for _ in range(3000):
        scale = 10 ** random.uniform(-3, 3)
        origin = [random.uniform(-scale, scale) for _ in range(3)]
        direction = [random.uniform(-1, 1) for _ in range(3)]
        if random.random() < 0.15:
            direction = [0.0, 0.0, 0.0]
        v = [[random.uniform(-scale, scale) for _ in range(3)] for _ in range(3)]
        if random.random() < 0.2:
            v[2] = [v[0][i] + (v[1][i] - v[0][i]) * random.choice([0.0, 1.0, 2.0]) for i in range(3)]
        yield origin + direction + v[0] + v[1] + v[2] + [random.randint(0, 1)]


def main(argv):
    out = Path(argv[1] if len(argv) > 1 else "corpus.txt")
    lines = [fmt(case) for case in cases()]
    out.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print("%d cases -> %s" % (len(lines), out))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
