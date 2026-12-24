"""Pack the authored 4K material study for the first-person Glock draw.

Run with the directory containing the five PNGs in maps/, slide_mask.png,
finish_terms.png, inputs/uv.npy, layout.bin, smooth.bin and indices.bin.
The mod carries the new layout and corrections. The original mesh, animation
weights and textures stay on the disc.
"""
import argparse
import io
import struct
from pathlib import Path

import numpy as np
from PIL import Image


def blocks(image):
    """Return the mip chain down to 4x4 as BC3 blocks, 16 blocks per page."""
    chain = bytearray()
    while image.width >= 4:
        data = io.BytesIO()
        image.save(data, "DDS", pixel_format="DXT5")
        raw = data.getvalue()
        if raw[84:88] != b"DXT5" or len(raw) != 128 + image.width**2:
            raise ValueError("Unexpected BC3 layout")
        chain.extend(raw[128:])
        image = Image.merge("RGBA", [channel.reduce(2) for channel in image.split()])
    chain.extend(bytes(-len(chain) % 256))
    return memoryview(chain)


def read(path, mode):
    with Image.open(path) as image:
        if image.size != (4096, 4096):
            raise ValueError(path)
        return np.array(image.convert(mode))


def surface(root, output):
    """Encode only edits to the live strip. Positions and skinning come from BLACK."""
    # Recover each refined corner's barycentric coordinates. Each of the two
    # midpoint passes writes the three corner children followed by the centre.
    weights = np.eye(3, dtype=np.int32)[None] * 4
    for _ in range(2):
        half = (weights + np.roll(weights, -1, axis=1)) // 2
        children = [np.stack((weights[:, j], half[:, j], half[:, j-1]), 1) for j in range(3)]
        weights = np.concatenate(children + [half])
    raw = np.fromfile(root / "layout.bin", "<f4").reshape(-1, 3, 14)
    refined = np.fromfile(root / "smooth.bin", "<f4").reshape(-1, 10)
    triangles = np.fromfile(root / "indices.bin", "<u2")
    count = len(raw)
    if count != 2559:
        raise ValueError("Unexpected Glock topology")
    first = 3 * (count + 138)  # skip the coarse model and the cartridge preview
    faces = triangles[first:first + count*48].reshape(16, count, 3)
    corners, entries = np.unique(faces, return_index=True)
    part, parent, corner = np.unravel_index(entries, faces.shape)
    factors = weights[part,corner]
    base = np.einsum("ij,ijk->ik", factors / 4, raw[parent,:,:3])
    offset = np.rint((refined[corners,:3] - base) * 10000)
    if np.max(np.abs(offset)) > 32767:
        raise ValueError("Subdivision exceeds the displacement range")
    # Separate the seam vertices in the new layout. Every row is an
    # alternating strip so the original pipeline and animation still apply.
    grid = {}
    index = np.searchsorted(corners, faces)
    for i in range(16):
        for k, (_, b, c) in enumerate(weights[i]):
            grid[b,c] = index[i,:,k]
    strips = []
    for row in range(1,5):
        seq = []
        for side in range(row):
            seq.extend([grid[side,row-side], grid[side,row-1-side]])
        seq.append(grid[row,0])
        part = np.stack(seq,1)
        # Pad each row with degenerate triangles. First triangle starts
        # on an even index, including after a stitched strip boundary.
        strips.append(np.column_stack([part[:,0],part[:,0],part,part[:,-1]]))
    strip = np.concatenate(strips,1).astype("<u2").ravel()
    tri = np.lib.stride_tricks.sliding_window_view(strip,3).copy()
    tri[1::2,:2] = tri[1::2,1::-1]
    tri = tri[(tri[:,0]!=tri[:,1]) & (tri[:,1]!=tri[:,2]) & (tri[:,0]!=tri[:,2])]

    def oriented(a):
        return sorted(min((x,y,z),(y,z,x),(z,x,y)) for x,y,z in a)

    if oriented(tri) != oriented(index.reshape(-1,3)):
        raise ValueError("Rebuilt strip differs from the smooth preview")
    recipe = np.column_stack([parent, factors[:,0] + factors[:,1]*8, offset,
                              np.rint(refined[corners,8:10]*65535)]).astype("<u2")
    with output.open("wb") as stream:
        stream.write(struct.pack("<4sII", b"UV02", len(recipe), len(strip)))
        stream.write(recipe.tobytes())
        stream.write(strip.tobytes())


def bake(root, output):
    uv = np.load(root / "inputs/uv.npy", allow_pickle=False)
    if uv.shape != (2559, 3, 2) or not ((uv >= 0) & (uv <= 1)).all():
        raise ValueError("Glock UV layout")
    maps = root / "maps"
    color = read(maps / "base_color.png", "RGB")
    ao = read(maps / "ao.png", "L")
    normal = read(maps / "normal.png", "RGB")
    specular = read(maps / "specular.png", "L")
    roughness = read(maps / "roughness.png", "L")
    slide = read(root / "slide_mask.png", "L") >= 128
    terms = read(root / "finish_terms.png", "RGB")[slide].astype("f") / 255
    grain = terms[:, 0] - .65
    rub = .35 * np.minimum(1, terms[:, 1] + .2 * terms[:, 2])
    ink = np.clip((color[slide, 1].astype("f") - 81) / 84, 0, 1)

    # Share identical regions of both mip chains between all three finishes.
    pages = {}
    indices = bytearray()

    def store(pixels):
        # Filter four independent channels. Premultiplying the reflectivity
        # or the X slope as opacity would change both the colour and normal.
        packed = blocks(Image.fromarray(pixels))
        for offset in range(0, len(packed), 256):
            page = bytes(packed[offset:offset+256])
            indices.extend(struct.pack("<I", pages.setdefault(page, len(pages))))

    def finish(tint=None, edge=None, gloss=0., shine=0., engraving=None):
        base = color.copy()
        spec = specular.copy()
        rough = roughness.copy()
        if tint is not None:
            coat = (1 + .47 * grain[:, None]) * np.array(tint, "f")
            coat += (np.array(edge, "f") - coat) * (.79 * rub[:, None])
            coat += (np.array(engraving, "f") - coat) * ink[:, None]
            base[slide] = np.rint(255 * (1.055 * coat**(1/2.4) - .055)).clip(0,255)
            spec[slide] = np.rint(255 * (shine + (.11 - shine) * ink))
            raw = np.clip(gloss + grain * 1.1 - rub * .20, .15, .58)
            rough[slide] = np.rint(255 * (.48 + .40 * (raw + (.54 - raw) * ink - .48)))
        # BLACK's opaque weapon shader uses base alpha for the sphere mask.
        # Apply local occlusion to colour only and keep lighting dynamic.
        for i in range(3):
            base[:,:,i] = np.rint(base[:,:,i] * np.sqrt(ao.astype("f") / 255))
        store(np.dstack((base, spec)))
        # BC3 stores X independently of Y. Blue carries perceptual roughness.
        store(np.dstack((rough,normal[:,:,1],rough,normal[:,:,0])))

    finish()
    finish((.632,.664,.705),(.81,.824,.844),.29,.86,(.078,.083,.092))
    finish((.86,.446,.089),(.78,.71,.54),.24,.89,(.044,.021,.006))
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("wb") as stream:
        stream.write(struct.pack("<4sIII", b"GK01", len(uv), len(indices)//24, len(pages)))
        stream.write(indices)
        for block in pages:
            stream.write(block)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    bake(args.root, args.output)
    surface(args.root, args.output.with_suffix(".uv"))
