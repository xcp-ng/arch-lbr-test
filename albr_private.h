#pragma once

#include <linux/kernel.h>
#include <linux/module.h>

#define aprintk(fmt, ...) printk("albr: " fmt, ##__VA_ARGS__)
#define apr_info(fmt, ...) printk(KERN_INFO "albr: " fmt, ##__VA_ARGS__)
#define apr_warn(fmt, ...) printk(KERN_WARNING "albr: " fmt, ##__VA_ARGS__)
#define apr_err(fmt, ...) printk(KERN_ERR "albr: " fmt, ##__VA_ARGS__)

#define acprintk(fmt, ...) \
	aprintk("%3d: " fmt, smp_processor_id(), ##__VA_ARGS__)
#define acpr_info(fmt, ...) \
	apr_info("%3d: " fmt, smp_processor_id(), ##__VA_ARGS__)
#define acpr_warn(fmt, ...) \
	apr_warn("%3d: " fmt, smp_processor_id(), ##__VA_ARGS__)
#define acpr_err(fmt, ...) \
	apr_err("%3d: " fmt, smp_processor_id(), ##__VA_ARGS__)

ssize_t albr_test_show(struct kobject *, struct attribute *, char *);
ssize_t albr_test_store(struct kobject *, struct attribute *, const char *,
			size_t);

static int try_wrmsrl(unsigned int msr, u64 val)
{
	u64 other;
	int ret;

	ret = wrmsrl_safe(msr, val);
	if (ret)
		return ret;
	ret = rdmsrl_safe(msr, &other);
	if (ret)
		return ret;
	return val == other ? 0 : -EIO;
}

#define DEFINE_MSR_SAVE(name, msr)                  \
	static inline u64 name##_save(void)         \
	{                                           \
		u64 name;                           \
		rdmsrl(msr, name);                  \
		return name;                        \
	}                                           \
	static inline void name##_restore(u64 name) \
	{                                           \
		WARN_ON(try_wrmsrl(msr, name));     \
	}

DEFINE_MSR_SAVE(lbr_ctl, MSR_ARCH_LBR_CTL);
DEFINE_MSR_SAVE(lbr_depth, MSR_ARCH_LBR_DEPTH);

bool check_arch_lbr(void);

static inline unsigned int depth_to_depth_bit(unsigned int depth)
{
	return 1u << ((depth / 8) - 1);
}

static inline unsigned int depth_bit_to_depth(unsigned int depth_bit)
{
	return fls(depth_bit) * 8;
}

static inline u64 add_adc(u64 a, u64 b)
{
	asm("addq %1,%0\n\t"
	    "adcq $0,%0\n\t"
	    : "+r"(a)
	    : "r"(b));
	return a;
}

int accumulate_msrs(unsigned int msr, unsigned int count, u64 *out);

int test_all_cpus(int (*threadfn)(void *data));

#define ACCUMULATE_LBR(depth, lbr_info, lbr_from, lbr_to)                   \
	AASSERT_EQ("d", 0,                                                  \
		   accumulate_msrs(MSR_ARCH_LBR_INFO_0, depth, &lbr_info)); \
	AASSERT_EQ("d", 0,                                                  \
		   accumulate_msrs(MSR_ARCH_LBR_FROM_0, depth, &lbr_from)); \
	AASSERT_EQ("d", 0, accumulate_msrs(MSR_ARCH_LBR_TO_0, depth, &lbr_to));

#define READ_LER(ler_info, ler_from, ler_to)                                \
	AASSERT_EQ("d", 0, rdmsrl_safe(0x1e0, &ler_info));                  \
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTFROMIP, &ler_from)); \
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTTOIP, &ler_to));

#define TEST_LBR(msg, expected_info, expected_from, expected_to, op, lbr_info, \
		 lbr_from, lbr_to)                                             \
	acpr_info(msg " lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",         \
		  lbr_info, lbr_from, lbr_to);                                 \
	AASSERT_##op("#llx", (u64)expected_info, (u64)lbr_info);               \
	AASSERT_##op("#llx", (u64)expected_from, (u64)lbr_from);               \
	AASSERT_##op("#llx", (u64)expected_to, (u64)lbr_to);

#define TEST_XS(msg, expected_lbr_ctl, expected_depth, xs)          \
	acpr_info(msg " xstate_bv=%#llx xcomp_bv=%#llx\n",          \
		  xs->header.xfeatures, xs->header.xcomp_bv);       \
	AASSERT_EQ("#llx", (u64)ALBR_XFEATURE_MASK_LBR,             \
		   xs->header.xfeatures &ALBR_XFEATURE_MASK_LBR);   \
	AASSERT_EQ("#llx", (u64)expected_lbr_ctl, xs->lbr.lbr_ctl); \
	AASSERT_EQ("#llx", (u64)expected_depth, xs->lbr.lbr_depth);

#define READ_XS(msg, lbr_ctl, depth, xs)                             \
	memset(xs, 0, ALBR_XSTATE_SIZE);                             \
	AASSERT_EQ("d", 0, albr_xsaves(xs, ALBR_XFEATURE_MASK_LBR)); \
	TEST_XS(msg, lbr_ctl, depth, xs);

#define ACCUMULATE_LBR_XS(depth, lbr_info, lbr_from, lbr_to, xs)          \
	lbr_info = 0, lbr_from = 0, lbr_to = 0;                           \
	for (unsigned int i = 0; i < depth; i++) {                        \
		lbr_info = add_adc(lbr_info,                              \
				   xs->lbr.entries[i].info & ~0xffffull); \
		lbr_from = add_adc(lbr_from, xs->lbr.entries[i].from);    \
		lbr_to = add_adc(lbr_to, xs->lbr.entries[i].to);          \
	}

#define TEST_LER(msg, expected_info, expected_from, expected_to, op, ler_info, \
		 ler_from, ler_to)                                             \
	acpr_info(msg " ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",         \
		  ler_info, ler_from, ler_to);                                 \
	AASSERT_##op("#llx", (u64)expected_info, (u64)ler_info);               \
	AASSERT_##op("#llx", (u64)expected_from, (u64)ler_from);               \
	AASSERT_##op("#llx", (u64)expected_to, (u64)ler_to);

#define TEST_LER_XS(msg, expected_info, expected_from, expected_to, op, xs) \
	acpr_info(msg " ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",      \
		  xs->lbr.ler_info, xs->lbr.ler_from, xs->lbr.ler_to);      \
	AASSERT_##op("#llx", (u64)expected_info, xs->lbr.ler_info);         \
	AASSERT_##op("#llx", (u64)expected_from, xs->lbr.ler_from);         \
	AASSERT_##op("#llx", (u64)expected_to, xs->lbr.ler_to);
