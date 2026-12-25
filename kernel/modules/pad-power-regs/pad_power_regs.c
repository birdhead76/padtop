// SPDX-License-Identifier: GPL-2.0-only
/*
 * TB371FC: read-only view of the charging registers for the pad-charge app.
 *
 *   /sys/kernel/pad_power/pm8150b       charger, Type-C and misc status
 *   /sys/kernel/pad_power/pm8150b_gpio  PMIC GPIOs
 *   /sys/kernel/pad_power/smb1396       charge pump on i2c16
 *
 * One "<address> <value>" line per register, in hex. The address lists are
 * fixed, nothing is ever written, and registers are only read when a file is.
 */
#include <linux/device.h>
#include <linux/i2c.h>
#include <linux/kobject.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/sysfs.h>

static const u16 pmic_regs[] = {
	0x1006, 0x1007, 0x100d, 0x1042, 0x1061, 0x1070, 0x1090,
	0x1107, 0x1108, 0x110b, 0x1140, 0x1150,
	0x1210,
	0x1307, 0x1308, 0x1310, 0x1342, 0x1344, 0x1365, 0x1366, 0x1370,
	0x1506, 0x1508, 0x1509, 0x150b,
	0x1606, 0x1607, 0x160a, 0x1648, 0x1651, 0x1690,
};

/* PM8150B has no GPIO 3, 4 and 7 */
static const u8 pmic_gpios[] = { 1, 2, 5, 6, 8, 9, 10, 11, 12 };
static const u8 gpio_regs[] = { 0x08, 0x40, 0x46 };

static const u16 pump_regs[] = {
	0x0103, 0x0104, 0x0105,
	0x2609, 0x2610, 0x2710, 0x2631, 0x2641, 0x2642, 0x2643, 0x2644,
	0x2632, 0x2634, 0x2635, 0x2636, 0x2637, 0x2656, 0x2669, 0x2671,
	0x267a, 0x2682, 0x2683, 0x27c3,
};

static struct platform_device *adc;	/* any PM8150B child: its parent has the regmap */
static struct kobject *kobj;

static int emit(struct regmap *map, unsigned int reg, char *buf, int len)
{
	unsigned int val;

	if (regmap_read(map, reg, &val))
		return sysfs_emit_at(buf, len, "%04x --\n", reg);
	return sysfs_emit_at(buf, len, "%04x %02x\n", reg, val);
}

static ssize_t pm8150b_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	struct regmap *map = dev_get_regmap(adc->dev.parent, NULL);
	int i, len = 0;

	if (!map)
		return -ENODEV;
	for (i = 0; i < ARRAY_SIZE(pmic_regs); i++)
		len += emit(map, pmic_regs[i], buf, len);
	return len;
}
static struct kobj_attribute pm8150b_attr = __ATTR_RO(pm8150b);

static ssize_t pm8150b_gpio_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	struct regmap *map = dev_get_regmap(adc->dev.parent, NULL);
	int i, j, len = 0;

	if (!map)
		return -ENODEV;
	for (i = 0; i < ARRAY_SIZE(pmic_gpios); i++)
		for (j = 0; j < ARRAY_SIZE(gpio_regs); j++)
			len += emit(map, 0xc000 + (pmic_gpios[i] - 1) * 0x100 + gpio_regs[j],
				    buf, len);
	return len;
}
static struct kobj_attribute pm8150b_gpio_attr = __ATTR_RO(pm8150b_gpio);

static ssize_t smb1396_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	struct device_node *np = of_find_compatible_node(NULL, NULL, "qcom,smb1396-cp");
	struct i2c_client *client = np ? of_find_i2c_device_by_node(np) : NULL;
	struct regmap *map;
	int i, len = -ENODEV;

	of_node_put(np);
	if (!client)
		return -ENODEV;

	/* The regmap belongs to the pump driver: keep it bound while reading */
	device_lock(&client->dev);
	map = client->dev.driver ? dev_get_regmap(&client->dev, NULL) : NULL;
	if (map)
		for (i = 0, len = 0; i < ARRAY_SIZE(pump_regs); i++)
			len += emit(map, pump_regs[i], buf, len);
	device_unlock(&client->dev);
	put_device(&client->dev);
	return len;
}
static struct kobj_attribute smb1396_attr = __ATTR_RO(smb1396);

static struct attribute *attrs[] = {
	&pm8150b_attr.attr,
	&pm8150b_gpio_attr.attr,
	&smb1396_attr.attr,
	NULL
};
static const struct attribute_group group = { .attrs = attrs };

static int __init pad_power_init(void)
{
	struct device_node *np;
	int ret;

	np = of_find_node_by_path("/soc@0/spmi@c440000/pmic@2/adc@3100");
	adc = np ? of_find_device_by_node(np) : NULL;
	of_node_put(np);
	if (!adc)
		return -ENODEV;

	kobj = kobject_create_and_add("pad_power", kernel_kobj);
	ret = kobj ? sysfs_create_group(kobj, &group) : -ENOMEM;
	if (ret) {
		kobject_put(kobj);
		platform_device_put(adc);
	}
	return ret;
}
module_init(pad_power_init);

static void __exit pad_power_exit(void)
{
	kobject_put(kobj);
	platform_device_put(adc);
}
module_exit(pad_power_exit);

MODULE_DESCRIPTION("TB371FC read-only view of the charging registers");
MODULE_LICENSE("GPL");
