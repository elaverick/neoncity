/* Which tile of an office floor lies where (docs/explorable-interiors-target.md, "The tiled floor"): one
 * source in the syntax C and GLSL share. src/office/floor_tiles.c compiles it for the CPU and the facade's
 * shader for the GPU, so the floor seen from the street and the floor walked on are the same tiles in the
 * same places; interior_bake --test runs both over 10,000 floors and compares them.
 *
 * A plate is a rectangle, its corners square or cut. Its floors are a ring of office round a core: the
 * ring's depth is its class's (OT_CLASSES), exactly the depth its modules are baked at, and the core takes
 * what is left, so nothing is stretched into the building. Round the ring go
 *   corner tiles   one at each corner, owning that patch of floor whichever of its two faces shows it
 *   edge tiles     1, 2 or 3 bays wide, between the corners, the core's wall behind them
 *   the hall       the edge tile the lifts open on, at the same place on every floor of the section
 *   through tiles  on a plate long enough, some floors leave one stretch beside the core open from glass
 *                  to glass: one tile, seen from both of its faces
 * Every other tile round the ring is one with desks, so no floor is all lounges and meeting rooms.
 * What a face's length leaves over from whole bays goes into the aisles beside its corner tiles (up to
 * half of otFlex16 each), and the little that remains stretches the edge tiles along the wall.
 *
 * Faces run as the building's outline does: face f from vertex f to f + 1, u metres along it, z metres in,
 * and the next face starts where it ends, running the way f looks in. Lengths are whole sixteenths of a
 * metre and every choice is made in integers, so C and GLSL can't part over a rounding. Floats only place
 * what was chosen. A cut corner's faces are measured from the corner the cut took away.
 *
 * The includer supplies the table of pieces (floor_tiles.c builds it from the catalogue):
 *   int otSlotFirst(int slot), int otSlotCount(int slot), OtPiece otPiece(int i)
 * and hash3i and hash_combine (src/core/hash.h, shaders/common.glsl). In C, OT_TYPES_ONLY gives the
 * types and constants alone. */

#ifndef TILE_RULES_TYPES
#define TILE_RULES_TYPES

#ifdef GL_core_profile
#define OT_STRUCT(N) struct N
#define OT_NEW(T, v) T v;
#define OT_FN
#define OT_I(x) int(x)
#define OT_U(x) uint(x)
#define OT_F(x) float(x)
#else
#include <stdbool.h>
#include <stdint.h>
typedef uint32_t uint;
#define OT_STRUCT(N) typedef struct N N; struct N
#define OT_NEW(T, v) T v = { 0 };
#define OT_FN static
#define OT_I(x) ((int)(x))
#define OT_U(x) ((uint)(x))
#define OT_F(x) ((float)(x))
#endif

#define OT_CLASSES     3     /* rings 4.5, 6 and 8 m deep */
#define OT_MAX_BAYS    24    /* the most a face's run between its corners may hold */
#define OT_LANE        0.45f /* half the lane between a periodic module's cells (floor_gen.c), where it is cut */

/* The table's slots: what a class needs, class by class, then the through pieces */
#define OT_SLOT_HALL1   0
#define OT_SLOT_HALL2   1
#define OT_SLOT_EDGE    2    /* + bays - 1 */
#define OT_SLOT_CORNER  5
#define OT_CLASS_SLOTS  6
#define OT_SLOT_THROUGH (OT_CLASSES * OT_CLASS_SLOTS)
#define OT_SLOTS        (OT_SLOT_THROUGH + 1)

/* A tile's kind, and which of its glass sides it is seen through */
#define OT_EDGE     0
#define OT_HALL     1
#define OT_CORNER   2
#define OT_THROUGH  3
#define OT_SEEN_FRONT 0
#define OT_SEEN_SIDE  1      /* a corner's other face: through the module's x = 0 */
#define OT_SEEN_BACK  2      /* a through tile's far face: through the module's z = D */

/* Why a plate has no tiles */
#define OT_R_NONE   0
#define OT_R_SHAPE  1        /* not a rectangle, nor one with its corners cut alike (floor_tiles.c) */
#define OT_R_THIN   2        /* no room for a core between two rings */
#define OT_R_CUT    3        /* its corners are cut deeper than any corner module leaves clear */
#define OT_R_LONG   4        /* past OT_MAX_BAYS */
#define OT_REJECTS  5

/* What can fill a tile: a module, or for a through piece a run of its cells. */
OT_STRUCT(OtPiece) {
    int   module;            /* its place in the catalogue */
    int   bays;              /* edge and hall: bays wide */
    int   desks;             /* how many stand on it */
    int   states;            /* the light states it is baked in, a bit each */
    int   cut16;             /* corner: the deepest cut it leaves clear */
    int   depth16;           /* its module's depth */
    int   wide0, wide1;      /* through: the widths and plate depths it can be stretched to and still be walked round */
    int   deep0, deep1;
    float x0, w;             /* where its tile starts in the module, and its width (m) */
};

/* A section's plate, planned: the same on every floor. */
OT_STRUCT(OtPlate) {
    uint  seed;
    int   section;
    int   a16, b16, cut16;   /* faces 0 and 2, faces 1 and 3, the corners' cut along each face */
    int   cls, reject;       /* the ring's class, or -1 and OT_R_* */
    int   longf;             /* 0 or 1: the parity of the long faces */
    int   ka, ea, kb, eb;    /* each run's bays, and what its corners' aisles take */
    int   tBays, tSide;      /* the stretch some floors open: bays (0: none), and the end of face longf it is at (1: far) */
    int   hall, hallBays, hallAt;   /* the face the lifts open on, bays, and the first */
    int   pad;
};

/* A facade's place on its plate, from what its vertices carry (otFace). diag: a cut corner's own face, the one after
 * plate face `face`. */
OT_STRUCT(OtFace) { int a16, b16, cut16, face, diag; };

/* The tile behind a point of a face, and where the face's point (u, z) lies in its module:
 * x = ox + xu u + xz z, z' = oz + zu u + zz z. */
OT_STRUCT(OtTile) {
    int   kind, seen, key, piece;   /* key: the same whichever face asks, and no two tiles' of a floor alike */
    int   mirror, at, bays, pad;    /* at: the first bay of the run, seen from this face (corners: the vertex) */
    float ox, oz, xu, xz, zu, zz;
    float lo, hi;                   /* the stretch of the face it owns (m) */
};

#endif

#ifndef OT_TYPES_ONLY
#ifndef TILE_RULES
#define TILE_RULES

OT_FN int otMin(int a, int b) { return a < b ? a : b; }
OT_FN int otMax(int a, int b) { return a > b ? a : b; }

OT_FN int otRing16(int c)    { return c == 0 ? 72 : c == 1 ? 96 : 128; }
OT_FN int otBay16(int c)     { return c == 2 ? 58 : 50; }    /* 3.125 m, and 3.625 */
OT_FN int otFlex16(int c)    { return c == 2 ? 48 : 40; }    /* the most a run's two corner aisles take */
OT_FN int otCoreMin16(int c) { return c == 0 ? 45 : c == 1 ? 58 : 74; }   /* the least a core may be left */

/* A corner's cut along each face, from its own face's width. */
OT_FN int otCut16(int diag16) { return OT_I(OT_F(diag16) * 0.70710678f + 0.5f); }

/* What a facade of a rectangular plate carries (src/city/mesh_building.c: facade_plate): its own width, the next face's and
 * the previous one's (1/16 m), and its place k in the outline. square: the corners aren't cut. Where they are, a full
 * face has a corner's face either side, alike, so it carries the plate's other face's width as the previous one's. */
OT_FN OtFace otFace(int own, int next, int prev, bool square, bool diag, int k) {
    OT_NEW(OtFace, f)
    f.diag = diag ? 1 : 0;
    f.cut16 = square ? 0 : otCut16(diag ? own : next);
    f.face = square ? k & 3 : diag ? ((k + 7) & 7) >> 1 : k >> 1;
    int mine = (diag ? prev : own) + 2 * f.cut16, other = (square || diag ? next : prev) + 2 * f.cut16;
    f.a16 = (f.face & 1) == 0 ? mine : other;
    f.b16 = (f.face & 1) == 0 ? other : mine;
    return f;
}

/* Does through piece q fit a stretch wt16 wide on a plate p16 deep? */
OT_FN bool otFits(OtPiece q, int wt16, int p16) {
    return wt16 >= q.wide0 && wt16 <= q.wide1 && p16 >= q.deep0 && p16 <= q.deep1;
}

OT_FN int otFitting(int wt16, int p16) {
    int first = otSlotFirst(OT_SLOT_THROUGH), count = otSlotCount(OT_SLOT_THROUGH), n = 0;
    for (int i = 0; i < count; ++i) if (otFits(otPiece(first + i), wt16, p16)) n++;
    return n;
}

OT_FN OtPlate otPlan(uint seed, int section, int a16, int b16, int cut16) {
    OT_NEW(OtPlate, p)
    p.seed = seed; p.section = section;
    p.a16 = a16; p.b16 = b16; p.cut16 = cut16;
    p.cls = -1; p.reject = OT_R_THIN;
    p.longf = b16 > a16 ? 1 : 0;
    p.ka = 0; p.ea = 0; p.kb = 0; p.eb = 0;
    p.tBays = 0; p.tSide = 0;
    p.hall = 0; p.hallBays = 0; p.hallAt = 0;
    p.pad = 0;
    int thin = otMin(a16, b16);
    for (int c = 0; c < OT_CLASSES; ++c) if (thin - 2 * otRing16(c) >= otCoreMin16(c)) p.cls = c;
    if (p.cls < 0) return p;
    int bay = otBay16(p.cls), ra = a16 - 2 * otRing16(p.cls), rb = b16 - 2 * otRing16(p.cls);
    p.ka = (ra + 5) / bay;
    p.ea = otMin(otMax(ra - p.ka * bay, 0), otFlex16(p.cls));
    p.kb = (rb + 5) / bay;
    p.eb = otMin(otMax(rb - p.kb * bay, 0), otFlex16(p.cls));
    int corner = p.cls * OT_CLASS_SLOTS + OT_SLOT_CORNER;
    if (otPiece(otSlotFirst(corner)).cut16 < cut16) { p.cls = -1; p.reject = OT_R_CUT; return p; }   /* the deepest is first */
    if (p.ka > OT_MAX_BAYS || p.kb > OT_MAX_BAYS) { p.cls = -1; p.reject = OT_R_LONG; return p; }
    p.reject = OT_R_NONE;

    uint h = hash3i(seed ^ 0x1A80u, section, 0, 0);
    int k = p.longf == 0 ? p.ka : p.kb, run = p.longf == 0 ? ra - p.ea : rb - p.eb;
    p.hall = p.longf + 2 * OT_I(h & 1u);
    p.tSide = OT_I((h >> 1) & 1u);
    for (int m = otMin(4, k - 2); m >= 2 && p.tBays == 0; --m) if (otFitting(run * m / k, thin) > 0) p.tBays = m;
    /* the hall in the middle of the core's own stretch */
    int core = k - p.tBays, low = (p.tSide == 0) == (p.hall == p.longf) ? p.tBays : 0;
    p.hallBays = core >= 2 ? 2 : 1;
    p.hallAt = low + (core - p.hallBays) / 2;
    return p;
}

/* Is this floor's stretch beside the core open from glass to glass? */
OT_FN bool otOpen(OtPlate p, int floorIdx) {
    return p.tBays > 0 && (hash3i(p.seed ^ 0x1A81u, p.section, floorIdx, 0) >> 8) % 100u < 60u;
}

/* The floor's light state, by the shares of floors in each (24-bit thresholds: after hours below c0, late
 * shift below c1, cleaners below c2, else screens). */
OT_FN int otState(OtPlate p, int floorIdx, uint c0, uint c1, uint c2) {
    uint s = hash_combine(hash3i(p.seed ^ 0x1A7Eu, p.section, floorIdx, 0), 2u) >> 8;
    return s < c0 ? 0 : s < c1 ? 1 : s < c2 ? 2 : 3;
}

/* The state a tile shows: the floor's, if its module is baked in it, else the first it is. */
OT_FN int otTileState(OtPiece q, int state) {
    if ((q.states & (1 << state)) != 0) return state;
    for (int s = 0; s < 4; ++s) if ((q.states & (1 << s)) != 0) return s;
    return 0;
}

/* What a place round the ring draws its tile by: each floor takes the next in turn, from a start of the place's
 * own, so a tile seldom stands over its like. */
OT_FN uint otTurn(OtPlate p, int place, int floorIdx) {
    return (hash3i(p.seed ^ 0x1A86u, p.section, place, 0) >> 8) + OT_U(floorIdx);
}

/* One of pieces [first, first + n): any, or only those with desks (work), by what it drew (h); not the one it follows if
 * there is another. */
OT_FN int otPick(int first, int n, bool work, uint h, int was) {
    int m = 0;
    for (int i = 0; i < n; ++i) if ((!work || otPiece(first + i).desks > 0) && first + i != was) m++;
    if (m == 0) return was >= first && was < first + n ? was : first + OT_I(h % OT_U(n));
    int k = OT_I(h % OT_U(m));
    for (int i = 0; i < n; ++i) {
        if ((work && otPiece(first + i).desks == 0) || first + i == was) continue;
        if (k == 0) return first + i;
        k--;
    }
    return first;
}

/* The corner tile at a vertex: in its own frame (its face starts there), or as the face that ends there sees it. */
OT_FN OtTile otCorner(OtPlate p, int floorIdx, int vertex, bool fromEnd) {
    int slot = p.cls * OT_CLASS_SLOTS + OT_SLOT_CORNER, first = otSlotFirst(slot), count = otSlotCount(slot), n = 0;
    for (int i = 0; i < count; ++i) if (otPiece(first + i).cut16 >= p.cut16) n++;   /* those that clear the cut come first */
    uint base = hash3i(p.seed ^ 0x1A83u, p.section, floorIdx, 0) >> 8, h = hash_combine(base, OT_U(vertex));
    OT_NEW(OtTile, t)
    t.kind = OT_CORNER;
    t.key = vertex;
    t.piece = -1;   /* round from vertex 0, no corner like the one before it */
    for (int v = 0; v <= vertex; ++v) t.piece = otPick(first, n, ((OT_U(v) ^ base) & 1u) == 0u, otTurn(p, 512 + v, floorIdx), t.piece);
    t.mirror = OT_I(h & 1u);
    t.at = vertex; t.bays = 0; t.pad = 0;
    int face = fromEnd ? (vertex + 3) & 3 : vertex, d = otRing16(p.cls), e = (face & 1) == 0 ? p.ea : p.eb;
    float len = OT_F((face & 1) == 0 ? p.a16 : p.b16) / 16.0f, own = OT_F(2 * d + e) / 32.0f;
    t.lo = fromEnd ? len - own : 0.0f;
    t.hi = fromEnd ? len : own;
    /* In the tile's own frame u' runs along its face and z' in. From the face that ends at the vertex, u' is
     * how far in and z' how far back from the end. Mirrored, the module lies with u' and z' exchanged. */
    bool side = fromEnd != (t.mirror != 0);
    t.seen = side ? OT_SEEN_SIDE : OT_SEEN_FRONT;
    float s = fromEnd ? -1.0f : 1.0f, o = fromEnd ? len : 0.0f;
    t.ox = side ? 0.0f : o; t.xu = side ? 0.0f : s; t.xz = side ? 1.0f : 0.0f;
    t.oz = side ? o : 0.0f; t.zu = side ? s : 0.0f; t.zz = side ? 0.0f : 1.0f;
    return t;
}

/* The tile over bay `bay` of a stretch [lo, hi) of a face's bays with the core behind it. */
OT_FN OtTile otEdge(OtPlate p, int floorIdx, int face, int lo, int hi, int bay) {
    uint r = hash3i(p.seed ^ 0x1A82u, p.section, floorIdx, 0), h = 0u;
    int at = lo, size = 1, was = -1, now = -1;
    for (int i = 0; i < OT_MAX_BAYS; ++i) {
        int n = hi - at;
        h = hash_combine(r, OT_U(face * 64 + at));
        size = n <= 3 ? n : n == 4 ? 2 : 2 + OT_I(h & 1u);
        int slot = p.cls * OT_CLASS_SLOTS + OT_SLOT_EDGE + size - 1, first = otSlotFirst(slot), count = otSlotCount(slot);
        now = otPick(first, count, ((OT_U(face + i) ^ (r >> 8)) & 1u) == 0u, otTurn(p, face * 64 + at, floorIdx), was);
        if (bay < at + size) break;
        was = now;
        at += size;
    }
    OT_NEW(OtTile, t)
    t.kind = OT_EDGE;
    t.piece = now;
    t.mirror = OT_I((h >> 1) & 1u);
    t.at = at; t.bays = size;
    return t;
}

/* The tile behind u (in 1/256 m, from the face's start) on a face of a floor. */
OT_FN OtTile otTileAt(OtPlate p, int floorIdx, int face, int uq) {
    bool even = (face & 1) == 0;
    int lenq = (even ? p.a16 : p.b16) * 16, k = even ? p.ka : p.kb;
    int cq = (2 * otRing16(p.cls) + (even ? p.ea : p.eb)) * 8;
    if (uq < cq) return otCorner(p, floorIdx, face, false);
    if (uq >= lenq - cq) return otCorner(p, floorIdx, (face + 1) & 3, true);
    int bay = otMin(otMax((uq - cq) * k / (lenq - 2 * cq), 0), k - 1), lo = 0, hi = k;
    float u0 = OT_F(cq) / 256.0f, bayW = OT_F(lenq - 2 * cq) / (256.0f * OT_F(k));
    bool isLong = (face & 1) == p.longf, open = isLong && otOpen(p, floorIdx);
    OT_NEW(OtTile, t)
    if (open) {
        bool low = (p.tSide == 0) == (face == p.longf);
        int t0 = low ? 0 : k - p.tBays, t1 = t0 + p.tBays;
        if (bay >= t0 && bay < t1) {
            /* the through tile, chosen as the canonical face (longf) would */
            int thin = otMin(p.a16, p.b16), wt16 = (lenq - 2 * cq) / 16 * p.tBays / k, n = otFitting(wt16, thin);
            uint h = hash3i(p.seed ^ 0x1A84u, p.section, floorIdx, 0);
            int pick = OT_I(otTurn(p, 1024, floorIdx) % OT_U(n)), first = otSlotFirst(OT_SLOT_THROUGH), count = otSlotCount(OT_SLOT_THROUGH);
            t.piece = first;
            for (int i = 0; i < count; ++i) {
                if (!otFits(otPiece(first + i), wt16, thin)) continue;
                if (pick == 0) { t.piece = first + i; break; }
                pick--;
            }
            OtPiece q = otPiece(t.piece);
            t.kind = OT_THROUGH;
            t.key = 1024;
            t.mirror = OT_I(h & 1u);
            t.at = t0; t.bays = p.tBays; t.pad = 0;
            t.lo = u0 + OT_F(t0) * bayW; t.hi = u0 + OT_F(t1) * bayW;
            float sx = (q.w + OT_LANE) / (t.hi - t.lo), P = OT_F(thin) / 16.0f, sz = OT_F(q.depth16) / OT_F(thin);
            /* from the canonical face: the aisle beside the core is the module's lane, past the end the core is at */
            bool coreLow = p.tSide == 1;
            float x0 = (t.mirror == 0) == coreLow ? q.x0 - OT_LANE : q.x0;
            float x1 = x0 + q.w + OT_LANE;
            bool far = face != p.longf;
            /* the far face runs back along the near one: the tile turned half round */
            bool fwd = (t.mirror == 0) != far;
            t.seen = far ? OT_SEEN_BACK : OT_SEEN_FRONT;
            t.xu = fwd ? sx : -sx; t.xz = 0.0f;
            t.ox = fwd ? x0 - t.lo * sx : x1 + t.lo * sx;
            t.zu = 0.0f; t.zz = far ? -sz : sz;
            t.oz = far ? P * sz : 0.0f;
            return t;
        }
        if (low) lo = t1; else hi = t0;
    }
    if (face == p.hall) {
        int h0 = p.hallAt, h1 = h0 + p.hallBays;
        if (bay >= h0 && bay < h1) {
            int slot = p.cls * OT_CLASS_SLOTS + (p.hallBays == 2 ? OT_SLOT_HALL2 : OT_SLOT_HALL1), count = otSlotCount(slot);
            uint h = hash3i(p.seed ^ 0x1A85u, p.section, floorIdx, 0);
            t.kind = OT_HALL;
            t.piece = otSlotFirst(slot) + OT_I(otTurn(p, 1025, floorIdx) % OT_U(count));
            t.mirror = OT_I(h & 1u);
            t.at = h0; t.bays = p.hallBays;
        } else {
            if (bay < h0) hi = h0; else lo = h1;
            t = otEdge(p, floorIdx, face, lo, hi, bay);
        }
    } else {
        t = otEdge(p, floorIdx, face, lo, hi, bay);
    }
    OtPiece q = otPiece(t.piece);
    t.seen = OT_SEEN_FRONT;
    t.key = 64 * (face + 1) + t.at;
    t.pad = 0;
    t.lo = u0 + OT_F(t.at) * bayW; t.hi = u0 + OT_F(t.at + t.bays) * bayW;
    float sx = q.w / (t.hi - t.lo);
    t.xu = t.mirror == 0 ? sx : -sx; t.xz = 0.0f;
    t.ox = t.mirror == 0 ? q.x0 - t.lo * sx : q.x0 + q.w + t.lo * sx;
    t.zu = 0.0f; t.zz = 1.0f; t.oz = 0.0f;
    return t;
}

#endif
#endif
