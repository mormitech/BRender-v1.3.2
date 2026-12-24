#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>

#define DRAW_LR           0
#define DRAW_RL           1
#define NON_WRAPPED       0
#define WRAPPED           1

#define DIR_F 0
#define DIR_B 1

typedef enum {
    eBlend_no,
    eBlend_yes
} tBlend_enabled;

typedef enum {
    eFog_no,
    eFog_yes,
} tFog_enabled;

// To deal with 32 / 64 pointer manipulation issues,
// we only add the base texture pointer when accessing pixels
#define WORK_COLOUR_BASE 0
#define WORK_DEPTH_BASE 0
#define WORK_TEXTURE_BASE 0
#define WORK_SHADE_BASE 0

static uint32_t low_bit_mask[] = {
	0,
	0,
	0,
	0x7,    // 2^3 = 8
	0xf,   // 2^4 = 16
	0x1f,   // 2^5 = 32
	0x3f,   // 2^6 = 64
	0x7f,   // 2^7 = 128
	0xff,   // 2^8 = 256
	0x1ff,  // 2^9 = 512
	0x3ff   // 2^10 = 1024
 };

static void MAKE_N_LOW_BIT_MASK(uint32_t *name, int n) {
	*name = low_bit_mask[n];
}

// Helpers for conditional logic based on directional

#define ADC_D(op1, op2, dirn) \
    if (dirn == DIR_F) { \
        ADC(op1, op2); \
    } else { \
        SBB(op1, op2); \
    }

#define ADD_D(op1, op2, dirn) \
    if (dirn == DIR_F) { \
        op1 += op2; \
    } else { \
        op1 -= op2; \
    }

#define ADD_SET_CF_D(op1, op2, dirn) \
    if (dirn == DIR_F) { \
        ADD_AND_SET_CF(op1, op2); \
    } else { \
        SUB_AND_SET_CF(op1, op2); \
    }

#define INC_D(op1, dirn) \
    if (dirn == DIR_F) { \
        op1++; \
    } else { \
        op1--; \
    }

#define JG_D(val, label, dirn) \
    if ((dirn == DIR_F && val > 0) || (dirn == DIR_B && val < 0)) { \
        goto label; \
    }

#define JL_D(val, label, dirn) \
    if ((dirn == DIR_F && val < 0) || (dirn == DIR_B && val > 0)) { \
        goto label; \
    }

#define JLE_D(val, label, dirn) \
    if ((dirn == DIR_F && val <= 0) || (dirn == DIR_B && val >= 0)) { \
        goto label; \
    }

/*
 * x86-style effective address for word accesses:
 * [base_off + 2*idx], with idx interpreted as raw 32-bit register bits.
 */
#define X86_WORD_EA(base_off, idx_bits) \
    ((uint32_t)(base_off) + (((uint32_t)(idx_bits)) << 1))

#define DEPTH_READ16(base_ptr, base_off, idx_bits) \
    (*(uint16_t *)((uint8_t *)(base_ptr) + X86_WORD_EA((base_off), (idx_bits))))

#define DEPTH_WRITE16(base_ptr, base_off, idx_bits, val16) \
    do { \
        *(uint16_t *)((uint8_t *)(base_ptr) + X86_WORD_EA((base_off), (idx_bits))) = (uint16_t)(val16); \
    } while (0)

/*
 * Helpers for the rasteriser loops that are written in plain C. They do the same integer arithmetic
 * as the assembly, but on local variables, so that the compiler can keep them in registers.
 */
#if defined(_MSC_VER) && _MSC_VER >= 1200
#define FORCE_INLINE static __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define FORCE_INLINE static inline __attribute__((always_inline))
#else
#define FORCE_INLINE static inline
#endif

// 16.16 with the integer part in the low half, so that a carry out of the fraction can be added to it
FORCE_INLINE uint32_t SWAP_HALVES(uint32_t v) {
    return (v << 16) | (v >> 16);
}

// A negative gradient carries into the fraction once more than it should: take one off to make up for it
FORCE_INLINE uint32_t FIX_GRADIENT_CARRY(uint32_t v) {
    return v < 0x80000000u ? v : v - 1;
}

// One step of a value with swapped halves, forwards or backwards, including the carry
FORCE_INLINE uint32_t STEP_SWAPPED(uint32_t v, uint32_t grad, int backwards) {
    if (backwards) {
        return v - grad - (v < grad);
    }
    v += grad;
    return v + (v < grad);
}

#endif
