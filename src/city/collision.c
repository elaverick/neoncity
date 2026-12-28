#include "city_internal.h"

/* ===========================================================================
 * Everything near one chunk
 * ========================================================================= */

static void collide_building(BlockLayout *L, const Building *b, const BGraph *bg);
static int coll_begin(BlockLayout *L, int n);
static void collide_vendor(void *ctx, const VendorSpot *s, const Vendor *v);

static int touches(const ChunkGen *g, double x0, double z0, double x1, double z1, double pad) {
    return x1 + pad >= g->ox && x0 - pad <= g->ox + CHUNK_SIZE && z1 + pad >= g->oz && z0 - pad <= g->oz + CHUNK_SIZE;
}

static Barrier *barrier(BlockLayout *L, const ChunkGen *g, DVec2 a, DVec2 b, float half, int low) {
    if (L->nbarrier >= MAX_BARRIERS || !touches(g, fmin(a.x, b.x), fmin(a.z, b.z), fmax(a.x, b.x), fmax(a.z, b.z), 1.0)) return NULL;
    Barrier *r = &L->barrier[L->nbarrier++];
    r->a[0] = a.x; r->a[1] = a.z; r->b[0] = b.x; r->b[1] = b.z; r->half = half; r->y = 0.0f; r->low = (uint8_t)low;
    return r;
}

/* The roads' bridges touching the chunk: their decks' pieces and their
 * parapets (on the parapet's centre line, stopping feet up on the deck). */
static void road_decks_layout(BlockLayout *L, const ChunkGen *g) {
    RoadDeck d[MAX_ROAD_DECKS];
    int n = city_road_decks(g->ox, g->oz, g->ox + CHUNK_SIZE, g->oz + CHUNK_SIZE, d, MAX_ROAD_DECKS);
    for (int k = 0; k < n; ++k) {
        RoadDeckSpan *o = &L->rdeck[L->nrdeck++];
        o->a[0] = d[k].a.x; o->a[1] = d[k].a.z; o->b[0] = d[k].b.x; o->b[1] = d[k].b.z;
        o->half = d[k].edge; o->ya = d[k].ya; o->yb = d[k].yb;
        for (int side = -1; side <= 1; side += 2) {
            double off = side * (d[k].edge + 0.5 * ROAD_PARAPET_W);
            Barrier *r = barrier(L, g, dadd(d[k].a, dscale(d[k].na, off * d[k].wa)), dadd(d[k].b, dscale(d[k].nb, off * d[k].wb)),
                                 0.5f * ROAD_PARAPET_W, BARRIER_DECK);
            if (r) r->y = fminf(d[k].ya, d[k].yb);
        }
    }
}

/* The rivers' channels touching the chunk: their outlines, the decks over
 * them, their walls (low) and parapets (on the parapet's centre line). */
static void channels_layout(BlockLayout *L, const ChunkGen *g) {
    const PlanArea *pa = g->pa;
    if (!pa->nchannels) return;
    for (int k = 0; k < pa->nchannels && L->nchan < MAX_CHANNELS; ++k) {
        const PlanChannel *c = &pa->channels[k];
        if (!touches(g, c->x0, c->z0, c->x1, c->z1, 0.0)) continue;
        L->chanbuilt[L->nchan] = c->built;
        CurbPoly *o = &L->chan[L->nchan++];
        o->n = c->n;
        for (int i = 0; i < c->n; ++i) { o->v[i][0] = c->v[i].x; o->v[i][1] = c->v[i].z; }
    }
    ChannelWall *w = (ChannelWall *)malloc(sizeof(ChannelWall) * 512);
    Parapet *pp = (Parapet *)malloc(sizeof(Parapet) * 512);
    DeckPiece *dk = (DeckPiece *)malloc(sizeof(DeckPiece) * 64);
    if (!w || !pp || !dk) fatal("out of memory laying out a chunk");
    int nd = city_bridge_decks(pa, dk, 64);
    for (int i = 0; i < nd && L->ndeck < MAX_DECKS; ++i) {
        double x0 = 1e300, z0 = 1e300, x1 = -1e300, z1 = -1e300;
        for (int q = 0; q < dk[i].n; ++q) {
            x0 = fmin(x0, dk[i].v[q].x); x1 = fmax(x1, dk[i].v[q].x);
            z0 = fmin(z0, dk[i].v[q].z); z1 = fmax(z1, dk[i].v[q].z);
        }
        if (!touches(g, x0, z0, x1, z1, 0.0)) continue;
        CurbPoly *o = &L->deck[L->ndeck++];
        o->n = dk[i].n;
        for (int q = 0; q < dk[i].n; ++q) { o->v[q][0] = dk[i].v[q].x; o->v[q][1] = dk[i].v[q].z; }
    }
    int nw = city_channel_walls(pa, w, 512);
    for (int i = 0; i < nw; ++i) barrier(L, g, w[i].a, w[i].b, 0.0f, 1);
    int np = city_channel_parapets(pa, w, nw, pp, 512);
    for (int i = 0; i < np; ++i) {
        DVec2 o = dscale(pp[i].out, 0.5 * CHANNEL_PARAPET_W);
        barrier(L, g, dadd(pp[i].a, o), dadd(pp[i].b, o), 0.5f * CHANNEL_PARAPET_W, 0);
    }
    free(w); free(pp); free(dk);
}

void city_layout(int cx, int cz, BlockLayout *L) {
    const double P = CHUNK_SIZE;
    ChunkGen g;
    /* as far round the chunk as its street furniture needs (city_props) */
    chunk_gen_init(&g, cx, cz, PROPS_PLAN_PAD, PROPS_BUILD_PAD, PROPS_LAMP_PAD);
    memset(L, 0, sizeof(*L));
    L->cx = cx; L->cz = cz;
    L->density = plan_density((cx + 0.5) * P, (cz + 0.5) * P);
    for (int i = 0; i < g.nb && L->nbuild < MAX_BUILDINGS; ++i) {
        const Building *b = &g.bld[i];
        if (!chunk_gen_owns(&g, b->ox, b->oz)) continue;
        L->build[L->nbuild++] = *b;
        collide_building(L, b, chunk_gen_graph(&g, i));
    }
    /* HM3a: the houses whose rows' middles lie in the chunk: their walls, enclosed porches and porches' posts */
    chunk_gen_homes(&g);
    for (int ri = 0; ri < g.nhrow; ++ri) {
        if (!chunk_gen_owns_home(&g, ri)) continue;
        double hv[512][4][2];   /* (HM7b2: the yards' things too) */
        const int n = city_home_outlines(&g, ri, hv, 512, 1);
        for (int k = 0; k < n && coll_begin(L, 4); ++k)
            for (int c = 0; c < 4; ++c) { L->collv[L->ncollv][0] = hv[k][c][0]; L->collv[L->ncollv][1] = hv[k][c][1]; L->ncollv++; }
        /* HM7b1c: its gates and doors, which the walker opens (src/app/house_gates.c) */
        L->ngate += city_home_gates(&g, ri, &L->gate[L->ngate], MAX_HOUSE_GATES - L->ngate);
    }
    {   /* HM7b1a: Britain's gated entries across its back lanes' mouths: their posts; their leaves the walker opens (HM7b1c) */
        const int g0 = L->ngate;
        L->ngate += city_lane_gate_recs(&g, &L->gate[L->ngate], MAX_HOUSE_GATES - L->ngate);
        for (int i = g0; i < L->ngate; ++i)
            for (int s = 0; s < L->gate[i].nleaf && coll_begin(L, 4); ++s) {
                const GateLeaf *f = &L->gate[i].leaf[s];
                const double px = f->h[0] - f->a[0] * 0.07, pz = f->h[1] - f->a[1] * 0.07, r = 0.06;
                static const double C[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };
                for (int c = 0; c < 4; ++c) { L->collv[L->ncollv][0] = px + C[c][0] * r; L->collv[L->ncollv][1] = pz + C[c][1] * r; L->ncollv++; }
            }
    }
    {   /* HM8c: Sub-Saharan Africa's walls round its estates: each pier and panel a box */
        EstWallPiece *w = (EstWallPiece *)malloc(sizeof(EstWallPiece) * 256);
        if (!w) fatal("out of memory colliding walls");
        for (int bi = 0; bi < g.pa->nblocks; ++bi) {
            const Block *bk = &g.pa->blocks[bi];
            if (bk->zone != ZONE_RESIDENTIAL || bk->x1 < g.ox || bk->x0 > g.ox + P || bk->z1 < g.oz || bk->z0 > g.oz + P) continue;
            const int n = city_estate_walls(&g, bi, w, 256);
            for (int i = 0; i < n && coll_begin(L, 4); ++i) {
                double ox = -(w[i].bz - w[i].az), oz = w[i].bx - w[i].ax;
                const double l = hypot(ox, oz);
                if (l < 1e-6) continue;
                ox *= w[i].half / l; oz *= w[i].half / l;
                if ((w[i].bx - w[i].ax) * oz - (w[i].bz - w[i].az) * ox < 0.0) { ox = -ox; oz = -oz; }   /* (a negative turn, like every outer loop) */
                const double C[4][2] = { { w[i].ax + ox, w[i].az + oz }, { w[i].bx + ox, w[i].bz + oz }, { w[i].bx - ox, w[i].bz - oz }, { w[i].ax - ox, w[i].az - oz } };
                for (int c = 0; c < 4; ++c) { L->collv[L->ncollv][0] = C[c][0]; L->collv[L->ncollv][1] = C[c][1]; L->ncollv++; }
            }
        }
        free(w);
    }
    {   /* HM6c2: the street's poles, standing in the walker's way as a lamp's column does */
        double pz[64][3];
        const int np = city_home_poles(cx, cz, pz, 64);
        for (int i = 0; i < np && coll_begin(L, 4); ++i) {
            const double r = pz[i][2] + 0.02;
            static const double C[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };
            for (int c = 0; c < 4; ++c) { L->collv[L->ncollv][0] = pz[i][0] + C[c][0] * r; L->collv[L->ncollv][1] = pz[i][1] + C[c][1] * r; L->ncollv++; }
        }
    }
    for (int i = 0; i < g.nl && L->nlamps < MAX_LAMPS; ++i)
        if (chunk_gen_owns(&g, g.lamp[i].x, g.lamp[i].z)) L->lamp[L->nlamps++] = g.lamp[i];
    /* the street furniture standing in the chunk: bins, bollards, post boxes, signal poles, dumpsters */
    Prop *pr = (Prop *)malloc(sizeof(Prop) * MAX_PROPS);
    if (!pr) fatal("out of memory laying out a chunk");
    int np = city_props(&g, g.ox, g.oz, g.ox + P, g.oz + P, PROPS_GROUND, pr, MAX_PROPS);
    for (int i = 0; i < np; ++i) {
        double v[4][2];
        int n = prop_outline(&pr[i], v);
        if (!n || !coll_begin(L, n)) continue;
        for (int k = 0; k < n; ++k) { L->collv[L->ncollv][0] = v[k][0]; L->collv[L->ncollv][1] = v[k][1]; L->ncollv++; }
    }
    free(pr);
    {   /* SF2: the lane vaults' posts */
        CityVault *cv = (CityVault *)malloc(sizeof(CityVault) * 32);
        if (!cv) fatal("out of memory colliding vaults");
        const int nv = city_vendor_vaults(&g, g.ox, g.oz, g.ox + CHUNK_SIZE, g.oz + CHUNK_SIZE, cv, 32);
        for (int i = 0; i < nv; ++i)
            for (int side = 0; side < 2; ++side)
                for (int k = 0; k < cv[i].plan.npost[side]; ++k) {
                    const float x = cv[i].plan.post[side][k], z = side ? cv[i].plan.span - cv[i].plan.inset : cv[i].plan.inset;
                    double wx, wz;
                    vault_world(&cv[i], x, z, &wx, &wz);
                    if (wx < g.ox || wx >= g.ox + CHUNK_SIZE || wz < g.oz || wz >= g.oz + CHUNK_SIZE || !coll_begin(L, 4)) continue;
                    static const float C[4][2] = { { -0.12f, -0.12f }, { -0.12f, 0.12f }, { 0.12f, 0.12f }, { 0.12f, -0.12f } };
                    for (int c = 0; c < 4; ++c) {
                        vault_world(&cv[i], x + C[c][0], z + C[c][1], &L->collv[L->ncollv][0], &L->collv[L->ncollv][1]);
                        L->ncollv++;
                    }
                }
        free(cv);
    }
    /* the street vendors: last, so city_test can tell them apart (vcoll0) */
    L->vcoll0 = L->ncoll;
    city_vendors(&g, collide_vendor, L);
    L->bounded = g.pa->bounded;
    for (int i = 0; i < g.pa->ntowns && L->nground < MAX_GROUND; ++i) {
        const Poly *gp = &g.pa->ground[i];
        double x0, z0, x1, z1;
        poly_bounds(gp, &x0, &z0, &x1, &z1);
        if (x1 < g.ox || x0 > g.ox + P || z1 < g.oz || z0 > g.oz + P) continue;
        CurbPoly *c = &L->ground[L->nground++];
        c->n = gp->n;
        for (int k = 0; k < c->n; ++k) { c->v[k][0] = gp->v[k].x; c->v[k][1] = gp->v[k].z; }
    }
    channels_layout(L, &g);
    road_decks_layout(L, &g);
    for (int i = 0; i < g.pa->nblocks && L->ncurbs < MAX_CURBS; ++i) {
        const Block *bk = &g.pa->blocks[i];
        if (bk->x1 < g.ox || bk->x0 > g.ox + P || bk->z1 < g.oz || bk->z0 > g.oz + P) continue;
        CurbPoly *c = &L->curb[L->ncurbs++];
        c->n = bk->curb.n;
        for (int k = 0; k < c->n; ++k) { c->v[k][0] = bk->curb.v[k].x; c->v[k][1] = bk->curb.v[k].z; }
        DropKerb dk[MAX_FRAME_DROPS];
        int nd = city_chunk_block_drops(&g, i, dk, MAX_FRAME_DROPS);   /* HM7a: with the houses' crossovers, as streets.c cuts them */
        for (int d = 0; d < nd && L->ndrops < MAX_DROPS; ++d) {
            double x0 = 1e300, z0 = 1e300, x1 = -1e300, z1 = -1e300;
            for (int k = 0; k < dk[d].n; ++k) {
                x0 = fmin(x0, dk[d].v[k][0]); x1 = fmax(x1, dk[d].v[k][0]);
                z0 = fmin(z0, dk[d].v[k][1]); z1 = fmax(z1, dk[d].v[k][1]);
            }
            if (x1 >= g.ox && x0 <= g.ox + P && z1 >= g.oz && z0 <= g.oz + P) L->drop[L->ndrops++] = dk[d];
        }
    }
    chunk_gen_free(&g);
}

/* ===========================================================================
 * Collision: what stands at street level
 * ========================================================================= */

/* A street vendor (vendor_solids): its boxes, and its decks and steps as floors. */
static void collide_vendor(void *ctx, const VendorSpot *s, const Vendor *v) {
    BlockLayout *L = (BlockLayout *)ctx;
    VendorSolid so[VENDOR_SOLIDS_MAX];
    int n = vendor_solids(v, so, VENDOR_SOLIDS_MAX);
    for (int i = 0; i < n; ++i) {
        const float c[4][2] = { { so[i].x0, so[i].z0 }, { so[i].x0, so[i].z1 }, { so[i].x1, so[i].z1 }, { so[i].x1, so[i].z0 } };
        int at = L->ncollv;
        if (so[i].floor) {
            if (L->nfloor >= MAX_FLOORS || L->ncollv + 4 > MAX_COLL_VERTS) continue;
            FloorPoly *f = &L->floor[L->nfloor++];
            f->y = s->y + so[i].y;
            f->at.first = at; f->at.n = 4; f->at.holeFirst = 0; f->at.holeN = 0; f->at.hours = -1;
        } else if (!coll_begin(L, 4)) continue;
        else if (so[i].show == NB_SHOW_OPEN) L->coll[L->ncoll - 1].hours = so[i].hours;   /* SF4: stools, A-frame */
        for (int k = 0; k < 4; ++k) {
            vendor_spot_world(s, c[k][0], c[k][1], &L->collv[L->ncollv][0], &L->collv[L->ncollv][1]);
            L->ncollv++;
        }
    }
}

static int coll_begin(BlockLayout *L, int n) {
    if (L->ncoll >= MAX_COLL || L->ncollv + n > MAX_COLL_VERTS) return 0;
    CollPoly *c = &L->coll[L->ncoll++];
    c->first = L->ncollv; c->n = n; c->holeFirst = 0; c->holeN = 0; c->hours = -1;
    return 1;
}

static void coll_vertex(BlockLayout *L, const Building *b, float x, float z) {
    DVec2 w = to_world(b, x, z);
    L->collv[L->ncollv][0] = w.x; L->collv[L->ncollv][1] = w.z; L->ncollv++;
}

/* A box in the building frame, given as a frame rectangle of an interior. */
static void coll_frame_box(BlockLayout *BL, const Building *b, const ILayout *L, float x0, float z0, float x1, float z1) {
    float ax, az, bx, bz;
    interior_to_local(L, x0, z0, &ax, &az);
    interior_to_local(L, x1, z1, &bx, &bz);
    if (!coll_begin(BL, 4)) return;
    float lx0 = minf(ax, bx), lx1 = maxf(ax, bx), lz0 = minf(az, bz), lz1 = maxf(az, bz);
    coll_vertex(BL, b, lx0, lz0); coll_vertex(BL, b, lx0, lz1); coll_vertex(BL, b, lx1, lz1); coll_vertex(BL, b, lx1, lz0);
}

/* A box given in building-frame metres. */
static void coll_frame_box_local(BlockLayout *BL, const Building *b, float x0, float z0, float x1, float z1) {
    if (!coll_begin(BL, 4)) return;
    coll_vertex(BL, b, x0, z0); coll_vertex(BL, b, x0, z1); coll_vertex(BL, b, x1, z1); coll_vertex(BL, b, x1, z0);
}

/* The treads of the steps up to an opening from u0 to u1 along edge e of
 * grounded section s, as floors, where the sill is too high a step from the
 * sidewalk (entrance_risers; emit_walls draws them). */
static void add_steps(BlockLayout *BL, const Building *b, const BSection *s, const EdgeInfo *e, float u0, float u1) {
    DVec2 wa = to_world(b, e->ax + e->ex * u0, e->az + e->ez * u0), wc = to_world(b, e->ax + e->ex * u1, e->az + e->ez * u1);
    float ga = city_ground_y(wa.x, wa.z) - building_base(b) + SIDEWALK_HEIGHT, gc = city_ground_y(wc.x, wc.z) - building_base(b) + SIDEWALK_HEIGHT;
    float rise = s->y0 - minf(ga, gc);
    int nr = entrance_risers(rise);
    float ox = -e->ez, oz = e->ex;   /* out of the building */
    for (int t = 1; t < nr; ++t) {
        if (BL->nfloor >= MAX_FLOORS || BL->ncollv + 4 > MAX_COLL_VERTS) return;
        FloorPoly *f = &BL->floor[BL->nfloor++];
        f->y = building_base(b) + s->y0 - rise * (float)t / (float)nr;
        f->at.first = BL->ncollv; f->at.n = 4; f->at.holeFirst = 0; f->at.holeN = 0;
        float d0 = (float)(t - 1) * STEP_TREAD, d1 = (float)t * STEP_TREAD;
        coll_vertex(BL, b, e->ax + e->ex * u0 + ox * d0, e->az + e->ez * u0 + oz * d0);
        coll_vertex(BL, b, e->ax + e->ex * u1 + ox * d0, e->az + e->ez * u1 + oz * d0);
        coll_vertex(BL, b, e->ax + e->ex * u1 + ox * d1, e->az + e->ez * u1 + oz * d1);
        coll_vertex(BL, b, e->ax + e->ex * u0 + ox * d1, e->az + e->ez * u0 + oz * d1);
    }
}

/* A planned ground floor's envelope: solid 0.3 m in from the facade, open at
 * its openings, with the steps up to them where they need steps. */
static void collide_envelope(BlockLayout *BL, const Building *b, const BGraph *g, const Behind *bh) {
    const BSection *s = &g->sec[bh->si];
    const BLoop *loops[2] = { &s->foot.outer, &s->foot.hole };
    for (int li = 0; li < 2; ++li)
        for (int k = 0; k < loops[li]->n; ++k) {
            EdgeInfo e = edge_of(loops[li], k);
            float op[8][3];
            int nop = face_openings(g, bh, li, k, op, 8);
            for (int i = 0; i < nop; ++i)
                for (int j = i; j > 0 && op[j][0] < op[j - 1][0]; --j) { float t[3]; memcpy(t, op[j], sizeof(t)); memcpy(op[j], op[j - 1], sizeof(t)); memcpy(op[j - 1], t, sizeof(t)); }
            for (int i = 0; i < nop && bsec_grounded(s); ++i) {
                float u0 = maxf(0.0f, op[i][0]), u1 = minf(e.len, op[i][1]);
                if (u1 - u0 >= 1e-3f) add_steps(BL, b, s, &e, u0, u1);
            }
            float cur = 0.0f;
            for (int o = 0; o <= nop; ++o) {
                float u0 = cur, u1 = o < nop ? op[o][0] : e.len;
                if (o < nop) cur = maxf(cur, op[o][1]);
                if (u1 - u0 < 0.05f || !coll_begin(BL, 4)) continue;
                float ix = e.ez * 0.3f, iz = -e.ex * 0.3f;          /* 0.3 m in from the facade */
                coll_vertex(BL, b, e.ax + e.ex * u0, e.az + e.ez * u0);
                coll_vertex(BL, b, e.ax + e.ex * u1, e.az + e.ez * u1);
                coll_vertex(BL, b, e.ax + e.ex * u1 + ix, e.az + e.ez * u1 + iz);
                coll_vertex(BL, b, e.ax + e.ex * u0 + ix, e.az + e.ez * u0 + iz);
            }
        }
}

/* A box given as a frame rectangle of an arcology. */
static void coll_arc_box(BlockLayout *BL, const Building *b, const ALayout *A, ARect r) {
    float ax, az, bx, bz;
    arcology_to_local(A, r.x0, r.z0, &ax, &az);
    arcology_to_local(A, r.x1, r.z1, &bx, &bz);
    if (!coll_begin(BL, 4)) return;
    float lx0 = minf(ax, bx), lx1 = maxf(ax, bx), lz0 = minf(az, bz), lz1 = maxf(az, bz);
    coll_vertex(BL, b, lx0, lz0); coll_vertex(BL, b, lx0, lz1); coll_vertex(BL, b, lx1, lz1); coll_vertex(BL, b, lx1, lz0);
}

/* An arcology's concourse level is walked into through its portals: columns,
 * cores, stairs, block masses, stalls and street furniture are solid. */
static void collide_arcology(BlockLayout *BL, const Building *b, const BGraph *g, const ALayout *A) {
    Behind bh = { NULL, A, A->tier[0].section };
    collide_envelope(BL, b, g, &bh);
    for (int c = 0; c < A->ncol; ++c) {
        float h = A->col[c].size * 0.5f * 1.15f;
        coll_arc_box(BL, b, A, (ARect){ A->col[c].x - h, A->col[c].z - h, A->col[c].x + h, A->col[c].z + h });
    }
    coll_arc_box(BL, b, A, A->spine);
    for (int k = 0; k < A->ncore; ++k) coll_arc_box(BL, b, A, A->core[k].r);
    for (int k = 0; k < A->nstair; ++k) coll_arc_box(BL, b, A, A->stair[k].r);
    ARect *rc = (ARect *)malloc(sizeof(ARect) * 512);
    if (!rc) fatal("out of memory building collision");
    int n = arc_rects(A, 1u << AU_BLOCK, -1, rc, 512);
    for (int k = 0; k < n; ++k) coll_arc_box(BL, b, A, rc[k]);
    free(rc);
    for (int s = 0; s < A->nstall; ++s) {
        const AStall *st = &A->stall[s];
        ARect r = st->r;
        if (st->vendor) continue;   /* SF5: a kit bar's unit: the bar's solids (collide_vendor) */
        if (st->closed) { coll_arc_box(BL, b, A, r); continue; }
        if (st->facing == 0 || st->facing == 2) {
            coll_arc_box(BL, b, A, (ARect){ r.x0, r.z0, r.x0 + 0.1f, r.z1 });
            coll_arc_box(BL, b, A, (ARect){ r.x1 - 0.1f, r.z0, r.x1, r.z1 });
        } else {
            coll_arc_box(BL, b, A, (ARect){ r.x0, r.z0, r.x1, r.z0 + 0.1f });
            coll_arc_box(BL, b, A, (ARect){ r.x0, r.z1 - 0.1f, r.x1, r.z1 });
        }
    }
    /* SF5b: the halls' walls (a skin 4 cm thick behind them (clear of the sites beside them, an SF5a bar out over the colonnade along one): the stall units' backs aren't solid; the facade's its own), the mouths' piers,
     * the tables with their stools or benches (the bars are the vendors': collide_vendor) */
    AHallWall *wl = (AHallWall *)malloc(sizeof(AHallWall) * 1024);
    if (!wl) fatal("out of memory building collision");
    for (int h = 0; h < A->nfhall; ++h) {
        const AHall *H = &A->fhall[h];
        const int nw = arcology_hall_walls(A, h, wl, 1024);
        for (int k = 0; k < nw; ++k) {
            const AHallWall *w = &wl[k];
            if (w->other == AU_OUT) continue;
            if (w->other == AU_STALL && w->stall >= 0 && A->stall[w->stall].vendor) continue;   /* (a kit bar's unit: its solids) */
            /* (on a street the skin's inside: the ways of the bars out over it may run along the wall) */
            const float l0 = w->line, l1 = w->line + (arcology_public(w->other) ? 0.04f : -0.04f) * (float)(w->nx + w->nz);
            if (w->nz) coll_arc_box(BL, b, A, (ARect){ w->a0, minf(l0, l1), w->a1, maxf(l0, l1) });
            else       coll_arc_box(BL, b, A, (ARect){ minf(l0, l1), w->a0, maxf(l0, l1), w->a1 });
        }
        const int mx = H->facing == 0 || H->facing == 2;
        const float p1 = H->line + (H->facing == 0 || H->facing == 3 ? 1.0f : -1.0f) * AR_HALL_PIER;
        for (int k = 0; k < H->npier; ++k) {
            const float a = H->pier[k], hp = 0.5f * AR_HALL_PIER;
            if (mx) coll_arc_box(BL, b, A, (ARect){ a - hp, minf(H->line, p1), a + hp, maxf(H->line, p1) });
            else    coll_arc_box(BL, b, A, (ARect){ minf(H->line, p1), a - hp, maxf(H->line, p1), a + hp });
        }
        for (int k = 0; k < H->nseat; ++k) {
            const float *s = H->seat[k];
            const int alongZ = H->seating == AH_LONG && fabsf(sinf(s[2])) > 0.5f;
            const float hx = H->seating == AH_LONG ? (alongZ ? 0.77f : 1.2f) : 0.7f, hz = H->seating == AH_LONG ? (alongZ ? 1.2f : 0.77f) : 0.7f;
            coll_arc_box(BL, b, A, (ARect){ s[0] - hx, s[1] - hz, s[0] + hx, s[1] + hz });
        }
    }
    free(wl);
    for (int f = 0; f < A->nfix; ++f) {
        const AFix *x = &A->fix[f];
        if (x->y0 > 0.5f || x->y1 < 0.3f || x->type == AX_PUDDLE || x->type == AX_AWNING || x->type == AX_STEAM) continue;
        coll_arc_box(BL, b, A, (ARect){ x->x0, x->z0, x->x1, x->z1 });
    }
}

/* A thin wall along the building-frame segment (ax, az)-(bx, bz), `half` either side of it. */
static void coll_segment(BlockLayout *BL, const Building *b, float ax, float az, float bx, float bz, float half) {
    float dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz);
    if (len < 1e-4f || !coll_begin(BL, 4)) return;
    float ox = -dz / len * half, oz = dx / len * half;
    coll_vertex(BL, b, ax + ox, az + oz); coll_vertex(BL, b, bx + ox, bz + oz);
    coll_vertex(BL, b, bx - ox, bz - oz); coll_vertex(BL, b, ax - ox, az - oz);
}

/* A lobby's automatic doors: each recorded, in world terms, for src/app/doors.c,
 * which moves what moves of them and pushes the walker out of it; and what
 * stands still of a revolving door, its drum's walls (as emit_revolving draws
 * them), the glass flanking the way in to it and its post, solid here. */
static void collide_doors(BlockLayout *BL, const Building *b, const BGraph *g, const ILayout *L) {
    IAutoDoor dd[IE_MAX_DOORS];
    int nd = interior_auto_doors(g, L, dd, IE_MAX_DOORS);
    for (int k = 0; k < nd; ++k) {
        const IAutoDoor *d = &dd[k];
        if (BL->ndoor < MAX_LOBBY_DOORS) {
            LobbyDoor *o = &BL->door[BL->ndoor++];
            DVec2 c = to_world(b, d->cx, d->cz);
            o->key = d->key; o->type = d->type; o->leaves = d->leaves; o->outer = d->outer;
            o->c[0] = c.x; o->c[1] = c.z;
            o->a[0] = (float)(b->c * d->ax - b->s * d->az); o->a[1] = (float)(b->s * d->ax + b->c * d->az);
            o->n[0] = (float)(b->c * d->nx - b->s * d->nz); o->n[1] = (float)(b->s * d->nx + b->c * d->nz);
            o->width = d->width; o->height = d->height; o->y = building_base(b) + d->y0; o->radius = d->radius;
        }
        if (d->type != IE_REVOLVE) continue;
        float R = d->radius, front = R + IE_DRUM_GAP, span = PI_F / (float)d->leaves;
#define DRUM_AT(p, r, X, Z) do { X = d->cx + (r) * (-cosf(p) * d->nx + sinf(p) * d->ax); Z = d->cz + (r) * (-cosf(p) * d->nz + sinf(p) * d->az); } while (0)
        for (int side = -1; side <= 1; side += 2) {
            float p0 = (float)side * PI_F * 0.5f - span;
            for (int i = 0; i < 8; ++i) {
                float pa = p0 + 2.0f * span * (float)i / 8.0f, pb = p0 + 2.0f * span * (float)(i + 1) / 8.0f, ax, az, bx, bz;
                DRUM_AT(pa, R + 0.016f, ax, az);
                DRUM_AT(pb, R + 0.016f, bx, bz);
                coll_segment(BL, b, ax, az, bx, bz, 0.03f);
            }
            float s = (float)side * (R + 0.03f);
            coll_segment(BL, b, d->cx + d->ax * s - d->nx * front, d->cz + d->az * s - d->nz * front, d->cx + d->ax * s, d->cz + d->az * s, 0.03f);
        }
#undef DRUM_AT
        coll_frame_box_local(BL, b, d->cx - 0.07f, d->cz - 0.07f, d->cx + 0.07f, d->cz + 0.07f);
    }
}

/* EI5a: the lifts that go up to its towers' floors, recorded for src/app/lifts.c. Their shafts are solid here: whoever is in one is that
 * file's to keep. */
static void collide_lifts(BlockLayout *BL, const Building *b, const BGraph *g, const ILayout *L) {
    const int n0 = BL->nlift;
    for (int d = 0; d < L->ndoor; ++d) {
        LobbyLiftAt at;
        if (!lobby_lift(L, d, &at) || at.k >= 2 || at.bank >= 4) continue;
        LobbyLift *o = NULL;
        for (int k = n0; k < BL->nlift && !o; ++k) if (BL->lift[k].section == at.sec && BL->lift[k].bank == at.bank) o = &BL->lift[k];
        if (!o) {
            if (BL->nlift >= MAX_LOBBY_LIFTS) continue;
            const BBank *q[4];
            const int nq = bsec_banks(g, at.sec, q, 4);
            if (at.bank >= nq) continue;
            o = &BL->lift[BL->nlift++];
            memset(o, 0, sizeof(*o));
            o->ox = b->ox; o->oz = b->oz; o->section = at.sec;
            o->bank = at.bank; o->lo = q[at.bank]->lo; o->hi = q[at.bank]->hi;
            o->in[0] = (float)(b->c * at.n[0] - b->s * at.n[1]); o->in[1] = (float)(b->s * at.n[0] + b->c * at.n[1]);
            o->along[0] = (float)(b->c * at.a[0] - b->s * at.a[1]); o->along[1] = (float)(b->s * at.a[0] + b->c * at.a[1]);
            o->y = building_base(b) + L->floorY;
            o->top = bgen_top_floor(g, -1);
        }
        const DVec2 c = to_world(b, at.c[0], at.c[1]);
        o->c[at.k][0] = c.x; o->c[at.k][1] = c.z; o->key[at.k] = at.key;
        if (at.k >= o->n) o->n = at.k + 1;
    }
}

/* A lobby is walked into: its envelope (open at the entrance), partitions,
 * cores and furniture are solid, the rest of the floor is not. */
static void collide_interior(BlockLayout *BL, const Building *b, const BGraph *g, const ILayout *L) {
    Behind bh = { L, NULL, L->section };
    collide_envelope(BL, b, g, &bh);
    collide_doors(BL, b, g, L);
    collide_lifts(BL, b, g, L);
    IWall *w = (IWall *)malloc(sizeof(IWall) * 4096);
    int16_t (*rc)[4] = (int16_t (*)[4])malloc(sizeof(int16_t) * 4 * 512);
    if (!w || !rc) fatal("out of memory building collision");
    int n = interior_walls(L, w, 4096);
    for (int k = 0; k < n; ++k) {
        if (w[k].door) continue;
        float x0, z0, x1, z1;
        run_strip(&w[k], 0.1f, &x0, &z0, &x1, &z1);
        coll_frame_box(BL, b, L, x0, z0, x1, z1);
    }
    for (int r = 0; r < L->nreg; ++r) {
        if (L->reg[r].kind != IK_SOLID || !L->reg[r].cells) continue;
        int nr = region_rects(L, r, 0, rc, 512);
        for (int q = 0; q < nr; ++q)
            coll_frame_box(BL, b, L, L->gx0 + rc[q][0] * IN_CELL, L->gz0 + rc[q][1] * IN_CELL, L->gx0 + rc[q][2] * IN_CELL, L->gz0 + rc[q][3] * IN_CELL);
    }
    for (int f = 0; f < L->nfix; ++f)
        if (L->fix[f].y1 > 0.3f) coll_frame_box(BL, b, L, L->fix[f].x0, L->fix[f].z0, L->fix[f].x1, L->fix[f].z1);
    free(w);
    free(rc);
}

/* Section s's outline as a floor at frame height y (a lobby's or concourse's floor). */
static void add_floor(BlockLayout *L, const Building *b, const BSection *s, float y) {
    const BLoop *loops[2] = { &s->foot.outer, &s->foot.hole };
    if (L->nfloor >= MAX_FLOORS || L->ncollv + loops[0]->n + loops[1]->n > MAX_COLL_VERTS) return;
    FloorPoly *f = &L->floor[L->nfloor++];
    f->y = building_base(b) + y;
    f->at.first = L->ncollv; f->at.n = loops[0]->n;
    for (int k = 0; k < loops[0]->n; ++k) coll_vertex(L, b, loops[0]->x[k], loops[0]->z[k]);
    f->at.holeFirst = L->ncollv; f->at.holeN = loops[1]->n;
    for (int k = 0; k < loops[1]->n; ++k) coll_vertex(L, b, loops[1]->x[k], loops[1]->z[k]);
}

/* Ground floors, piers, cores and columns are solid; a planned lobby is walked
 * into, on its own floor. */
static void collide_building(BlockLayout *L, const Building *b, const BGraph *bg) {
    Interiors in;
    interiors_plan(b, bg, &in);
    for (int si = 0; si < bg->nsec; ++si) {
        const BSection *s = &bg->sec[si];
        if (s->y0 > SIDEWALK_HEIGHT + 0.5f || bsec_open(s)) continue;   /* under a rack or frame: its legs */
        const ILayout *il = interior_of(&in, si);
        if (il) { collide_interior(L, b, bg, il); add_floor(L, b, s, il->floorY); continue; }
        if (in.arc && in.arc->tier[0].section == si) { collide_arcology(L, b, bg, in.arc); add_floor(L, b, s, in.arc->floorY); continue; }
        const BLoop *loops[2] = { &s->foot.outer, &s->foot.hole };
        if (!coll_begin(L, loops[0]->n + loops[1]->n)) break;
        CollPoly *c = &L->coll[L->ncoll - 1];
        c->n = loops[0]->n;
        for (int k = 0; k < loops[0]->n; ++k) coll_vertex(L, b, loops[0]->x[k], loops[0]->z[k]);
        c->holeFirst = L->ncollv; c->holeN = loops[1]->n;
        for (int k = 0; k < loops[1]->n; ++k) coll_vertex(L, b, loops[1]->x[k], loops[1]->z[k]);
    }
    interiors_free(&in);
    /* the piers of a curtain wall's relief that reach the street (emit_relief) */
    for (int si = 0; si < bg->nsec; ++si) {
        const BLoop *l = &bg->sec[si].foot.outer;
        for (int k = 0; k < l->n && bsec_grounded(&bg->sec[si]); ++k) {
            float span[64][2], d = 0.0f;
            int np = relief_ground_piers(bg, si, k, span, &d, 64);
            EdgeInfo e = edge_of(l, k);
            float ox = -e.ez * d, oz = e.ex * d;   /* out of the building */
            for (int p = 0; p < np && coll_begin(L, 4); ++p) {
                float ua = span[p][0], ub = span[p][1];
                coll_vertex(L, b, e.ax + e.ex * ua + ox, e.az + e.ez * ua + oz);
                coll_vertex(L, b, e.ax + e.ex * ub + ox, e.az + e.ez * ub + oz);
                coll_vertex(L, b, e.ax + e.ex * ub, e.az + e.ez * ub);
                coll_vertex(L, b, e.ax + e.ex * ua, e.az + e.ez * ua);
            }
        }
    }
    for (int k = 0; k < bg->nsup; ++k) {
        const BSupport *sp = &bg->sup[k];
        if ((sp->type != SUP_COLUMN && sp->type != SUP_LEG) || sp->y0 > SIDEWALK_HEIGHT + 0.5f) continue;
        if (!coll_begin(L, 4)) break;
        float h = sp->size * 0.5f;
        float cx[4] = { -h, -h, h, h }, cz[4] = { -h, h, h, -h };   /* negative turn, like every outer loop */
        for (int q = 0; q < 4; ++q) coll_vertex(L, b, sp->x0 + cx[q], sp->z0 + cz[q]);
    }
    if (bgen_industrial(bg)) {   /* a plant's fence and its (shut) gate: a thin strip along each run */
        FenceRun run[INDUSTRY_MAX_FENCE];
        int nr = industry_fence(bg, run, INDUSTRY_MAX_FENCE);
        for (int i = 0; i < nr && coll_begin(L, 4); ++i) {
            const FenceRun *r = &run[i];
            float len = sqrtf((r->x1 - r->x0) * (r->x1 - r->x0) + (r->z1 - r->z0) * (r->z1 - r->z0));
            float ox = (r->z1 - r->z0) / len * 0.08f, oz = -(r->x1 - r->x0) / len * 0.08f;
            if ((r->x1 - r->x0) * oz - (r->z1 - r->z0) * ox < 0.0f) { ox = -ox; oz = -oz; }   /* a negative turn, like every outer loop */
            coll_vertex(L, b, r->x0 + ox, r->z0 + oz); coll_vertex(L, b, r->x1 + ox, r->z1 + oz);
            coll_vertex(L, b, r->x1 - ox, r->z1 - oz); coll_vertex(L, b, r->x0 - ox, r->z0 - oz);
        }
    }
}
