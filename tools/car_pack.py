#!/usr/bin/env python3
"""car_pack: turns the urban pod (a textured .glb from a generator, one mesh, one base colour) into the game's car model,
assets/models/urban_pod.glb, with doors that open and a glass canopy.

    py -3.14 -P -E tools/car_pack.py "<Downloads>/3d assets/urban pod.glb" [--height 1.55] [--preview DIR]

The source is a two-seat pod: a grey body under a black canopy, both door openings left empty (a recessed silver frame
round each, the shut line outside it), no rear window, an inner headliner a few centimetres under the canopy. This tool:

- Scales it to --height (metres, the wheel discs on the ground), its front to +z, centred, standing on y = 0.
- Finds the canopy: the dark triangles above the waist that most directions from outside see first (its inside face, the
  headliner under it, is taken away where it lies under the glass, so the glass shows the cabin), and fills the open rear
  window with a glass panel continuing the canopy round it (a biharmonic surface from the ring round the hole).
- Builds each door from its side view: the opening and its frame band out to the shut line (the outermost closed edge of
  the depth map round the opening), set in by a 2 mm gap; its outer skin the body's surface continued over the opening
  (biharmonic from the ring outside the shut line), so it closes flush; its inside 11 cm in below the belt and 3.4 cm in
  round the glass, held clear of the body's frame band behind it; a black frame round flush glass above the belt (the
  line between the grey paint and the black canopy at the opening's front and rear edges). Each turns about a vertical
  hinge at its front edge, on the skin, behind the front wing.
- Paints the doors (assets/textures/urban_pod_door/): outside the body's paint (its colours at the shut line carried
  across), a flush handle, the black frame; inside a door card (plastic, a fabric insert, an armrest, a pull, a speaker).
- Writes the body's maps (assets/textures/urban_pod/): the source's colour, roughness and metalness by what each texel
  is (paint, chrome, lamp, black plastic), a flat normal.

The model file holds six meshes (each one indexed triangle primitive, models.h): body, glass (the canopy and the rear
window), door_left, door_left_glass, door_right, door_right_glass. The doors' nodes carry their hinge in "extras":
{"hinge": [x, y, z], "axis": [x, y, z], "open": degrees}, the door turning by open degrees about axis (right hand) through
hinge. Materials: urban_pod (body and glass), urban_pod_door (doors and their glass); the glass is shaded in the game.
"""
import argparse
import io
import json
import os
import struct

import numpy as np
import scipy.sparse as sp
import scipy.sparse.linalg as spla
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
from scipy.spatial import ConvexHull, Delaunay
from skimage import measure, morphology

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))

# ------------------------------------------------------------------------------------------------------------- glb ---
CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}


def glb_read(path):
    data = open(path, 'rb').read()
    _, _, length = struct.unpack_from('<III', data, 0)
    off, chunks = 12, []
    while off < length:
        clen, _ = struct.unpack_from('<II', data, off)
        chunks.append(data[off + 8: off + 8 + clen])
        off += 8 + clen
    js = json.loads(chunks[0])
    binc = chunks[1]

    def acc(i):
        a = js['accessors'][i]
        bv = js['bufferViews'][a['bufferView']]
        o = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        n = NC[a['type']]
        dt = np.dtype(CT[a['componentType']])
        stride = bv.get('byteStride', 0)
        if stride and stride != n * dt.itemsize:
            raw = np.frombuffer(binc, np.uint8, count=stride * a['count'], offset=o).reshape(a['count'], stride)
            return np.frombuffer(raw[:, :n * dt.itemsize].tobytes(), dt).reshape(a['count'], n).copy()
        return np.frombuffer(binc, dt, count=a['count'] * n, offset=o).reshape(a['count'], n).copy()

    pr = js['meshes'][0]['primitives'][0]
    img = js['images'][js['textures'][js['materials'][pr['material']]['pbrMetallicRoughness']['baseColorTexture']['index']]['source']]
    bv = js['bufferViews'][img['bufferView']]
    tex = Image.open(io.BytesIO(binc[bv.get('byteOffset', 0): bv.get('byteOffset', 0) + bv['byteLength']])).convert('RGB')
    return (acc(pr['attributes']['POSITION']).astype(np.float64), acc(pr['attributes']['NORMAL']).astype(np.float64),
            acc(pr['attributes']['TEXCOORD_0']).astype(np.float64), acc(pr['indices']).reshape(-1, 3).astype(np.int64), tex)


def glb_write(path, meshes):
    """meshes: dicts of name, pos, nrm, uv, idx (flat), material, extras (optional)"""
    blob = io.BytesIO()
    views, accs, gm, nodes, mats, mi = [], [], [], [], [], {}

    def add(arr, target, typ, ctype, minmax=False):
        arr = np.ascontiguousarray(arr)
        while blob.tell() % 4:
            blob.write(b'\0')
        views.append({'buffer': 0, 'byteOffset': blob.tell(), 'byteLength': arr.nbytes, 'target': target})
        blob.write(arr.tobytes())
        a = {'bufferView': len(views) - 1, 'componentType': ctype, 'count': int(arr.shape[0]), 'type': typ}
        if minmax:
            a['min'] = [float(x) for x in arr.min(0)]
            a['max'] = [float(x) for x in arr.max(0)]
        accs.append(a)
        return len(accs) - 1

    for m in meshes:
        if m['material'] not in mi:
            mi[m['material']] = len(mats)
            mats.append({'name': m['material'], 'doubleSided': True})
        big = len(m['pos']) > 65535
        prim = {'attributes': {'POSITION': add(m['pos'].astype(np.float32), 34962, 'VEC3', 5126, True),
                               'NORMAL': add(m['nrm'].astype(np.float32), 34962, 'VEC3', 5126),
                               'TEXCOORD_0': add(m['uv'].astype(np.float32), 34962, 'VEC2', 5126)},
                'indices': add(m['idx'].astype(np.uint32 if big else np.uint16).ravel(), 34963, 'SCALAR', 5125 if big else 5123),
                'material': mi[m['material']]}
        gm.append({'name': m['name'], 'primitives': [prim]})
        node = {'mesh': len(gm) - 1, 'name': m['name']}
        if m.get('extras'):
            node['extras'] = m['extras']
        nodes.append(node)
    while blob.tell() % 4:
        blob.write(b'\0')
    js = {'asset': {'version': '2.0', 'generator': 'NeonCity tools/car_pack.py'}, 'scene': 0,
          'scenes': [{'nodes': list(range(len(nodes)))}], 'nodes': nodes, 'meshes': gm, 'materials': mats,
          'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': blob.tell()}]}
    jb = json.dumps(js, separators=(',', ':')).encode()
    jb += b' ' * ((4 - len(jb) % 4) % 4)
    bb = blob.getvalue()
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(jb) + 8 + len(bb)))
        f.write(struct.pack('<II', len(jb), 0x4E4F534A))
        f.write(jb)
        f.write(struct.pack('<II', len(bb), 0x004E4942))
        f.write(bb)


# --------------------------------------------------------------------------------------------------------- raster ---
def raster(P, idx, res, lo=None, hi=None):
    """Orthographic z-buffer of points P (n,3) seen down -P[:,2] (nearest = largest P[:,2]): image axes P[:,0], P[:,1],
    pixels res across. Returns depth (H,W; -inf empty), triangle (H,W; -1 empty), barycentrics (H,W,3), lo."""
    if lo is None:
        lo = (P[:, 0].min() - 2 * res, P[:, 1].min() - 2 * res)
        hi = (P[:, 0].max() + 2 * res, P[:, 1].max() + 2 * res)
    W = int(np.ceil((hi[0] - lo[0]) / res)); H = int(np.ceil((hi[1] - lo[1]) / res))
    depth = np.full((H, W), -np.inf); tid = np.full((H, W), -1, np.int64); bary = np.zeros((H, W, 3))
    for t, (i, j, k) in enumerate(idx):
        A, B, C = P[i], P[j], P[k]
        x0 = int(max(0, np.floor((min(A[0], B[0], C[0]) - lo[0]) / res)))
        x1 = int(min(W - 1, np.ceil((max(A[0], B[0], C[0]) - lo[0]) / res)))
        y0 = int(max(0, np.floor((min(A[1], B[1], C[1]) - lo[1]) / res)))
        y1 = int(min(H - 1, np.ceil((max(A[1], B[1], C[1]) - lo[1]) / res)))
        if x1 < x0 or y1 < y0:
            continue
        den = (B[1] - C[1]) * (A[0] - C[0]) + (C[0] - B[0]) * (A[1] - C[1])
        if abs(den) < 1e-14:
            continue
        X, Y = np.meshgrid(lo[0] + (np.arange(x0, x1 + 1) + 0.5) * res, lo[1] + (np.arange(y0, y1 + 1) + 0.5) * res)
        w0 = ((B[1] - C[1]) * (X - C[0]) + (C[0] - B[0]) * (Y - C[1])) / den
        w1 = ((C[1] - A[1]) * (X - C[0]) + (A[0] - C[0]) * (Y - C[1])) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= -1e-9) & (w1 >= -1e-9) & (w2 >= -1e-9)
        if not inside.any():
            continue
        d = w0 * A[2] + w1 * B[2] + w2 * C[2]
        sub = depth[y0:y1 + 1, x0:x1 + 1]
        better = inside & (d > sub)
        sub[better] = d[better]
        tid[y0:y1 + 1, x0:x1 + 1][better] = t
        bary[y0:y1 + 1, x0:x1 + 1][better] = np.stack([w0, w1, w2], -1)[better]
    return depth, tid, bary, lo


def tex_sample(ta, uv):
    H, W = ta.shape[:2]
    x = np.clip((uv[..., 0] % 1.0) * W, 0, W - 1).astype(int)
    y = np.clip((uv[..., 1] % 1.0) * H, 0, H - 1).astype(int)
    return ta[y, x]


def raster_colour(ta, uv, idx, tid, bary):
    t = np.where(tid >= 0, tid, 0)
    tri = idx[t]
    puv = bary[..., 0:1] * uv[tri[..., 0]] + bary[..., 1:2] * uv[tri[..., 1]] + bary[..., 2:3] * uv[tri[..., 2]]
    return tex_sample(ta, puv).astype(np.float64)


def ray_hits(pos, idx, o, d, tmax):
    """first hit t (inf: none) and triangle of rays o + t d against every triangle (Moller-Trumbore, brute force)"""
    A = pos[idx[:, 0]]; e1 = pos[idx[:, 1]] - A; e2 = pos[idx[:, 2]] - A
    best_t = np.full(len(o), np.inf); best = np.full(len(o), -1)
    for r in range(len(o)):
        p = np.cross(d[r], e2)
        det = (e1 * p).sum(1)
        ok = np.abs(det) > 1e-14
        inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
        s = o[r] - A
        u = (s * p).sum(1) * inv
        q = np.cross(s, e1)
        v = (q * d[r]).sum(1) * inv
        t = (e2 * q).sum(1) * inv
        hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-6) & (t < tmax)
        if hit.any():
            k = np.argmin(np.where(hit, t, np.inf))
            best_t[r], best[r] = t[k], k
    return best_t, best


# ------------------------------------------------------------------------------------------------------- surfaces ---
def biharmonic_fill(val, known, unknown):
    """the unknown cells of a grid filled by the least-squares biharmonic surface through the known ones"""
    H, W = val.shape
    dom = known | unknown
    ids = -np.ones((H, W), np.int64)
    nu = int(unknown.sum())
    ids[unknown] = np.arange(nu)
    c = np.zeros_like(dom)
    c[1:-1, 1:-1] = dom[1:-1, 1:-1] & dom[:-2, 1:-1] & dom[2:, 1:-1] & dom[1:-1, :-2] & dom[1:-1, 2:]
    rows = np.argwhere(c)
    nr = len(rows)
    ri, rj, rv, rhs = [], [], [], np.zeros(nr)
    for di, dj, w in ((0, 0, -4.0), (-1, 0, 1.0), (1, 0, 1.0), (0, -1, 1.0), (0, 1, 1.0)):
        ii, jj = rows[:, 0] + di, rows[:, 1] + dj
        isu = unknown[ii, jj]
        ri.append(np.arange(nr)[isu]); rj.append(ids[ii, jj][isu]); rv.append(np.full(isu.sum(), w))
        rhs[~isu] -= w * val[ii[~isu], jj[~isu]]
    A = sp.csr_matrix((np.concatenate(rv), (np.concatenate(ri), np.concatenate(rj))), shape=(nr, nu))
    x = spla.spsolve((A.T @ A + sp.identity(nu) * 1e-9).tocsc(), A.T @ rhs)
    out = val.copy()
    out[unknown] = x
    return out


class Field:
    """a smooth height field over a side's image plane: a coarse grid (cells h pixels) sampled bilinearly"""

    def __init__(self, G, h, res, lo):
        self.G, self.h, self.res, self.lo = G, h, res, lo

    def __call__(self, a, b):
        fa = (np.asarray(a) - self.lo[0]) / self.res / self.h - 0.5
        fb = (np.asarray(b) - self.lo[1]) / self.res / self.h - 0.5
        return ndi.map_coordinates(self.G, [fb, fa], order=3, mode='nearest')

    def grad(self, a, b, e=None):
        e = e or self.res * self.h * 0.5
        return ((self(a + e, b) - self(a - e, b)) / (2 * e), (self(a, b + e) - self(a, b - e)) / (2 * e))


def continue_surface(D, m, R, sd, res, lo, h=4, ring=(2, 40)):
    """the surface round region R continued over it: biharmonic over a grid of h pixels from the ring outside"""
    H, W = D.shape
    Hc, Wc = H // h, W // h

    def blocks(a):
        return a[:Hc * h, :Wc * h].reshape(Hc, h, Wc, h)
    Dc, mc, sdc = blocks(np.where(m, D, 0.0)), blocks(m), blocks(sd)
    rg = mc & (sdc > ring[0] * res) & (sdc < ring[1] * res)
    cnt = rg.sum((1, 3))
    val = np.where(rg, Dc, 0).sum((1, 3)) / np.maximum(cnt, 1)
    known = cnt >= h * h // 2
    cen = sd[h // 2:Hc * h:h, h // 2:Wc * h:h]
    unknown = (cen < 3 * res) & ~known
    known &= ndi.binary_dilation(unknown, iterations=12)
    G = biharmonic_fill(val, known, unknown)
    # beyond the domain: the nearest value (the bicubic sample reaches a cell or two outside)
    dom = known | unknown
    _, (ii, jj) = ndi.distance_transform_edt(~dom, return_indices=True)
    return Field(G[ii, jj], h, res, lo)


def harmonic_colour(col, known, unknown, h=4):
    """colours carried from the known pixels across the unknown (Laplace, coarse)"""
    H, W = known.shape
    Hc, Wc = H // h, W // h

    def blocks(a):
        return a[:Hc * h, :Wc * h].reshape((Hc, h, Wc, h) + a.shape[2:])
    kc = blocks(known)
    cnt = kc.sum((1, 3))
    kn = cnt > 0
    un = blocks(unknown).any((1, 3)) & ~kn
    kn &= ndi.binary_dilation(un, iterations=6)
    out = np.zeros((Hc, Wc, 3))
    dom = kn | un
    ids = -np.ones((Hc, Wc), np.int64)
    nu = int(un.sum())
    ids[un] = np.arange(nu)
    cells = np.argwhere(un)
    for ch in range(3):
        v = np.where(kc, blocks(col[..., ch]), 0).sum((1, 3)) / np.maximum(cnt, 1)
        ri, rj, rv, rhs = [], [], [], np.zeros(nu)
        ri.append(np.arange(nu)); rj.append(np.arange(nu)); diag = np.zeros(nu)
        for di, dj in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            ii = np.clip(cells[:, 0] + di, 0, Hc - 1); jj = np.clip(cells[:, 1] + dj, 0, Wc - 1)
            ind = dom[ii, jj]
            diag += ind
            isu = un[ii, jj] & ind
            ri.append(np.arange(nu)[isu]); rj.append(ids[ii, jj][isu]); rv.append(np.full(isu.sum(), -1.0))
            isk = kn[ii, jj] & ind & ~un[ii, jj]
            rhs[isk] += v[ii[isk], jj[isk]]
        rv.insert(0, np.maximum(diag, 1))
        A = sp.csr_matrix((np.concatenate(rv), (np.concatenate(ri), np.concatenate(rj))), shape=(nu, nu))
        x = spla.spsolve(A.tocsc(), rhs)
        o = v.copy()
        o[un] = x
        out[..., ch] = o
    big = np.repeat(np.repeat(out, h, 0), h, 1)
    full = np.zeros((H, W, 3))
    full[:Hc * h, :Wc * h] = big
    return ndi.gaussian_filter(full, (h, h, 0))


def edge_flood(D, m, box, res, lo, t=0.0010):
    """the region the outermost closed edge (a jump in the depth's second difference) round a box's middle encloses"""
    step = np.zeros_like(m)
    Dz = np.where(m, D, -1.0)
    for dy, dx in ((0, 1), (1, 0), (1, 1), (1, -1)):
        a = np.roll(np.roll(Dz, dy, 0), dx, 1); b = np.roll(np.roll(Dz, -dy, 0), -dx, 1)
        step |= np.abs(a - 2 * Dz + b) > t
    step[~m] = True
    bx = np.zeros_like(m)
    r0, c0 = int((box[1] - lo[1]) / res), int((box[0] - lo[0]) / res)
    r1, c1 = int((box[3] - lo[1]) / res), int((box[2] - lo[0]) / res)
    bx[r0:r1, c0:c1] = True
    border = bx & ~ndi.binary_erosion(bx)
    flood = (~step | ~m) & bx
    lab, _ = ndi.label(flood)
    ids = np.unique(lab[border & flood]); ids = ids[ids > 0]
    return largest(ndi.binary_fill_holes(bx & ~np.isin(lab, ids)))


def largest(R):
    lab, n = ndi.label(R)
    if n == 0:
        return R
    return lab == (1 + int(np.argmax(ndi.sum(R, lab, range(1, n + 1)))))


def smooth_region(R, r):
    k = morphology.disk(r)
    R = ndi.binary_closing(ndi.binary_opening(R, k), k)
    return largest(ndi.binary_fill_holes(R))


def signed_distance(R, res):
    return (ndi.distance_transform_edt(~R) - ndi.distance_transform_edt(R)) * res


def contour_loop(F, level, res, lo, spacing):
    """the longest contour of image F at level, as (a, b) points every `spacing`, counter-clockwise"""
    cs = measure.find_contours(F, level)
    c = max(cs, key=len)
    p = np.stack([lo[0] + (c[:, 1] + 0.5) * res, lo[1] + (c[:, 0] + 0.5) * res], 1)
    if np.linalg.norm(p[0] - p[-1]) < 1e-9:
        p = p[:-1]
    seg = np.linalg.norm(np.roll(p, -1, 0) - p, axis=1)
    s = np.concatenate([[0], np.cumsum(seg)])
    n = max(8, int(round(s[-1] / spacing)))
    q = np.linspace(0, s[-1], n, endpoint=False)
    pc = np.concatenate([p, p[:1]])
    out = np.stack([np.interp(q, s, pc[:, 0]), np.interp(q, s, pc[:, 1])], 1)
    area = 0.5 * np.sum(out[:, 0] * np.roll(out[:, 1], -1) - np.roll(out[:, 0], -1) * out[:, 1])
    return out if area > 0 else out[::-1]


def img_sample(F, res, lo, a, b, order=1):
    return ndi.map_coordinates(F, [(np.asarray(b) - lo[1]) / res - 0.5, (np.asarray(a) - lo[0]) / res - 0.5], order=order, mode='nearest')


def triangulate(loops, lines, inside, spacing, keep):
    """Delaunay over the loops' and lines' points and a grid inside (spacing), kept clear of them; triangles whose
    centroid `inside` (a function of (a, b) arrays) says are in. Returns points (n,2), triangles (m,3) and each
    triangle's label inside() returned."""
    pts = [l for l in loops] + [l for l in lines]
    edge_pts = np.concatenate(pts)
    lo, hi = edge_pts.min(0), edge_pts.max(0)
    ga, gb = np.meshgrid(np.arange(lo[0], hi[0], spacing), np.arange(lo[1], hi[1], spacing))
    g = np.stack([ga.ravel(), gb.ravel()], 1)
    g = g[inside(g[:, 0], g[:, 1]) > 0]
    from scipy.spatial import cKDTree
    d, _ = cKDTree(edge_pts).query(g)
    g = g[d > keep]
    P = np.concatenate([edge_pts, g])
    tri = Delaunay(P).simplices
    c = P[tri].mean(1)
    lab = inside(c[:, 0], c[:, 1])
    k = lab > 0
    return P, tri[k], lab[k]


# --------------------------------------------------------------------------------------------------------- canopy ---
def classify(tex):
    """per texel: 0 dark, 1 paint grey, 2 chrome, 3 lamp red, 4 other"""
    a = np.asarray(tex).astype(np.float64)
    lum = a @ np.array([0.2126, 0.7152, 0.0722])
    mx, mn = a.max(-1), a.min(-1)
    sat = (mx - mn) / np.maximum(mx, 1)
    cls = np.full(lum.shape, 4, np.uint8)
    cls[lum < 45] = 0
    cls[(lum >= 45) & (lum < 150) & (sat < 0.15)] = 1
    cls[(lum >= 150) & (sat < 0.2)] = 2
    cls[(a[..., 0] > 2.0 * a[..., 1]) & (a[..., 0] > 60)] = 3
    return cls


def find_canopy(pos, nrm, uv, idx, ta, log):
    bc = np.array([[1, 0, 0], [0, 1, 0], [0, 0, 1], [1 / 3, 1 / 3, 1 / 3], [.6, .2, .2], [.2, .6, .2], [.2, .2, .6]])
    tuv = uv[idx]
    lum = np.mean([tex_sample(ta, (tuv * b[None, :, None]).sum(1)).astype(float) @ np.array([0.2126, 0.7152, 0.0722]) for b in bc], 0)
    cen = pos[idx].mean(1)
    H = pos[:, 1].max() - pos[:, 1].min()
    # how many of 160 directions from outside see each triangle first
    rng = np.random.default_rng(1)
    vis = np.zeros(len(idx), np.int32)
    res = H / 140.0
    for k in range(160):
        while True:
            d = rng.normal(size=3); d /= np.linalg.norm(d)
            if d[1] > -0.25:
                break
        up = np.array([0, 1, 0]) if abs(d[1]) < 0.9 else np.array([1, 0, 0])
        a = np.cross(up, d); a /= np.linalg.norm(a)
        b = np.cross(d, a)
        _, tid, _, _ = raster(np.stack([pos @ a, pos @ b, pos @ d], 1), idx, res)
        vis += np.bincount(tid[tid >= 0], minlength=len(idx)) > 0
    n = nrm[idx].mean(1)
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    waist = pos[:, 1].min() + 0.33 * H
    canopy = (lum < 22) & (cen[:, 1] > waist) & (vis >= 30) & (n[:, 1] > -0.3)
    seed = canopy.sum()
    # grown over the welded mesh into the dark triangles at its edges that carry its surface on (their faces agree
    # with the canopy triangle they touch): the slivers and patches the visibility test left behind
    _, wid = np.unique(np.round(pos / (1e-5 * H)).astype(np.int64), axis=0, return_inverse=True)
    wid = wid.ravel()[idx]
    fn = np.cross(pos[idx[:, 1]] - pos[idx[:, 0]], pos[idx[:, 2]] - pos[idx[:, 0]])
    fn /= np.linalg.norm(fn, axis=1, keepdims=True) + 1e-12
    fn *= np.where((fn * n).sum(1) < 0, -1.0, 1.0)[:, None]
    e = np.concatenate([np.sort(wid[:, [a, b]], 1) for a, b in ((0, 1), (1, 2), (2, 0))])
    et = np.tile(np.arange(len(idx)), 3)
    o = np.lexsort((e[:, 1], e[:, 0]))
    e, et = e[o], et[o]
    same = np.all(e[1:] == e[:-1], 1)
    pa, pb = et[:-1][same], et[1:][same]
    cand = (lum < 40) & (cen[:, 1] > waist) & (vis >= 2) & (n[:, 1] > -0.3)
    agree = (fn[pa] * fn[pb]).sum(1) > 0.8
    for _ in range(12):
        grow = np.zeros(len(idx), bool)
        for a, b in ((pa, pb), (pb, pa)):
            k = canopy[a] & ~canopy[b] & cand[b] & agree
            grow[b[k]] = True
        if not grow.any():
            break
        canopy |= grow
    # the slivers along the roof rails: the darkest, a few rings more, folding further
    loose = (fn[pa] * fn[pb]).sum(1) > 0.3
    for _ in range(3):
        grow = np.zeros(len(idx), bool)
        for a, b in ((pa, pb), (pb, pa)):
            k = canopy[a] & ~canopy[b] & cand[b] & (lum[b] < 22) & loose
            grow[b[k]] = True
        canopy |= grow
    # the dark trim strips and loose quads lying just under the canopy (within 2.5% of the height, nearly parallel)
    from scipy.spatial import cKDTree
    ci = np.where(canopy)[0]
    kt = cKDTree(cen[ci])
    near_d, near_k = kt.query(cen, k=1)
    under = ~canopy & (lum < 30) & (cen[:, 1] > waist + 0.1 * H) & (near_d < 0.025 * H) & \
        (np.abs((fn * fn[ci[near_k]]).sum(1)) > 0.5)
    canopy |= under
    # dark triangles held in the canopy (two of their edges on it), whatever way they face: its holes and teeth
    for _ in range(4):
        nb = np.bincount(np.concatenate([pb[canopy[pa]], pa[canopy[pb]]]), minlength=len(idx))
        fill = ~canopy & (nb >= 2) & (lum < 40) & (cen[:, 1] > waist)
        if not fill.any():
            break
        canopy |= fill
    # and the scraps the canopy's triangles cut off: small pieces of the rest, all dark, above the waist
    import scipy.sparse as sp
    keep = ~canopy[pa] & ~canopy[pb]
    g = sp.coo_matrix((np.ones(keep.sum()), (pa[keep], pb[keep])), shape=(len(idx), len(idx)))
    nc, lab = sp.csgraph.connected_components(g, directed=False)
    lab = np.where(canopy, -1, lab)
    sz = np.bincount(lab[lab >= 0], minlength=nc)
    hi = np.bincount(lab[lab >= 0], weights=((lum < 40) & (cen[:, 1] > waist))[lab >= 0], minlength=nc)
    scrap = (lab >= 0) & (sz[np.maximum(lab, 0)] <= 12) & (hi[np.maximum(lab, 0)] == sz[np.maximum(lab, 0)])
    canopy |= scrap
    log(f'canopy: {canopy.sum()} triangles of {len(idx)} ({canopy.sum() - seed} grown at its edges)')
    return canopy, lum, vis


def find_headliner(pos, nrm, idx, canopy, lum, reach, waist):
    """the inner layer under the canopy: the dark triangles above the waist from which a ray either way along their
    normal meets the canopy first, within reach, nearly parallel to them"""
    fn = np.cross(pos[idx[:, 1]] - pos[idx[:, 0]], pos[idx[:, 2]] - pos[idx[:, 0]])
    fn /= np.linalg.norm(fn, axis=1, keepdims=True) + 1e-12
    cen = pos[idx].mean(1)
    cand = np.where(~canopy & (lum < 60) & (cen[:, 1] > waist))[0]
    head = np.zeros(len(idx), bool)
    votes = np.zeros(len(idx), np.int32)
    for w in ((1 / 3, 1 / 3, 1 / 3), (0.7, 0.15, 0.15), (0.15, 0.7, 0.15), (0.15, 0.15, 0.7)):
        o = (pos[idx[cand]] * np.array(w)[None, :, None]).sum(1)
        for sg in (1.0, -1.0):
            d = fn[cand] * sg
            t, k = ray_hits(pos, idx, o + d * 1e-5, d, reach)
            hit = k >= 0
            ok = np.zeros(len(cand), bool)
            ok[hit] = canopy[k[hit]] & (np.abs((fn[k[hit]] * fn[cand[hit]]).sum(1)) > 0.6)
            votes[cand[ok]] += 1
    head[votes >= 2] = True
    return head


# ---------------------------------------------------------------------------------------------------------- doors ---
def door_side(pos, idx, uv, ta, cls_tex, s, H, log):
    """one side's door (s = +1 left, -1 right): its outline, skin, inside, belt and window, as fields over (z, y)"""
    res = H / 830.0                                     # ~0.5 mm in the source's units
    P = np.stack([pos[:, 2], pos[:, 1], s * pos[:, 0]], 1)
    D, tid, bary, lo = raster(P, idx, res)
    m = tid >= 0
    col = raster_colour(ta, uv, idx, tid, bary)
    ccl = raster_colour(cls_tex[..., None], uv, idx, tid, bary)[..., 0]
    zmin, zmax, ymin, ymax = pos[:, 2].min(), pos[:, 2].max(), pos[:, 1].min(), pos[:, 1].max()
    L, Hh = zmax - zmin, ymax - ymin
    box = (zmin + 0.22 * L, ymin + 0.08 * Hh, zmax - 0.18 * L, ymax + 0.02 * Hh)
    R = smooth_region(edge_flood(D, m, box, res, lo, t=0.0024 * Hh), 9)
    sd = signed_distance(R, res)
    S = continue_surface(D, m, R, sd, res, lo)
    log(f'door {"left" if s > 0 else "right"}: {R.sum() * res * res / (Hh * Hh):.3f} of the height squared')
    return dict(s=s, res=res, lo=lo, D=D, m=m, col=col, cls=ccl, R=R, sd=sd, S=S, H=Hh)


def door_geometry(d, log):
    """the door's meshes (in the source's units, x = s * depth) and its painting's fields"""
    res, lo, s, Hh = d['res'], d['lo'], d['s'], d['H']
    u = Hh / 0.416                                      # the source's units per its height in the first file (0.416)
    gap, fw, wb, T_lo, T_fr = 0.0006 * u, 0.0065 * u, 0.0040 * u, 0.030 * u, 0.0092 * u
    sd, S, D, m = d['sd'], d['S'], d['D'], d['m']
    HH, WW = sd.shape
    za = lo[0] + (np.arange(WW) + 0.5) * res
    ya = lo[1] + (np.arange(HH) + 0.5) * res
    Zg, Yg = np.meshgrid(za, ya)
    loop = contour_loop(sd, -gap, res, lo, 0.002 * u)
    # the belt: where the ring outside the shut line turns from grey paint to the black canopy, front and rear
    gy, gx = np.gradient(sd)
    nl = np.stack([img_sample(gx, res, lo, loop[:, 0], loop[:, 1]), img_sample(gy, res, lo, loop[:, 0], loop[:, 1])], 1)
    nl /= np.linalg.norm(nl, axis=1, keepdims=True) + 1e-12
    cls = []
    for k in range(len(loop)):
        votes = []
        for t in (4, 6, 8, 10, 12):
            q = loop[k] + nl[k] * (gap + t * res)
            j, i = int((q[0] - lo[0]) / res), int((q[1] - lo[1]) / res)
            if 0 <= i < HH and 0 <= j < WW and m[i, j]:
                votes.append(int(round(d['cls'][i, j])))
        cls.append(max(set(votes), key=votes.count) if votes else -1)
    cls = np.array(cls)
    dark = ndi.median_filter((cls == 0).astype(float), 15, mode='wrap') > 0.5
    paint = ndi.median_filter((cls == 1).astype(float), 15, mode='wrap') > 0.5
    lab = np.where(dark, 0, np.where(paint, 1, -1))
    # transitions dark <-> paint (skipping unknown), the rear one and the front one
    known = np.where(lab >= 0)[0]
    tr = []
    for a, b in zip(known, np.roll(known, -1)):
        if lab[a] != lab[b]:
            tr.append(0.5 * (loop[a] + loop[b]))
    tr = np.array(tr)
    zc = 0.5 * (loop[:, 0].min() + loop[:, 0].max())
    rear = tr[tr[:, 0] < zc]; front = tr[tr[:, 0] >= zc]
    if len(rear) == 0 or len(front) == 0:
        raise SystemExit('car_pack: no belt found (where the paint meets the canopy round the opening)')
    br = rear[np.argmax(rear[:, 1])]; bf = front[np.argmax(front[:, 1])]
    log(f'  belt from ({br[0]:.4f}, {br[1]:.4f}) to ({bf[0]:.4f}, {bf[1]:.4f}); {len(tr)} transitions')

    def belt(z):
        return br[1] + (np.asarray(z) - br[0]) * (bf[1] - br[1]) / (bf[0] - br[0])
    # the window: above the belt, the frame's width in from the edge, corners rounded
    rr = 0.004 * u
    a1 = sd + gap + fw
    a2 = belt(Zg) + wb - Yg
    win = 0.5 * (a1 + a2 + np.sqrt((a1 - a2) ** 2 + rr * rr)) - 0.5 * rr
    wloop = contour_loop(win, 0.0, res, lo, 0.002 * u)
    # the inside: T_lo below the belt, T_fr round the glass, a sill between; clear of the body's frame band behind it
    zb = np.linspace(loop[:, 0].min(), loop[:, 0].max(), 400)

    def thickness(z, y):
        t = np.clip((np.asarray(y) - (belt(z) - 0.0035 * u)) / (0.0035 * u), 0, 1)
        t = t * t * (3 - 2 * t)
        return T_lo + (T_fr - T_lo) * t
    Sf = S(Zg.ravel(), Yg.ravel()).reshape(sd.shape)
    near = m & (D > Sf - T_lo - 0.004 * u) & (sd < 0.002 * u)
    # the most the door may be thick at each point (the body's frame band behind it, 4.5 mm clear), eroded and blurred
    # so the inside is smooth at the mesh's spacing: never thicker than allowed, at least 5.6 mm
    Tmax = np.where(near, Sf - D - 0.0012 * u, T_lo)
    Tmax = ndi.grey_erosion(Tmax, size=(31, 31))
    Tmax = np.minimum(ndi.gaussian_filter(Tmax, 10), ndi.grey_erosion(Tmax, size=(11, 11)))
    Tmax = ndi.gaussian_filter(Tmax, 4)
    Th = np.clip(np.minimum(thickness(Zg, Yg), Tmax), 0.0015 * u, None)
    I = Field(Sf - Th, 1, res, lo)
    # the sill's two lines (the inside steps there), inside the door and below the window
    lines = []
    for off in (0.0, -0.0035 * u):
        p = np.stack([zb, belt(zb) + off], 1)
        k = (img_sample(sd, res, lo, p[:, 0], p[:, 1]) < -(gap + 0.003 * u)) & (img_sample(win, res, lo, p[:, 0], p[:, 1]) > 0.002 * u)
        p = p[k]
        if len(p):
            seg = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
            q = np.arange(0, seg[-1], 0.002 * u)
            lines.append(np.stack([np.interp(q, seg, p[:, 0]), np.interp(q, seg, p[:, 1])], 1))

    def label(a, b):
        out = np.zeros(len(a), np.int32)
        inn = img_sample(sd, res, lo, a, b) < -gap
        out[inn] = 1
        out[inn & (img_sample(win, res, lo, a, b) < 0)] = 2
        return out
    P2, tri, lab2 = triangulate([loop, wloop], lines, label, 0.009 * u, 0.0035 * u)
    # every edge of the two loops must be in the triangulation (else the walls won't meet the faces)
    E = set()
    for t in tri:
        for i in range(3):
            E.add((min(t[i], t[(i + 1) % 3]), max(t[i], t[(i + 1) % 3])))
    n0, n1 = len(loop), len(wloop)
    miss = sum((min(i, (i + 1) % n0), max(i, (i + 1) % n0)) not in E for i in range(n0))
    miss += sum((min(n0 + i, n0 + (i + 1) % n1), max(n0 + i, n0 + (i + 1) % n1)) not in E for i in range(n1))
    log(f'  {len(P2)} points, {len(tri)} triangles ({(lab2 == 2).sum()} glass), {miss} loop edges missing')
    d.update(loop=loop, wloop=wloop, belt=belt, br=br, bf=bf, P2=P2, tri=tri, lab=lab2, I=I, win=win, gap=gap, u=u)
    return d


def door_meshes(d, uvmap):
    """the door's body (outside, inside, the walls round its edge and the window's) and its glass, x = s * depth"""
    s, S, I, P2, tri, lab = d['s'], d['S'], d['I'], d['P2'], d['tri'], d['lab']
    z, y = P2[:, 0], P2[:, 1]
    So, Ii = S(z, y), I(z, y)
    gSz, gSy = S.grad(z, y)
    gIz, gIy = I.grad(z, y)

    def nrm(dx, gz, gy):
        n = np.stack([s * dx * np.ones_like(gz), -dx * gy, -dx * gz], 1)
        return n / np.linalg.norm(n, axis=1, keepdims=True)
    po = np.stack([s * So, y, z], 1); no = nrm(1.0, gSz, gSy)
    pi = np.stack([s * Ii, y, z], 1); ni = nrm(-1.0, gIz, gIy)
    uvo, uvi = uvmap(z, y, 0), uvmap(z, y, 1)
    body_t = tri[lab == 1]
    glass_t = tri[lab == 2]

    def wind(t, p, n):
        """each triangle wound so its face agrees with its vertices' normals"""
        f = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
        flip = (f * n[t].sum(1)).sum(1) < 0
        t = t.copy()
        t[flip] = t[flip][:, ::-1]
        return t
    V, N, UV, T = [po, pi], [no, ni], [uvo, uvi], [wind(body_t, po, no), wind(body_t, pi, ni) + len(po)]
    base = 2 * len(po)
    # walls: round the outline (facing out of the door) and round the window (facing into it)
    for li, (start, n, sgn) in enumerate(((0, len(d['loop']), 1.0), (len(d['loop']), len(d['wloop']), -1.0))):
        k = np.arange(start, start + n)
        a = P2[k]
        tng = np.roll(a, -1, 0) - np.roll(a, 1, 0)
        out2 = np.stack([tng[:, 1], -tng[:, 0]], 1)             # right of a counter-clockwise loop: outward
        out2 /= np.linalg.norm(out2, axis=1, keepdims=True)
        out2 *= sgn
        wn = np.stack([np.zeros(n), out2[:, 1], out2[:, 0]], 1)
        V += [po[k], pi[k]]; N += [wn, wn]; UV += [uvo[k], uvo[k]]
        o, i_ = base + np.arange(n), base + n + np.arange(n)
        on, inn = np.roll(o, -1), np.roll(i_, -1)
        q = np.concatenate([np.stack([o, on, inn], 1), np.stack([o, inn, i_], 1)])
        pw, nw = np.concatenate(V), np.concatenate(N)
        T.append(wind(q, pw, nw))
        base += 2 * n
    body = dict(pos=np.concatenate(V), nrm=np.concatenate(N), uv=np.concatenate(UV), idx=np.concatenate(T))
    # the glass: one sheet, the skin's surface (the frame's outside meets it at the window's loop)
    used = np.unique(glass_t)
    remap = -np.ones(len(P2), np.int64)
    remap[used] = np.arange(len(used))
    glass = dict(pos=po[used], nrm=no[used], uv=uvo[used], idx=wind(remap[glass_t], po[used], no[used]))
    return body, glass


def hinge_of(d):
    """a vertical hinge at the door's front edge, on the skin (the most outboard skin along that edge)"""
    loop, S, s = d['loop'], d['S'], d['s']
    zf = loop[:, 0].max()
    front = loop[loop[:, 0] > zf - 0.03 * d['u']]
    x = s * (S(front[:, 0], front[:, 1]).max() + 0.0004 * d['u'])
    return np.array([x, 0.0, zf + 0.0006 * d['u']])


# ------------------------------------------------------------------------------------------------------- painting ---
def srgb(c):
    return np.clip(np.asarray(c, np.float64), 0, 255)


def paint_door(d, quad, Wq):
    """the door's albedo, orm and height over its quadrant of the atlas (outside, inside)"""
    res, lo, s, u = d['res'], d['lo'], d['s'], d['u']
    z0, z1, y0, y1 = d['box']
    za = z0 + (np.arange(Wq) + 0.5) / Wq * (z1 - z0)
    ya = y1 - (np.arange(Wq) + 0.5) / Wq * (y1 - y0)
    Z, Y = np.meshgrid(za, ya)
    belt = d['belt'](Z)
    sdq = img_sample(d['sd'], res, lo, Z, Y)
    winq = img_sample(d['win'], res, lo, Z, Y)
    # the body's paint at the shut line carried across the door
    if 'paintfield' not in d:
        ring = d['m'] & (d['sd'] > 2 * res) & (d['sd'] < 30 * res) & (np.abs(d['cls'] - 1) < 0.5)
        d['paintfield'] = harmonic_colour(d['col'], ring, d['R'])
        canopy = d['m'] & (d['sd'] > 2 * res) & (d['sd'] < 30 * res) & (d['cls'] < 0.5)
        d['black'] = d['col'][canopy].mean(0)
    pf = np.stack([img_sample(d['paintfield'][..., c], res, lo, Z, Y) for c in range(3)], -1)
    black = np.maximum(d['black'], 4.0)
    out = {}
    # ---- outside
    alb = pf.copy()
    rough = np.full(Z.shape, 0.38); metal = np.full(Z.shape, 0.1); h = np.zeros(Z.shape)
    above = Y > belt
    alb[above] = black
    rough[above] = 0.12; metal[above] = 0.0
    # the handle: flush, a third of the way from the rear, 4.5 cm under the belt
    zr, zf = d['loop'][:, 0].min(), d['loop'][:, 0].max()
    hz = zr + 0.30 * (zf - zr); hy = d['belt'](hz) - 0.012 * u
    hw, hh = 0.024 * u, 0.0042 * u
    q = np.maximum(np.abs(Z - hz) - (hw - hh), 0) ** 2 + (Y - hy) ** 2
    rec = np.sqrt(q) - hh
    inrec = rec < 0
    alb[inrec] = (22, 22, 24)
    lip = inrec & (Y > hy) & (rec > -0.0016 * u)
    alb[lip] = (170, 172, 176)
    rough[inrec] = 0.5; metal[inrec] = 0.0
    rough[lip] = 0.25; metal[lip] = 1.0
    h -= np.clip(-rec / (0.001 * u), 0, 1) * 0.006
    out['outside'] = (alb, rough, metal, h)
    # ---- inside: the door card
    alb = np.zeros(Z.shape + (3,)) + (30, 30, 32)
    rough = np.full(Z.shape, 0.65); metal = np.zeros(Z.shape); h = np.zeros(Z.shape)
    inset = sdq < -(d['gap'] + 0.010 * u)
    band = inset & (Y < belt - 0.010 * u) & (Y > belt - 0.050 * u)
    alb[band] = (62, 62, 66); rough[band] = 0.92
    arm = inset & (Y <= belt - 0.050 * u) & (Y > belt - 0.060 * u)
    alb[arm] = (44, 44, 47); rough[arm] = 0.55; h[arm] += 0.012
    # the pull, near the front
    pz, py = zf - 0.07 * u, belt - 0.030 * u
    q = np.sqrt(np.maximum(np.abs(Z - pz) - 0.008 * u, 0) ** 2 + (Y - py) ** 2) - 0.0035 * u
    pull = q < 0
    alb[pull] = (150, 152, 156); rough[pull] = 0.2; metal[pull] = 1.0; h[pull] -= 0.004
    # a speaker low at the front
    sz, sy = zf - 0.085 * u, d['loop'][:, 1].min() + 0.035 * u
    r = np.hypot(Z - sz, Y - sy)
    spk = (r < 0.022 * u) & inset
    holes = spk & ((np.sin(Z / (0.0016 * u) * np.pi) * np.sin(Y / (0.0016 * u) * np.pi)) > 0.5)
    alb[spk] = (18, 18, 19); alb[holes] = (6, 6, 6)
    h[spk] -= 0.002
    # above the belt: black plastic round the glass
    up = Y > belt
    alb[up] = (16, 16, 17); rough[up] = 0.5
    out['inside'] = (alb, rough, metal, h)
    return out


def height_to_normal(h, texel):
    gy, gx = np.gradient(h, texel)
    n = np.stack([-gx, gy, np.ones_like(h)], -1)    # +x along u (image right), +y image up (B in modelFrame)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return ((n * 0.5 + 0.5) * 255).round().astype(np.uint8)


def body_maps(tex):
    a = np.asarray(tex)
    cls = classify(tex)
    cls = ndi.median_filter(cls, 3)
    rough = np.choose(cls, [0.55, 0.38, 0.22, 0.2, 0.5])
    metal = np.choose(cls, [0.0, 0.1, 1.0, 0.0, 0.0])
    orm = np.stack([np.full(cls.shape, 255), (rough * 255).round(), (metal * 255).round()], -1).astype(np.uint8)
    return a, orm, cls


# ------------------------------------------------------------------------------------------------------------ main ---
def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('src')
    ap.add_argument('--height', type=float, default=1.55)
    ap.add_argument('--name', default='urban_pod')
    ap.add_argument('--open', type=float, default=68.0, help='how far a door opens, degrees')
    ap.add_argument('--preview', help='a folder for check images')
    args = ap.parse_args()
    log = print
    pos0, nrm0, uv, idx, tex = glb_read(args.src)
    # into the game's frame: the source's front (-x) to +z, x across, y up
    pos = np.stack([pos0[:, 2], pos0[:, 1], -pos0[:, 0]], 1)
    nrm = np.stack([nrm0[:, 2], nrm0[:, 1], -nrm0[:, 0]], 1)
    H = pos[:, 1].max() - pos[:, 1].min()
    ta = np.asarray(tex)
    alb, orm, cls_tex = body_maps(tex)

    canopy, lum, vis = find_canopy(pos, nrm, uv, idx, ta, log)
    head = find_headliner(pos, nrm, idx, canopy, lum, 0.07 * H, pos[:, 1].min() + 0.33 * H)
    log(f'headliner under the glass: {head.sum()} triangles')

    # the rear window: the hole the canopy leaves seen from behind, filled
    Pb = np.stack([pos[:, 0], pos[:, 1], -pos[:, 2]], 1)
    res = H / 830.0
    keep = ~head
    Db, tidb, _, lob = raster(Pb, idx[keep], res)
    canopy_k = canopy[keep]
    mb = tidb >= 0
    xmin, xmax = pos[:, 0].min(), pos[:, 0].max()
    ylo, yhi = pos[:, 1].min(), pos[:, 1].max()
    xc, Wd = 0.5 * (xmin + xmax), xmax - xmin
    # what the canopy's edge round the hole encloses (the seats seen through it included)
    rear = smooth_region(edge_flood(Db, mb, (xc - 0.35 * Wd, ylo + 0.5 * H, xc + 0.35 * Wd, yhi + 0.02 * H), res, lob,
                                    t=0.0024 * H), 5)
    if rear.sum() * res * res < 0.02 * H * H:
        rear[:] = False
    if rear.any():
        sdr = signed_distance(rear, res)
        # the canopy round it continued across (the surface's depth seen from behind: -z)
        Sr = continue_surface(np.where(mb, Db, 0.0), mb, rear, sdr, res, lob, ring=(2, 25))
        rl = contour_loop(sdr, 2.5 * res, res, lob, 0.0015 * H / 0.416)
        Pr, tr, _ = triangulate([rl], [], lambda a, b: (img_sample(sdr, res, lob, a, b) < 2.5 * res).astype(np.int32),
                                0.006 * H / 0.416, 0.002 * H / 0.416)
        zr = Sr(Pr[:, 0], Pr[:, 1])
        gx, gy = Sr.grad(Pr[:, 0], Pr[:, 1])
        rp = np.stack([Pr[:, 0], Pr[:, 1], -zr], 1)
        # facing back: the surface -z = depth(x, y) has the gradient (-gx, -gy, -1) of depth + z
        rn = np.stack([-gx, -gy, -np.ones_like(gx)], 1)
        rn /= np.linalg.norm(rn, axis=1, keepdims=True)
        f = np.cross(rp[tr[:, 1]] - rp[tr[:, 0]], rp[tr[:, 2]] - rp[tr[:, 0]])
        flip = (f * rn[tr].sum(1)).sum(1) < 0
        tr[flip] = tr[flip][:, ::-1]
        log(f'rear window: {len(tr)} triangles')
        rear_mesh = (rp, rn, tr)
    else:
        log('rear window: no hole found')
        rear_mesh = None

    # the doors
    cls_tex3 = cls_tex.astype(np.float64)
    doors = []
    for s in (1, -1):
        d = door_side(pos, idx[keep], uv, ta, cls_tex3, s, H, log)
        d = door_geometry(d, log)
        doors.append(d)

    # ---- into metres
    sc = args.height / H
    off = np.array([0.5 * (xmin + xmax), ylo, 0.5 * (pos[:, 2].min() + pos[:, 2].max())])

    def M(p):
        return (p - off) * sc

    # the door atlas: [left outside | left inside] over [right outside | right inside], each Wq square
    Wq = 1024
    for d in doors:
        lp = d['loop']
        mz = 0.01 * d['u']
        d['box'] = (lp[:, 0].min() - mz, lp[:, 0].max() + mz, lp[:, 1].min() - mz, lp[:, 1].max() + mz)

    def uvmap_for(di, d):
        z0, z1, y0, y1 = d['box']

        def f(z, y, inside):
            uu = (np.asarray(z) - z0) / (z1 - z0) * 0.5 + 0.5 * inside
            vv = (y1 - np.asarray(y)) / (y1 - y0) * 0.5 + 0.5 * di
            return np.stack([uu, vv], 1)
        return f
    datl = np.zeros((2 * Wq, 2 * Wq, 3), np.uint8)
    dorm = np.zeros((2 * Wq, 2 * Wq, 3), np.uint8)
    dnrm = np.zeros((2 * Wq, 2 * Wq, 3), np.uint8)
    for di, d in enumerate(doors):
        pt = paint_door(d, di, Wq)
        texel = (d['box'][1] - d['box'][0]) * sc / Wq
        for k, key in enumerate(('outside', 'inside')):
            a, r, mt, h = pt[key]
            sl = (slice(di * Wq, (di + 1) * Wq), slice(k * Wq, (k + 1) * Wq))
            datl[sl] = srgb(a).round().astype(np.uint8)
            dorm[sl] = np.stack([np.full(r.shape, 255), (r * 255).round(), (mt * 255).round()], -1).astype(np.uint8)
            dnrm[sl] = height_to_normal(ndi.gaussian_filter(h, 1.0), texel)

    out_models = os.path.join(ROOT, 'assets', 'models')
    out_tex = os.path.join(ROOT, 'assets', 'textures')
    os.makedirs(out_models, exist_ok=True)
    name, dname = args.name, args.name + '_door'
    for nm, (A_, O_, N_) in ((name, (alb, orm, None)), (dname, (datl, dorm, dnrm))):
        os.makedirs(os.path.join(out_tex, nm), exist_ok=True)
        Image.fromarray(A_).save(os.path.join(out_tex, nm, 'albedo.png'))
        o = Image.fromarray(O_)
        if nm == name:
            o = o.resize((1024, 1024), Image.BILINEAR)
        o.save(os.path.join(out_tex, nm, 'orm.png'))
        n_ = N_ if N_ is not None else np.full((64, 64, 3), (128, 128, 255), np.uint8)
        Image.fromarray(n_).save(os.path.join(out_tex, nm, 'normal.png'))

    # ---- the body and its glass
    body_t = idx[keep & ~canopy]
    glass_t = idx[canopy & keep]

    def pack(t, p, n, uv_):
        """the triangles t's corners, their normals smoothed (the source's are each face's own: faceted) over the faces
        round each position within 40 degrees of the corner's face, then welded where position, uv and normal agree"""
        t = np.asarray(t)
        fnr = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])        # area-weighted
        fu = fnr / (np.linalg.norm(fnr, axis=1, keepdims=True) + 1e-20)
        # (the source's own normal says which way a face faces where its winding disagrees)
        fsg = np.sign((fu * n[t].mean(1)).sum(1)); fsg[fsg == 0] = 1
        fnr *= fsg[:, None]; fu *= fsg[:, None]
        _, wp = np.unique(np.round(p / (1e-6 * H)).astype(np.int64), axis=0, return_inverse=True)
        wp = wp.ravel()
        cw = wp[t].ravel()                      # each corner's position
        cf = np.repeat(np.arange(len(t)), 3)    # its face
        o = np.argsort(cw, kind='stable')
        cws, cfs = cw[o], cf[o]
        starts = np.r_[0, np.nonzero(np.diff(cws))[0] + 1, len(cws)]
        cn = np.zeros((len(cw), 3))
        for a, b in zip(starts[:-1], starts[1:]):
            fs = cfs[a:b]
            if len(fs) == 1:
                cn[o[a]] = fu[fs[0]]
                continue
            ok = (fu[fs] @ fu[fs].T) > np.cos(np.radians(40.0))
            cn[o[a:b]] = ok.astype(float) @ fnr[fs]
        cl = np.linalg.norm(cn, axis=1)
        src = n[t].reshape(-1, 3)                 # (a sliver's corner with nothing round it: the source's own)
        cn = np.where((cl > 1e-12)[:, None], cn / np.maximum(cl, 1e-20)[:, None], src)
        cn /= np.linalg.norm(cn, axis=1, keepdims=True)
        cuv = uv_[t].reshape(-1, 2)
        key = np.concatenate([cw[:, None].astype(np.float64), np.round(cuv * 1e5), np.round(cn * 500)], 1)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        return dict(pos=M(p[t.ravel()[first]]), nrm=cn[first].astype(np.float32), uv=cuv[first], idx=inv.ravel().reshape(-1, 3))
    body = pack(body_t, pos, nrm, uv)
    body.update(name='body', material=name)
    gl = pack(glass_t, pos, nrm, uv)
    if rear_mesh is not None:
        rp, rn, tr = rear_mesh
        # its uv: a canopy texel (the glass is shaded in the game; the uv only reads the canopy's tint)
        cuv = uv[glass_t[0, 0]]
        n0 = len(gl['pos'])
        gl['pos'] = np.concatenate([gl['pos'], M(rp)])
        gl['nrm'] = np.concatenate([gl['nrm'], rn])
        gl['uv'] = np.concatenate([gl['uv'], np.tile(cuv, (len(rp), 1))])
        gl['idx'] = np.concatenate([gl['idx'], tr + n0])
    gl.update(name='glass', material=name)
    meshes = [body, gl]
    for di, d in enumerate(doors):
        db, dg = door_meshes(d, uvmap_for(di, d))
        side = 'left' if d['s'] > 0 else 'right'
        hz = hinge_of(d)
        hinge = M(np.array([hz[0], ylo, hz[2]]))
        ext = {'hinge': [round(float(v), 5) for v in hinge], 'axis': [0.0, -1.0 if d['s'] > 0 else 1.0, 0.0], 'open': args.open}
        for mesh, nm in ((db, f'door_{side}'), (dg, f'door_{side}_glass')):
            mesh['pos'] = M(mesh['pos'])
            mesh.update(name=nm, material=dname)
        db['extras'] = ext
        dg['extras'] = ext
        meshes += [db, dg]
        log(f'door_{side}: {len(db["idx"])} + {len(dg["idx"])} glass triangles, hinge {ext["hinge"]}')
    for mm in meshes:
        mm['idx'] = np.asarray(mm['idx']).reshape(-1, 3)
        log(f'  {mm["name"]}: {len(mm["pos"])} vertices, {len(mm["idx"])} triangles')
    glb_write(os.path.join(out_models, name + '.glb'), meshes)
    lo_ = np.min([mm['pos'].min(0) for mm in meshes], 0); hi_ = np.max([mm['pos'].max(0) for mm in meshes], 0)
    log(f'wrote assets/models/{name}.glb: {hi_[0] - lo_[0]:.2f} x {hi_[1] - lo_[1]:.2f} x {hi_[2] - lo_[2]:.2f} m')
    if args.preview:
        os.makedirs(args.preview, exist_ok=True)
        np.savez_compressed(os.path.join(args.preview, 'sel.npz'), canopy=canopy, head=head)
        for d in doors:
            im = Image.fromarray(np.clip(d['col'], 0, 255)[::-1].astype(np.uint8)).convert('RGB')
            dr = ImageDraw.Draw(im)
            Hp = d['col'].shape[0]

            def px(p):
                return [((q[0] - d['lo'][0]) / d['res'], Hp - (q[1] - d['lo'][1]) / d['res']) for q in p]
            dr.line(px(np.concatenate([d['loop'], d['loop'][:1]])), fill=(0, 255, 0))
            dr.line(px(np.concatenate([d['wloop'], d['wloop'][:1]])), fill=(0, 200, 255))
            dr.line(px([d['br'], d['bf']]), fill=(255, 0, 255))
            im.save(os.path.join(args.preview, f'door_{"left" if d["s"] > 0 else "right"}.png'))
        Image.fromarray(datl).save(os.path.join(args.preview, 'door_albedo.png'))


if __name__ == '__main__':
    main()
