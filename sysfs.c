#include "albr_private.h"
#include "albr_tests.h"

ssize_t albr_test_show(struct kobject *kobj, struct attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%zu\n", albr_max_tests());
}

ssize_t albr_test_store(struct kobject *kobj, struct attribute *attr,
			const char *buf, size_t count)
{
	int testno;
	int ret;
	albr_test test;

	ret = kstrtoint(buf, 10, &testno);
	if (ret)
		return ret;

	test = albr_get_tests(testno);
	if (!test)
		return -ENOENT;
	apr_info("running test %d\n", testno);
	ret = test();
	if (ret)
		return ret;
	return count;
}
