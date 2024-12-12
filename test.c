#include <linux/smp.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include "albr_tests.h"
#include "xss.h"

static DEFINE_MUTEX(albr_test0_lock);

static void albr_test0_doit(struct albr_xregs_state *xs, unsigned int depth,
			    u64 orig_lbr_ctl)
{
	u64 lbr_info, lbr_from, lbr_to;
	u64 lbr_info_xs, lbr_from_xs, lbr_to_xs;

	acpr_info("woken from sleep\n");

	mutex_lock(&albr_test0_lock);

	/* test with lbr active */

	AASSERT(accumulate_msrs(MSR_ARCH_LBR_INFO_0, depth, &lbr_info) == 0);
	AASSERT(accumulate_msrs(MSR_ARCH_LBR_FROM_0, depth, &lbr_from) == 0);
	AASSERT(accumulate_msrs(MSR_ARCH_LBR_TO_0, depth, &lbr_to) == 0);
	acpr_info("summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info, lbr_from, lbr_to);
	AASSERT(lbr_info);
	AASSERT(lbr_from);
	AASSERT(lbr_to);

	lbr_ctl_restore(orig_lbr_ctl);

	/* test with lbr inactive */

	AASSERT(accumulate_msrs(MSR_ARCH_LBR_INFO_0, depth, &lbr_info) == 0);
	AASSERT(accumulate_msrs(MSR_ARCH_LBR_FROM_0, depth, &lbr_from) == 0);
	AASSERT(accumulate_msrs(MSR_ARCH_LBR_TO_0, depth, &lbr_to) == 0);
	acpr_info("of summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info, lbr_from, lbr_to);
	AASSERT(lbr_info);
	AASSERT(lbr_from);
	AASSERT(lbr_to);

	/* test xsaves read with lbr active */

	memset(xs, 0, ALBR_XSTATE_SIZE);
	albr_xsaves(xs, XFEATURE_MASK_LBR);
	lbr_info_xs = 0, lbr_from_xs = 0, lbr_to_xs = 0;
	for (unsigned int i = 0; i < depth; i++) {
		lbr_info_xs = add_adc(lbr_info_xs, xs->lbr.entries[i].info);
		lbr_from_xs = add_adc(lbr_from_xs, xs->lbr.entries[i].from);
		lbr_to_xs = add_adc(lbr_to_xs, xs->lbr.entries[i].to);
	}
	acpr_info("xs summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info_xs, lbr_from_xs, lbr_to_xs);
	AASSERT(lbr_info_xs == lbr_info);
	AASSERT(lbr_from_xs == lbr_from);
	AASSERT(lbr_to_xs == lbr_to);

	/* clear lbr */

	AASSERT(try_wrmsrl(MSR_ARCH_LBR_DEPTH, depth) == 0);

	/* test with lbr zeroed */

	AASSERT(accumulate_msrs(MSR_ARCH_LBR_INFO_0, depth, &lbr_info) == 0);
	AASSERT(accumulate_msrs(MSR_ARCH_LBR_FROM_0, depth, &lbr_from) == 0);
	AASSERT(accumulate_msrs(MSR_ARCH_LBR_TO_0, depth, &lbr_to) == 0);
	acpr_info("of zeroed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info, lbr_from, lbr_to);
	AASSERT(!lbr_info);
	AASSERT(!lbr_from);
	AASSERT(!lbr_to);

	/* test xsaves read with lbr zeroed */

	memset(xs, 0, ALBR_XSTATE_SIZE);
	albr_xsaves(xs, XFEATURE_MASK_LBR);
	lbr_info_xs = 0, lbr_from_xs = 0, lbr_to_xs = 0;
	for (unsigned int i = 0; i < depth; i++) {
		lbr_info_xs = add_adc(lbr_info_xs, xs->lbr.entries[i].info);
		lbr_from_xs = add_adc(lbr_from_xs, xs->lbr.entries[i].from);
		lbr_to_xs = add_adc(lbr_to_xs, xs->lbr.entries[i].to);
	}
	acpr_info("xs zeroed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info_xs, lbr_from_xs, lbr_to_xs);
	AASSERT(lbr_info_xs == lbr_info);
	AASSERT(lbr_from_xs == lbr_from);
	AASSERT(lbr_to_xs == lbr_to);

aassert_fail:
	mutex_unlock(&albr_test0_lock);
}

static int albr_test0_cpu(void *info)
{
	bool success = false;

	AASSERT_GOTO(check_arch_lbr(), done);

	u64 orig_lbr_ctl = lbr_ctl_save();
	AASSERT_GOTO(!orig_lbr_ctl, done);

	u64 orig_lbr_depth = lbr_depth_save();

	acpr_info("lbr_ctl=%#llx, lbr_depth=%#llx\n", orig_lbr_ctl,
		  orig_lbr_depth);

	struct albr_xregs_state *xs = albr_xstate_alloc();
	AASSERT(xs);

	for (unsigned int depth = 8; depth <= 64; depth += 8) {
		if (cpuid_eax(0x1c) & depth_to_depth_bit(depth)) {
			acpr_info("testing depth %u\n", depth);
			AASSERT(try_wrmsrl(MSR_ARCH_LBR_DEPTH, depth) == 0);
			AASSERT(try_wrmsrl(
					MSR_ARCH_LBR_CTL,
					(3ull << ARCH_LBR_CTL_CPL_OFFSET) |
						(0x7full
						 << ARCH_LBR_CTL_FILTER_OFFSET) |
						ARCH_LBR_CTL_LBREN) == 0);
			msleep(100);
			albr_test0_doit(xs, depth, orig_lbr_ctl);
		}
	}

	success = true;

aassert_fail:
	if (xs)
		albr_xstate_free(xs);

	lbr_depth_restore(orig_lbr_depth);
	lbr_ctl_restore(orig_lbr_ctl);

	acpr_info("test 0 %s\n", success ? "succeeded" : "failed");

done:
	return 0;
}

static void albr_test0(void)
{
	unsigned int cpu;
	struct task_struct **threads =
		kcalloc(NR_CPUS, sizeof(void *), GFP_KERNEL);

	if (!threads) {
		apr_err("cannot allocate thread list\n");
		return;
	}

	unsigned int nthreads = 0;
	for_each_online_cpu(cpu) {
		struct task_struct *thread = kthread_run_on_cpu(
			albr_test0_cpu, NULL, cpu, "albr/%u");
		if (IS_ERR_OR_NULL(thread))
			apr_err("cannot start thread on cpu %u\n", cpu);
		threads[nthreads++] = thread;
	}
	for (unsigned int i = 0; i < nthreads; i++)
		if (!IS_ERR_OR_NULL(threads[i]))
			kthread_stop(threads[i]);
	kfree(threads);

	apr_info("test 0 finished\n");
}

static const albr_test albr_tests[] = {
	albr_test0,
};

const albr_test albr_get_tests(int testno)
{
	if (testno < 0 || testno >= albr_max_tests())
		return NULL;
	return albr_tests[testno];
}

size_t albr_max_tests()
{
	return ARRAY_SIZE(albr_tests);
}
