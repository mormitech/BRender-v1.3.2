#ifndef PFPSETUP_H
#define PFPSETUP_H

#include <stdint.h>
#include "../softrend/ddi/priminfo.h"

// All return one of PFPSETUP_...
int TriangleSetup_ZPT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);
int TriangleSetup_ZPTI(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);

int TriangleSetup_ZPT_NOCHEAT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);
int TriangleSetup_ZPTI_NOCHEAT(brp_vertex *v0, brp_vertex *v1, brp_vertex *v2);

#endif
