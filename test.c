#include <linux/smp.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include "albr_tests.h"
#include "xss.h"

enum albr_exfuncs {
	ALBR_EXFUNC_RDMSR,
	ALBR_EXFUNC_MEMACCESS,
	ALBR_EXFUNC_MAX,
};

static const char *albr_exfunc_names[ALBR_EXFUNC_MAX] = {
	"rdmsr",
	"memaccess",
};

static enum albr_exfuncs albr_exfunc = ALBR_EXFUNC_MEMACCESS;

static int albr_set_exfunc(const char *val,
			   const struct kernel_param *kp)
{
	unsigned int i;

	for (i = 0; i < ALBR_EXFUNC_MAX; i++) {
		if (!strncmp(albr_exfunc_names[i], val,
			     strlen(albr_exfunc_names[i]))) {
			albr_exfunc = (enum albr_exfuncs)i;
			return 0;
		}
	}
	return -EINVAL;
}

static int albr_get_exfunc(char *buffer,
			   const struct kernel_param *kp)
{
	return sprintf(buffer, "%s\n", albr_exfunc_names[(unsigned int)albr_exfunc]);
}

module_param_call(exception_function, albr_set_exfunc, albr_get_exfunc, NULL, 0644);

static void albr_trigger_exception(void)
{
	switch (albr_exfunc) {
		case ALBR_EXFUNC_RDMSR:
		{
			/* force an exception by accessing a reserved MSR */
			/* 
			 * note: rdmsr is not yet usable on Xen since LER setting
			 * after exception injection is not yet implemented
			 */
			u64 dummy;
			acpr_info("forcing rdmsr exception %d\n", rdmsrl_safe(0x4000ffff, &dummy));
			break;
		}
		case ALBR_EXFUNC_MEMACCESS:
		{
			/* force an exception by accessing a non-canonical address */
			int dummy;
			acpr_info("forcing memaccess exception %lu\n",
				  copy_from_user(&dummy, (const void *)(1ull << 62),
						 sizeof(dummy)));
			break;
		}
		default:
			unreachable();
	}
}

static DEFINE_MUTEX(albr_test0_lock);

static int albr_test0_doit(unsigned int depth, u64 orig_lbr_ctl,
			   u64 curr_lbr_ctl)
{
	u64 lbr_info, lbr_from, lbr_to;
	u64 lbr_info_2, lbr_from_2, lbr_to_2;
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

	albr_trigger_exception();

	/* test with lbr active */

	ACCUMULATE_LBR(depth, lbr_info, lbr_from, lbr_to);
	TEST_LBR("ac summed", 0, 0, 0, NE, lbr_info, lbr_from, lbr_to);

	/* test xsaves with lbr active */

	READ_XS("x0", curr_lbr_ctl, depth, xs);

	/* phase 2 */

	AASSERT_EQ("d", 0, try_wrmsrl(MSR_ARCH_LBR_CTL, 0));

	/* test with lbr inactive */

	ACCUMULATE_LBR(depth, lbr_info, lbr_from, lbr_to);
	TEST_LBR("of summed", 0, 0, 0, NE, lbr_info, lbr_from, lbr_to);
	READ_LER(ler_info, ler_from, ler_to);
	TEST_LER("of       ", 0, 0, 0, NE, ler_info, ler_from, ler_to);

	/* test xsaves read with lbr inactive */

	READ_XS("xs", 0, depth, xs);
	ACCUMULATE_LBR_XS(depth, lbr_info_2, lbr_from_2, lbr_to_2, xs);
	TEST_LBR("xs summed", lbr_info, lbr_from, lbr_to, EQ, lbr_info_2,
		 lbr_from_2, lbr_to_2);
	TEST_LER_XS("xs       ", ler_info, ler_from, ler_to, EQ, xs);

	/* test xrstors */
	AASSERT_EQ("d", 0, albr_xrstors(xs, ALBR_XFEATURE_MASK_LBR));
	ACCUMULATE_LBR(depth, lbr_info_2, lbr_from_2, lbr_to_2);
	TEST_LBR("xr summed", lbr_info, lbr_from, lbr_to, EQ, lbr_info_2,
		 lbr_from_2, lbr_to_2);
	READ_LER(ler_info_2, ler_from_2, ler_to_2);
	TEST_LER("xr       ", ler_info, ler_from, ler_to, EQ, ler_info_2,
		 ler_from_2, ler_to_2);

	/* force vmexit if any */

	cpuid(0x1c, &eax, &ebx, &ecx, &edx);
	acpr_info("cpuid 0x1c: %08x %08x %08x", eax, ebx, ecx);

	/* test xsaves read once more with lbr inactive */

	READ_XS("x2", 0, depth, xs);
	ACCUMULATE_LBR_XS(depth, lbr_info_2, lbr_from_2, lbr_to_2, xs);
	TEST_LBR("x2 summed", lbr_info, lbr_from, lbr_to, EQ, lbr_info_2,
		 lbr_from_2, lbr_to_2);
	TEST_LER_XS("x2       ", ler_info, ler_from, ler_to, EQ, xs);

	/* clear lbr */

	AASSERT_EQ("d", 0, try_wrmsrl(MSR_ARCH_LBR_DEPTH, depth));

	/* test with lbr zeroed */

	ACCUMULATE_LBR(depth, lbr_info, lbr_from, lbr_to);
	TEST_LBR("of zeroed", 0, 0, 0, EQ, lbr_info, lbr_from, lbr_to);

	/* clearing lbr doesn't clear ler */

	READ_LER(ler_info_2, ler_from_2, ler_to_2);
	TEST_LER("of       ", ler_info, ler_from, ler_to, EQ, ler_info_2,
		 ler_from_2, ler_to_2);

	/* test xsaves read with lbr zeroed */

	READ_XS("x3", 0, depth, xs);
	ACCUMULATE_LBR_XS(depth, lbr_info, lbr_from, lbr_to, xs);
	TEST_LBR("x3 summed", 0, 0, 0, EQ, lbr_info, lbr_from, lbr_to);
	READ_LER(ler_info_2, ler_from_2, ler_to_2);
	TEST_LER("x3       ", ler_info, ler_from, ler_to, EQ, ler_info_2,
		 ler_from_2, ler_to_2);

	/* clear lbr with xrstors */
	memset(xs, 0, ALBR_XSTATE_SIZE);
	xs->header.xcomp_bv = XCOMP_BV_COMPACTED_FORMAT |
			      ALBR_XFEATURE_MASK_LBR;
	AASSERT_EQ("d", 0, albr_xrstors(xs, ALBR_XFEATURE_MASK_LBR));

	/* this should clear ler */
	READ_LER(ler_info, ler_from, ler_to);
	TEST_LER("r0       ", 0, 0, 0, EQ, ler_info, ler_from, ler_to);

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

	AASSERT_EQ("d", 0, albr_xsaves(data->xs, ALBR_XFEATURE_MASK_LBR));
	acpr_info("xs xstate_bv=%#llx xcomp_bv=%#llx\n",
		  data->xs->header.xfeatures, data->xs->header.xcomp_bv);
	AASSERT_EQ("#llx", (u64)ALBR_XFEATURE_MASK_LBR,
		   data->xs->header.xfeatures & ALBR_XFEATURE_MASK_LBR);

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
	AASSERT_EQ("d", 0, albr_xrstors(data->xs, ALBR_XFEATURE_MASK_LBR));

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

static albr_test albr_tests[] = {
	albr_test0,
	albr_test1,
};

albr_test albr_get_tests(int testno)
{
	if (testno < 0 || testno >= albr_max_tests())
		return NULL;
	return albr_tests[testno];
}

size_t albr_max_tests()
{
	return ARRAY_SIZE(albr_tests);
}
