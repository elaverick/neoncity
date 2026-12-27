/* Which tile of an office floor lies where (docs/explorable-interiors-target.md, "The tiled floor"): one
 * source in the syntax C and GLSL share. src/office/floor_tiles.c compiles it for the CPU and the facade's
 * shader for the GPU, so the floor seen from the street and the floor walked on are the same tiles in the
 * same places; interior_bake --test runs both over 10,000 floors and compares them.
 *
 * A plate is a rectangle, its corners square or cut, or round (a drum of 12 or 16 sides). Its floors are a ring of office round a core: the
 * ring's depth behind each face is one of three classes' (OT_CLASSES), exactly the depths its modules are
 * baked at, and the core takes what is left, so nothing is stretched into the building. The core stands in
 * the middle (OT_CORE_MID, the same depth all round), off it (a deep side and shallow ones), or against one
 * face or two, which it then blanks (otBlank): the tower's choice, the same on every floor of the section
 * (src/gen/building_core.c), given to otPlan. Round the ring go
 *   corner tiles   one at each corner the core leaves, owning that patch of floor whichever of its two faces
 *                  shows it: a square, or 8 x 4.5 m where a deep side meets a shallow one
 *   edge tiles     1, 2 or 3 bays wide, between the corners, the core's wall behind them
 *   the hall       the edge tile the lifts open on, at the same place on every floor of the section
 *   through tiles  on a plate long enough, some floors leave one stretch beside the core open from glass
 *                  to glass: one tile, seen from both of its faces (only round a core in the middle)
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
 * types and constants alone, OT_SHAPE_ONLY those and what needs no table: the plate's rings, runs, core and lifts. */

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

#define OT_CLASSES     4     /* rings 4.5, 6 and 8 m deep, and 3.5 (OT_SHALLOW), which only the plates with room for no other take */
#define OT_RINGS       3     /* the first of them */
#define OT_SHALLOW     3
#define OT_MAX_BAYS    24    /* the most a face's run between its corners may hold */
#define OT_LANE        0.45f /* half the lane between a periodic module's cells (floor_gen.c), where it is cut */

/* The table's slots: what a class needs, class by class, then the through pieces */
#define OT_SLOT_HALL1   0
#define OT_SLOT_HALL2   1
#define OT_SLOT_EDGE    2    /* + bays - 1 */
#define OT_SLOT_CORNER  5
#define OT_CLASS_SLOTS  6
#define OT_SLOT_THROUGH (OT_CLASSES * OT_CLASS_SLOTS)
#define OT_SLOT_UNEVEN  (OT_SLOT_THROUGH + 1)   /* the corners 8 m by 4.5 */
#define OT_SLOT_ROUND   (OT_SLOT_UNEVEN + 1)    /* + class (4.5, 6 and 8 m): the corners of a round plate, and of one cut deeper than any other clears */
#define OT_SLOTS        (OT_SLOT_ROUND + OT_RINGS)

/* Where the core stands (OtPlate.core): a scheme and the face it leans to or stands against, core = scheme * 4 + face; a
 * corner's is the first of its two faces. In a scheme's rings "across" is the face opposite, for a corner's the two free
 * ones. Fits the 63 values a facade's vertex has for it. */
#define OT_CORE_MID     0    /* the deepest ring that leaves a core, all round (0 to 3: all the same) */
#define OT_CORE_OFF     1    /* 8 m across, 4.5 on the other three sides */
#define OT_CORE_OFF2    2    /* 8 m on the two sides across from a corner, 4.5 on its own two */
#define OT_CORE_FACE    3    /* against the face; rings of 4.5, 6 (4) or 8 m (5) */
#define OT_CORE_FACE_DEEP 6  /* ... 8 m across, 4.5 at the sides */
#define OT_CORE_FACE_WIDE 7  /* ... 4.5 m across, 8 at the sides */
#define OT_CORE_CORNER  8    /* in the corner where the face ends; rings of 4.5, 6 (9) or 8 m (10) */
#define OT_CORE_CORNER_DEEP 11   /* ... 8 m across from the face, 4.5 from the next one */
#define OT_CORE_CORNER_WIDE 12   /* ... 4.5 and 8 */
#define OT_CORE_SCHEMES 13
/* The schemes of the plates that none of those suits (OT_AUTO), all with rings of 3.5 m */
#define OT_CORE_MID3    13   /* in the middle */
#define OT_CORE_FACE3   14   /* against the face */
#define OT_CORE_CORNER3 15   /* in the corner where the face ends */
#define OT_CORE_END3    16   /* across the plate from side to side, against the face and the two beside it: a wing's shallow end */

/* What a facade carries (otSite) in place of its section's core, where the core isn't its tower's choice but the rules' own (otAuto) */
#define OT_AUTO   52         /* a rectangle no scheme above fits */
#define OT_ELL    53         /* an L, or a T (extra from 1024 on) */
#define OT_PLAIN  54         /* extra: a 12-sided drum's size across (1/16 m), a 16-sided one's 512 up, or a cross (1024) */
#define OT_UEE    55         /* to 58, and those 64 up */
#define OT_COURT  59         /* to 62, likewise: round a courtyard */
#define OT_EXTRAS 2040       /* the values of extra a facade has room for */
#define OT_PAIR   127        /* and those of each of a pair of widths, from OT_PAIR_LEAST on, over 8 of its places */
#define OT_PAIR_LEAST 112
#define OT_BASE_LEAST 128    /* a U's base */

/* A tile's kind, and which of its glass sides it is seen through */
#define OT_EDGE     0
#define OT_HALL     1
#define OT_CORNER   2
#define OT_THROUGH  3
#define OT_SOLID    4        /* no tile: the core, standing against this face */
#define OT_SEEN_FRONT 0
#define OT_SEEN_SIDE  1      /* a corner's other face: through the module's x = 0 */
#define OT_SEEN_BACK  2      /* a through tile's far face: through the module's z = D */

/* Why a plate has no tiles */
#define OT_R_NONE   0
#define OT_R_SHAPE  1        /* not a rectangle, nor one with its corners cut alike (floor_tiles.c) */
#define OT_R_THIN   2        /* no room for a core between its rings, or for whole bays beside it */
#define OT_R_CUT    3        /* its corners are cut deeper than any corner module leaves clear, or it is rounder */
#define OT_R_LONG   4        /* past OT_MAX_BAYS */
#define OT_REJECTS  5

/* What can fill a tile: a module, or for a through piece a run of its cells. */
OT_STRUCT(OtPiece) {
    int   module;            /* its place in the catalogue */
    int   bays;              /* edge and hall: bays wide */
    int   desks;             /* how many stand on it */
    int   turn16;            /* edge and hall: cut16 on a plate of 16 sides, whose glass turns away less sharply */
    int   cut16;             /* corner: the deepest cut it leaves clear; edge: how far past its ends the glass may start to turn away (OtPlate.ends16) */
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
    int   cls, reject;       /* the ring's class (across from the core, if they differ), or -1 and OT_R_* */
    int   core, rings, wall; /* where the core stands (OT_CORE_*), each face's ring class (2 bits a face), and the faces the core stands against (a bit each) */
    int   longf;             /* 0 or 1: the parity of the long faces */
    int   tBays, tSide;      /* the stretch some floors open: bays (0: none), and the end of face longf it is at (1: far) */
    int   hall, hallBays, hallAt;   /* the face the lifts open on, bays (0: no tile has their doors), and the first */
    int   round_, ends16;    /* a drum's sides, 12 or 16 (0: none), and how far (1/16 m) past the ends of its faces' runs its flat glass starts */
    int   party, pf, p0, p1, pin;   /* the faces with another part of the building behind a wall, not glass (a bit each); and face pf (-1: none) where only
                              * from p0 to p1 is (pin 1), or all but that (0) */
};

/* What of a face lies between its corner tiles (1/256 m along it): the run of k bays, or the core where it stands against
 * this face (k 0). k -1: a length no whole bays and aisles make. */
OT_STRUCT(OtRun) { int from, to, k; };

/* A facade's place on its plate, from what its vertices carry (otSite). diag: a cut corner's own face, the one after
 * plate face `face`; of a drum's, which one after it, or before (negative). A building that is no rectangle is several plates (sub), each the floor of
 * one of its parts, with walls between them (party, pf, p0, p1, pin: OtPlate's): off16 is where the facade starts along its plate's
 * face. own16: its own width. hall: where the lifts open on these floors (otHallAt), 0 the plate's own place. */
OT_STRUCT(OtFace) { int a16, b16, cut16, face, diag, core, round_, off16, own16, sub, party, pf, p0, p1, pin, hall; };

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
#ifndef TILE_RULES_SHAPE
#define TILE_RULES_SHAPE

OT_FN int otMin(int a, int b) { return a < b ? a : b; }
OT_FN int otMax(int a, int b) { return a > b ? a : b; }

OT_FN int otRing16(int c)    { return c == 0 ? 72 : c == 1 ? 96 : c == 2 ? 128 : 56; }
OT_FN int otBay16(int c)     { return c == 2 ? 58 : 50; }    /* 3.125 m, and 3.625 */
OT_FN int otFlex16(int c)    { return c == 2 ? 48 : c == 3 ? 44 : 40; }    /* the most a run's two corner aisles take */
OT_FN int otCoreMin16(int c) { return c == 0 ? 45 : c == 1 ? 58 : 74; }   /* the least a core may be left */
OT_FN int otClear16(int c)   { return c == 0 ? 50 : c == 1 ? 62 : c == 2 ? 90 : 36; }   /* the deepest corner cut a class's corner tiles leave clear */
#define OT_DEEP16 123        /* ... and the 8 m ring's round ones */
OT_FN int otDrumLeast16(int c) { return c == 0 ? 181 : c == 1 ? 237 : 309; }   /* the least a drum with a class's ring measures across */
#define OT_DRUM_MOST16 464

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
    f.core = 0; f.round_ = 0; f.off16 = 0; f.own16 = own; f.sub = 0;
    f.party = 0; f.pf = -1; f.p0 = 0; f.p1 = 0; f.pin = 0; f.hall = 0;
    return f;
}

/* A stretch of a facade as face `face` of a part a16 by b16: off16 from the facade's start to the face's, back. */
OT_FN OtFace otPart(int sub, int a16, int b16, int face, int off16, int own16) {
    OT_NEW(OtFace, f)
    f.a16 = a16; f.b16 = b16; f.cut16 = 0; f.face = face; f.diag = 0;
    f.core = OT_AUTO; f.round_ = 0; f.off16 = off16; f.own16 = own16; f.sub = sub;
    f.party = 0; f.pf = -1; f.p0 = 0; f.p1 = 0; f.pin = 0; f.hall = 0;
    return f;
}

/* A plate too thin for a ring all round its core, and long: two, wall to wall, so that no core stands along the whole of a
 * side. uq: 1/256 m along the facade. */
OT_FN OtFace otHalve(OtFace f, int uq) {
    int lf = f.b16 > f.a16 ? 1 : 0, len = otMax(f.a16, f.b16), thin = otMin(f.a16, f.b16), half_ = len / 2;
    if (f.round_ != 0 || f.cut16 != 0 || thin < 112 || thin >= 157 || len < 304) return f;
    int turn = (f.face - lf) & 3, u = uq + f.off16 * 16;
    bool far_ = turn == 1 || (turn == 0 && u >= half_ * 16) || (turn == 2 && u < (len - half_) * 16);   /* which half, along face lf */
    int mine = far_ ? len - half_ : half_, start = far_ ? half_ : 0;
    if (turn == 0) f.off16 -= start;
    if (turn == 2 && !far_) f.off16 -= len - half_;
    int end_ = (lf + (far_ ? 3 : 1)) & 3, other = (lf + (far_ ? 1 : 3)) & 3;   /* the face the wall is, and the one it keeps */
    f.party = (f.party & ~(1 << end_)) | (1 << end_);
    if (f.pf == end_) f.pf = -1;
    if (f.pf >= 0 && f.pf != other) {   /* on a long face: what of it this half has */
        int s = ((f.pf - lf) & 3) == 0 ? start : len - start - mine;
        f.p0 = otMin(otMax(f.p0 - s, 0), mine); f.p1 = otMin(otMax(f.p1 - s, 0), mine);
        bool none = f.p1 <= f.p0, all_ = f.p0 == 0 && f.p1 == mine;
        if (none || all_) {
            if (all_ == (f.pin != 0)) f.party |= 1 << f.pf;
            f.pf = -1;
        }
    }
    if (lf == 0) f.a16 = mine; else f.b16 = mine;
    f.sub = 4 + f.sub * 2 + (far_ ? 1 : 0);
    return f;
}

/* The same for any facade whose floors are tiled (src/office/floor_plate.c: office_site): code is what it carries in its core's place
 * (diag apart) and extra the widths its neighbours don't tell; a rectangle's three tell all, and its extra is where the lifts of these floors
 * open (otHallAt). Its faces are numbered as the building generator's shapes are
 * (building_archetypes.c: make_foot), k; uq is where along it (1/256 m), as one facade may cross from part to part. */
OT_FN OtFace otSite(int code, int extra, int own, int next, int prev, bool square, bool diag, int k, int uq) {
    if (code <= OT_AUTO) {
        OtFace f = otFace(own, next, prev, square, diag, k);
        f.core = code; f.hall = extra;
        return code == OT_AUTO ? otHalve(f, uq) : f;
    }
    int u = uq / 16;
    if (code == OT_PLAIN) {
        if (extra >= 1024) {   /* a cross: its arms, round a core that fills the middle */
            int side = k % 3;
            OtFace f = otPart(k / 3, side == 1 ? next : own, side == 0 ? next : side == 1 ? own : prev, side, 0, own);
            f.party = 8;
            return otHalve(f, uq);
        }
        int n = extra >= 512 ? 16 : 12, q = n / 4;
        OtFace f = otPart(0, extra & 511, extra & 511, (k / q) & 3, 0, own);
        f.round_ = n; f.diag = k % q;
        if (f.diag * 2 > q) { f.diag -= q; f.face = (f.face + 1) & 3; }   /* nearer the next flat one: so many before it */
        return f;
    }
    if (code == OT_ELL && extra < 1024) {
        /* from its inner corner: the wing's inner side and its end, the long outer side of both, the other's length, its end and its inner side */
        int m = (k + 4) % 6;
        int dn = m == 0 ? own : m == 1 ? prev : m == 2 ? own - extra : 0;
        if (m < 2 || (m == 2 && u < dn)) {
            OtFace f = otPart(1, dn, m == 0 ? next : m == 1 ? own : prev, m, 0, own);
            f.party = 8;
            return otHalve(f, uq);
        }
        int ad = m == 2 ? extra : m == 3 ? next : m == 4 ? own : prev, w = m == 2 ? next : m == 3 ? own : m == 4 ? prev : own + extra;
        int aw = m == 2 ? prev : m == 4 ? w - next : extra;
        OtFace f = otPart(0, ad, w, m - 2, m == 2 ? -dn : 0, own);
        f.pf = 3; f.p0 = w - aw; f.p1 = w; f.pin = 1;
        return otHalve(f, uq);
    }
    if (code == OT_ELL) {   /* a T: half its bar's underside, the bar's end, length and other end, the underside again, then the stem's three */
        int s = extra - 1024;
        if (k >= 5) {
            OtFace f = otPart(1, k == 6 ? prev : own, k == 5 ? next : k == 6 ? own : prev, k - 5, 0, own);
            f.party = 8;
            return otHalve(f, uq);
        }
        int h = k == 0 || k == 4 ? own : k == 1 ? prev : k == 3 ? next : (own - s) / 2;
        int bar = k == 0 ? next : k == 2 ? next : k == 4 ? prev : own, w = k == 1 ? next : k == 2 ? own : k == 3 ? prev : 2 * h + s;
        OtFace f = otPart(0, bar, w, k == 0 ? 3 : k - 1, k == 0 ? w - h : 0, own);
        f.pf = 3; f.p0 = h; f.p1 = w - h; f.pin = 1;
        return otHalve(f, uq);
    }
    extra += (((code - OT_UEE) & 3) + (diag ? 4 : 0)) * OT_EXTRAS;   /* the rest of it, which the code carries */
    int one = extra / OT_PAIR, two = extra % OT_PAIR + OT_PAIR_LEAST;
    if (code < OT_COURT) {
        /* a U: an arm's inner side and its end, the outer side of the arm and the base, the base's length, the same back, the base's inner side */
        int m = (k + 5) % 8, base = one + OT_BASE_LEAST, arm = two;
        if (m < 2 || (m == 2 && u < own - base)) {
            OtFace f = otPart(1, m == 0 ? own : m == 1 ? prev : own - base, m == 0 ? next : m == 1 ? own : prev, m, 0, own);
            f.party = 8;
            return otHalve(f, uq);
        }
        if (m == 5 || m == 6 || (m == 4 && u >= base)) {
            OtFace f = otPart(2, m == 4 ? own - base : m == 5 ? next : own, m == 4 ? next : m == 5 ? own : prev, m - 4, m == 4 ? -base : 0, own);
            f.party = 8;
            return otHalve(f, uq);
        }
        int w = m == 2 ? next : m == 3 ? own : m == 4 ? prev : own + 2 * arm;
        OtFace f = otPart(0, base, w, m == 7 ? 3 : m - 2, m == 2 ? base - own : m == 7 ? arm : 0, own);
        f.pf = 3; f.p0 = arm; f.p1 = w - arm; f.pin = 0;
        return otHalve(f, uq);
    }
    /* round a courtyard (its faces 4 to 7, the first the way face 0 runs): a bar along each of faces 0 and 2, and a side between them each way */
    int wa = two, wd = one + OT_PAIR_LEAST, j = k & 3;
    bool hole = k >= 4;
    if ((j & 1) == 0) {
        int w = hole ? own + 2 * wa : own;
        OtFace f = otPart(hole ? 1 - j / 2 : j / 2, w, wd, hole ? 2 : 0, hole ? wa : 0, own);
        f.pf = 2; f.p0 = wa; f.p1 = w - wa; f.pin = 0;
        return otHalve(f, uq);
    }
    int d = own + (hole ? 2 * wd : 0), w = hole ? next + 2 * wa : next;
    if (!hole && (u < wd || u >= d - wd)) {   /* a bar's end: face 1's start the first bar's, its end the other's; face 3's the other way */
        bool start = u < wd;
        OtFace f = otPart(start == (j == 1) ? 0 : 1, w, wd, start ? 1 : 3, start ? 0 : wd - d, own);
        f.pf = 2; f.p0 = wa; f.p1 = w - wa; f.pin = 0;
        return otHalve(f, uq);
    }
    OtFace f = otPart(j == 1 ? 2 : 3, wa, d - 2 * wd, hole ? 3 : 1, hole ? 0 : -wd, own);
    f.party = 5;
    return otHalve(f, uq);
}

/* A scheme's ring classes, 2 bits a face from the one the core leans to or stands against (whose own is its corner tiles'
 * there), and the faces it stands against, a bit each. */
OT_FN int otCoreRings(int scheme) {
    if (scheme == OT_CORE_OFF || scheme == OT_CORE_FACE_DEEP) return 32;   /* 4.5, 4.5, 8, 4.5 */
    if (scheme == OT_CORE_OFF2) return 160;                                /* 4.5, 4.5, 8, 8 */
    if (scheme == OT_CORE_FACE_WIDE) return 138;                           /* 8, 8, 4.5, 8 */
    if (scheme == OT_CORE_CORNER_DEEP) return 40;                          /* 4.5, 8, 8, 4.5 */
    if (scheme == OT_CORE_CORNER_WIDE) return 130;                         /* 8, 4.5, 4.5, 8 */
    return 85 * (scheme >= OT_CORE_CORNER ? scheme - OT_CORE_CORNER : scheme - OT_CORE_FACE);
}

OT_FN int otClass(OtPlate p, int face) { return (p.rings >> ((face & 3) * 2)) & 3; }
OT_FN bool otWall(OtPlate p, int face) { return ((p.wall >> (face & 3)) & 1) != 0; }
OT_FN int otLen16(OtPlate p, int face) { return (face & 1) == 0 ? p.a16 : p.b16; }
/* How far in from a face the core stands: its ring, or nothing. */
OT_FN int otIn16(OtPlate p, int face) { return otWall(p, face) ? 0 : otRing16(otClass(p, face)); }

/* Is there a wall, not glass, at u (1/16 m) along a face? */
OT_FN bool otPartyAt(OtPlate p, int face, float u16) {
    int g = face & 3;
    if (((p.party >> g) & 1) != 0) return true;
    if (g != p.pf) return false;
    bool in_ = u16 > OT_F(p.p0) && u16 < OT_F(p.p1);
    return in_ == (p.pin != 0);
}

OT_FN OtRun otRun(OtPlate p, int face) {
    int len = otLen16(p, face), r0 = otRing16(otClass(p, face + 3)), r1 = otRing16(otClass(p, face + 1)), run = len - r0 - r1;
    OT_NEW(OtRun, r)
    if (otWall(p, face)) {   /* on past the corner if it stands against the next face too */
        r.from = otWall(p, face + 3) ? 0 : r0 * 16;
        r.to = (len - (otWall(p, face + 1) ? 0 : r1)) * 16;
        r.k = 0;
        return r;
    }
    int bay = otBay16(otClass(p, face)), flex = otFlex16(otClass(p, face));
    r.k = run < 0 ? -1 : (run + 5) / bay;
    int e = otMin(otMax(run - r.k * bay, 0), flex);
    if (r.k == 0 && p.round_ != 0) e = run;
    else if (r.k == 0 && run > flex) r.k = -1;   /* too long for the corners' aisles, too short for a bay */
    r.from = (2 * r0 + e) * 8;
    r.to = len * 16 - (2 * r1 + e) * 8;
    return r;
}

/* A plate's rings and core: everything but what is drawn from the table. */
OT_FN OtPlate otShape(uint seed, int section, int a16, int b16, int cut16, int core) {
    OT_NEW(OtPlate, p)
    p.seed = seed; p.section = section;
    p.a16 = a16; p.b16 = b16; p.cut16 = cut16;
    p.cls = -1; p.reject = OT_R_THIN;
    p.core = core; p.rings = 0; p.wall = 0;
    p.longf = b16 > a16 ? 1 : 0;
    p.tBays = 0; p.tSide = 0;
    p.hall = 0; p.hallBays = 0; p.hallAt = 0;
    p.round_ = 0; p.ends16 = 0; p.party = 0; p.pf = -1; p.p0 = 0; p.p1 = 0; p.pin = 0;
    int thin = otMin(a16, b16), scheme = core >> 2, f = core & 3, cls = -1;
    if (scheme == OT_CORE_MID) {
        for (int c = 0; c < OT_RINGS; ++c) if (thin - 2 * otRing16(c) >= otCoreMin16(c)) cls = c;
        if (cls < 0) return p;
        p.rings = 85 * cls;
        if (otClear16(cls) < cut16) { p.reject = OT_R_CUT; return p; }
        if (otRun(p, 0).k > OT_MAX_BAYS || otRun(p, 1).k > OT_MAX_BAYS) { p.reject = OT_R_LONG; return p; }
        p.cls = cls; p.reject = OT_R_NONE;
        return p;
    }
    if (scheme >= OT_CORE_SCHEMES) return p;
    int r = otCoreRings(scheme), w = scheme >= OT_CORE_CORNER ? 3 : scheme >= OT_CORE_FACE ? 1 : 0;
    p.rings = ((r << (2 * f)) | (r >> (8 - 2 * f))) & 255;
    p.wall = ((w << f) | (w >> (4 - f))) & 15;
    if (a16 - otIn16(p, 1) - otIn16(p, 3) < otCoreMin16(0) || b16 - otIn16(p, 0) - otIn16(p, 2) < otCoreMin16(0)) return p;
    int most = 0;
    for (int g = 0; g < 4; ++g) {
        int k = otRun(p, g).k;
        if (k < 0) return p;
        most = otMax(most, k);
        if (otClear16(otClass(p, g)) < cut16) { p.reject = OT_R_CUT; return p; }
    }
    if (most == 0) return p;   /* nowhere for the lifts to open on */
    if (most > OT_MAX_BAYS) { p.reject = OT_R_LONG; return p; }
    p.cls = otClass(p, f + 2); p.reject = OT_R_NONE;
    return p;
}

/* The plate behind a facade, whichever way its core is chosen: the tower's own, or for OT_AUTO the first of these it has room for: in the
 * middle; against a long side; in a corner; or, on a part of a building, right across against the wall it shares with the rest.
 * Against such a wall where there is a choice, as it takes no glass. */
OT_FN OtPlate otShapeAt(uint seed, int section, OtFace f) {
    int thin = otMin(f.a16, f.b16);
    bool old = f.core != OT_AUTO || (f.round_ == 0 && thin >= 189);
    OtPlate p = otShape(seed ^ (OT_U(f.sub) * 0x9E3779B1u), section, f.a16, f.b16, f.cut16, old && f.core != OT_AUTO ? f.core : 0);
    p.party = f.party; p.pf = f.pf; p.p0 = f.p0; p.p1 = f.p1; p.pin = f.pin;
    if (old) {
        if (f.core == OT_AUTO && p.reject == OT_R_CUT && (p.rings & 3) == 2 && f.cut16 <= OT_DEEP16) { p.cls = 2; p.reject = OT_R_NONE; }
        return p;
    }
    p.cls = -1; p.reject = OT_R_THIN; p.wall = 0;
    if (f.round_ != 0) {
        int c = thin >= otDrumLeast16(2) ? 2 : thin >= otDrumLeast16(1) ? 1 : 0;
        if (thin < otDrumLeast16(0)) return p;
        if (thin > OT_DRUM_MOST16) { p.reject = OT_R_CUT; return p; }
        p.round_ = f.round_; p.core = 0; p.rings = 85 * c;
        OtRun r = otRun(p, 0);
        p.ends16 = otMax((thin * (f.round_ == 12 ? 375 : 411) + 1023) / 1024 - r.from / 16, 0);
        p.cls = c; p.reject = OT_R_NONE;
        return p;
    }
    uint h = hash3i(p.seed ^ 0x1A8Eu, section, 0, 0);
    int scheme = OT_CORE_MID3, at = 0, w = 0;
    if (thin < 157) {
        int pick = OT_I(h & 3u), want = -1;
        for (int g = 0; g < 4; ++g) if (((p.party >> ((pick + g) & 3)) & 1) != 0 && want < 0) want = (pick + g) & 3;
        if (thin < 112) {
            if (want < 0) return p;
            if (otLen16(p, want) < 112 || otLen16(p, want + 1) < 58) return p;
            scheme = OT_CORE_END3; at = want; w = 11;
        } else if (otMax(f.a16, f.b16) >= 157) {
            scheme = OT_CORE_FACE3; w = 1;
            at = p.longf + (pick & 2);
            if (((p.party >> p.longf) & 1) != 0 || p.pf == p.longf) at = p.longf;
            else if (((p.party >> (p.longf + 2)) & 1) != 0 || p.pf == p.longf + 2) at = p.longf + 2;
        } else {
            scheme = OT_CORE_CORNER3; w = 3;
            at = want < 0 ? pick : want;
        }
    }
    p.core = scheme * 4 + at; p.rings = 255;
    p.wall = ((w << at) | (w >> (4 - at))) & 15;
    if (otClear16(OT_SHALLOW) < f.cut16) { p.reject = OT_R_CUT; return p; }
    for (int g = 0; g < 4; ++g) {
        int k = otRun(p, g).k;
        if (k < 0) return p;
        if (k > OT_MAX_BAYS) { p.reject = OT_R_LONG; return p; }
    }
    p.cls = OT_SHALLOW; p.reject = OT_R_NONE;
    return p;
}

/* Is there a through piece for a stretch wt16 wide on a plate p16 deep? The pieces' own ranges (otFits), put together, so that the
 * plate can be planned without the table; floor_tiles.c checks that a piece fits wherever this says one does. A tower's lifts are
 * planned by it, its lobby's too, so it isn't widened when a change to the modules lets one fit more. */
OT_FN bool otStretch(int w, int p) {
    return (w >= 91 && w <= 115 && p >= 160 && p <= 230) ||
           (w >= 100 && w <= 126 && ((p >= 214 && p <= 307) || (p >= 320 && p <= 460))) ||
           (w >= 159 && w <= 201 && ((p >= 214 && p <= 307) || (p >= 427 && p <= 614))) ||
           (w >= 193 && w <= 244 && ((p >= 214 && p <= 300) || (p >= 344 && p <= 460)));
}

/* A plate, planned: its rings and core, the stretch some of its floors open, and where the lifts let you out. The game's
 * lobbies are planned round the same lifts (office_hall, floor_plate.c). */
OT_FN OtPlate otPlanned(OtPlate p) {
    if (p.cls < 0) return p;
    uint h = hash3i(p.seed ^ 0x1A80u, p.section, 0, 0);
    if (p.core >= 4 || p.round_ != 0 || p.party != 0 || p.pf >= 0) {
        /* the lifts open across from the core, a corner's or one leaning two ways on either side of it */
        int scheme = p.core >> 2, f = p.core + 2;
        if (scheme == OT_CORE_MID || scheme == OT_CORE_MID3) f += OT_I(h & 3u);
        else if (scheme != OT_CORE_FACE3 && scheme != OT_CORE_END3 && (scheme == OT_CORE_OFF2 || scheme >= OT_CORE_CORNER)) f += OT_I(h & 1u);
        p.hall = f & 3;
        for (int i = 1; i < 4 && otRun(p, p.hall).k < 1; ++i) p.hall = (f + i) & 3;
        if (otRun(p, p.hall).k < 1) p.hall = f & 3;   /* no bay on any: still a face the core leaves free */
        int k = otRun(p, p.hall).k;
        p.hallBays = k >= 4 || (p.round_ != 0 && k == 2) ? 2 : k > 0 ? 1 : 0;   /* not at one end of a drum's, where its glass turns away */
        if (p.round_ == 16 && k == 3) p.hallBays = 0;   /* nor one bay, as none beside it would clear the glass */
        p.hallAt = p.hallBays == 0 ? 0 : (k - p.hallBays) / 2;
        return p;
    }
    OtRun r = otRun(p, p.longf);
    int k = r.k, run = (r.to - r.from) / 16;
    p.hall = p.longf + 2 * OT_I(h & 1u);
    p.tSide = OT_I((h >> 1) & 1u);
    for (int m = otMin(4, k - 2); m >= 2 && p.tBays == 0; --m) if (otStretch(run * m / k, otMin(p.a16, p.b16))) p.tBays = m;
    /* the hall in the middle of the core's own stretch */
    int core_ = k - p.tBays, low = (p.tSide == 0) == (p.hall == p.longf) ? p.tBays : 0;
    p.hallBays = core_ >= 2 ? 2 : 1;
    p.hallAt = low + (core_ - p.hallBays) / 2;
    return p;
}
OT_FN OtPlate otPlan(uint seed, int section, int a16, int b16, int cut16, int core) {
    return otPlanned(otShape(seed, section, a16, b16, cut16, core));
}
/* A tower's lifts stand in banks, each with its own stretch of floors and its own place on the plate for the hall (EI9;
 * src/gen/building_lifts.c): 1 + the face it looks out of + 4 for a pair of lifts + 8 * its first bay; 0 the plate's own (floor_plate.h: OFFICE_HALL_CODE). */
OT_FN OtPlate otHallAt(OtPlate p, int code) {
    if (code > 0 && p.cls >= 0) { p.hall = (code - 1) & 3; p.hallBays = 1 + (((code - 1) >> 2) & 1); p.hallAt = (code - 1) >> 3; }
    return p;
}
OT_FN OtPlate otPlanAt(uint seed, int section, OtFace f) { return otHallAt(otPlanned(otShapeAt(seed, section, f)), f.hall); }

#endif
#if !defined(OT_SHAPE_ONLY) && !defined(TILE_RULES)
#define TILE_RULES

/* Does through piece q fit a stretch wt16 wide on a plate p16 deep? */
OT_FN bool otFits(OtPiece q, int wt16, int p16) {
    return wt16 >= q.wide0 && wt16 <= q.wide1 && p16 >= q.deep0 && p16 <= q.deep1;
}

OT_FN int otFitting(int wt16, int p16) {
    int first = otSlotFirst(OT_SLOT_THROUGH), count = otSlotCount(OT_SLOT_THROUGH), n = 0;
    for (int i = 0; i < count; ++i) if (otFits(otPiece(first + i), wt16, p16)) n++;
    return n;
}

/* Is this floor's stretch beside the core open from glass to glass? */
OT_FN bool otOpen(OtPlate p, int floorIdx) {
    return p.tBays > 0 && (hash3i(p.seed ^ 0x1A81u, p.section, floorIdx, 0) >> 8) % 100u < 60u;
}

/* That stretch, along face longf. */
OT_FN OtRun otOpenRun(OtPlate p) {
    OtRun r = otRun(p, p.longf);
    int t0 = p.tSide == 0 ? 0 : r.k - p.tBays, len = r.to - r.from, k = otMax(r.k, 1);
    r.to = r.from + len * (t0 + p.tBays) / k;
    r.from = r.from + len * t0 / k;
    r.k = p.tBays;
    return r;
}

/* The floor's light state, by the shares of floors in each (24-bit thresholds: after hours below c0, late
 * shift below c1, cleaners below c2, else screens). */
OT_FN int otState(OtPlate p, int floorIdx, uint c0, uint c1, uint c2) {
    uint s = hash_combine(hash3i(p.seed ^ 0x1A7Eu, p.section, floorIdx, 0), 2u) >> 8;
    return s < c0 ? 0 : s < c1 ? 1 : s < c2 ? 2 : 3;
}

/* The state a tile shows: the floor's. But on a late shift only some of a floor's tiles are at work, and those by the lifts:
 * the others are left dark but for their screens. */
OT_FN int otTileState(OtPlate p, int floorIdx, OtTile t, int state) {
    if (state != 1 || t.kind == OT_HALL) return state;
    return (hash3i(p.seed ^ 0x1A87u, p.section, floorIdx, t.key) >> 8) % 100u < 45u ? 1 : 3;
}

/* What a place round the ring draws its tile by: each floor takes the next in turn, from a start of the place's
 * own, so a tile seldom stands over its like. */
OT_FN uint otTurn(OtPlate p, int place, int floorIdx) {
    return (hash3i(p.seed ^ 0x1A86u, p.section, place, 0) >> 8) + OT_U(floorIdx);
}

/* How far past its ends the glass of a plate with that many sides may start to turn away. */
OT_FN int otClears(OtPiece q, int sides) { return sides == 16 ? q.turn16 : q.cut16; }

/* One of pieces [first, first + n): any, or only those with desks (work), by what it drew (h); not the one it follows if
 * there is another. least: how much of a cut (OtPiece.cut16) it must clear. */
OT_FN int otPick(int first, int n, bool work, uint h, int was, int least, int sides) {
    int m = 0;
    for (int i = 0; i < n; ++i) if ((!work || otPiece(first + i).desks > 0) && first + i != was && otClears(otPiece(first + i), sides) >= least) m++;
    if (m == 0 && work && least > 0) {   /* none with desks clears it */
        work = false;
        for (int i = 0; i < n; ++i) if (first + i != was && otClears(otPiece(first + i), sides) >= least) m++;
    }
    if (m == 0) return was >= first && was < first + n ? was : first + OT_I(h % OT_U(n));
    int k = OT_I(h % OT_U(m));
    for (int i = 0; i < n; ++i) {
        if ((work && otPiece(first + i).desks == 0) || first + i == was || otClears(otPiece(first + i), sides) < least) continue;
        if (k == 0) return first + i;
        k--;
    }
    return first;
}

/* The corner tiles for a vertex: its two faces' rings alike, or a deep one and a shallow. */
OT_FN int otCornerSlot(OtPlate p, int vertex) {
    int c = otClass(p, vertex);
    if (p.round_ != 0 || (c == 2 && p.cut16 > otClear16(2))) return OT_SLOT_ROUND + c;
    return c == otClass(p, vertex + 3) ? c * OT_CLASS_SLOTS + OT_SLOT_CORNER : OT_SLOT_UNEVEN;
}

/* Does its module lie with its x along the face that ends there (1), rather than the one that starts (0)? An uneven one lies
 * its long side along the face with the shallow ring; one with the core beside it, up to the glass, has it at its z's end,
 * where every corner tile can be shut off (floor_tiles.c). */
OT_FN int otCornerMirror(OtPlate p, uint base, int vertex) {
    if (otClass(p, vertex) != otClass(p, vertex + 3)) return otClass(p, vertex) == 0 ? 0 : 1;
    if (p.wall != 0 && otWall(p, vertex) != otWall(p, vertex + 3)) return otWall(p, vertex) ? 1 : 0;
    return OT_I(hash_combine(base, OT_U(vertex)) & 1u);
}

/* The corner tile at a vertex: in its own frame (its face starts there), or as the face that ends there sees it. */
OT_FN OtTile otCorner(OtPlate p, int floorIdx, int vertex, bool fromEnd) {
    uint base = hash3i(p.seed ^ 0x1A83u, p.section, floorIdx, 0) >> 8;
    OT_NEW(OtTile, t)
    t.kind = OT_CORNER;
    t.key = vertex;
    t.piece = -1;   /* round from vertex 0, no corner like the one before it */
    int slot = -1, first = 0, n = 0;
    int least = p.round_ != 0 ? p.a16 : p.cut16 > otClear16(2) ? OT_DRUM_MOST16 : p.cut16;   /* a round corner goes by how wide a drum it is for */
    for (int v = 0; v <= vertex; ++v) {
        int own = otCornerSlot(p, v);
        if (own != slot) {
            slot = own;
            first = otSlotFirst(slot);
            int count = otSlotCount(slot);
            n = 0;
            for (int i = 0; i < count; ++i) if (otPiece(first + i).cut16 >= least) n++;   /* those that clear the cut come first */
        }
        bool work = p.wall != 0 || p.round_ != 0 || p.party != 0 || p.pf >= 0 ? ((p.core >> 2) >= OT_CORE_CORNER && (p.core >> 2) < OT_CORE_SCHEMES) || OT_I(base & 3u) != v   /* fewer tiles to have desks on: all its corners, or all but one */
                                : ((OT_U(v) ^ base) & 1u) == 0u;
        t.piece = otPick(first, n, work, otTurn(p, 512 + v, floorIdx), t.piece, 0, 0);
    }
    t.mirror = otCornerMirror(p, base, vertex);
    t.at = vertex; t.bays = 0; t.pad = 0;
    int face = fromEnd ? (vertex + 3) & 3 : vertex;
    OtRun r = otRun(p, face);
    float len = OT_F(otLen16(p, face)) / 16.0f;
    t.lo = fromEnd ? OT_F(r.to) / 256.0f : 0.0f;
    t.hi = fromEnd ? len : OT_F(r.from) / 256.0f;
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
        int slot = otClass(p, face) * OT_CLASS_SLOTS + OT_SLOT_EDGE + size - 1, first = otSlotFirst(slot), count = otSlotCount(slot);
        now = otPick(first, count, ((OT_U(face + i) ^ (r >> 8)) & 1u) == 0u, otTurn(p, face * 64 + at, floorIdx), was, p.ends16, p.round_);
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

/* Where to ask otTileAt for the tile a ray goes into, from at (m) along a face len16 long, running v along it. Between
 * tiles the ray stands on their border, which need not be a whole 1/256 m: the next one on, or it stays in the tile it leaves. */
OT_FN int otOnward(float at, float v, int len16) {
    float u = at * 256.0f;
    return otMin(otMax(OT_I(v > 0.0f ? u + 0.96875f : u - 0.03125f), 0), len16 * 16);
}

/* The tile behind u (in 1/256 m, from the face's start) on a face of a floor. */
OT_FN OtTile otTileAt(OtPlate p, int floorIdx, int face, int uq) {
    OtRun r = otRun(p, face);
    int k = r.k;
    bool end = uq >= r.to;
    if (end || uq < r.from) return otCorner(p, floorIdx, end ? (face + 1) & 3 : face, end);   /* one call: a shader has each in full */
    OT_NEW(OtTile, t)
    if (k < 1) {   /* the core itself, which has no tile */
        t.kind = OT_SOLID; t.seen = OT_SEEN_FRONT; t.key = -1; t.piece = 0;
        t.mirror = 0; t.at = 0; t.bays = 0; t.pad = 0;
        t.ox = 0.0f; t.oz = 0.0f; t.xu = 1.0f; t.xz = 0.0f; t.zu = 0.0f; t.zz = 1.0f;
        t.lo = OT_F(r.from) / 256.0f; t.hi = OT_F(r.to) / 256.0f;
        return t;
    }
    int bay = otMin(otMax((uq - r.from) * k / (r.to - r.from), 0), k - 1), lo = 0, hi = k;
    float u0 = OT_F(r.from) / 256.0f, bayW = OT_F(r.to - r.from) / (256.0f * OT_F(k));
    bool isLong = (face & 1) == p.longf, open = isLong && otOpen(p, floorIdx);
    if (open) {
        bool low = (p.tSide == 0) == (face == p.longf);
        int t0 = low ? 0 : k - p.tBays, t1 = t0 + p.tBays;
        if (bay >= t0 && bay < t1) {
            /* the through tile, chosen as the canonical face (longf) would */
            int thin = otMin(p.a16, p.b16), wt16 = (r.to - r.from) / 16 * p.tBays / k, n = otFitting(wt16, thin);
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
    bool hall = false;
    if (face == p.hall) {
        int h0 = p.hallAt, h1 = h0 + p.hallBays;
        hall = bay >= h0 && bay < h1;
        if (hall) {
            int slot = otClass(p, face) * OT_CLASS_SLOTS + (p.hallBays == 2 ? OT_SLOT_HALL2 : OT_SLOT_HALL1), count = otSlotCount(slot);
            uint h = hash3i(p.seed ^ 0x1A85u, p.section, floorIdx, 0);
            t.kind = OT_HALL;
            t.piece = otSlotFirst(slot) + OT_I(otTurn(p, 1025, floorIdx) % OT_U(count));
            t.mirror = OT_I(h & 1u);
            t.at = h0; t.bays = p.hallBays;
        } else if (bay < h0) {
            hi = h0;
        } else {
            lo = h1;
        }
    }
    if (!hall) t = otEdge(p, floorIdx, face, lo, hi, bay);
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
