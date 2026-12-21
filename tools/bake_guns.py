"""Measure weapon geometry from an extracted BLACK Xbox disc for Gameplay+."""

import argparse
import json
import math
from pathlib import Path
import struct


ASSETS = Path(__file__).resolve().parents[1] / "assets"


class Models:
    """Read the model dictionaries and indexed triangle strips used by BLACK's model loader."""

    def __init__(self, path):
        self.path = path
        self.data = path.read_bytes()

    def read(self, offset, layout="I"):
        """Read a little-endian scalar or vector within the file."""
        if offset < 0 or offset + struct.calcsize("<" + layout) > len(self.data):
            raise ValueError(f"{self.path} + {offset:#x}: invalid field")
        values = struct.unpack_from("<" + layout, self.data, offset)
        return values[0] if len(values) == 1 else values

    def entries(self, first, count, stride):
        """Reject truncated tables before walking them."""
        end = first + count * stride
        if first < 0 or end > len(self.data):
            raise ValueError(f"{self.path} + {first:#x}: invalid table")
        return range(first, end, stride)

    def models(self, first_person):
        """The FP header selects the gun itself. Separate attachments have their own keys."""
        base = self.read(32 if first_person else 4)
        for entry in self.entries(base + self.read(base + 12), self.read(base + 8), 16):
            if not first_person or self.read(entry, "Q") == self.read(16, "Q"):
                yield base + self.read(entry + 8)

    def texture(self, model, part):
        """Resolve the part's one-based colour texture slot."""
        material = model + self.read(model + 56) + self.read(part, "h")
        slot = self.read(material + 4)
        if self.read(material, "B") not in (4, 7) or not 1 <= slot <= self.read(model + 80):
            raise ValueError(f"{self.path} + {part:#x}: unsupported weapon material")
        name = model + self.read(model + self.read(model + 76) + 4 * (slot - 1))
        return self.read(name, "32s").split(b"\0", 1)[0].decode("ascii").upper()

    def vertices(self, batch, stride):
        """Check the indexed positions against each draw's authored bounds."""
        if self.read(batch + 20) != stride:
            raise ValueError(f"{self.path} + {batch:#x}: unexpected vertex stride")
        start = batch + self.read(batch + 4)
        for draw in self.entries(batch + self.read(batch + 12), self.read(batch + 16), 48):
            count = self.read(draw + 36, "H")
            if count < 3 or self.read(draw + 32) != 6:
                raise ValueError(f"{self.path} + {draw:#x}: expected a triangle strip")
            indices = self.read(draw + self.read(draw + 40), f"{count}H")
            points = [self.read(start + j * stride, "3f") for j in set(indices)]
            for axis, low, high in zip(zip(*points), self.read(draw + 16, "3f"), self.read(draw, "3f")):
                if not all(map(math.isfinite, axis)) or not math.isclose(min(axis), low, abs_tol=1e-4) or not math.isclose(max(axis), high, abs_tol=1e-4):
                    raise ValueError(f"{self.path} + {draw:#x}: inconsistent vertex bounds")
            yield from points

    def measure(self, first_person, weapons):
        """Use the FP database ID even when the gun shares another weapon's texture."""
        for model in self.models(first_person):
            points = []
            names = set()
            parts = self.entries(model + self.read(model + 32), self.read(model + 36), 6)
            for j, part in enumerate(parts):
                name = self.texture(model, part)
                if first_person and name in ("BG1_ARM", "BG1_ARM_NEW"):
                    continue
                names.add(name)
                batch = model + self.read(model + 28) + 28 * j
                points.extend(self.vertices(batch, 36 if first_person else 24))
            if len(names) != 1:
                raise ValueError(f"{self.path} + {model:#x}: ambiguous weapon")
            weapon = self.path.stem.upper() if first_person else names.pop().removesuffix("_LOD")
            if weapon in weapons:
                yield weapon, dimensions(points)


def dimensions(points):
    """Measure bind-space extents and estimate the front centre from the forward rim."""
    size = [round(max(axis) - min(axis), 4) for axis in zip(*points)]
    front = max(z for x, y, z in points)
    # Widen the slice for coarse meshes with a single forward vertex.
    for depth in (0.002, 0.01):
        rim = {(x, y) for x, y, z in points if z >= front - depth}
        if len(rim) >= 3:
            centre = [(min(axis) + max(axis)) / 2 for axis in zip(*rim)]
            return {"size": size, "front": [round(v, 4) for v in (*centre, front)]}
    raise ValueError("Insufficient vertices at the front of the weapon")


def bake(root):
    """Require complete, consistent measurements across all available level copies."""
    weapons = json.loads((ASSETS / "projectiles.json").read_text(encoding="utf-8"))["weapons"]
    result = {name: {} for name in weapons}
    for view, pattern in (("first_person", "*/fpguns/*.db"), ("world", "*/stg_0001/guns.bin")):
        for path in sorted((root / "levels").glob(pattern)):
            if view == "first_person" and path.stem.upper() not in weapons:
                continue
            for name, values in Models(path).measure(view == "first_person", weapons):
                if result[name].setdefault(view, values) != values:
                    raise ValueError(f"{path}: inconsistent {view} geometry for {name}")
        missing = [name for name in weapons if view not in result[name]]
        if missing:
            raise ValueError(f"Missing {view} geometry for {', '.join(missing)}")
    return {"weapons": result}


def main():
    """Write only derived measurements or verify the checked-in catalog."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Extracted Xbox disc directory containing levels/")
    parser.add_argument("--check", action="store_true", help="Compare against assets/guns.json without writing")
    args = parser.parse_args()
    output = ASSETS / "guns.json"
    try:
        catalog = bake(args.disc)
        if args.check:
            if json.loads(output.read_text(encoding="utf-8")) != catalog:
                parser.error(f"{output} differs from the measured geometry")
        else:
            rows = [f"    {json.dumps(name)}: {json.dumps(views)}" for name, views in catalog["weapons"].items()]
            output.write_text('{\n  "weapons": {\n' + ",\n".join(rows) + "\n  }\n}\n", encoding="utf-8")
    except (ValueError, OSError) as error:
        parser.error(str(error))
    print(f"{len(catalog['weapons'])} weapons measured in both views")


if __name__ == "__main__":
    main()
