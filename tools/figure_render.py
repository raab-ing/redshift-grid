"""Heightfield-based pseudo-3D figure rendering for procedural artwork.

Each figure is a relief heightfield z(x,y) accumulated from capsule/sphere
primitives. Normals come from the heightfield gradient, giving smooth merged
organic shading instead of segmented shapes. Used by generate_art2.py.
"""
import numpy as np


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / max(e1 - e0, 1e-9), 0.0, 1.0)
    return t * t * (3 - 2 * t)


class FigureBuilder:
    def __init__(self, width, height):
        self.W = width
        self.H = height
        self.z = np.zeros((height, width), dtype=np.float64)
        self.part_id = np.zeros((height, width), dtype=np.int32)
        self.nparts = 0
        ys, xs = np.mgrid[0:height, 0:width]
        self.xs = xs.astype(np.float64)
        self.ys = ys.astype(np.float64)

    def sphere(self, cx, cy, rx, ry, depth, part=None):
        """Add an ellipsoidal cap centered at cx,cy with radii rx,ry and z-height depth."""
        lx = (self.xs - cx) / rx
        ly = (self.ys - cy) / ry
        r2 = lx * lx + ly * ly
        inside = np.clip(1.0 - r2, 0.0, None)
        cap = depth * np.sqrt(inside)
        self._merge(cap, part)

    def capsule(self, x1, y1, x2, y2, radius, depth, part=None):
        """Add a tube (capsule) from x1,y1 to x2,y2 with given radius and z-height."""
        ax, ay = x2 - x1, y2 - y1
        len2 = ax * ax + ay * ay
        t = np.clip(((self.xs - x1) * ax + (self.ys - y1) * ay) / max(len2, 1e-9), 0.0, 1.0)
        px = x1 + t * ax
        py = y1 + t * ay
        d = np.sqrt((self.xs - px) ** 2 + (self.ys - py) ** 2) / radius
        inside = np.clip(1.0 - d * d, 0.0, None)
        cap = depth * np.sqrt(inside)
        self._merge(cap, part)

    def box(self, cx, cy, hw, hh, depth, part=None):
        lx = np.clip(1.0 - np.abs(self.xs - cx) / hw, 0.0, 1.0)
        ly = np.clip(1.0 - np.abs(self.ys - cy) / hh, 0.0, 1.0)
        cap = depth * np.sqrt(np.clip(lx * ly, 0, 1))
        self._merge(cap, part)

    def _merge(self, cap, part):
        new = cap > self.z
        if part is not None:
            self.part_id = np.where(new, part, self.part_id)
        self.z = np.maximum(self.z, cap)

    def normals(self, strength=1.0):
        dzdy, dzdx = np.gradient(self.z)
        nx = -dzdx * strength
        ny = -dzdy * strength
        nz = np.ones_like(self.z)
        norm = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-9
        return nx / norm, ny / norm, nz / norm

    def silhouette(self, thresh=0.5):
        return (self.z > thresh).astype(np.float64)
