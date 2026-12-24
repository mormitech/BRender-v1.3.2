#include "brender.h"
#include "priminfo.h"
#include "fpsetup.h"
#include "fpwork.h"
#include "work.h"
#include "common.h"

/*
 * Depth tested, linearly textured triangles for 8 bit textures of any size, after zb8awtm.asm.
 * u is in 16.16 pixels; v is the offset of the row in the texture, with its fraction kept apart.
 */

FORCE_INLINE uint32_t WRAP_U(uint32_t u, const int32_t width) {
    while ((int32_t)u < 0) {
        u += width;
    }
    while ((int32_t)u >= width) {
        u -= width;
    }
    return u;
}

FORCE_INLINE uint32_t WRAP_V(uint32_t v, const uint32_t size) {
    while ((int32_t)v < 0) {
        v += size;
    }
    while (v >= size) {
        v -= size;
    }
    return v;
}

FORCE_INLINE void HALF_TRIANGLE_ARBITRARY(uint32_t *minor_x, uint32_t d_minor_x, int32_t *half_count, const int lit, const int blend, const int backwards) {
    const uint8_t *texture = work.texture.base;
    const uint8_t *shade_table = work.shade_table;
    const uint8_t *blend_table = work.blend_table;
    const int32_t width = workspaceA.uUpperBound;
    const uint32_t size = work.texture.size;
    const uint32_t d_z = workspace.d_z_x;
    const uint32_t d_i = workspace.d_i_x;
    const uint32_t d_u = workspaceA.dux;
    const uint32_t d_v = workspaceA.dvx;
    const uint32_t d_v_carry = workspaceA.dvxc;
    const uint32_t d_v_f = workspaceA.dvxf;
    int32_t lines;

    for (lines = *half_count; lines >= 0; lines--) {
        int32_t x = (int32_t)((workspace.xm >> 16) - (*minor_x >> 16));
        uint32_t main_carry, v_carry;

        if (backwards ? x >= 0 : x <= 0) {
            uint8_t *colour_end = (uint8_t *)work.colour.base + (uint32_t)(workspace.scanAddress + (*minor_x >> 16));
            uint16_t *depth_end = (uint16_t *)((uint8_t *)work.depth.base + (uint32_t)(workspace.depthAddress + (*minor_x >> 16) * 2));
            uint32_t z = workspace.s_z;
            uint32_t i = workspace.s_i;
            uint32_t u = workspaceA.su;
            uint32_t v = workspaceA.sv;
            uint32_t v_f = workspaceA.svf;

            for (;;) {
                const uint16_t depth = (uint16_t)(z >> 16);
                if (depth <= depth_end[x]) {
                    uint32_t texel = texture[v + (u >> 16)];
                    if (texel != 0) {
                        if (lit) {
                            texel = shade_table[((i >> 8) & 0xff00) | texel];
                        }
                        if (blend) {
                            // blended pixels do not change the depth
                            texel = blend_table[((uint32_t)colour_end[x] << 8) | texel];
                        } else {
                            depth_end[x] = depth;
                        }
                        colour_end[x] = (uint8_t)texel;
                    }
                }
                if (x == 0) {
                    break;
                }
                if (backwards) {
                    v -= v_f < d_v_f ? d_v_carry : d_v;
                    v_f -= d_v_f;
                    u -= d_u;
                    z -= d_z;
                    i -= d_i;
                    x--;
                } else {
                    v_f += d_v_f;
                    v += v_f < d_v_f ? d_v_carry : d_v;
                    u += d_u;
                    z += d_z;
                    i += d_i;
                    x++;
                }
                v = WRAP_V(v, size);
                u = WRAP_U(u, width);
            }
        }

        workspace.xm_f += workspace.d_xm_f;
        main_carry = workspace.xm_f < workspace.d_xm_f;
        if (main_carry) {
            workspaceA.svf += workspaceA.dvy1f;
            v_carry = workspaceA.svf < workspaceA.dvy1f;
            workspaceA.sv += v_carry ? workspaceA.dvy1c : workspaceA.dvy1;
            workspaceA.su += workspaceA.duy1;
            workspace.s_z += workspace.d_z_y_1;
            workspace.s_i += workspace.d_i_y_1;
        } else {
            workspaceA.svf += workspaceA.dvy0f;
            v_carry = workspaceA.svf < workspaceA.dvy0f;
            workspaceA.sv += v_carry ? workspaceA.dvy0c : workspaceA.dvy0;
            workspaceA.su += workspaceA.duy0;
            workspace.s_z += workspace.d_z_y_0;
            workspace.s_i += workspace.d_i_y_0;
        }
        workspaceA.sv = WRAP_V(workspaceA.sv, size);
        workspaceA.su = WRAP_U(workspaceA.su, width);
        workspace.xm += workspace.d_xm;
        *minor_x += d_minor_x;
        workspace.scanAddress += work.colour.stride_b;
        workspace.depthAddress += work.depth.stride_b;
    }
    *half_count = lines;
}

FORCE_INLINE void TRIANGLE_ARBITRARY(const int lit, const int blend) {
    SETUP_START_ADDRESSES();
    workspace.xm_f = workspace.xm << 16;
    workspace.d_xm_f = workspace.d_xm << 16;

    if (workspace.flip == 0) {
        HALF_TRIANGLE_ARBITRARY(&workspace.x1, workspace.d_x1, &workspace.topCount, lit, blend, 0);
        HALF_TRIANGLE_ARBITRARY(&workspace.x2, workspace.d_x2, &workspace.bottomCount, lit, blend, 0);
    } else {
        HALF_TRIANGLE_ARBITRARY(&workspace.x1, workspace.d_x1, &workspace.topCount, lit, blend, 1);
        HALF_TRIANGLE_ARBITRARY(&workspace.x2, workspace.d_x2, &workspace.bottomCount, lit, blend, 1);
    }
}

void BR_ASM_CALL TriangleRender_ZT_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    if (TriangleSetup_ZT_ARBITRARY(v0, v1, v2) == FPSETUP_SUCCESS) {
        TRIANGLE_ARBITRARY(0, 0);
    }
}

void BR_ASM_CALL TriangleRender_ZTI_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    if (TriangleSetup_ZTI_ARBITRARY(v0, v1, v2) == FPSETUP_SUCCESS) {
        TRIANGLE_ARBITRARY(1, 0);
    }
}

void BR_ASM_CALL TriangleRender_ZTI_I8_D16_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
void BR_ASM_CALL TriangleRender_ZTIF_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
void BR_ASM_CALL TriangleRender_ZTIF_I8_D16_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
void BR_ASM_CALL TriangleRender_ZTIB_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
void BR_ASM_CALL TriangleRender_ZTIB_I8_D16_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
void BR_ASM_CALL TriangleRender_ZTIFB_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
void BR_ASM_CALL TriangleRender_ZTIFB_I8_D16_FLAT(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}

void BR_ASM_CALL TriangleRender_ZTF_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
void BR_ASM_CALL TriangleRender_ZTB_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    if (TriangleSetup_ZT_ARBITRARY(v0, v1, v2) == FPSETUP_SUCCESS) {
        TRIANGLE_ARBITRARY(0, 1);
    }
}
void BR_ASM_CALL TriangleRender_ZTFB_I8_D16(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    // Not implemented
    BrAbort();
}
