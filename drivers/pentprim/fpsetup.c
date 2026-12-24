#include <stdint.h>
#include "../softrend/ddi/priminfo.h"
#include "fpsetup.h"
#include "fpwork.h"
#include "work.h"
#include <string.h>
#include "common.h"

/*
 * Triangle setup, after fpsetup.asm. The assembly ran on the FPU's stack; here each value has a name, and
 * each statement is one FPU operation in the original order, so that it rounds the same way: do not merge
 * or reorder them. A value that was copied on the FPU stack goes through a double.
 */

uint64_t  fconv_d16_12[2] = {0x04238000000000000, 0x04238000000010000};
uint64_t  fconv_d16_m[2]  = {0x04238000000010000, 0x04238000000000000};

float fp_one          = 1.0f;
float fp_two          = 2.0f;
float fp_four         = 4.0f;

uint32_t fp_conv_d   = 0x59C00000;
uint32_t fp_conv_d8  = 0x55C00000;
uint32_t fp_conv_d8r = 0x5DC00000;
uint32_t fp_conv_d16 = 0x51C00000;
uint32_t fp_conv_d24 = 0x4DC00000;
uint32_t fp_conv_d32 = 0x49C00000;

uint16_t fp_single_cw   = 0x107f;
uint16_t fp_double_cw   = 0x127f;
uint16_t fp_extended_cw = 0x137f;

int      sort_table_1[] = {1, 2, 0, 0, 0, 0, 2, 1};
int      sort_table_0[] = {0, 0, 0, 2, 1, 0, 1, 2};
int      sort_table_2[] = {2, 1, 0, 1, 2, 0, 0, 0};
uint32_t flip_table[8]  = {0x00000000, 0x80000000, 0x80000000, 0x00000000,
                           0x80000000, 0x00000000, 0x00000000, 0x80000000};


float                            temp;
double                         temporary_intensity;
struct workspace_t               workspace;
struct ArbitraryWidthWorkspace_t workspaceA;

// // FIXME: These are originally macros. Functions for now
//

// A screen coordinate (a positive float) to an integer, rounding down
FORCE_INLINE uint32_t COORD_TO_INT(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    return ((bits & 0x007fffff) | (1u << 23)) >> (((((127u + 23) << 23 | 0x07fffff) - bits) >> 23) & 31);
}

FORCE_INLINE uint32_t FLOAT_BITS(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    return bits;
}

FORCE_INLINE uint32_t LOW_DWORD(fp_real v) {
    fp64_t u;
    u.double_val = (double)v;
    return u.dword_low;
}

// Sorts the vertices and sets up the edges
int SETUP_FLOAT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2, tSorted_vertices *sorted, uint32_t *direction)
{
    const brp_vertex *top, *mid, *bot;
    uint32_t order, top_y, mid_y, bot_y, flip;
    fp_real dx1, dx2, dy1, dy2, area1, area2, area, iarea, dy1_a, dy2_a, dx1_a, dx2_a;
    fp_real dsy1, dsy2, dsy3, p, q, r, s, ex1, ex2, ex3, grad_top, grad_main, grad_bot, fdy_top, fdy_mid;
    fp_real x1, x2, xm;

    dx2 = (fp_real)v2->comp_f[C_SX] - v0->comp_f[C_SX];
    dx1 = (fp_real)v1->comp_f[C_SX] - v0->comp_f[C_SX];
    dy2 = (fp_real)v2->comp_f[C_SY] - v0->comp_f[C_SY];
    dy1 = (fp_real)v1->comp_f[C_SY] - v0->comp_f[C_SY];
    area1 = (double)dx1 * dy2;
    area2 = (double)dx2 * dy1;
    area = area1 - area2;
    iarea = fp_one / area;

    // sort the vertices by comparing the bits of the (positive) floats
    top_y = FLOAT_BITS(v0->comp_f[C_SY]);
    mid_y = FLOAT_BITS(v1->comp_f[C_SY]);
    bot_y = FLOAT_BITS(v2->comp_f[C_SY]);
    order = (uint32_t)(mid_y < top_y) << 2 | (uint32_t)(bot_y < top_y) << 1 | (uint32_t)(bot_y < mid_y);

    workspace.v0 = v0;
    workspace.v1 = v1;
    workspace.v2 = v2;
    sorted->top = workspace.v0_array[sort_table_0[order]];
    sorted->mid = workspace.v0_array[sort_table_1[order]];
    sorted->bot = workspace.v0_array[sort_table_2[order]];
    top = sorted->top;
    mid = sorted->mid;
    bot = sorted->bot;

    top_y = COORD_TO_INT(top->comp_f[C_SY]);
    mid_y = COORD_TO_INT(mid->comp_f[C_SY]);
    bot_y = COORD_TO_INT(bot->comp_f[C_SY]);

    dsy1 = fp_one;
    dsy2 = fp_one;
    if (top_y != mid_y) {
        dsy1 = (fp_real)mid->comp_f[C_SY] - top->comp_f[C_SY];
    } else if (top_y == bot_y) {
        workspace.topCount = -1;
        workspace.bottomCount = -1;
        return FPSETUP_EMPTY_TRIANGLE;
    }
    if (top_y == mid_y || mid_y != bot_y) {
        dsy2 = (fp_real)bot->comp_f[C_SY] - mid->comp_f[C_SY];
    }

    dy1_a = dy1 * iarea;
    dy2_a = dy2 * iarea;
    dx1_a = dx1 * iarea;
    dsy3 = (fp_real)bot->comp_f[C_SY] - top->comp_f[C_SY];
    dx2_a = dx2 * iarea;
    AS_FLOAT(workspace.iarea) = (float)iarea;
    AS_FLOAT(workspace.dx1_a) = (float)dx1_a;
    AS_FLOAT(workspace.dy2_a) = (float)dy2_a;
    AS_FLOAT(workspace.dx2_a) = (float)dx2_a;
    AS_FLOAT(workspace.dy1_a) = (float)dy1_a;

    // gradients of the three edges, with one division for all of them
    p = (double)dsy3 * dsy2;
    ex1 = (fp_real)mid->comp_f[C_SX] - top->comp_f[C_SX];
    q = (double)p * dsy1;
    ex2 = (fp_real)bot->comp_f[C_SX] - mid->comp_f[C_SX];
    r = fp_one / q;
    p = p * ex1;
    grad_top = p * r;
    ex3 = (fp_real)bot->comp_f[C_SX] - top->comp_f[C_SX];
    s = dsy1 * r;
    grad_bot = dsy3 * ex2;
    grad_main = dsy2 * ex3;
    grad_main = grad_main * s;
    grad_bot = grad_bot * s;

    workspace.t_y = top_y + 1;
    workspace.topCount = (int32_t)(mid_y - (top_y + 1));
    workspace.bottomCount = (int32_t)(bot_y - (mid_y + 1));
    workspace.flip = flip_table[order];
    flip = (workspace.flip ^ workspace.iarea) >> 31;
    *direction = flip;

    // x of each edge at its first scanline
    fdy_mid = (fp_real)(int32_t)(mid_y + 1) - mid->comp_f[C_SY];
    fdy_top = (fp_real)(int32_t)(top_y + 1) - top->comp_f[C_SY];
    x2 = fdy_mid * grad_bot;
    AS_FLOAT(workspace.t_dy) = (float)fdy_top;
    x1 = fdy_top * grad_top;
    x2 = x2 + mid->comp_f[C_SX];
    xm = (double)fdy_top * grad_main;
    x1 = x1 + top->comp_f[C_SX];
    xm = xm + top->comp_f[C_SX];

    // to 16.16, the edges on the right one pixel less
    workspace.d_x1 = LOW_DWORD(grad_top + FP_CONV_D16);
    workspace.d_xm = LOW_DWORD(grad_main + FP_CONV_D16);
    workspace.d_x2 = LOW_DWORD(grad_bot + FP_CONV_D16);
    workspace.x1 = LOW_DWORD(x1 + (flip ? FP_CONV_D16 + 1.0 : FP_CONV_D16));
    workspace.x2 = LOW_DWORD(x2 + (flip ? FP_CONV_D16 + 1.0 : FP_CONV_D16));
    workspace.xm = LOW_DWORD(xm + (flip ? FP_CONV_D16 : FP_CONV_D16 + 1.0));

    // distance from the top vertex to the first pixel, and the whole steps of the main edge
    AS_FLOAT(workspace.t_dx) = (float)((fp_real)((int32_t)workspace.xm >> 16) - top->comp_f[C_SX]);
    AS_FLOAT(workspace.xstep_0) = (float)((int32_t)workspace.d_xm >> 16);
    AS_FLOAT(workspace.xstep_1) = (float)(((int32_t)workspace.d_xm >> 16) + 1);
    return FPSETUP_SUCCESS;
}

// All the per-triangle work for one parameter: start value, and gradients along x and down the main edge
void SETUP_FLOAT_PARAM(int comp, const brp_vertex *top, fp64_t *s_p, fp64_t *d_p_x, double conv, int is_unsigned)
{
    const float v0 = workspace.v0->comp_f[comp];
    fp_real dp1, dp2, a, b, grad_x, grad_y, step_0, step_1, start, along_x, along_y;

    dp2 = (fp_real)workspace.v2->comp_f[comp] - v0;
    dp1 = (fp_real)workspace.v1->comp_f[comp] - v0;
    a = (double)dp2 * AS_FLOAT(workspace.dy1_a);
    b = (double)dp1 * AS_FLOAT(workspace.dy2_a);
    grad_x = b - a;
    a = dp2 * AS_FLOAT(workspace.dx1_a);
    b = dp1 * AS_FLOAT(workspace.dx2_a);
    grad_y = a - b;
    step_0 = (double)grad_x * AS_FLOAT(workspace.xstep_0);
    step_1 = (double)grad_x * AS_FLOAT(workspace.xstep_1);
    step_0 = step_0 + grad_y;
    step_1 = step_1 + grad_y;
    along_x = AS_FLOAT(workspace.t_dx) * grad_x;
    along_y = AS_FLOAT(workspace.t_dy) * grad_y;
    start = along_x + top->comp_f[comp];
    start = start + along_y;

    s_p->dword_low = LOW_DWORD(start + conv);
    s_p->dword_high = LOW_DWORD(step_1 + conv);
    d_p_x->dword_low = LOW_DWORD(grad_x + conv);
    d_p_x->dword_high = LOW_DWORD(step_0 + conv);
    if (is_unsigned) {
        s_p->dword_low ^= 0x80000000;
    }
}

void SETUP_START_ADDRESSES(void)
{
    workspace.scanAddress = work.colour.stride_b * (workspace.t_y - 1) - 1;
    workspace.depthAddress = work.depth.stride_b * (workspace.t_y - 1) - 2;
}

#define PARAM(comp, name, conv, is_unsigned) \
    SETUP_FLOAT_PARAM(comp, sorted.top, (fp64_t *)&workspace.s_##name##_double, (fp64_t *)&workspace.d_##name##_x_double, conv, is_unsigned)

// Keeps the fraction (8.24) and makes the integer part 0 or -1
FORCE_INLINE int32_t REMOVE_INTEGER_PART(uint32_t v)
{
    return (int32_t)((v & 0x80000000) ? v | 0xff000000 : v & 0xffffff);
}

FORCE_INLINE uint32_t MULTIPLY_UP(int32_t v, uint32_t dimension, double conv)
{
    fp_real t = (fp_real)v * (fp_real)(int32_t)dimension;
    return LOW_DWORD(t + conv);
}

// Textures of any size: u in 16.16 pixels, v as an offset of whole rows and a separate fraction
static void ARBITRARY_SETUP(void)
{
    const uint32_t w = work.texture.width_p, h = work.texture.height, stride = work.texture.stride_b;
    uint32_t sv, dvx, dvy0, dvy1;

    workspaceA.su = MULTIPLY_UP(workspace.s_u & 0xffffff, w, FP_CONV_D8R);
    workspaceA.dux = MULTIPLY_UP(REMOVE_INTEGER_PART(workspace.d_u_x), w, FP_CONV_D8R);
    workspaceA.duy0 = MULTIPLY_UP(REMOVE_INTEGER_PART(workspace.d_u_y_0), w, FP_CONV_D8R);
    workspaceA.duy1 = MULTIPLY_UP(REMOVE_INTEGER_PART(workspace.d_u_y_1), w, FP_CONV_D8R);
    sv = MULTIPLY_UP(workspace.s_v & 0xffffff, h, FP_CONV_D8R);
    dvx = MULTIPLY_UP(REMOVE_INTEGER_PART(workspace.d_v_x), h, FP_CONV_D8R);
    dvy0 = MULTIPLY_UP(REMOVE_INTEGER_PART(workspace.d_v_y_0), h, FP_CONV_D8R);
    dvy1 = MULTIPLY_UP(REMOVE_INTEGER_PART(workspace.d_v_y_1), h, FP_CONV_D8R);

    workspaceA.svf = sv << 16;
    workspaceA.dvxf = dvx << 16;
    workspaceA.dvy0f = dvy0 << 16;
    workspaceA.dvy1f = dvy1 << 16;
    workspaceA.sv = MULTIPLY_UP((int32_t)sv >> 16, stride, FP_CONV_D);
    workspaceA.dvx = MULTIPLY_UP((int32_t)dvx >> 16, stride, FP_CONV_D);
    workspaceA.dvy0 = MULTIPLY_UP((int32_t)dvy0 >> 16, stride, FP_CONV_D);
    workspaceA.dvy1 = MULTIPLY_UP((int32_t)dvy1 >> 16, stride, FP_CONV_D);
    workspaceA.dvy0c = workspaceA.dvy0 + stride;
    workspaceA.dvy1c = workspaceA.dvy1 + stride;
    workspaceA.dvxc = workspaceA.dvx + stride;

    workspaceA.uUpperBound = (int32_t)(w << 16);
    workspaceA.vUpperBound = work.texture.size;
    // rounding can put the start just past the edge
    if (workspaceA.sv >= workspaceA.vUpperBound) {
        workspaceA.sv -= work.texture.size;
    }
    if ((int32_t)workspaceA.su >= workspaceA.uUpperBound) {
        workspaceA.su -= workspaceA.uUpperBound;
    }
}

int TriangleSetup_Z(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2)
{
    tSorted_vertices sorted;

    workspace.colour = (LOW_DWORD(v0->comp_f[C_I] + FP_CONV_D16) >> 16) & 0xff;
    if (SETUP_FLOAT(v0, v1, v2, &sorted, &workspace.flip) != FPSETUP_SUCCESS) {
        return FPSETUP_EMPTY_TRIANGLE;
    }
    PARAM(C_SZ, z, FP_CONV_D16, 1);
    return FPSETUP_SUCCESS;
}

int TriangleSetup_ZI(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2)
{
    tSorted_vertices sorted;

    if (SETUP_FLOAT(v0, v1, v2, &sorted, &workspace.flip) != FPSETUP_SUCCESS) {
        return FPSETUP_EMPTY_TRIANGLE;
    }
    PARAM(C_SZ, z, FP_CONV_D16, 1);
    PARAM(C_I, i, FP_CONV_D16, 0);
    return FPSETUP_SUCCESS;
}

int TriangleSetup_ZT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2)
{
    tSorted_vertices sorted;

    if (SETUP_FLOAT(v0, v1, v2, &sorted, &workspace.flip) != FPSETUP_SUCCESS) {
        return FPSETUP_EMPTY_TRIANGLE;
    }
    PARAM(C_SZ, z, FP_CONV_D16, 1);
    PARAM(C_U, u, FP_CONV_D16, 0);
    PARAM(C_V, v, FP_CONV_D16, 0);
    return FPSETUP_SUCCESS;
}

int TriangleSetup_ZTI(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2)
{
    tSorted_vertices sorted;

    if (SETUP_FLOAT(v0, v1, v2, &sorted, &workspace.flip) != FPSETUP_SUCCESS) {
        return FPSETUP_EMPTY_TRIANGLE;
    }
    PARAM(C_SZ, z, FP_CONV_D16, 1);
    PARAM(C_U, u, FP_CONV_D16, 0);
    PARAM(C_V, v, FP_CONV_D16, 0);
    PARAM(C_I, i, FP_CONV_D16, 0);
    return FPSETUP_SUCCESS;
}

int TriangleSetup_ZT_ARBITRARY(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2)
{
    tSorted_vertices sorted;

    if (SETUP_FLOAT(v0, v1, v2, &sorted, &workspace.flip) != FPSETUP_SUCCESS) {
        return FPSETUP_EMPTY_TRIANGLE;
    }
    PARAM(C_SZ, z, FP_CONV_D16, 1);
    PARAM(C_U, u, FP_CONV_D24, 0);
    PARAM(C_V, v, FP_CONV_D24, 0);
    ARBITRARY_SETUP();
    return FPSETUP_SUCCESS;
}

int TriangleSetup_ZTI_ARBITRARY(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2)
{
    tSorted_vertices sorted;

    if (SETUP_FLOAT(v0, v1, v2, &sorted, &workspace.flip) != FPSETUP_SUCCESS) {
        return FPSETUP_EMPTY_TRIANGLE;
    }
    PARAM(C_SZ, z, FP_CONV_D16, 1);
    PARAM(C_U, u, FP_CONV_D24, 0);
    PARAM(C_V, v, FP_CONV_D24, 0);
    PARAM(C_I, i, FP_CONV_D16, 0);
    ARBITRARY_SETUP();
    return FPSETUP_SUCCESS;
}
