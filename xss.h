#pragma once

#include <linux/kernel.h>
#include <linux/module.h>

#define ALBR_XFEATURE_MASK_LBR (1 << 15)

#ifdef CONFIG_X86_64
#define ALBR_REX_PREFIX "0x48, "
#else
#define ALBR_REX_PREFIX
#endif

/* These macros all use (%edi)/(%rdi) as the single memory argument. */
#define ALBR_XSAVE ".byte " ALBR_REX_PREFIX "0x0f,0xae,0x27"
#define ALBR_XSAVEOPT ".byte " ALBR_REX_PREFIX "0x0f,0xae,0x37"
#define ALBR_XSAVEC ".byte " ALBR_REX_PREFIX "0x0f,0xc7,0x27"
#define ALBR_XSAVES ".byte " ALBR_REX_PREFIX "0x0f,0xc7,0x2f"
#define ALBR_XRSTOR ".byte " ALBR_REX_PREFIX "0x0f,0xae,0x2f"
#define ALBR_XRSTORS ".byte " ALBR_REX_PREFIX "0x0f,0xc7,0x1f"

#define ALBR_XSTATE_OP(op, st, lmask, hmask, err)                       \
	asm volatile("1:" op "\n\t"                                     \
		     "xor %[err], %[err]\n"                             \
		     "2:\n\t" _ASM_EXTABLE_TYPE(1b, 2b,                 \
						EX_TYPE_FAULT_MCE_SAFE) \
		     : [err] "=a"(err)                                  \
		     : "D"(st), "m"(*st), "a"(lmask), "d"(hmask)        \
		     : "memory")

struct albr_fxregs_state {
	u16 cwd; /* Control Word			*/
	u16 swd; /* Status Word			*/
	u16 twd; /* Tag Word			*/
	u16 fop; /* Last Instruction Opcode		*/
	union {
		struct {
			u64 rip; /* Instruction Pointer		*/
			u64 rdp; /* Data Pointer			*/
		};
		struct {
			u32 fip; /* FPU IP Offset			*/
			u32 fcs; /* FPU IP Selector			*/
			u32 foo; /* FPU Operand Offset		*/
			u32 fos; /* FPU Operand Selector		*/
		};
	};
	u32 mxcsr; /* MXCSR Register State */
	u32 mxcsr_mask; /* MXCSR Mask		*/

	/* 8*16 bytes for each FP-reg = 128 bytes:			*/
	u32 st_space[32];

	/* 16*16 bytes for each XMM-reg = 256 bytes:			*/
	u32 xmm_space[64];

	u32 padding[12];

	union {
		u32 padding1[12];
		u32 sw_reserved[12];
	};

} __attribute__((aligned(16)));

struct albr_lbr_entry {
	u64 from;
	u64 to;
	u64 info;
};

struct albr_arch_lbr_state {
	u64 lbr_ctl;
	u64 lbr_depth;
	u64 ler_from;
	u64 ler_to;
	u64 ler_info;
	struct albr_lbr_entry entries[];
};

struct albr_xstate_header {
	u64 xfeatures;
	u64 xcomp_bv;
	u64 reserved[6];
} __attribute__((packed));

struct albr_xregs_state {
	struct albr_fxregs_state i387;
	struct albr_xstate_header header;
	struct albr_arch_lbr_state lbr;
} __attribute__((packed, aligned(64)));

#define ALBR_XSTATE_SIZE \
	(sizeof(struct albr_xregs_state) + sizeof(struct albr_lbr_entry) * 32)

static inline int albr_xsaves(struct albr_xregs_state *xstate, u64 mask)
{
	int err;

	ALBR_XSTATE_OP(ALBR_XSAVES, xstate, (u32)mask, (u32)(mask >> 32), err);
	if (err)
		return err;

	if (!(xstate->header.xcomp_bv & XCOMP_BV_COMPACTED_FORMAT))
		return -EIO;
	if (!(xstate->header.xcomp_bv & XFEATURE_MASK_LBR))
		return -EIO;
	if (!(xstate->header.xfeatures & XFEATURE_MASK_LBR))
		return -ENOENT;

	return 0;
}

static inline int albr_xrstors(struct albr_xregs_state *xstate, u64 mask)
{
	int err;

	ALBR_XSTATE_OP(ALBR_XRSTORS, xstate, (u32)mask, (u32)(mask >> 32), err);
	return err;
}

static inline struct albr_xregs_state *albr_xstate_alloc(void)
{
	return kcalloc(1, 4096, GFP_KERNEL);
}

static inline void albr_xstate_free(struct albr_xregs_state *p)
{
	kfree(p);
}
