#include <linux/kthread.h>
#include "albr_private.h"

bool check_arch_lbr(void)
{
	if (!this_cpu_has(X86_FEATURE_ARCH_LBR))
		return false;
	if (!this_cpu_has(X86_FEATURE_XSAVES))
		return false;
	return true;
}

int accumulate_msrs(unsigned int msr, unsigned int count, u64 *out)
{
	u64 outval = 0;
	u64 tmp;
	int ret;
	for (unsigned int i = 0; i < count; i++) {
		if ((ret = rdmsrl_safe(msr + i, &tmp)))
			return ret;
		outval = add_adc(outval, tmp);
	}
	*out = outval;
	return 0;
}

int test_all_cpus(int (*threadfn)(void *data))
{
	unsigned int cpu;
	struct task_struct **threads =
		kcalloc(nr_cpu_ids, sizeof(void *), GFP_KERNEL);
	struct completion *completions =
		kcalloc(nr_cpu_ids, sizeof(struct completion), GFP_KERNEL);

	if (!threads) {
		apr_err("cannot allocate thread list\n");
		return -ENOMEM;
	}

	for_each_online_cpu(cpu) {
		init_completion(&completions[cpu]);
		struct task_struct *thread = kthread_create_on_cpu(
			threadfn, &completions[cpu], cpu, "albr/%u");
		if (!IS_ERR(thread)) {
			/*
			 * we must grab a reference to the kthread here;
			 * otherwise, if the kthread dies before we get a
			 * chance to stop it, kthread_stop() will end up
			 * referencing a dead object
			 */
			get_task_struct(thread);
			wake_up_process(thread);
			threads[cpu] = thread;
		} else {
			apr_err("cannot start thread on cpu %u: %ld\n", cpu,
				PTR_ERR(thread));
		}
	}
	for (unsigned int cpu = 0; cpu < nr_cpu_ids; cpu++) {
		if (!IS_ERR_OR_NULL(threads[cpu])) {
			wait_for_completion(&completions[cpu]);
			kthread_stop_put(threads[cpu]);
		}
	}

	kfree(threads);
	return 0;
}
