#include "brender.h"
#include "fpsetup.h"
#include "zb8p2.h"

// skip_setup: the perspective setup found that a linear triangle will do, and has set it up already
void BR_ASM_CALL TriangleRender_ZTB_I8_D16_POW2(brp_block *block, int pow2, int skip_setup, brp_vertex *v0, brp_vertex *v1, brp_vertex *v2) {
    if (!skip_setup && TriangleSetup_ZT(v0, v1, v2) != FPSETUP_SUCCESS) {
        return;
    }
    TRIANGLE_POW2(pow2, 0, 1);
}

void BR_ASM_CALL TriangleRender_ZTB_I8_D16_8(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    TriangleRender_ZTB_I8_D16_POW2(block, 3, 0, v0, v1, v2);
}

void BR_ASM_CALL TriangleRender_ZTB_I8_D16_16(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    TriangleRender_ZTB_I8_D16_POW2(block, 4, 0, v0, v1, v2);
}

void BR_ASM_CALL TriangleRender_ZTB_I8_D16_32(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    TriangleRender_ZTB_I8_D16_POW2(block, 5, 0, v0, v1, v2);
}

void BR_ASM_CALL TriangleRender_ZTB_I8_D16_64(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
	TriangleRender_ZTB_I8_D16_POW2(block, 6, 0, v0, v1, v2);
}

void BR_ASM_CALL TriangleRender_ZTB_I8_D16_128(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    TriangleRender_ZTB_I8_D16_POW2(block, 7, 0, v0, v1, v2);
}

void BR_ASM_CALL TriangleRender_ZTB_I8_D16_256(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
	TriangleRender_ZTB_I8_D16_POW2(block, 8, 0, v0, v1, v2);
}

void BR_ASM_CALL TriangleRender_ZTB_I8_D16_1024(brp_block *block, brp_vertex *v0, brp_vertex *v1,brp_vertex *v2) {
    TriangleRender_ZTB_I8_D16_POW2(block, 10, 0, v0, v1, v2);
}
