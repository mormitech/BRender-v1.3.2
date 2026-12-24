#include "brender.h"
#include "priminfo.h"
#include "fpsetup.h"
#include "pfpsetup.h"
#include "work.h"
#include "fpwork.h"
#include "common.h"

/*
 * Depth tested triangles with perspective, for 8 bit textures with a power of two size, after fti8pizp.asm.
 *
 * There is no division: u and v are kept as a fraction, u_num / q and v_num / q. The fraction is always
 * between 0 and 1, and the texture offset moves one texel whenever it would leave that range. How that is
 * checked depends on which way the fraction can go along a scanline:
 */
enum tScan_direction {
    eScan_direction_i, // only up
    eScan_direction_d, // only down
    eScan_direction_b  // both ways
};

// The version of BRender shipped with Carmageddon disabled perspective cheating for blended triangles
// (BRender v1.3.2 has perspective cheating enabled except for fogged triangles): they use the NOCHEAT setup

// The perspective setup found that a linear triangle will do
void BR_ASM_CALL TriangleRender_ZT_I8_D16_POW2(brp_block *block, int pow2, int skip_setup, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);
void BR_ASM_CALL TriangleRender_ZTI_I8_D16_POW2(brp_block *block, int pow2, int skip_setup, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);

// A texture offset has the texel's u in the low byte (moved up so that it wraps by itself) and v in the next byte
typedef struct tSize_specific_params {
    int pre;       // shift left to get there
    int u_step;    // one texel
    int post1;     // and back again
    uint32_t post2;
} tSize_specific_params;

static const tSize_specific_params size_specific_params[] = {
    { 3, 8, 3, 0x03ff },     // 32x32
    { 2, 4, 2, 0x0fff },     // 64x64
    { 1, 2, 2, 0x3fff },     // 128x128. The assembly has post1 = 1 here
    { 0, 1, 0, 0xffffffff }, // 256x256
};

FORCE_INLINE uint32_t MOVE_U(uint32_t offset, int step) {
    return (offset & ~0xffu) | ((offset + step) & 0xff);
}

FORCE_INLINE uint32_t MOVE_V(uint32_t offset, int step) {
    return (offset & ~0xff00u) | ((offset + (uint32_t)step * 0x100) & 0xff00);
}

typedef struct tScanline {
    uint8_t *colour;
    uint16_t *depth;
    int32_t count; // pixels after the first one
    int32_t steps_left; // see MAX_TEXEL_STEPS
    uint32_t source;
    uint32_t z, d_z;
    uint32_t i, d_i;
    uint32_t q, d_q;
    uint32_t u, d_u;
    uint32_t v, d_v;
} tScanline;

// Brings a numerator back between 0 and q, and counts the texels that takes. The numerator's gradient is
// changed along with it. For `i` the numerator has one q less, so that its sign is the only thing to look at.
//
// On a very thin triangle the gradients are so large that q can end up at (or below) nothing. The original
// then went on for a very long time, or for ever. This many steps are allowed for a whole triangle (a few
// hundredths of a second) before the rest of it is given up. Nothing less than a freeze gets there.
#define MAX_TEXEL_STEPS (1 << 26)
#define COUNT_TEXEL                                             \
    if (--steps_left < 0) {                                     \
        s->steps_left = steps_left;                             \
        return;                                                 \
    }

#define FOLLOW_TEXEL(num, d_num, udirection, FORWARD, BACK)     \
    if ((udirection) == eScan_direction_i) {                    \
        while ((int32_t)num >= 0) {                             \
            COUNT_TEXEL FORWARD;                                \
            d_num -= d_q;                                       \
            num -= q;                                           \
        }                                                       \
    } else if ((udirection) == eScan_direction_d) {             \
        if ((int32_t)num < 0) {                                 \
            do {                                                \
                COUNT_TEXEL BACK;                               \
                d_num += d_q;                                   \
                num += q;                                       \
            } while (num >= q);                                 \
        }                                                       \
    } else if ((int32_t)num < 0) {                              \
        do {                                                    \
            COUNT_TEXEL BACK;                                   \
            d_num += d_q;                                       \
            num += q;                                           \
        } while ((int32_t)num < 0);                             \
    } else {                                                    \
        while ((int32_t)num >= (int32_t)q) {                    \
            COUNT_TEXEL FORWARD;                                \
            d_num -= d_q;                                       \
            num -= q;                                           \
        }                                                       \
    }

FORCE_INLINE void SCANLINE_ZPT(tScanline *s, const tSize_specific_params *size, const int lit, const int blend, const int backwards, const int u_direction, const int v_direction) {
    const uint8_t *texture = work.texture.base;
    const uint8_t *shade_table = work.shade_table;
    const uint8_t *blend_table = work.blend_table;
    const int pre = size->pre, u_step = size->u_step, post1 = size->post1;
    const uint32_t post2 = size->post2;
    const uint32_t d_z = s->d_z, d_i = s->d_i, d_q = s->d_q;
    uint8_t *colour = s->colour;
    uint16_t *depth = s->depth;
    int32_t count = s->count;
    uint32_t source = s->source;
    uint32_t z = SWAP_HALVES(s->z);
    uint32_t i = s->i;
    uint32_t q = s->q;
    uint32_t u = s->u, d_u = s->d_u;
    uint32_t v = s->v, d_v = s->d_v;
    int32_t steps_left = s->steps_left;

    if (u_direction == eScan_direction_i) {
        u -= q;
        d_u -= d_q;
    }
    if (v_direction == eScan_direction_i) {
        v -= q;
        d_v -= d_q;
    }

    for (;;) {
        if ((uint16_t)z <= *depth) {
            uint32_t texel = texture[source];
            if (texel != 0) {
                if (lit) {
                    texel = shade_table[((i >> 8) & 0xff00) | texel];
                }
                if (blend) {
                    // blended pixels do not change the depth
                    texel = blend_table[((uint32_t)*colour << 8) | texel];
                } else {
                    *depth = (uint16_t)z;
                }
                *colour = (uint8_t)texel;
            }
        }
        if (count-- == 0) {
            s->steps_left = steps_left;
            return;
        }

        z = STEP_SWAPPED(z, d_z, backwards);
        source <<= pre;
        if (backwards) {
            colour--;
            depth--;
            i -= d_i;
            q -= d_q;
            u -= d_u;
        } else {
            colour++;
            depth++;
            i += d_i;
            q += d_q;
            u += d_u;
        }
        FOLLOW_TEXEL(u, d_u, u_direction, source = MOVE_U(source, u_step), source = MOVE_U(source, -u_step))
        v = backwards ? v - d_v : v + d_v;
        FOLLOW_TEXEL(v, d_v, v_direction, source = MOVE_V(source, 1), source = MOVE_V(source, -1))
        source = (source >> post1) & post2;
    }
}

// Signed: does `a` go up faster than `b`, in the direction that the scanline is drawn?
FORCE_INLINE int GREATER(uint32_t a, uint32_t b, const int backwards) {
    return backwards ? (int32_t)a < (int32_t)b : (int32_t)a > (int32_t)b;
}

FORCE_INLINE void DRAW_SCANLINE_ZPT(tScanline *s, const tSize_specific_params *size, const int lit, const int blend, const int backwards) {
    const int u_up = GREATER(s->d_u, 0, backwards);
    const int v_up = GREATER(s->d_v, 0, backwards);

    // When q goes down, u / q can go up although u goes down
    if (GREATER(0, s->d_q, backwards)
        && ((!u_up && GREATER(s->d_u, s->d_q, backwards)) || (!v_up && GREATER(s->d_v, s->d_q, backwards)))) {
        SCANLINE_ZPT(s, size, lit, blend, backwards, eScan_direction_b, eScan_direction_b);
    } else if (u_up) {
        if (v_up) {
            SCANLINE_ZPT(s, size, lit, blend, backwards, eScan_direction_i, eScan_direction_i);
        } else {
            SCANLINE_ZPT(s, size, lit, blend, backwards, eScan_direction_i, eScan_direction_d);
        }
    } else {
        if (v_up) {
            SCANLINE_ZPT(s, size, lit, blend, backwards, eScan_direction_d, eScan_direction_i);
        } else {
            SCANLINE_ZPT(s, size, lit, blend, backwards, eScan_direction_d, eScan_direction_d);
        }
    }
}

FORCE_INLINE void HALF_TRIANGLE_ZPT(tScanline *s, uint32_t x_end, uint32_t d_x_end, int32_t lines, const tSize_specific_params *size, const int lit, const int blend, const int backwards) {
    for (; lines >= 0 && s->steps_left >= 0; lines--) {
        const int32_t x = workspace.xm & 0xffff;
        const int32_t end = x_end >> 16;
        uint32_t xm;

        if (backwards ? x >= end : x <= end) {
            // Bring u and v between 0 and q, by whole texels
            const int32_t q = work.pq.current;
            const uint32_t d_q = work.pq.grad_x, d_q_y = work.pq.d_nocarry;
            uint32_t source = s->source << size->pre;
            uint32_t p = work.pu.current, d_p = work.pu.grad_x, d_p_y = work.pu.d_nocarry;

            if ((int32_t)p >= q) {
                do {
                    source = MOVE_U(source, size->u_step);
                    d_p -= d_q;
                    d_p_y -= d_q_y;
                    p -= q;
                } while ((int32_t)p >= q && --s->steps_left >= 0);
            } else {
                while ((int32_t)p < 0 && --s->steps_left >= 0) {
                    source = MOVE_U(source, -size->u_step);
                    d_p += d_q;
                    d_p_y += d_q_y;
                    p += q;
                }
            }
            work.pu.current = p;
            work.pu.grad_x = d_p;
            work.pu.d_nocarry = d_p_y;
            s->u = p;
            s->d_u = d_p;

            p = work.pv.current;
            d_p = work.pv.grad_x;
            d_p_y = work.pv.d_nocarry;
            if ((int32_t)p >= q) {
                do {
                    source = MOVE_V(source, 1);
                    d_p -= d_q;
                    d_p_y -= d_q_y;
                    p -= q;
                } while ((int32_t)p >= q && --s->steps_left >= 0);
            } else {
                while ((int32_t)p < 0 && --s->steps_left >= 0) {
                    source = MOVE_V(source, -1);
                    d_p += d_q;
                    d_p_y += d_q_y;
                    p += q;
                }
            }
            work.pv.current = p;
            work.pv.grad_x = d_p;
            work.pv.d_nocarry = d_p_y;
            s->v = p;
            s->d_v = d_p;

            s->source = (source >> size->post1) & size->post2;
            s->q = q;
            s->z = workspace.s_z;
            s->i = workspace.s_i;
            s->colour = (uint8_t *)work.colour.base + (uint32_t)(workspace.scanAddress + x);
            s->depth = (uint16_t *)((uint8_t *)work.depth.base + (uint32_t)(workspace.depthAddress + x * 2));
            s->count = backwards ? x - end : end - x;
            if (s->steps_left < 0) {
                return;
            }
            DRAW_SCANLINE_ZPT(s, size, lit, blend, backwards);
        }

        workspace.scanAddress += work.colour.stride_b;
        workspace.depthAddress += work.depth.stride_b;
        x_end += d_x_end;
        work.pu.current = (uint32_t)work.pu.current + work.pu.d_nocarry;
        work.pv.current = (uint32_t)work.pv.current + work.pv.d_nocarry;
        xm = workspace.xm + workspace.d_xm;
        if (xm < workspace.d_xm) {
            // the main edge moves one more pixel
            xm++;
            work.pq.current = (uint32_t)work.pq.current + work.pq.d_carry;
            work.pu.current = (uint32_t)work.pu.current + work.pu.grad_x;
            work.pv.current = (uint32_t)work.pv.current + work.pv.grad_x;
            workspace.s_z += workspace.d_z_y_1;
            workspace.s_i += workspace.d_i_y_1;
        } else {
            work.pq.current = (uint32_t)work.pq.current + work.pq.d_nocarry;
            workspace.s_z += workspace.d_z_y_0;
            workspace.s_i += workspace.d_i_y_0;
        }
        workspace.xm = xm;
    }
}

// Both halves, after the setup
FORCE_INLINE void TRIANGLE_ZPT(int pow2, const int lit, const int blend) {
    const tSize_specific_params *size = &size_specific_params[pow2 - 5];
    const uint32_t mask = (1u << pow2) - 1;
    tScanline s;

    SETUP_START_ADDRESSES();
    workspace.xm = SWAP_HALVES(workspace.xm);
    workspace.d_xm = SWAP_HALVES(FIX_GRADIENT_CARRY(workspace.d_xm));
    s.d_z = SWAP_HALVES(FIX_GRADIENT_CARRY(workspace.d_z_x));
    s.d_i = FIX_GRADIENT_CARRY(workspace.d_i_x);
    s.d_q = work.pq.grad_x;
    s.steps_left = MAX_TEXEL_STEPS;
    s.source = ((uint32_t)work.awsl.v_current & mask) << pow2 | ((uint32_t)work.awsl.u_current & mask);

    if (work.tsl.direction == 0) {
        HALF_TRIANGLE_ZPT(&s, workspace.x1, workspace.d_x1, workspace.topCount, size, lit, blend, 0);
        HALF_TRIANGLE_ZPT(&s, workspace.x2, workspace.d_x2, workspace.bottomCount, size, lit, blend, 0);
    } else {
        HALF_TRIANGLE_ZPT(&s, workspace.x1, workspace.d_x1, workspace.topCount, size, lit, blend, 1);
        HALF_TRIANGLE_ZPT(&s, workspace.x2, workspace.d_x2, workspace.bottomCount, size, lit, blend, 1);
    }
}

// One copy of the code for each kind; the size is looked up
static void TRIANGLE_ZPT_PLAIN(int pow2) {
    TRIANGLE_ZPT(pow2, 0, 0);
}

static void TRIANGLE_ZPTI(int pow2) {
    TRIANGLE_ZPT(pow2, 1, 0);
}

static void TRIANGLE_ZPTB(int pow2) {
    TRIANGLE_ZPT(pow2, 0, 1);
}

void BR_ASM_CALL TriangleRender_ZPT_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    switch (TriangleSetup_ZPT(v0, v1, v2)) {
    case PFPSETUP_LINEAR:
        TriangleRender_ZT_I8_D16_POW2(block, 5, 1, v0, v1, v2);
        break;
    case PFPSETUP_PERSPECTIVE:
        TRIANGLE_ZPT_PLAIN(5);
        break;
    }
}

void BR_ASM_CALL TriangleRender_ZPT_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    switch (TriangleSetup_ZPT(v0, v1, v2)) {
    case PFPSETUP_LINEAR:
        TriangleRender_ZT_I8_D16_POW2(block, 6, 1, v0, v1, v2);
        break;
    case PFPSETUP_PERSPECTIVE:
        TRIANGLE_ZPT_PLAIN(6);
        break;
    }
}

void BR_ASM_CALL TriangleRender_ZPT_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    switch (TriangleSetup_ZPT(v0, v1, v2)) {
    case PFPSETUP_LINEAR:
        TriangleRender_ZT_I8_D16_POW2(block, 8, 1, v0, v1, v2);
        break;
    case PFPSETUP_PERSPECTIVE:
        TRIANGLE_ZPT_PLAIN(8);
        break;
    }
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    switch (TriangleSetup_ZPTI(v0, v1, v2)) {
    case PFPSETUP_LINEAR:
        TriangleRender_ZTI_I8_D16_POW2(block, 5, 1, v0, v1, v2);
        break;
    case PFPSETUP_PERSPECTIVE:
        TRIANGLE_ZPTI(5);
        break;
    }
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    switch (TriangleSetup_ZPTI(v0, v1, v2)) {
    case PFPSETUP_LINEAR:
        TriangleRender_ZTI_I8_D16_POW2(block, 6, 1, v0, v1, v2);
        break;
    case PFPSETUP_PERSPECTIVE:
        TRIANGLE_ZPTI(6);
        break;
    }
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    switch (TriangleSetup_ZPTI(v0, v1, v2)) {
    case PFPSETUP_LINEAR:
        TriangleRender_ZTI_I8_D16_POW2(block, 7, 1, v0, v1, v2);
        break;
    case PFPSETUP_PERSPECTIVE:
        TRIANGLE_ZPTI(7);
        break;
    }
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    switch (TriangleSetup_ZPTI(v0, v1, v2)) {
    case PFPSETUP_LINEAR:
        TriangleRender_ZTI_I8_D16_POW2(block, 8, 1, v0, v1, v2);
        break;
    case PFPSETUP_PERSPECTIVE:
        TRIANGLE_ZPTI(8);
        break;
    }
}

void BR_ASM_CALL TriangleRender_ZPTB_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    if (TriangleSetup_ZPT_NOCHEAT(v0, v1, v2) != PFPSETUP_EMPTY_TRIANGLE) {
        TRIANGLE_ZPTB(6);
    }
}

void BR_ASM_CALL TriangleRender_ZPTB_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    if (TriangleSetup_ZPT_NOCHEAT(v0, v1, v2) != PFPSETUP_EMPTY_TRIANGLE) {
        TRIANGLE_ZPTB(8);
    }
}

// Not implemented

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_32_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_64_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_128_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPT_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_256_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTI_I8_D16_1024_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPT_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_32_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTF_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_64_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTF_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_128_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTF_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_256_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTF_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIF_I8_D16_1024_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTF_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_32_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTB_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_64_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_128_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTB_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_256_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIB_I8_D16_1024_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTB_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_32_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTFB_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_64_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTFB_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_128_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTFB_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_256_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTFB_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTIFB_I8_D16_1024_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZPTFB_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
