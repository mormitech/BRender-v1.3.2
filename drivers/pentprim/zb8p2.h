#ifndef ZB8P2_H
#define ZB8P2_H

/*
 * The inner loops of zb8p2unl.asm, zb8p2lit.asm and zb8p2ulb.asm: a depth tested, linearly textured half
 * triangle, for 8 bit textures with a power of two size. Included by the C file of each. `lit`, `blend` and
 * `backwards` are constants, so that the compiler makes one loop for each combination in use.
 */
#include "common.h"
#include "fpwork.h"
#include "work.h"

FORCE_INLINE void HALF_TRIANGLE_POW2(uint32_t *minor_x, uint32_t d_minor_x, int32_t *half_count, int pow2, const int lit, const int blend, const int backwards) {
    const uint8_t *texture = work.texture.base;
    const uint8_t *shade_table = work.shade_table;
    const uint8_t *blend_table = work.blend_table;
    const uint32_t colour_stride = work.colour.stride_b;
    const uint32_t depth_stride = work.depth.stride_b;
    const uint32_t d_z = workspace.d_z_x;
    const uint32_t d_i = workspace.d_i_x;
    const uint32_t d_u = workspace.d_u_x;
    const uint32_t d_v = workspace.d_v_x;
    const uint32_t d_xm = workspace.d_xm;
    const uint32_t d_xm_f = workspace.d_xm_f;
    const int v_shift = 16 - pow2;
    uint32_t start_z = workspace.s_z;
    uint32_t start_i = workspace.s_i;
    uint32_t start_u = workspace.s_u;
    uint32_t start_v = workspace.s_v;
    uint32_t xm = workspace.xm;
    uint32_t xm_f = workspace.xm_f;
    uint32_t x_end = *minor_x;
    uint32_t scan = workspace.scanAddress;
    uint32_t depth_scan = workspace.depthAddress;
    uint32_t u_mask, v_mask;
    int32_t lines = *half_count;

    MAKE_N_LOW_BIT_MASK(&u_mask, pow2);
    v_mask = u_mask << pow2;

    for (; lines >= 0; lines--) {
        // x counts up (or down) to 0, relative to the pixel at the end of the line
        int32_t x = (int32_t)((xm >> 16) - (x_end >> 16));

        if (backwards ? x >= 0 : x <= 0) {
            uint8_t *colour_end = (uint8_t *)work.colour.base + (uint32_t)(scan + (x_end >> 16));
            uint16_t *depth_end = (uint16_t *)((uint8_t *)work.depth.base + (uint32_t)(depth_scan + (x_end >> 16) * 2));
            uint32_t z = SWAP_HALVES(start_z);
            uint32_t i = start_i;
            uint32_t u = start_u;
            uint32_t v = start_v;

            for (;;) {
                if ((uint16_t)z <= depth_end[x]) {
                    uint32_t texel = texture[((u >> 16) & u_mask) | ((v >> v_shift) & v_mask)];
                    if (texel != 0) {
                        if (lit) {
                            texel = shade_table[((i >> 8) & 0xff00) | texel];
                        }
                        if (blend) {
                            texel = blend_table[((uint32_t)colour_end[x] << 8) | texel];
                        }
                        depth_end[x] = (uint16_t)z;
                        colour_end[x] = (uint8_t)texel;
                    }
                }
                if (x == 0) {
                    break;
                }
                z = STEP_SWAPPED(z, d_z, backwards);
                if (backwards) {
                    x--;
                    i -= d_i;
                    u -= d_u;
                    v -= d_v;
                } else {
                    x++;
                    i += d_i;
                    u += d_u;
                    v += d_v;
                }
            }
        }

        // next line: another gradient when the main edge moves one more pixel
        xm_f += d_xm_f;
        if (xm_f < d_xm_f) {
            start_z += workspace.d_z_y_1;
            start_u += workspace.d_u_y_1;
            start_v += workspace.d_v_y_1;
            if (lit) {
                start_i += workspace.d_i_y_1;
            }
        } else {
            start_z += workspace.d_z_y_0;
            start_u += workspace.d_u_y_0;
            start_v += workspace.d_v_y_0;
            if (lit) {
                start_i += workspace.d_i_y_0;
            }
        }
        xm += d_xm;
        x_end += d_minor_x;
        scan += colour_stride;
        depth_scan += depth_stride;
    }

    *half_count = lines;
    *minor_x = x_end;
    workspace.s_z = start_z;
    workspace.s_i = start_i;
    workspace.s_u = start_u;
    workspace.s_v = start_v;
    workspace.xm = xm;
    workspace.xm_f = xm_f;
    workspace.scanAddress = scan;
    workspace.depthAddress = depth_scan;
}

// Both halves, after the setup
FORCE_INLINE void TRIANGLE_POW2(int pow2, const int lit, const int blend) {
    SETUP_START_ADDRESSES();
    workspace.xm_f = workspace.xm << 16;
    workspace.d_xm_f = workspace.d_xm << 16;
    workspace.d_z_x = SWAP_HALVES(FIX_GRADIENT_CARRY(workspace.d_z_x));

    if (workspace.flip == 0) {
        HALF_TRIANGLE_POW2(&workspace.x1, workspace.d_x1, &workspace.topCount, pow2, lit, blend, 0);
        HALF_TRIANGLE_POW2(&workspace.x2, workspace.d_x2, &workspace.bottomCount, pow2, lit, blend, 0);
    } else {
        HALF_TRIANGLE_POW2(&workspace.x1, workspace.d_x1, &workspace.topCount, pow2, lit, blend, 1);
        HALF_TRIANGLE_POW2(&workspace.x2, workspace.d_x2, &workspace.bottomCount, pow2, lit, blend, 1);
    }
}

#endif
