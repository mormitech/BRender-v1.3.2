#include <stdint.h>
#include "../softrend/ddi/priminfo.h"
#include "fpsetup.h"
#include "pfpsetup.h"
#include "fpwork.h"
#include "work.h"
#include <math.h>
#include <string.h>
#include "common.h"

/*
 * Perspective triangle setup, after pfpsetup.asm. See fpsetup.c: one statement for each FPU operation.
 */

FORCE_INLINE uint32_t FLOAT_BITS(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    return bits;
}

// Index into the sort tables, from the bits of three positive floats
FORCE_INLINE uint32_t SORT_ORDER(float a, float b, float c) {
    const uint32_t ia = FLOAT_BITS(a), ib = FLOAT_BITS(b), ic = FLOAT_BITS(c);
    return (uint32_t)(ib < ia) << 2 | (uint32_t)(ic < ia) << 1 | (uint32_t)(ic < ib);
}

// Can the perspective be left out? Yes if w_range * screen_range < w_min * 4
static int SETUP_FLOAT_CHECK_PERSPECTIVE_CHEAT(const tSorted_vertices *sorted) {
    const brp_vertex *v[3];
    uint32_t order;
    fp_real x_range, y_range, range, w_min, w_range;

    v[0] = sorted->top;
    v[1] = sorted->mid;
    v[2] = sorted->bot;

    order = SORT_ORDER(v[0]->comp_f[C_SX], v[1]->comp_f[C_SX], v[2]->comp_f[C_SX]);
    y_range = (fp_real)v[2]->comp_f[C_SY] - v[0]->comp_f[C_SY];
    x_range = (fp_real)v[sort_table_2[order]]->comp_f[C_SX] - v[sort_table_0[order]]->comp_f[C_SX];
    range = (double)x_range - y_range;
    range = (FLOAT_BITS((float)range) & 0x80000000) ? y_range : x_range;

    order = SORT_ORDER(v[0]->comp_f[C_W], v[1]->comp_f[C_W], v[2]->comp_f[C_W]);
    w_min = v[sort_table_0[order]]->comp_f[C_W];
    w_range = (fp_real)v[sort_table_2[order]]->comp_f[C_W] - w_min;
    w_range = w_range * range;
    w_min = w_min * fp_four;
    return FLOAT_BITS((float)w_range) < FLOAT_BITS((float)w_min);
}

// The statements below were converted from the assembly's FPU stack operations by a program: t1, t2...
// are the values that were on the stack.
//
// With the pixel's q = 1/w scaled by all three w: q0 = w1*w2, q1 = w0*w2, q2 = w0*w1, and u' = u*q, v' = v*q
// (relative to a whole texel near the top vertex), each parameter p gets:
//   pdx = dp1 * dy2_a - dp2 * dy1_a
//   pdy = dp2 * dx1_a - dp1 * dx2_a
//   pdy_0 = pdy + xstep_0 * pdx
//   pstart = param_t + pdx * fdx + pdy * fdy
static void SETUP_FLOAT_UV_PERSPECTIVE(const tSorted_vertices *sorted) {
    const brp_vertex *top = sorted->top, *mid = sorted->mid, *bot = sorted->bot;
    float q0, q1, q2;
    uint32_t maxuv;

    const fp_real t1 = workspace.flip == 0 ? (fp_real)AS_FLOAT(workspace.iarea) : -(fp_real)AS_FLOAT(workspace.iarea);
    const fp_real t2 = mid->comp_f[C_SX];
    const fp_real t3 = t2 - top->comp_f[C_SX];
    const fp_real t4 = bot->comp_f[C_SX];
    const fp_real t5 = t4 - top->comp_f[C_SX];
    const fp_real t6 = t3 * t1;
    const fp_real t7 = mid->comp_f[C_SY];
    const fp_real t8 = t5 * t1;
    const fp_real t9 = t7 - top->comp_f[C_SY];
    const fp_real t10 = bot->comp_f[C_SY];
    const fp_real t11 = t10 - top->comp_f[C_SY];
    const fp_real t12 = t9 * t1;
    AS_FLOAT(workspace.dx1_a) = (float)t6;
    const fp_real t13 = t1 * t11;
    AS_FLOAT(workspace.dy1_a) = (float)t12;
    AS_FLOAT(workspace.dx2_a) = (float)t8;
    AS_FLOAT(workspace.dy2_a) = (float)t13;
    const fp_real t14 = top->comp_f[C_U];
    work.awsl.u_current = (int32_t)round((double)t14);
    const fp_real t15 = (int32_t)work.awsl.u_current;
    const fp_real t16 = top->comp_f[C_V];
    work.awsl.v_current = (int32_t)round((double)t16);
    const fp_real t17 = (int32_t)work.awsl.v_current;
    const fp_real t18 = mid->comp_f[C_W];
    const fp_real t19 = t18 * bot->comp_f[C_W];
    const fp_real t20 = top->comp_f[C_U];
    const fp_real t21 = t20 - t15;
    const fp_real t22 = top->comp_f[C_V];
    const fp_real t23 = t22 - t17;
    const fp_real t24 = (double)t19;
    q0 = (float)t24;
    const fp_real t25 = fabs((double)t24);
    const fp_real t26 = (double)t21;
    const fp_real t27 = fabs((double)t26);
    const fp_real t28 = t25 + t27;
    const fp_real t29 = (double)t23;
    const fp_real t30 = fabs((double)t29);
    const fp_real t31 = t28 + t30;
    const fp_real t32 = t21 * t19;
    const fp_real t33 = bot->comp_f[C_W];
    const fp_real t34 = t23 * t19;
    AS_FLOAT(maxuv) = (float)t31;
    const fp_real t35 = mid->comp_f[C_U];
    const fp_real t36 = t33 * top->comp_f[C_W];
    const fp_real t37 = t35 - t15;
    const fp_real t38 = mid->comp_f[C_V];
    const fp_real t39 = t38 - t17;
    const fp_real t40 = t37 * t36;
    const fp_real t41 = top->comp_f[C_W];
    const fp_real t42 = t39 * t36;
    q1 = (float)t36;
    const fp_real t43 = t41 * mid->comp_f[C_W];
    const fp_real t44 = bot->comp_f[C_U] - t15;
    const fp_real t45 = bot->comp_f[C_V] - t17;
    const fp_real t46 = AS_FLOAT(maxuv);
    const fp_real t47 = t44 * t43;
    q2 = (float)t43;
    const fp_real t48 = t45 * t43;
    const fp_real t49 = (double)t32;
    const fp_real t50 = fabs((double)t49);
    const fp_real t51 = t46 + t50;
    const fp_real t52 = (double)t34;
    const fp_real t53 = fabs((double)t52);
    const fp_real t54 = t51 + t53;
    const fp_real t55 = (double)t40;
    const fp_real t56 = fabs((double)t55);
    const fp_real t57 = t54 + t56;
    const fp_real t58 = (double)t42;
    const fp_real t59 = fabs((double)t58);
    const fp_real t60 = t57 + t59;
    const fp_real t61 = (double)t47;
    const fp_real t62 = fabs((double)t61);
    const fp_real t63 = t60 + t62;
    const fp_real t64 = (double)t48;
    const fp_real t65 = fabs((double)t64);
    const fp_real t66 = t63 + t65;
    const fp_real t67 = t42 - t34;
    const fp_real t68 = t48 - t34;
    const fp_real t69 = t40 - t32;
    const fp_real t70 = t47 - t32;
    AS_FLOAT(maxuv) = (float)t66;

    // Scale by 2^(28 - ceil(log2(maxuv))), so that no value overflows while rasterising
    if ((maxuv & 0x007fffff) != 0) {
        maxuv = (maxuv & 0xff800000) + (1 << 23);
    }
    maxuv = 0x8D000000 - maxuv;

    const fp_real t71 = (double)t69;
    const fp_real t72 = t71 * AS_FLOAT(workspace.dy2_a);
    const fp_real t73 = (double)t70;
    const fp_real t74 = t73 * AS_FLOAT(workspace.dy1_a);
    const fp_real t75 = t69 * AS_FLOAT(workspace.dx2_a);
    const fp_real t76 = t72 - t74;
    const fp_real t77 = t70 * AS_FLOAT(workspace.dx1_a);
    const fp_real t78 = AS_FLOAT(workspace.t_dx);
    const fp_real t79 = t78 * t76;
    const fp_real t80 = t77 - t75;
    const fp_real t81 = AS_FLOAT(workspace.t_dy);
    const fp_real t82 = t32 + t79;
    const fp_real t83 = t81 * t80;
    const fp_real t84 = (double)t76;
    const fp_real t85 = t82 + t83;
    const fp_real t86 = t84 * AS_FLOAT(workspace.xstep_0);
    const fp_real t87 = (double)t67;
    const fp_real t88 = t85 * AS_FLOAT(maxuv);
    const fp_real t89 = t80 + t86;
    const fp_real t90 = t76 * AS_FLOAT(maxuv);
    const fp_real t91 = t88 + FP_CONV_D;
    const fp_real t92 = t89 * AS_FLOAT(maxuv);
    const fp_real t93 = t90 + FP_CONV_D;
    work.pu.currentpix_double = (double)t91;
    const fp_real t94 = (double)t68;
    const fp_real t95 = t92 + FP_CONV_D;
    work.pu.grad_x_double = (double)t93;
    const fp_real t96 = t67 * AS_FLOAT(workspace.dy2_a);
    work.pu.d_carry_double = (double)t95;
    const fp_real t97 = t68 * AS_FLOAT(workspace.dy1_a);
    const fp_real t98 = t87 * AS_FLOAT(workspace.dx2_a);
    work.pu.current = work.pu.currentpix;
    work.pu.d_nocarry = work.pu.d_carry;
    const fp_real t99 = t94 * AS_FLOAT(workspace.dx1_a);
    const fp_real t100 = t96 - t97;
    const fp_real t101 = AS_FLOAT(workspace.t_dx);
    const fp_real t102 = t99 - t98;
    const fp_real t103 = t101 * t100;
    const fp_real t104 = AS_FLOAT(workspace.t_dy);
    const fp_real t105 = t104 * t102;
    const fp_real t106 = t34 + t103;
    const fp_real t107 = (double)t100;
    const fp_real t108 = t106 + t105;
    const fp_real t109 = t107 * AS_FLOAT(workspace.xstep_0);
    const fp_real t110 = t100 * AS_FLOAT(maxuv);
    const fp_real t111 = t102 + t109;
    const fp_real t112 = t108 * AS_FLOAT(maxuv);
    const fp_real t113 = t110 + FP_CONV_D;
    const fp_real t114 = t111 * AS_FLOAT(maxuv);
    const fp_real t115 = t112 + FP_CONV_D;
    const fp_real t116 = t114 + FP_CONV_D;
    work.pv.grad_x_double = (double)t113;
    work.pv.currentpix_double = (double)t115;
    work.pv.d_carry_double = (double)t116;
    work.pv.current = work.pv.currentpix;
    work.pv.d_nocarry = work.pv.d_carry;
    const fp_real t117 = q2;
    const fp_real t118 = t117 - q0;
    const fp_real t119 = q1;
    const fp_real t120 = t119 - q0;
    const fp_real t121 = (double)t118;
    const fp_real t122 = t121 * AS_FLOAT(workspace.dy1_a);
    const fp_real t123 = (double)t120;
    const fp_real t124 = t123 * AS_FLOAT(workspace.dy2_a);
    const fp_real t125 = AS_FLOAT(workspace.t_dx);
    const fp_real t126 = t118 * AS_FLOAT(workspace.dx1_a);
    const fp_real t127 = AS_FLOAT(workspace.t_dy);
    const fp_real t128 = t120 * AS_FLOAT(workspace.dx2_a);
    const fp_real t129 = t124 - t122;
    const fp_real t130 = q0;
    const fp_real t131 = t126 - t128;
    const fp_real t132 = (double)t129;
    const fp_real t133 = t132 * AS_FLOAT(workspace.xstep_0);
    const fp_real t134 = (double)t129;
    const fp_real t135 = t134 * AS_FLOAT(workspace.xstep_1);
    const fp_real t136 = t133 + t131;
    const fp_real t137 = t125 * t129;
    const fp_real t138 = t135 + t131;
    const fp_real t139 = t127 * t131;
    const fp_real t140 = t137 + t130;
    const fp_real t141 = t136 * AS_FLOAT(maxuv);
    const fp_real t142 = t138 * AS_FLOAT(maxuv);
    const fp_real t143 = t139 + t140;
    const fp_real t144 = t129 * AS_FLOAT(maxuv);
    const fp_real t145 = t141 + FP_CONV_D;
    const fp_real t146 = t143 * AS_FLOAT(maxuv);
    const fp_real t147 = t142 + FP_CONV_D;
    const fp_real t148 = t144 + FP_CONV_D;
    const fp_real t149 = t146 + FP_CONV_D;
    work.pq.d_carry_double = (double)t147;
    work.pq.grad_x_double = (double)t145;
    work.pq.currentpix_double = (double)t149;
    work.pq.d_nocarry = work.pq.grad_x;
    work.pq.current = work.pq.currentpix;
    work.pq.grad_x_double = (double)t148;
}

#define PARAM(comp, name, is_unsigned) \
    SETUP_FLOAT_PARAM(comp, sorted.top, (fp64_t *)&workspace.s_##name##_double, (fp64_t *)&workspace.d_##name##_x_double, FP_CONV_D16, is_unsigned)

FORCE_INLINE int PERSPECTIVE_SETUP(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2, int lit, int cheat) {
    tSorted_vertices sorted;
    uint32_t direction;

    if (SETUP_FLOAT(v0, v1, v2, &sorted, &direction) != FPSETUP_SUCCESS) {
        return PFPSETUP_EMPTY_TRIANGLE;
    }
    work.tsl.direction = direction;
    PARAM(C_SZ, z, 1);
    if (lit) {
        PARAM(C_I, i, 0);
    }
    if (cheat && SETUP_FLOAT_CHECK_PERSPECTIVE_CHEAT(&sorted)) {
        workspace.flip = direction;
        PARAM(C_U, u, 0);
        PARAM(C_V, v, 0);
        return PFPSETUP_LINEAR;
    }
    SETUP_FLOAT_UV_PERSPECTIVE(&sorted);
    return PFPSETUP_PERSPECTIVE;
}

int TriangleSetup_ZPT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    return PERSPECTIVE_SETUP(v0, v1, v2, 0, 1);
}

int TriangleSetup_ZPT_NOCHEAT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    return PERSPECTIVE_SETUP(v0, v1, v2, 0, 0);
}

int TriangleSetup_ZPTI(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    return PERSPECTIVE_SETUP(v0, v1, v2, 1, 1);
}

int TriangleSetup_ZPTI_NOCHEAT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    return PERSPECTIVE_SETUP(v0, v1, v2, 1, 0);
}
