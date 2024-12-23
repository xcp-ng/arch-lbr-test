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
