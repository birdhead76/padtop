// SPDX-License-Identifier: GPL-2.0-only
/*
 * TB371FC bring-up test: raise SMB_EN from the PM8150B for a short time, the
 * way the stock smb5 driver selects the charge pump, with the SMB1396 switcher
 * left off. Both PM8150B registers are put back after "seconds", on rmmod, and
 * as soon as the pump shows its switcher on or stops answering.
 */
#include <linux/device.h>
#include <linux/i2c.h>
#include <linux/jiffies.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/workqueue.h>

#define MISC_SMB_EN_CMD		0x1648
#define  EN_CP_CMD		BIT(0)
#define MISC_SMB_CFG		0x1690
#define  SMB_EN_SEL		BIT(4)

#define PUMP_SWITCH_EN		0x2631	/* bit 0 switcher, bit 1 slave */
#define PUMP_MODE_STATUS	0x2641
#define PUMP_CFG0		0x2634
#define  PUMP_SW_EN_SWITCHER	BIT(3)	/* switcher follows PUMP_SWITCH_EN */
#define PUMP_PRE_EN_DCDC	BIT(6)

static unsigned int seconds = 30;
module_param(seconds, uint, 0444);

static struct platform_device *adc;
static struct regmap *pmic;
static unsigned int old_cfg, old_cmd;
static unsigned long end;
static bool raised;
static struct delayed_work work;

/* Returns 0 when the pump answers and its switcher is off */
static int pump_check(bool first)
{
	struct device_node *np = of_find_compatible_node(NULL, NULL, "qcom,smb1396-cp");
	struct i2c_client *client = np ? of_find_i2c_device_by_node(np) : NULL;
	unsigned int sw = 0, mode = 0, cfg = 0;
	struct regmap *map;
	int ret = -ENODEV;

	of_node_put(np);
	if (!client)
		return -ENODEV;

	device_lock(&client->dev);
	map = client->dev.driver ? dev_get_regmap(&client->dev, NULL) : NULL;
	if (map) {
		ret = regmap_read(map, PUMP_SWITCH_EN, &sw);
		if (!ret)
			ret = regmap_read(map, PUMP_MODE_STATUS, &mode);
		if (!ret)
			ret = regmap_read(map, PUMP_CFG0, &cfg);
	}
	device_unlock(&client->dev);
	put_device(&client->dev);

	if (!ret && ((sw & 3) || (mode & PUMP_PRE_EN_DCDC) || !(cfg & PUMP_SW_EN_SWITCHER)))
		ret = -EBUSY;
	if (ret || first)
		pr_info("smben-test: pump switch %02x mode %02x cfg0 %02x: %d\n",
			sw, mode, cfg, ret);
	return ret;
}

static void restore(const char *why)
{
	unsigned int cfg = 0, cmd = 0;
	int r1, r2;

	if (!raised)
		return;
	raised = false;
	r1 = regmap_write(pmic, MISC_SMB_EN_CMD, old_cmd);
	r2 = regmap_write(pmic, MISC_SMB_CFG, old_cfg);
	regmap_read(pmic, MISC_SMB_EN_CMD, &cmd);
	regmap_read(pmic, MISC_SMB_CFG, &cfg);
	pr_info("smben-test: restored (%s): %d %d, cmd %02x cfg %02x\n",
		why, r1, r2, cmd, cfg);
}

static void work_fn(struct work_struct *w)
{
	if (pump_check(false)) {
		restore("pump not idle");
		return;
	}
	if (time_after(jiffies, end)) {
		restore("time is up");
		return;
	}
	schedule_delayed_work(&work, msecs_to_jiffies(100));
}

static int __init smben_init(void)
{
	struct device_node *np;
	int ret;

	seconds = clamp(seconds, 1U, 60U);
	np = of_find_node_by_path("/soc@0/spmi@c440000/pmic@2/adc@3100");
	adc = np ? of_find_device_by_node(np) : NULL;
	of_node_put(np);
	if (!adc)
		return -ENODEV;
	pmic = dev_get_regmap(adc->dev.parent, NULL);
	ret = pmic ? pump_check(true) : -ENODEV;
	if (!ret)
		ret = regmap_read(pmic, MISC_SMB_CFG, &old_cfg);
	if (!ret)
		ret = regmap_read(pmic, MISC_SMB_EN_CMD, &old_cmd);
	/* Only start from the state seen before: nothing selected, nothing on */
	if (!ret && (old_cfg != 0x02 || old_cmd != 0x00))
		ret = -EBUSY;
	if (ret)
		goto put;

	INIT_DELAYED_WORK(&work, work_fn);
	end = jiffies + seconds * HZ;
	raised = true;
	ret = regmap_update_bits(pmic, MISC_SMB_CFG, SMB_EN_SEL, SMB_EN_SEL);
	if (!ret)
		ret = regmap_update_bits(pmic, MISC_SMB_EN_CMD, EN_CP_CMD, EN_CP_CMD);
	if (ret) {
		restore("write failed");
		goto put;
	}
	pr_info("smben-test: SMB_EN raised for %u s\n", seconds);
	schedule_delayed_work(&work, msecs_to_jiffies(20));
	return 0;
put:
	platform_device_put(adc);
	return ret;
}
module_init(smben_init);

static void __exit smben_exit(void)
{
	cancel_delayed_work_sync(&work);
	restore("rmmod");
	platform_device_put(adc);
}
module_exit(smben_exit);

MODULE_DESCRIPTION("TB371FC SMB_EN bring-up test");
MODULE_LICENSE("GPL");
