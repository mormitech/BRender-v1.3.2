#ifndef FPSETUP_H
#define FPSETUP_H

#include "priminfo.h"

extern uint64_t  fconv_d16_12[2];
extern uint64_t  fconv_d16_m[2];
extern float fp_one        ;
extern float fp_two        ;
extern float fp_four        ;

extern uint32_t fp_conv_d;
extern uint32_t fp_conv_d8;
extern uint32_t fp_conv_d8r;
extern uint32_t fp_conv_d16 ;
extern uint32_t fp_conv_d24 ;
extern uint32_t fp_conv_d32 ;

extern uint16_t fp_single_cw ;
extern uint16_t fp_double_cw ;
extern uint16_t fp_extended_cw ;

extern int      sort_table_1[];
extern int      sort_table_0[];
extern int      sort_table_2[];
extern uint32_t flip_table[8];

enum {
    FPSETUP_SUCCESS,
    FPSETUP_EMPTY_TRIANGLE
};

// What a perspective setup decided
enum {
    PFPSETUP_EMPTY_TRIANGLE,
    PFPSETUP_LINEAR,      // perspective hardly shows: use the linear rasteriser
    PFPSETUP_PERSPECTIVE
};

// The type of the FPU's registers. Every operation of the setup rounds to it
typedef long double fp_real;

#define FP_CONV_D   6755399441055744.0      // 1.5 * 2^52: the low dword of the sum is the integer
#define FP_CONV_D8R 1729382256910270464.0   // 1.5 * 2^60: the integer shifted right by 8
#define FP_CONV_D16 103079215104.0          // 1.5 * 2^36: 16.16
#define FP_CONV_D24 402653184.0             // 1.5 * 2^28: 8.24

#define AS_FLOAT(x) (*(float *)&(x))

// The vertices from top to bottom
typedef struct tSorted_vertices {
    brp_vertex *top;
    brp_vertex *mid;
    brp_vertex *bot;
} tSorted_vertices;

typedef union fp64_t fp64_t;

int SETUP_FLOAT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2, tSorted_vertices *sorted, uint32_t *direction);
void SETUP_FLOAT_PARAM(int comp, const brp_vertex *top, fp64_t *s_p, fp64_t *d_p_x, double conv, int is_unsigned);

// All return FPSETUP_SUCCESS or FPSETUP_EMPTY_TRIANGLE
int TriangleSetup_Z(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);
int TriangleSetup_ZI(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);
int TriangleSetup_ZT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);
int TriangleSetup_ZTI(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);

int TriangleSetup_ZT_ARBITRARY(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);
int TriangleSetup_ZTI_ARBITRARY(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);

// Offsets of the start of the first scanline
void SETUP_START_ADDRESSES(void);

#endif
