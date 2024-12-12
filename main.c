#include <linux/sysfs.h>
#include "albr_private.h"

static void albr_kobj_release(struct kobject *kobj)
{
}

static struct kobject albr_kobj;

static const struct sysfs_ops albr_sysfs_ops = {
	.show = albr_test_show,
	.store = albr_test_store,
};

static struct attribute albr_attr_test = {
	.name = "test",
	.mode = 0644,
};

static struct attribute *albr_attrs[] = {
	&albr_attr_test,
	NULL,
};

ATTRIBUTE_GROUPS(albr);

static const struct kobj_type albr_kobj_type = {
	.sysfs_ops = &albr_sysfs_ops,
	.release = albr_kobj_release,
	.default_groups = albr_groups,
};

static int __init albr_init(void)
{
	int ret;

	ret = kobject_init_and_add(&albr_kobj, &albr_kobj_type, kernel_kobj,
				   "%s", "arch_lbr_test");
	if (ret)
		return ret;

	return 0;
}
module_init(albr_init);

static void __exit albr_exit(void)
{
	kobject_put(&albr_kobj);
}
module_exit(albr_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Arch LBR test module");
MODULE_AUTHOR("Vates");
