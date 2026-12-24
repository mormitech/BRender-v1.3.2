#include "brender.h"
#include "fpsetup.h"
#include "fpwork.h"
#include "work.h"
#include "common.h"

// A depth tested half triangle of one colour, after zb8.asm
FORCE_INLINE void HALF_TRIANGLE_Z_I8_D16(uint32_t *minor_x, uint32_t d_minor_x, int32_t *half_count, const int backwards) {
    const uint32_t d_z = workspace.d_z_x;
    const uint8_t colour = workspace.colour & 0xff;
    int32_t lines;

    for (lines = *half_count; lines >= 0; lines--) {
        int32_t x = (int32_t)((workspace.xm >> 16) - (*minor_x >> 16));
        uint32_t carry;

        if (backwards ? x >= 0 : x <= 0) {
            uint8_t *colour_end = (uint8_t *)work.colour.base + (uint32_t)(workspace.scanAddress + (*minor_x >> 16));
            uint16_t *depth_end = (uint16_t *)((uint8_t *)work.depth.base + (uint32_t)(workspace.depthAddress + (*minor_x >> 16) * 2));
            uint32_t z = SWAP_HALVES(workspace.s_z);

            carry = 0;
            for (;;) {
                // The assembly compares all 32 bits, with the fraction from before the carry on both sides:
                // when the carry runs over into the fraction, the pixel is always behind (or in front)
                const uint32_t fraction = z & 0xffff0000;
                z = backwards ? z - carry : z + carry;
                if (z <= (fraction | depth_end[x])) {
                    depth_end[x] = (uint16_t)z;
                    colour_end[x] = colour;
                }
                if (x == 0) {
                    break;
                }
                if (backwards) {
                    carry = z < d_z;
                    z -= d_z;
                    x--;
                } else {
                    z += d_z;
                    carry = z < d_z;
                    x++;
                }
            }
        }

        workspace.xm_f += workspace.d_xm_f;
        {
            const uint32_t d_z_y = workspace.xm_f < workspace.d_xm_f ? workspace.d_z_y_1 : workspace.d_z_y_0;
            const uint32_t z = workspace.s_z + d_z_y;
            workspace.s_z = z + (z < d_z_y);
        }
        workspace.xm += workspace.d_xm;
        *minor_x += d_minor_x;
        workspace.scanAddress += work.colour.stride_b;
        workspace.depthAddress += work.depth.stride_b;
    }
    *half_count = lines;
}

void BR_ASM_CALL TriangleRender_Z_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    if (TriangleSetup_Z(v0, v1, v2) != FPSETUP_SUCCESS) {
        return;
    }
    SETUP_START_ADDRESSES();
    workspace.xm_f = workspace.xm << 16;
    workspace.d_xm_f = workspace.d_xm << 16;
    workspace.d_z_x = SWAP_HALVES(FIX_GRADIENT_CARRY(workspace.d_z_x));

    if (workspace.flip == 0) {
        HALF_TRIANGLE_Z_I8_D16(&workspace.x1, workspace.d_x1, &workspace.topCount, 0);
        HALF_TRIANGLE_Z_I8_D16(&workspace.x2, workspace.d_x2, &workspace.bottomCount, 0);
    } else {
        HALF_TRIANGLE_Z_I8_D16(&workspace.x1, workspace.d_x1, &workspace.topCount, 1);
        HALF_TRIANGLE_Z_I8_D16(&workspace.x2, workspace.d_x2, &workspace.bottomCount, 1);
    }
}

void BR_ASM_CALL TriangleRender_Z_I8_D16_ShadeTable(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
