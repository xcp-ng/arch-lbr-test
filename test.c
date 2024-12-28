#include <linux/smp.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include "albr_tests.h"
#include "xss.h"

static DEFINE_MUTEX(albr_test0_lock);

static int albr_test0_doit(unsigned int depth, u64 orig_lbr_ctl,
			   u64 curr_lbr_ctl)
{
	u64 lbr_info, lbr_from, lbr_to;
	u64 lbr_info_xs, lbr_from_xs, lbr_to_xs;
	u64 ler_info, ler_from, ler_to;
	u64 ler_info_2, ler_from_2, ler_to_2;
	unsigned int eax, ebx, ecx, edx;
	u64 tmp;
	unsigned long flags;
	struct albr_xregs_state *xs;
	int ret = -EIO;

	xs = albr_xstate_alloc();
	AASSERT_NE("p", NULL, xs);
	acpr_info("xs=%px\n", xs);

	/* gather some data */
	msleep(100);

	mutex_lock(&albr_test0_lock);
	local_irq_save(flags);

	acpr_info("woken from sleep\n");

	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_XSS, &tmp));
	if (!(tmp & ALBR_XFEATURE_MASK_LBR))
		acpr_err("IA32_XSS LBR is off, ask your OS to turn it on");
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_ARCH_LBR_CTL, &tmp));
	AASSERT_EQ("#llx", curr_lbr_ctl, tmp);
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_ARCH_LBR_DEPTH, &tmp));
	AASSERT_EQ("#llx", (uint64_t)depth, tmp);

	/*
	 * force an exception by accessing a non-canonical address
	 * rdmsr is not usable here since LER setting after exception
	 * injection is not yet implemented
	 */
	int dummy;
	acpr_info("forcing exception %lu\n",
		  copy_from_user(&dummy, (const void *)(1ull << 62),
				 sizeof(dummy)));

	/* test with lbr active */

	AASSERT_EQ("d", 0,
		   accumulate_msrs(MSR_ARCH_LBR_INFO_0, depth, &lbr_info));
	AASSERT_EQ("d", 0,
		   accumulate_msrs(MSR_ARCH_LBR_FROM_0, depth, &lbr_from));
	AASSERT_EQ("d", 0, accumulate_msrs(MSR_ARCH_LBR_TO_0, depth, &lbr_to));
	acpr_info("ac summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info, lbr_from, lbr_to);
	AASSERT_NE("#llx", 0ull, lbr_info);
	AASSERT_NE("#llx", 0ull, lbr_from);
	AASSERT_NE("#llx", 0ull, lbr_to);

	/* test xsaves with lbr active */

	memset(xs, 0, ALBR_XSTATE_SIZE);
	AASSERT_EQ("d", 0, albr_xsaves(xs, XFEATURE_MASK_LBR));
	acpr_info("xs xstate_bv=%#llx xcomp_bv=%#llx\n", xs->header.xfeatures,
		  xs->header.xcomp_bv);
	AASSERT_EQ("#llx", (u64)XFEATURE_MASK_LBR,
		   xs->header.xfeatures & XFEATURE_MASK_LBR);
	AASSERT_EQ("#llx", curr_lbr_ctl, xs->lbr.lbr_ctl);
	AASSERT_EQ("#llx", (u64)depth, xs->lbr.lbr_depth);

	/* phase 2 */

	AASSERT_EQ("d", 0, try_wrmsrl(MSR_ARCH_LBR_CTL, 0));

	/* test with lbr inactive */

	AASSERT_EQ("d", 0,
		   accumulate_msrs(MSR_ARCH_LBR_INFO_0, depth, &lbr_info));
	AASSERT_EQ("d", 0,
		   accumulate_msrs(MSR_ARCH_LBR_FROM_0, depth, &lbr_from));
	AASSERT_EQ("d", 0, accumulate_msrs(MSR_ARCH_LBR_TO_0, depth, &lbr_to));
	acpr_info("of summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info, lbr_from, lbr_to);
	AASSERT_NE("#llx", 0ull, lbr_info);
	AASSERT_NE("#llx", 0ull, lbr_from);
	AASSERT_NE("#llx", 0ull, lbr_to);

	AASSERT_EQ("d", 0, rdmsrl_safe(0x1e0, &ler_info));
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTFROMIP, &ler_from));
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTTOIP, &ler_to));
	acpr_info("of        ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",
		  ler_info, ler_from, ler_to);
	AASSERT_NE("#llx", 0ull, ler_info);
	AASSERT_NE("#llx", 0ull, ler_from);
	AASSERT_NE("#llx", 0ull, ler_to);

	/* test xsaves read with lbr inactive */

	memset(xs, 0, ALBR_XSTATE_SIZE);
	AASSERT_EQ("d", 0, albr_xsaves(xs, XFEATURE_MASK_LBR));
	acpr_info("xs xstate_bv=%#llx xcomp_bv=%#llx\n", xs->header.xfeatures,
		  xs->header.xcomp_bv);
	AASSERT_EQ("#llx", (u64)XFEATURE_MASK_LBR,
		   xs->header.xfeatures & XFEATURE_MASK_LBR);
	AASSERT_EQ("#llx", orig_lbr_ctl, xs->lbr.lbr_ctl);
	AASSERT_EQ("#llx", (u64)depth, xs->lbr.lbr_depth);

	lbr_info_xs = 0, lbr_from_xs = 0, lbr_to_xs = 0;
	for (unsigned int i = 0; i < depth; i++) {
		lbr_info_xs = add_adc(lbr_info_xs,
				      xs->lbr.entries[i].info & ~0xffffull);
		lbr_from_xs = add_adc(lbr_from_xs, xs->lbr.entries[i].from);
		lbr_to_xs = add_adc(lbr_to_xs, xs->lbr.entries[i].to);
	}
	acpr_info("xs summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info_xs, lbr_from_xs, lbr_to_xs);
	AASSERT_EQ("#llx", lbr_info, lbr_info_xs);
	AASSERT_EQ("#llx", lbr_from, lbr_from_xs);
	AASSERT_EQ("#llx", lbr_to, lbr_to_xs);

	acpr_info("xs        ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",
		  xs->lbr.ler_info, xs->lbr.ler_from, xs->lbr.ler_to);
	AASSERT_EQ("#llx", ler_info, xs->lbr.ler_info);
	AASSERT_EQ("#llx", ler_from, xs->lbr.ler_from);
	AASSERT_EQ("#llx", ler_to, xs->lbr.ler_to);

	/* test xrstors */
	AASSERT_EQ("d", 0, albr_xrstors(xs, XFEATURE_MASK_LBR));

	lbr_info_xs = 0, lbr_from_xs = 0, lbr_to_xs = 0;
	for (unsigned int i = 0; i < depth; i++) {
		lbr_info_xs = add_adc(lbr_info_xs,
				      xs->lbr.entries[i].info & ~0xffffull);
		lbr_from_xs = add_adc(lbr_from_xs, xs->lbr.entries[i].from);
		lbr_to_xs = add_adc(lbr_to_xs, xs->lbr.entries[i].to);
	}
	acpr_info("xs summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info_xs, lbr_from_xs, lbr_to_xs);
	AASSERT_EQ("#llx", lbr_info, lbr_info_xs);
	AASSERT_EQ("#llx", lbr_from, lbr_from_xs);
	AASSERT_EQ("#llx", lbr_to, lbr_to_xs);

	acpr_info("xs        ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",
		  xs->lbr.ler_info, xs->lbr.ler_from, xs->lbr.ler_to);
	AASSERT_EQ("#llx", ler_info, xs->lbr.ler_info);
	AASSERT_EQ("#llx", ler_from, xs->lbr.ler_from);
	AASSERT_EQ("#llx", ler_to, xs->lbr.ler_to);

	/* force vmexit if any */

	cpuid(0x1c, &eax, &ebx, &ecx, &edx);
	acpr_info("cpuid 0x1c: %08x %08x %08x", eax, ebx, ecx);

	/* test xsaves read once more with lbr inactive */

	memset(xs, 0, ALBR_XSTATE_SIZE);
	AASSERT_EQ("d", 0, albr_xsaves(xs, XFEATURE_MASK_LBR));
	acpr_info("xs xstate_bv=%#llx xcomp_bv=%#llx\n", xs->header.xfeatures,
		  xs->header.xcomp_bv);
	AASSERT_EQ("#llx", (u64)XFEATURE_MASK_LBR,
		   xs->header.xfeatures & XFEATURE_MASK_LBR);
	AASSERT_EQ("#llx", orig_lbr_ctl, xs->lbr.lbr_ctl);
	AASSERT_EQ("#llx", (u64)depth, xs->lbr.lbr_depth);

	lbr_info_xs = 0, lbr_from_xs = 0, lbr_to_xs = 0;
	for (unsigned int i = 0; i < depth; i++) {
		lbr_info_xs = add_adc(lbr_info_xs,
				      xs->lbr.entries[i].info & ~0xffffull);
		lbr_from_xs = add_adc(lbr_from_xs, xs->lbr.entries[i].from);
		lbr_to_xs = add_adc(lbr_to_xs, xs->lbr.entries[i].to);
	}
	acpr_info("x2 summed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info_xs, lbr_from_xs, lbr_to_xs);
	AASSERT_EQ("#llx", lbr_info, lbr_info_xs);
	AASSERT_EQ("#llx", lbr_from, lbr_from_xs);
	AASSERT_EQ("#llx", lbr_to, lbr_to_xs);

	acpr_info("x2        ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",
		  xs->lbr.ler_info, xs->lbr.ler_from, xs->lbr.ler_to);
	AASSERT_EQ("#llx", ler_info, xs->lbr.ler_info);
	AASSERT_EQ("#llx", ler_from, xs->lbr.ler_from);
	AASSERT_EQ("#llx", ler_to, xs->lbr.ler_to);

	/* clear lbr */

	AASSERT_EQ("d", 0, try_wrmsrl(MSR_ARCH_LBR_DEPTH, depth));

	/* test with lbr zeroed */

	AASSERT_EQ("d", 0,
		   accumulate_msrs(MSR_ARCH_LBR_INFO_0, depth, &lbr_info));
	AASSERT_EQ("d", 0,
		   accumulate_msrs(MSR_ARCH_LBR_FROM_0, depth, &lbr_from));
	AASSERT_EQ("d", 0, accumulate_msrs(MSR_ARCH_LBR_TO_0, depth, &lbr_to));
	acpr_info("of zeroed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info, lbr_from, lbr_to);
	AASSERT_EQ("#llx", 0ull, lbr_info);
	AASSERT_EQ("#llx", 0ull, lbr_from);
	AASSERT_EQ("#llx", 0ull, lbr_to);

	/* clearing lbr doesn't clear ler */

	AASSERT_EQ("d", 0, rdmsrl_safe(0x1e0, &ler_info_2));
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTFROMIP, &ler_from_2));
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTTOIP, &ler_to_2));
	acpr_info("of        ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",
		  ler_info_2, ler_from_2, ler_to_2);
	AASSERT_EQ("#llx", ler_info, ler_info_2);
	AASSERT_EQ("#llx", ler_from, ler_from_2);
	AASSERT_EQ("#llx", ler_to, ler_to_2);

	/* test xsaves read with lbr zeroed */

	memset(xs, 0, ALBR_XSTATE_SIZE);
	AASSERT_EQ("d", 0, albr_xsaves(xs, XFEATURE_MASK_LBR));
	acpr_info("xs xstate_bv=%#llx xcomp_bv=%#llx\n", xs->header.xfeatures,
		  xs->header.xcomp_bv);
	AASSERT_EQ("#llx", (u64)XFEATURE_MASK_LBR,
		   xs->header.xfeatures & XFEATURE_MASK_LBR);
	AASSERT_EQ("#llx", orig_lbr_ctl, xs->lbr.lbr_ctl);
	AASSERT_EQ("#llx", (u64)depth, xs->lbr.lbr_depth);

	lbr_info_xs = 0, lbr_from_xs = 0, lbr_to_xs = 0;
	for (unsigned int i = 0; i < depth; i++) {
		lbr_info_xs = add_adc(lbr_info_xs,
				      xs->lbr.entries[i].info & ~0xffffull);
		lbr_from_xs = add_adc(lbr_from_xs, xs->lbr.entries[i].from);
		lbr_to_xs = add_adc(lbr_to_xs, xs->lbr.entries[i].to);
	}
	acpr_info("xs zeroed lbr_info=%#llx lbr_from=%#llx lbr_to=%#llx\n",
		  lbr_info_xs, lbr_from_xs, lbr_to_xs);
	AASSERT_EQ("#llx", lbr_info, lbr_info_xs);
	AASSERT_EQ("#llx", lbr_from, lbr_from_xs);
	AASSERT_EQ("#llx", lbr_to, lbr_to_xs);

	acpr_info("xs        ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",
		  xs->lbr.ler_info, xs->lbr.ler_from, xs->lbr.ler_to);
	AASSERT_EQ("#llx", ler_info, xs->lbr.ler_info);
	AASSERT_EQ("#llx", ler_from, xs->lbr.ler_from);
	AASSERT_EQ("#llx", ler_to, xs->lbr.ler_to);

	/* clear lbr with xrstors */
	memset(xs, 0, ALBR_XSTATE_SIZE);
	xs->header.xcomp_bv = XCOMP_BV_COMPACTED_FORMAT | XFEATURE_MASK_LBR;
	AASSERT_EQ("d", 0, albr_xrstors(xs, XFEATURE_MASK_LBR));

	/* this should clear ler */
	AASSERT_EQ("d", 0, rdmsrl_safe(0x1e0, &ler_info));
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTFROMIP, &ler_from));
	AASSERT_EQ("d", 0, rdmsrl_safe(MSR_IA32_LASTINTTOIP, &ler_to));
	acpr_info("of zeroed ler_info=%#llx ler_from=%#llx ler_to=%#llx\n",
		  ler_info, ler_from, ler_to);
	AASSERT_EQ("#llx", 0ull, ler_info);
	AASSERT_EQ("#llx", 0ull, ler_from);
	AASSERT_EQ("#llx", 0ull, ler_to);

	ret = 0;

aassert_fail:
	local_irq_restore(flags);
	mutex_unlock(&albr_test0_lock);

	if (xs)
		albr_xstate_free(xs);

	return ret;
}

static int albr_test0_cpu(void *info)
{
	bool success = false;

	AASSERT_GOTO(check_arch_lbr(), done);

	u64 orig_lbr_depth = lbr_depth_save();
	u64 orig_lbr_ctl = lbr_ctl_save();
	AASSERT_GOTO(!orig_lbr_ctl, done);

	acpr_info("lbr_ctl=%#llx, lbr_depth=%#llx\n", orig_lbr_ctl,
		  orig_lbr_depth);

	for (unsigned int depth = 8; depth <= 64; depth += 8) {
		if (!(cpuid_eax(0x1c) & depth_to_depth_bit(depth)))
			continue;

		acpr_info("testing depth %u\n", depth);
		AASSERT_EQ("d", 0, try_wrmsrl(MSR_ARCH_LBR_CTL, 0));
		AASSERT_EQ("d", 0, try_wrmsrl(MSR_ARCH_LBR_DEPTH, depth));
		u64 new_lbr_ctl = (3ull << ARCH_LBR_CTL_CPL_OFFSET) |
				  (0x7full << ARCH_LBR_CTL_FILTER_OFFSET) |
				  ARCH_LBR_CTL_LBREN;
		AASSERT_EQ("d", 0, try_wrmsrl(MSR_ARCH_LBR_CTL, new_lbr_ctl));
		AASSERT_EQ("d", 0, albr_test0_doit(depth, 0, new_lbr_ctl));
	}

	success = true;

aassert_fail:
	lbr_ctl_restore(orig_lbr_ctl);
	lbr_depth_restore(orig_lbr_depth);

	acpr_info("test 0 %s\n", success ? "succeeded" : "failed");

done:
	return success ? 0 : -EIO;
}

static int albr_test0(void)
{
	int ret;
	ret = test_all_cpus(albr_test0_cpu);
	apr_info("test 0 %s\n", ret == 0 ? "succeeded" : "failed");
	return ret;
}

static void albr_detect_cpu(void *info)
{
	int *lips_buf = info;
	unsigned int cpu = smp_processor_id();
	if (cpu < nr_cpu_ids)
		WRITE_ONCE(lips_buf[cpu], !!(cpuid_ecx(0x1c) & (1u << 31)));
	else
		apr_err("%u>=%u", cpu, nr_cpu_ids);
}

struct test1 {
	struct albr_xregs_state *xs;
	u64 lbr_ctl, lbr_depth;
};

static int albr_test1_lip(void *info)
{
	struct test1 *data = info;
	acpr_info("test1 lip");

	u64 orig_lbr_depth = lbr_depth_save();
	u64 orig_lbr_ctl = lbr_ctl_save();

	data->lbr_depth = depth_bit_to_depth(cpuid_eax(0x1c) & 0xff);
	wrmsrl(MSR_ARCH_LBR_DEPTH, data->lbr_depth);
	data->lbr_ctl = (2ull << ARCH_LBR_CTL_CPL_OFFSET) |
			(0x7full << ARCH_LBR_CTL_FILTER_OFFSET) |
			ARCH_LBR_CTL_LBREN;
	wrmsrl(MSR_ARCH_LBR_CTL, data->lbr_ctl);
	msleep(1000);

	AASSERT_EQ("d", 0, albr_xsaves(data->xs, XFEATURE_MASK_LBR));
	acpr_info("xs xstate_bv=%#llx xcomp_bv=%#llx\n",
		  data->xs->header.xfeatures, data->xs->header.xcomp_bv);
	AASSERT_EQ("#llx", (u64)XFEATURE_MASK_LBR,
		   data->xs->header.xfeatures & XFEATURE_MASK_LBR);

aassert_fail:
	lbr_ctl_restore(orig_lbr_ctl);
	lbr_depth_restore(orig_lbr_depth);

	acpr_info("test1 lip done");

	return 0;
}

static int albr_test1_eip(void *info)
{
	struct test1 *data = info;
	acpr_info("test1 eip");

	u64 orig_lbr_depth = lbr_depth_save();
	u64 orig_lbr_ctl = lbr_ctl_save();

	AASSERT_EQ("d", 0, wrmsrl_safe(MSR_ARCH_LBR_CTL, 0));
	AASSERT_EQ("d", 0, albr_xrstors(data->xs, XFEATURE_MASK_LBR));

	u64 found_depth;
	rdmsrl(MSR_ARCH_LBR_DEPTH, found_depth);
	acpr_info("found depth %llu\n", found_depth);
	AASSERT_EQ("#llx", data->lbr_depth, found_depth);

	for (u64 i = 0; i < found_depth; i++) {
		u64 info, from, to;
		AASSERT_EQ("d", 0, rdmsrl_safe(MSR_ARCH_LBR_INFO_0 + i, &info));
		AASSERT_EQ("d", 0, rdmsrl_safe(MSR_ARCH_LBR_FROM_0 + i, &from));
		AASSERT_EQ("d", 0, rdmsrl_safe(MSR_ARCH_LBR_TO_0 + i, &to));
		acpr_info("at depth %2llu lbr_info=%#llx vs %#llx\n", i, info,
			  data->xs->lbr.entries[i].info & ~0xffffull);
		acpr_info("at depth %2llu lbr_from=%#llx vs %#llx\n", i, from,
			  data->xs->lbr.entries[i].from);
		acpr_info("at depth %2llu lbr_to=%#llx vs %#llx\n", i, to,
			  data->xs->lbr.entries[i].to);
	}

aassert_fail:
	lbr_ctl_restore(orig_lbr_ctl);
	lbr_depth_restore(orig_lbr_depth);

	return 0;
}

static int albr_test1_doit(unsigned int lipid, unsigned int eipid)
{
	int ret = -EIO;

	struct albr_xregs_state *xs = NULL;
	struct test1 *test1 = NULL;

	xs = albr_xstate_alloc();
	AASSERT(xs);

	test1 = kmalloc(sizeof(struct test1), GFP_KERNEL);
	AASSERT(test1);
	test1->xs = xs;

	struct task_struct *lipthread = kthread_create_on_cpu(
		albr_test1_lip, test1, lipid, "albr-lip/%u");
	AASSERT(!IS_ERR(lipthread));
	get_task_struct(lipthread);
	wake_up_process(lipthread);
	AASSERT_EQ("d", 0, kthread_stop(lipthread));

	struct task_struct *eipthread = kthread_create_on_cpu(
		albr_test1_eip, test1, eipid, "albr-eip/%u");
	AASSERT(!IS_ERR(eipthread));
	get_task_struct(eipthread);
	wake_up_process(eipthread);
	AASSERT_EQ("d", 0, kthread_stop(eipthread));

	ret = 0;

aassert_fail:
	kfree(test1);
	kfree(xs);
	return ret;
}

static int albr_test1(void)
{
	unsigned int lipid = UINT_MAX, eipid = UINT_MAX;
	bool success = false;

	AASSERT(check_arch_lbr());

	int *lips_buf = kmalloc(nr_cpu_ids * sizeof(int), GFP_KERNEL);
	memset(lips_buf, -1, nr_cpu_ids * sizeof(int));
	on_each_cpu(albr_detect_cpu, lips_buf, 1);

	for (unsigned int i = 0; i < nr_cpu_ids; i++) {
		if (lips_buf[i] == 0)
			eipid = i;
		else if (lips_buf[i] == 1)
			lipid = i;
		else
			apr_info("lips_buf[%u]=%d\n", i, lips_buf[i]);
	}

	apr_info("lipid=%u, eipid=%u\n", lipid, eipid);

	kfree(lips_buf);

	if (lipid != UINT_MAX && eipid != UINT_MAX)
		AASSERT_EQ("d", 0, albr_test1_doit(lipid, eipid));

	success = true;

aassert_fail:
	apr_info("test 1 %s\n", success ? "succeeded" : "failed");
	return success ? 0 : -EIO;
}

static const albr_test albr_tests[] = {
	albr_test0,
	albr_test1,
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
