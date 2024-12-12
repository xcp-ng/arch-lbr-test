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
