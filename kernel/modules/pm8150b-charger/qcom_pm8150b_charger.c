// SPDX-License-Identifier: GPL-2.0-only
/*
 * Qualcomm PM8150B (SMB5) battery charger: charge enable and supervision
 *
 * The charger keeps the float voltage, fast charge current and input current
 * limit it was left with by the boot firmware. This driver commands the
 * charge loop on, optionally lowers (never raises) the two battery limits to
 * the values of the monitored battery, and switches charging off again when
 * the PMIC or an external fuel gauge reports a condition charging must not
 * continue in.
 *
 * Register names, bit positions and parameter scaling follow the vendor
 * driver (LineageOS android_kernel_xiaomi_sm8250, branch lineage-22.2,
 * drivers/power/supply/qcom/):
 *   smb5-reg.h   lines 31-63    CHGR status and CHARGING_ENABLE_CMD
 *   smb5-reg.h   lines 130-141  AICL_ICL_STATUS and POWER_PATH_STATUS
 *   qpnp-smb5.c  lines 111-146  smb5_pm8150b_params: fcc 0..8 A in 50 mA
 *                               steps, fv 3.6..4.79 V in 10 mV steps,
 *                               AICL result 0..5 A in 50 mA steps
 *   smb5-lib.c   lines 394-415  value = raw * step + min
 *   smb5-lib.c   lines 2167-2183 the only writer of CHARGING_ENABLE_CMD
 */

#include <linux/bits.h>
#include <linux/device.h>
#include <linux/jiffies.h>
#include <linux/mod_devicetable.h>
#include <linux/interrupt.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/power_supply.h>
#include <linux/property.h>
#include <linux/regmap.h>
#include <linux/workqueue.h>

#include "pm8150b_charger.h"

/* Offsets from the CHGR peripheral base (0x1000 on PM8150B) */
#define CHGR_STATUS_1			0x006
#define  CHGR_STATUS_MASK		GENMASK(2, 0)
#define CHGR_STATUS_2			0x007
#define  CHGR_ERROR_BAT_OV		BIT(1)
#define CHGR_STATUS_7			0x00d
#define  BAT_TEMP_HOT_SOFT		BIT(5)
#define  BAT_TEMP_COLD_SOFT		BIT(4)
#define  BAT_TEMP_TOO_HOT		BIT(3)
#define  BAT_TEMP_TOO_COLD		BIT(2)
#define  BAT_TEMP_TOO_HOT_AFP		BIT(1)
#define  BAT_TEMP_TOO_COLD_AFP		BIT(0)
#define  BAT_TEMP_HOT_HARD		(BAT_TEMP_TOO_HOT | BAT_TEMP_TOO_HOT_AFP)
#define  BAT_TEMP_COLD_HARD		(BAT_TEMP_TOO_COLD | BAT_TEMP_TOO_COLD_AFP)
#define CHGR_CHARGING_ENABLE_CMD	0x042
#define  CHARGING_ENABLE_CMD_BIT	BIT(0)
#define CHGR_FAST_CHARGE_CURRENT_CFG	0x061
#define CHGR_FLOAT_VOLTAGE_CFG		0x070
#define CHGR_JEITA_EN_CFG		0x090
/* DCDC peripheral */
#define DCDC_AICL_ICL_STATUS		0x108
#define DCDC_POWER_PATH_STATUS		0x10b
#define  VALID_INPUT_POWER_SOURCE_STS	BIT(0)
#define DCDC_FSW_SEL			0x150
#define  DCDC_FSW_SEL_MASK		GENMASK(3, 0)
/* twice the switching frequency is selected: 2100 kHz, that is 1050 kHz */
#define  DCDC_FSW_1050_KHZ		0x08
/* USBIN peripheral */
#define USBIN_INT_RT_STS		0x310
#define  USBIN_OV_RT_STS		BIT(3)
#define USBIN_CMD_ICL_OVERRIDE		0x342
#define  ICL_OVERRIDE			BIT(0)
#define USBIN_ADAPTER_ALLOW_OVERRIDE	0x344
#define  ADAPTER_ALLOW_MASK		GENMASK(3, 0)
#define  ADAPTER_ALLOW_CONTINUOUS	BIT(3)
#define USBIN_LOAD_CFG			0x365
#define  ICL_OVERRIDE_AFTER_APSD	BIT(4)
#define USBIN_ICL_OPTIONS		0x366
#define  USBIN_MODE_CHG			BIT(0)
#define USBIN_CURRENT_LIMIT_CFG		0x370
/* MISC peripheral */
#define MISC_AICL_CMD			0x644
#define  RESTART_AICL			BIT(1)
#define MISC_SMB_EN_CMD			0x648
#define  EN_CP_CMD			BIT(0)
#define MISC_SMB_CFG			0x690
#define  SMB_EN_SEL			BIT(4)
#define MISC_WD_CFG			0x651

enum {
	INHIBIT_CHARGE = 0,
	TRICKLE_CHARGE,
	PRE_CHARGE,
	FULLON_CHARGE,
	TAPER_CHARGE,
	TERMINATE_CHARGE,
	PAUSE_CHARGE,
	DISABLE_CHARGE,
};

#define FCC_STEP_UA			50000
#define FCC_MAX_UA			8000000
#define FV_MIN_UV			3600000
#define FV_STEP_UV			10000
#define FV_MAX_UV			4790000
#define ICL_STEP_UA			50000

/* Charge current whenever the conditions for the battery maximum do not hold */
#define FCC_BASE_UA			2000000
/* Highest input current taken from a 9 V contract */
#define ICL_PD_MAX_UA			3000000
#define PD_FAST_UV			9000000
/* A PPS contract is taken like the 9 V one within this range */
#define PPS_FAST_MIN_UV			7000000
#define PPS_FAST_MAX_UV			11000000
/* Input current left to this charger while the charge pump runs */
#define CP_MAIN_ICL_UA			500000
/* "online" of a TCPM source supply */
#define TCPM_ONLINE_PPS			2
/*
 * Fuel gauge temperature window for more than the base current, in tenths of
 * a degree Celsius, with GAUGE_TEMP_HYST to get back in.
 */
#define FAST_TEMP_MIN			150
#define FAST_TEMP_MAX			400
/* An input limit stuck this low at 9 V means AICL collapsed: run it again. */
#define AICL_STUCK_UA			500000
#define AICL_STUCK_TIME			(30 * HZ)

#define MONITOR_INTERVAL		(10 * HZ)
#define MONITOR_INTERVAL_CP		HZ
/* Charging stays off for this long after the last observed fault. */
#define FAULT_HOLDOFF			(60 * HZ)

/*
 * Charge window for the fuel gauge temperature, in tenths of a degree
 * Celsius. Charging stops outside 0..45 and resumes inside 2..43. No reduced
 * current or voltage is applied near the edges, hence the narrow window.
 */
#define GAUGE_TEMP_COLD			0
#define GAUGE_TEMP_HOT			450
#define GAUGE_TEMP_HYST			20
/* Stop when the fuel gauge voltage exceeds the float voltage by this much. */
#define GAUGE_OV_MARGIN_UV		50000

#define FAULT_IO			BIT(0)
#define FAULT_BAT_OV			BIT(1)
#define FAULT_PMIC_HOT			BIT(2)
#define FAULT_PMIC_COLD			BIT(3)
#define FAULT_GAUGE_READ		BIT(4)
#define FAULT_GAUGE_HOT			BIT(5)
#define FAULT_GAUGE_COLD		BIT(6)
#define FAULT_GAUGE_OV			BIT(7)
#define FAULT_LIMITS			BIT(8)

struct pm8150b_charger {
	struct device *dev;
	struct regmap *regmap;
	u32 base;
	struct power_supply *psy;
	struct power_supply *gauge;
	struct delayed_work monitor;
	/* Serialises the charge enable decision and the state below. */
	struct mutex lock;
	unsigned int faults;
	unsigned long holdoff_end;
	bool holdoff;
	bool user_inhibit;
	bool suspended;
	bool enabled;
	unsigned int last_status;
	bool last_online;
	/* Fast polls left after a USBIN interrupt, while APSD settles. */
	unsigned int settle_polls;

	/* Higher input voltage from USB PD; only with "qcom,pd-source" */
	bool has_pd;
	struct power_supply *pd;
	struct notifier_block nb;
	unsigned int fcc_base;		/* register values */
	unsigned int fcc_fast;
	unsigned int fw_fsw;		/* as left by the boot firmware */
	unsigned int fw_icl;
	unsigned int fw_load_cfg;
	bool pd_9v;			/* 9 V or PPS in the fast range */
	bool pps;
	bool cp;			/* SMB_EN given to the charge pump */
	bool fast;
	bool usbin_ov;
	bool temp_valid;
	int temp;
	unsigned long aicl_ok;		/* jiffies */
};

static int pm8150b_read(struct pm8150b_charger *chip, unsigned int reg,
			unsigned int *val)
{
	return regmap_read(chip->regmap, chip->base + reg, val);
}

static int pm8150b_get_fcc_ua(struct pm8150b_charger *chip, int *ua)
{
	unsigned int raw;
	int ret;

	ret = pm8150b_read(chip, CHGR_FAST_CHARGE_CURRENT_CFG, &raw);
	if (ret)
		return ret;
	*ua = raw * FCC_STEP_UA;
	return 0;
}

static int pm8150b_get_fv_uv(struct pm8150b_charger *chip, int *uv)
{
	unsigned int raw;
	int ret;

	ret = pm8150b_read(chip, CHGR_FLOAT_VOLTAGE_CFG, &raw);
	if (ret)
		return ret;
	*uv = FV_MIN_UV + raw * FV_STEP_UV;
	return 0;
}

static int pm8150b_get_online(struct pm8150b_charger *chip, bool *online)
{
	unsigned int val;
	int ret;

	ret = pm8150b_read(chip, DCDC_POWER_PATH_STATUS, &val);
	if (ret)
		return ret;
	*online = val & VALID_INPUT_POWER_SOURCE_STS;
	return 0;
}

static unsigned int pm8150b_gauge_faults(struct pm8150b_charger *chip)
{
	union power_supply_propval val;
	unsigned int faults = 0;
	int cold = GAUGE_TEMP_COLD, hot = GAUGE_TEMP_HOT;
	int fv_uv;

	chip->temp_valid = false;

	if (power_supply_get_property(chip->gauge, POWER_SUPPLY_PROP_TEMP, &val)) {
		faults |= FAULT_GAUGE_READ;
	} else {
		if (chip->faults & FAULT_GAUGE_COLD)
			cold += GAUGE_TEMP_HYST;
		if (chip->faults & FAULT_GAUGE_HOT)
			hot -= GAUGE_TEMP_HYST;
		if (val.intval < cold)
			faults |= FAULT_GAUGE_COLD;
		else if (val.intval > hot)
			faults |= FAULT_GAUGE_HOT;
		chip->temp = val.intval;
		chip->temp_valid = true;
	}

	if (power_supply_get_property(chip->gauge, POWER_SUPPLY_PROP_VOLTAGE_NOW,
				      &val))
		faults |= FAULT_GAUGE_READ;
	else if (pm8150b_get_fv_uv(chip, &fv_uv))
		faults |= FAULT_IO;
	else if (val.intval > fv_uv + GAUGE_OV_MARGIN_UV)
		faults |= FAULT_GAUGE_OV;

	return faults;
}

static unsigned int pm8150b_read_faults(struct pm8150b_charger *chip)
{
	unsigned int faults = 0;
	unsigned int val;

	if (pm8150b_read(chip, CHGR_STATUS_2, &val))
		faults |= FAULT_IO;
	else if (val & CHGR_ERROR_BAT_OV)
		faults |= FAULT_BAT_OV;

	if (pm8150b_read(chip, CHGR_STATUS_7, &val)) {
		faults |= FAULT_IO;
	} else {
		if (val & BAT_TEMP_HOT_HARD)
			faults |= FAULT_PMIC_HOT;
		if (val & BAT_TEMP_COLD_HARD)
			faults |= FAULT_PMIC_COLD;
	}

	if (chip->gauge)
		faults |= pm8150b_gauge_faults(chip);

	return faults;
}

static int pm8150b_command_charging(struct pm8150b_charger *chip, bool enable)
{
	int ret;

	ret = regmap_update_bits(chip->regmap,
				 chip->base + CHGR_CHARGING_ENABLE_CMD,
				 CHARGING_ENABLE_CMD_BIT,
				 enable ? CHARGING_ENABLE_CMD_BIT : 0);
	if (ret)
		dev_err_ratelimited(chip->dev, "cannot %s charging: %d\n",
				    enable ? "enable" : "disable", ret);
	else
		chip->enabled = enable;
	return ret;
}

static int pm8150b_set_bits(struct pm8150b_charger *chip, unsigned int reg,
			    unsigned int mask, unsigned int val)
{
	int ret;

	/* Reads first, writes only a changed value. */
	ret = regmap_update_bits(chip->regmap, chip->base + reg, mask, val);
	if (ret)
		dev_err_ratelimited(chip->dev, "cannot write 0x%04x: %d\n",
				    chip->base + reg, ret);
	return ret;
}

/* Program the charge current and read it back. */
static int pm8150b_set_fcc(struct pm8150b_charger *chip, unsigned int raw)
{
	unsigned int check;
	int ret;

	ret = pm8150b_set_bits(chip, CHGR_FAST_CHARGE_CURRENT_CFG, 0xff, raw);
	if (!ret)
		ret = pm8150b_read(chip, CHGR_FAST_CHARGE_CURRENT_CFG, &check);
	if (!ret && check != raw)
		ret = -EIO;
	return ret;
}

/* USB PD state of the port: PD in use, and the contract if there is one. */
static bool pm8150b_get_pd(struct pm8150b_charger *chip, int *uv, int *ua,
			   bool *pps)
{
	union power_supply_propval val;

	*uv = 0;
	*ua = 0;
	*pps = false;
	if (!chip->pd) {
		struct power_supply *psy;

		/* The port driver may register long after this one. */
		psy = power_supply_get_by_reference(dev_fwnode(chip->dev),
						    "qcom,pd-source");
		if (IS_ERR_OR_NULL(psy))
			return false;
		WRITE_ONCE(chip->pd, psy);
	}

	if (power_supply_get_property(chip->pd, POWER_SUPPLY_PROP_USB_TYPE, &val))
		return false;
	/* The type names what the source can do, also on a fixed contract. */
	switch (val.intval) {
	case POWER_SUPPLY_USB_TYPE_PD:
	case POWER_SUPPLY_USB_TYPE_PD_PPS:
	case POWER_SUPPLY_USB_TYPE_PD_SPR_AVS:
	case POWER_SUPPLY_USB_TYPE_PD_PPS_SPR_AVS:
		break;
	default:
		return false;
	}
	if (power_supply_get_property(chip->pd, POWER_SUPPLY_PROP_ONLINE, &val) ||
	    !val.intval)
		return true;
	*pps = val.intval == TCPM_ONLINE_PPS;
	/* With PPS the maximum is what could be asked for, not the contract. */
	if (power_supply_get_property(chip->pd,
				      *pps ? POWER_SUPPLY_PROP_CURRENT_NOW :
					     POWER_SUPPLY_PROP_CURRENT_MAX, &val))
		return true;
	*ua = val.intval;
	if (power_supply_get_property(chip->pd, POWER_SUPPLY_PROP_VOLTAGE_NOW, &val))
		return true;
	*uv = val.intval;
	return true;
}

static bool pm8150b_fast_temp(struct pm8150b_charger *chip)
{
	int min = FAST_TEMP_MIN, max = FAST_TEMP_MAX;

	if (!chip->temp_valid)
		return false;
	if (!chip->fast) {
		min += GAUGE_TEMP_HYST;
		max -= GAUGE_TEMP_HYST;
	}
	return chip->temp >= min && chip->temp <= max;
}

/*
 * Vendor smblib_select_sec_charger_locked(): SMB_EN goes to the charge pump
 * instead of a parallel charger, under hardware control.
 */
static int pm8150b_smb_en(struct pm8150b_charger *chip, bool on)
{
	int ret;

	if (!on) {
		ret = pm8150b_set_bits(chip, MISC_SMB_EN_CMD, EN_CP_CMD, 0);
		return pm8150b_set_bits(chip, MISC_SMB_CFG, SMB_EN_SEL, 0) ?: ret;
	}
	ret = pm8150b_set_bits(chip, MISC_SMB_CFG, SMB_EN_SEL, SMB_EN_SEL);
	return ret ?: pm8150b_set_bits(chip, MISC_SMB_EN_CMD, EN_CP_CMD,
				       EN_CP_CMD);
}

static void pm8150b_cp_off(struct pm8150b_charger *chip, const char *why)
{
	lockdep_assert_held(&chip->lock);
	if (!chip->cp)
		return;
	/* Kept until the writes went through, so that a failed one repeats. */
	if (pm8150b_smb_en(chip, false))
		return;
	chip->cp = false;
	dev_info(chip->dev, "charge pump deselected: %s\n", why);
}

/*
 * Input side of a USB PD contract, vendor smb5-lib.c:
 *   smblib_set_usb_pd_allowed_voltage()  without an override the PMIC keeps
 *       the 5 V window it saw at plug-in and takes 9 V for an overvoltage. It
 *       has to be in place before the source moves VBUS, hence on PD, not on
 *       the finished contract.
 *   smblib_set_usb_pd_fsw()              1050 kHz at 9 V
 *   smblib_icl_override()                SW_OVERRIDE_HC_MODE: the programmed
 *       input limit applies. With a PD contract the Type-C Rp level no longer
 *       tells what the source can deliver.
 * At 5 V the input limit is left to the hardware as before.
 */
static void pm8150b_update_pd(struct pm8150b_charger *chip, bool may_charge)
{
	unsigned int raw, icl;
	bool pd, pps, pd_9v, fast, ov;
	int uv, ua;
	int ret = 0;

	lockdep_assert_held(&chip->lock);
	if (!chip->has_pd)
		return;

	pd = pm8150b_get_pd(chip, &uv, &ua, &pps);
	pd_9v = pd && ua >= ICL_STEP_UA &&
		(pps ? uv >= PPS_FAST_MIN_UV && uv <= PPS_FAST_MAX_UV :
		       uv == PD_FAST_UV);
	fast = pd_9v && may_charge && pm8150b_fast_temp(chip);
	chip->pps = pps;

	/* Before anything else changes, and before the input limit goes up */
	if (!fast || !pps)
		pm8150b_cp_off(chip, !pps ? "no PPS contract" :
			       !pd_9v ? "contract out of range" :
			       !may_charge ? "charging stopped" :
					     "battery temperature");

	/* Down before the input changes, up only after it did. */
	if (!fast && pm8150b_set_fcc(chip, chip->fcc_base)) {
		dev_err(chip->dev, "cannot lower the charge current, charging stays off\n");
		chip->faults |= FAULT_LIMITS;
		pm8150b_command_charging(chip, false);
	}

	if (pd) {
		ret |= pm8150b_set_bits(chip, DCDC_FSW_SEL, DCDC_FSW_SEL_MASK,
					DCDC_FSW_1050_KHZ);
		ret |= pm8150b_set_bits(chip, USBIN_ADAPTER_ALLOW_OVERRIDE,
					ADAPTER_ALLOW_MASK,
					ADAPTER_ALLOW_CONTINUOUS);
	} else {
		pm8150b_set_bits(chip, USBIN_ADAPTER_ALLOW_OVERRIDE,
				 ADAPTER_ALLOW_MASK, 0);
		pm8150b_set_bits(chip, DCDC_FSW_SEL, DCDC_FSW_SEL_MASK,
				 chip->fw_fsw & DCDC_FSW_SEL_MASK);
	}

	if (pd_9v) {
		icl = min(ua, chip->cp ? CP_MAIN_ICL_UA : ICL_PD_MAX_UA) / ICL_STEP_UA;
		ret |= pm8150b_set_bits(chip, USBIN_CURRENT_LIMIT_CFG, 0xff, icl);
		ret |= pm8150b_set_bits(chip, USBIN_ICL_OPTIONS, USBIN_MODE_CHG,
					USBIN_MODE_CHG);
		ret |= pm8150b_set_bits(chip, USBIN_CMD_ICL_OVERRIDE,
					ICL_OVERRIDE, 0);
		ret |= pm8150b_set_bits(chip, USBIN_LOAD_CFG,
					ICL_OVERRIDE_AFTER_APSD,
					ICL_OVERRIDE_AFTER_APSD);
	} else if (chip->pd_9v) {
		pm8150b_set_bits(chip, USBIN_LOAD_CFG, ICL_OVERRIDE_AFTER_APSD,
				 chip->fw_load_cfg & ICL_OVERRIDE_AFTER_APSD);
		pm8150b_set_bits(chip, USBIN_CURRENT_LIMIT_CFG, 0xff,
				 chip->fw_icl);
	}

	if (fast && (ret || pm8150b_set_fcc(chip, chip->fcc_fast))) {
		dev_warn_ratelimited(chip->dev, "9 V setup failed, staying at the base current\n");
		fast = false;
		if (pm8150b_set_fcc(chip, chip->fcc_base)) {
			chip->faults |= FAULT_LIMITS;
			pm8150b_command_charging(chip, false);
		}
	}

	if (pd_9v != chip->pd_9v || fast != chip->fast)
		dev_info(chip->dev, "input %d mV %d mA, battery at most %u mA\n",
			 uv / 1000, ua / 1000,
			 (fast ? chip->fcc_fast : chip->fcc_base) *
			 (FCC_STEP_UA / 1000));
	if (pd_9v != chip->pd_9v)
		chip->aicl_ok = jiffies;
	chip->pd_9v = pd_9v;
	chip->fast = fast;

	if (!pm8150b_read(chip, USBIN_INT_RT_STS, &raw)) {
		ov = raw & USBIN_OV_RT_STS;
		if (ov && !chip->usbin_ov)
			dev_warn(chip->dev, "input overvoltage (contract %d mV)\n",
				 uv / 1000);
		chip->usbin_ov = ov;
	}

	if (!pd_9v || !chip->enabled || chip->cp ||
	    pm8150b_read(chip, DCDC_AICL_ICL_STATUS, &raw) ||
	    raw * ICL_STEP_UA > AICL_STUCK_UA) {
		chip->aicl_ok = jiffies;
	} else if (time_after(jiffies, chip->aicl_ok + AICL_STUCK_TIME)) {
		dev_info(chip->dev, "input limit stuck at %u mA, restarting AICL\n",
			 raw * (ICL_STEP_UA / 1000));
		regmap_write_bits(chip->regmap, chip->base + MISC_AICL_CMD,
				  RESTART_AICL, RESTART_AICL);
		chip->aicl_ok = jiffies;
	}
}

/* Decide whether charging may run and command the PMIC accordingly. */
static void pm8150b_update(struct pm8150b_charger *chip)
{
	/* Limits that are not applied and verified stay a fault until re-probe. */
	unsigned int faults = chip->faults & FAULT_LIMITS;
	bool enable;

	lockdep_assert_held(&chip->lock);

	faults |= pm8150b_read_faults(chip);
	if (faults != chip->faults) {
		if (faults)
			dev_warn(chip->dev, "charging stopped, faults 0x%03x\n",
				 faults);
		else
			dev_info(chip->dev, "faults cleared\n");
		chip->faults = faults;
	}
	if (faults) {
		chip->holdoff = true;
		chip->holdoff_end = jiffies + FAULT_HOLDOFF;
	} else if (chip->holdoff && time_after(jiffies, chip->holdoff_end)) {
		chip->holdoff = false;
	}

	enable = !faults && !chip->holdoff && !chip->user_inhibit &&
		 !chip->suspended;
	/* Written every time so that a lost or failed write is repeated. */
	pm8150b_command_charging(chip, enable);
	pm8150b_update_pd(chip, enable);
}

static void pm8150b_monitor(struct work_struct *work)
{
	struct pm8150b_charger *chip =
		container_of(to_delayed_work(work), struct pm8150b_charger,
			     monitor);
	unsigned int status = 0;
	bool online = false;
	bool changed;

	mutex_lock(&chip->lock);
	pm8150b_update(chip);
	pm8150b_read(chip, CHGR_STATUS_1, &status);
	pm8150b_get_online(chip, &online);
	status &= CHGR_STATUS_MASK;
	changed = status != chip->last_status || online != chip->last_online;
	chip->last_status = status;
	chip->last_online = online;
	mutex_unlock(&chip->lock);

	if (changed)
		power_supply_changed(chip->psy);

	if (READ_ONCE(chip->settle_polls)) {
		WRITE_ONCE(chip->settle_polls, chip->settle_polls - 1);
		schedule_delayed_work(&chip->monitor, msecs_to_jiffies(500));
		return;
	}
	schedule_delayed_work(&chip->monitor, READ_ONCE(chip->cp) ?
			      MONITOR_INTERVAL_CP : MONITOR_INTERVAL);
}

/*
 * Plug-in (both edges) and APSD source change. The power path and the
 * charger state settle within about a second of the edge, so poll every
 * 500 ms for a few rounds instead of waiting for the 10 s monitor.
 */
static irqreturn_t pm8150b_usbin_irq(int irq, void *data)
{
	struct pm8150b_charger *chip = data;

	WRITE_ONCE(chip->settle_polls, 6);
	mod_delayed_work(system_wq, &chip->monitor, msecs_to_jiffies(50));
	return IRQ_HANDLED;
}

/* The port changed its contract; the input has to follow within milliseconds. */
static int pm8150b_psy_event(struct notifier_block *nb, unsigned long event,
			     void *data)
{
	struct pm8150b_charger *chip =
		container_of(nb, struct pm8150b_charger, nb);
	struct power_supply *psy = data, *pd = READ_ONCE(chip->pd);

	if (event != PSY_EVENT_PROP_CHANGED || READ_ONCE(chip->suspended))
		return NOTIFY_DONE;
	if (pd ? psy == pd : psy != chip->psy && psy != chip->gauge)
		mod_delayed_work(system_wq, &chip->monitor, 0);
	return NOTIFY_OK;
}

static char *pm8150b_supplicants[] = { "mm8013" };
static const char * const pm8150b_irq_names[] = {
	"usbin-plugin", "usbin-src-change",
};

static int pm8150b_get_status(struct pm8150b_charger *chip, int *status,
			      int *charge_type)
{
	unsigned int val;
	bool online;
	int ret;

	ret = pm8150b_get_online(chip, &online);
	if (ret)
		return ret;
	ret = pm8150b_read(chip, CHGR_STATUS_1, &val);
	if (ret)
		return ret;

	*charge_type = POWER_SUPPLY_CHARGE_TYPE_NONE;
	if (!online) {
		*status = POWER_SUPPLY_STATUS_DISCHARGING;
		return 0;
	}

	switch (val & CHGR_STATUS_MASK) {
	case TRICKLE_CHARGE:
	case PRE_CHARGE:
		*status = POWER_SUPPLY_STATUS_CHARGING;
		*charge_type = POWER_SUPPLY_CHARGE_TYPE_TRICKLE;
		break;
	case FULLON_CHARGE:
		*status = POWER_SUPPLY_STATUS_CHARGING;
		*charge_type = POWER_SUPPLY_CHARGE_TYPE_FAST;
		break;
	case TAPER_CHARGE:
		*status = POWER_SUPPLY_STATUS_CHARGING;
		*charge_type = POWER_SUPPLY_CHARGE_TYPE_STANDARD;
		break;
	case TERMINATE_CHARGE:
		*status = POWER_SUPPLY_STATUS_FULL;
		break;
	case INHIBIT_CHARGE:
	case PAUSE_CHARGE:
	case DISABLE_CHARGE:
	default:
		*status = POWER_SUPPLY_STATUS_NOT_CHARGING;
		break;
	}
	return 0;
}

static int pm8150b_get_health(struct pm8150b_charger *chip, int *health)
{
	unsigned int faults, val;
	int ret;

	ret = pm8150b_read(chip, CHGR_STATUS_7, &val);
	if (ret)
		return ret;

	mutex_lock(&chip->lock);
	faults = chip->faults;
	mutex_unlock(&chip->lock);

	if (faults & (FAULT_BAT_OV | FAULT_GAUGE_OV))
		*health = POWER_SUPPLY_HEALTH_OVERVOLTAGE;
	else if (faults & (FAULT_PMIC_HOT | FAULT_GAUGE_HOT))
		*health = POWER_SUPPLY_HEALTH_OVERHEAT;
	else if (faults & (FAULT_PMIC_COLD | FAULT_GAUGE_COLD))
		*health = POWER_SUPPLY_HEALTH_COLD;
	else if (faults)
		*health = POWER_SUPPLY_HEALTH_UNSPEC_FAILURE;
	else if (val & BAT_TEMP_HOT_SOFT)
		*health = POWER_SUPPLY_HEALTH_WARM;
	else if (val & BAT_TEMP_COLD_SOFT)
		*health = POWER_SUPPLY_HEALTH_COOL;
	else
		*health = POWER_SUPPLY_HEALTH_GOOD;
	return 0;
}

static int pm8150b_get_property(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	struct pm8150b_charger *chip = power_supply_get_drvdata(psy);
	unsigned int raw;
	int status, type;
	bool online;
	int ret;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		ret = pm8150b_get_online(chip, &online);
		if (ret)
			return ret;
		val->intval = online;
		return 0;
	case POWER_SUPPLY_PROP_STATUS:
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		ret = pm8150b_get_status(chip, &status, &type);
		if (ret)
			return ret;
		val->intval = psp == POWER_SUPPLY_PROP_STATUS ? status : type;
		return 0;
	case POWER_SUPPLY_PROP_HEALTH:
		return pm8150b_get_health(chip, &val->intval);
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		return pm8150b_get_fcc_ua(chip, &val->intval);
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		return pm8150b_get_fv_uv(chip, &val->intval);
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		/* The limit AICL settled on, not the configured maximum. */
		ret = pm8150b_read(chip, DCDC_AICL_ICL_STATUS, &raw);
		if (ret)
			return ret;
		val->intval = raw * ICL_STEP_UA;
		return 0;
	case POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR:
		mutex_lock(&chip->lock);
		val->intval = chip->user_inhibit ?
			POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE :
			POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO;
		mutex_unlock(&chip->lock);
		return 0;
	default:
		return -EINVAL;
	}
}

static int pm8150b_set_property(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val)
{
	struct pm8150b_charger *chip = power_supply_get_drvdata(psy);

	if (psp != POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR)
		return -EINVAL;
	if (val->intval != POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO &&
	    val->intval != POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE)
		return -EINVAL;

	mutex_lock(&chip->lock);
	chip->user_inhibit =
		val->intval == POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE;
	pm8150b_update(chip);
	mutex_unlock(&chip->lock);
	return 0;
}

static int pm8150b_property_is_writeable(struct power_supply *psy,
					 enum power_supply_property psp)
{
	return psp == POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR;
}

static const enum power_supply_property pm8150b_properties[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_CHARGE_TYPE,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
	POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
	POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR,
};

static const struct power_supply_desc pm8150b_psy_desc = {
	.name = "pm8150b-charger",
	.type = POWER_SUPPLY_TYPE_USB,
	.properties = pm8150b_properties,
	.num_properties = ARRAY_SIZE(pm8150b_properties),
	.get_property = pm8150b_get_property,
	.set_property = pm8150b_set_property,
	.property_is_writeable = pm8150b_property_is_writeable,
	.charge_behaviours = BIT(POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO) |
			     BIT(POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE),
};

int pm8150b_charger_select_cp(struct power_supply *psy, bool on)
{
	struct pm8150b_charger *chip;
	int ret = 0;

	if (IS_ERR_OR_NULL(psy) || psy->desc != &pm8150b_psy_desc)
		return -EINVAL;
	chip = power_supply_get_drvdata(psy);

	mutex_lock(&chip->lock);
	if (!on) {
		pm8150b_cp_off(chip, "released");
		if (chip->cp)
			ret = -EIO;
		else if (!chip->suspended)
			pm8150b_update_pd(chip, chip->enabled);
		goto unlock;
	}

	if (chip->suspended) {
		ret = -EBUSY;
		goto unlock;
	}
	/* Fresh faults, temperature and contract */
	pm8150b_update(chip);
	if (!chip->pps || !chip->fast) {
		ret = -EBUSY;
		goto unlock;
	}
	/* Marked first: this lowers the own input limit before SMB_EN rises */
	chip->cp = true;
	pm8150b_update_pd(chip, chip->enabled);
	if (!chip->cp) {
		ret = -EBUSY;
		goto unlock;
	}
	ret = pm8150b_smb_en(chip, true);
	if (ret) {
		pm8150b_cp_off(chip, "write error");
		pm8150b_update_pd(chip, chip->enabled);
	} else {
		dev_info(chip->dev, "charge pump selected\n");
		mod_delayed_work(system_wq, &chip->monitor, MONITOR_INTERVAL_CP);
	}
unlock:
	mutex_unlock(&chip->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(pm8150b_charger_select_cp);

/* Lower a limit register to at most @want; a lower programmed value stays. */
static int pm8150b_lower_limit(struct pm8150b_charger *chip, unsigned int reg,
			       unsigned int want, const char *name)
{
	unsigned int raw, check;
	int ret;

	ret = pm8150b_read(chip, reg, &raw);
	if (ret)
		return ret;
	if (raw <= want)
		return 0;

	ret = regmap_write(chip->regmap, chip->base + reg, want);
	if (ret)
		return ret;
	ret = pm8150b_read(chip, reg, &check);
	if (ret)
		return ret;
	if (check != want) {
		dev_err(chip->dev, "%s limit reads back 0x%02x, wrote 0x%02x\n",
			name, check, want);
		return -EIO;
	}
	dev_info(chip->dev, "%s limit lowered from 0x%02x to 0x%02x\n",
		 name, raw, want);
	return 0;
}

static int pm8150b_apply_battery_limits(struct pm8150b_charger *chip)
{
	struct power_supply_battery_info *info;
	int ret;

	ret = power_supply_get_battery_info(chip->psy, &info);
	if (ret == -ENODEV)
		return 0;	/* no monitored-battery: keep what is programmed */
	if (ret)
		return ret;

	if (info->constant_charge_current_max_ua >= 0) {
		ret = pm8150b_lower_limit(chip, CHGR_FAST_CHARGE_CURRENT_CFG,
					  info->constant_charge_current_max_ua /
					  FCC_STEP_UA, "fast charge current");
		if (ret)
			goto out;
	}

	if (info->constant_charge_voltage_max_uv >= 0) {
		if (info->constant_charge_voltage_max_uv < FV_MIN_UV) {
			ret = -EINVAL;
			goto out;
		}
		ret = pm8150b_lower_limit(chip, CHGR_FLOAT_VOLTAGE_CFG,
					  (info->constant_charge_voltage_max_uv -
					   FV_MIN_UV) / FV_STEP_UV,
					  "float voltage");
	}
out:
	power_supply_put_battery_info(chip->psy, info);
	return ret;
}

static int pm8150b_check_limits(struct pm8150b_charger *chip)
{
	int fcc_ua, fv_uv, ret;

	ret = pm8150b_get_fcc_ua(chip, &fcc_ua);
	if (ret)
		return ret;
	ret = pm8150b_get_fv_uv(chip, &fv_uv);
	if (ret)
		return ret;
	if (fcc_ua > FCC_MAX_UA || fv_uv > FV_MAX_UV) {
		dev_err(chip->dev, "limits out of range: %d uA, %d uV\n",
			fcc_ua, fv_uv);
		return -ERANGE;
	}
	dev_info(chip->dev, "charging with at most %d uA up to %d uV\n",
		 fcc_ua, fv_uv);
	return 0;
}

/* Split the verified battery limit into a base and a 9 V charge current. */
static int pm8150b_init_pd(struct pm8150b_charger *chip)
{
	int ret;

	ret = pm8150b_read(chip, CHGR_FAST_CHARGE_CURRENT_CFG, &chip->fcc_fast);
	if (!ret)
		ret = pm8150b_read(chip, DCDC_FSW_SEL, &chip->fw_fsw);
	if (!ret)
		ret = pm8150b_read(chip, USBIN_CURRENT_LIMIT_CFG, &chip->fw_icl);
	if (!ret)
		ret = pm8150b_read(chip, USBIN_LOAD_CFG, &chip->fw_load_cfg);
	if (ret)
		return ret;

	chip->fcc_base = min(chip->fcc_fast, FCC_BASE_UA / FCC_STEP_UA);
	ret = pm8150b_set_fcc(chip, chip->fcc_base);
	if (ret)
		return ret;
	chip->has_pd = true;
	dev_info(chip->dev, "%u mA, up to %u mA with a 9 V contract\n",
		 chip->fcc_base * (FCC_STEP_UA / 1000),
		 chip->fcc_fast * (FCC_STEP_UA / 1000));
	return 0;
}

static void pm8150b_log_state(struct pm8150b_charger *chip)
{
	static const struct {
		unsigned int reg;
		const char *name;
	} regs[] = {
		{ CHGR_STATUS_1, "status1" },
		{ CHGR_STATUS_2, "status2" },
		{ CHGR_STATUS_7, "status7" },
		{ CHGR_CHARGING_ENABLE_CMD, "enable" },
		{ CHGR_FAST_CHARGE_CURRENT_CFG, "fcc" },
		{ CHGR_FLOAT_VOLTAGE_CFG, "fv" },
		{ CHGR_JEITA_EN_CFG, "jeita-en" },
		{ DCDC_AICL_ICL_STATUS, "aicl-icl" },
		{ DCDC_POWER_PATH_STATUS, "power-path" },
		{ DCDC_FSW_SEL, "fsw-sel" },
		{ USBIN_INT_RT_STS, "usbin-rt" },
		{ USBIN_CMD_ICL_OVERRIDE, "icl-override" },
		{ USBIN_ADAPTER_ALLOW_OVERRIDE, "adapter-allow" },
		{ USBIN_LOAD_CFG, "load-cfg" },
		{ USBIN_ICL_OPTIONS, "icl-options" },
		{ USBIN_CURRENT_LIMIT_CFG, "icl-cfg" },
		{ MISC_WD_CFG, "wd-cfg" },
	};
	unsigned int val;
	int i;

	for (i = 0; i < ARRAY_SIZE(regs); i++) {
		if (pm8150b_read(chip, regs[i].reg, &val))
			dev_info(chip->dev, "%s: read failed\n", regs[i].name);
		else
			dev_info(chip->dev, "%s (0x%04x) = 0x%02x\n",
				 regs[i].name, chip->base + regs[i].reg, val);
	}
}

static void pm8150b_stop(struct pm8150b_charger *chip)
{
	cancel_delayed_work_sync(&chip->monitor);
	mutex_lock(&chip->lock);
	WRITE_ONCE(chip->suspended, true);
	pm8150b_cp_off(chip, "stopping");
	pm8150b_command_charging(chip, false);
	if (chip->has_pd) {
		pm8150b_set_fcc(chip, chip->fcc_base);
		chip->fast = false;
	}
	mutex_unlock(&chip->lock);
}

static int pm8150b_probe(struct platform_device *pdev)
{
	struct power_supply_config cfg = {};
	struct device *dev = &pdev->dev;
	struct pm8150b_charger *chip;
	int i, irq, ret;

	chip = devm_kzalloc(dev, sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;

	chip->dev = dev;
	chip->regmap = dev_get_regmap(dev->parent, NULL);
	if (!chip->regmap)
		return dev_err_probe(dev, -ENODEV, "no parent regmap\n");

	ret = device_property_read_u32(dev, "reg", &chip->base);
	if (ret)
		return dev_err_probe(dev, ret, "no base address\n");

	ret = devm_mutex_init(dev, &chip->lock);
	if (ret)
		return ret;
	INIT_DELAYED_WORK(&chip->monitor, pm8150b_monitor);
	/* Held until the limits below are applied and verified. */
	chip->faults = FAULT_LIMITS;
	platform_set_drvdata(pdev, chip);

	if (device_property_present(dev, "qcom,fuel-gauge")) {
		chip->gauge = devm_power_supply_get_by_reference(dev,
								 "qcom,fuel-gauge");
		if (IS_ERR(chip->gauge))
			return dev_err_probe(dev, PTR_ERR(chip->gauge),
					     "cannot look up the fuel gauge\n");
		if (!chip->gauge)
			return dev_err_probe(dev, -EPROBE_DEFER,
					     "fuel gauge not registered yet\n");
	}

	pm8150b_log_state(chip);

	cfg.drv_data = chip;
	cfg.fwnode = dev_fwnode(dev);
	/* The gauge reports this charger's state while it is online. */
	cfg.supplied_to = pm8150b_supplicants;
	cfg.num_supplicants = ARRAY_SIZE(pm8150b_supplicants);
	chip->psy = devm_power_supply_register(dev, &pm8150b_psy_desc, &cfg);
	if (IS_ERR(chip->psy))
		return dev_err_probe(dev, PTR_ERR(chip->psy),
				     "cannot register power supply\n");

	/*
	 * From here on the supply is visible, so failures leave it registered
	 * with charging held off instead of failing the probe half way.
	 */
	mutex_lock(&chip->lock);
	ret = pm8150b_apply_battery_limits(chip);
	if (!ret)
		ret = pm8150b_check_limits(chip);
	if (!ret && device_property_present(dev, "qcom,pd-source"))
		ret = pm8150b_init_pd(chip);
	if (ret)
		dev_err(dev, "battery limits not applied (%d), charging stays off\n",
			ret);
	else
		chip->faults &= ~FAULT_LIMITS;
	mutex_unlock(&chip->lock);

	if (chip->has_pd) {
		chip->nb.notifier_call = pm8150b_psy_event;
		if (power_supply_reg_notifier(&chip->nb)) {
			chip->nb.notifier_call = NULL;
			dev_warn(dev, "no notifier, following PD by polling\n");
		}
	}

	schedule_delayed_work(&chip->monitor, 0);

	/* Without these the 10 s poll still notices plug and unplug. */
	for (i = 0; i < ARRAY_SIZE(pm8150b_irq_names); i++) {
		irq = platform_get_irq_byname_optional(pdev, pm8150b_irq_names[i]);
		if (irq < 0)
			continue;
		ret = devm_request_threaded_irq(dev, irq, NULL, pm8150b_usbin_irq,
						IRQF_ONESHOT, pm8150b_irq_names[i],
						chip);
		if (ret)
			dev_warn(dev, "%s interrupt: %d\n", pm8150b_irq_names[i], ret);
	}
	return 0;
}

static void pm8150b_remove(struct platform_device *pdev)
{
	/*
	 * Nothing supervises the battery once the driver is gone, so the
	 * charge loop goes back to the state the driver found it in.
	 */
	struct pm8150b_charger *chip = platform_get_drvdata(pdev);

	if (chip->nb.notifier_call)
		power_supply_unreg_notifier(&chip->nb);
	chip->nb.notifier_call = NULL;
	pm8150b_stop(chip);

	/* The adapter override stays while VBUS may still be at 9 V. */
	if (chip->has_pd && chip->pd_9v) {
		pm8150b_set_bits(chip, USBIN_LOAD_CFG, ICL_OVERRIDE_AFTER_APSD,
				 chip->fw_load_cfg & ICL_OVERRIDE_AFTER_APSD);
		pm8150b_set_bits(chip, USBIN_CURRENT_LIMIT_CFG, 0xff,
				 chip->fw_icl);
	}
	if (chip->pd)
		power_supply_put(chip->pd);
	chip->pd = NULL;
}

static int pm8150b_suspend(struct device *dev)
{
	/* The monitor does not run while suspended: no unsupervised charge. */
	pm8150b_stop(dev_get_drvdata(dev));
	return 0;
}

static int pm8150b_resume(struct device *dev)
{
	struct pm8150b_charger *chip = dev_get_drvdata(dev);

	mutex_lock(&chip->lock);
	WRITE_ONCE(chip->suspended, false);
	mutex_unlock(&chip->lock);
	schedule_delayed_work(&chip->monitor, 0);
	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(pm8150b_pm_ops, pm8150b_suspend, pm8150b_resume);

static const struct of_device_id pm8150b_charger_of_match[] = {
	{ .compatible = "qcom,pm8150b-charger" },
	{ }
};
MODULE_DEVICE_TABLE(of, pm8150b_charger_of_match);

static struct platform_driver pm8150b_charger_driver = {
	.probe = pm8150b_probe,
	.remove = pm8150b_remove,
	.shutdown = pm8150b_remove,
	.driver = {
		.name = "qcom-pm8150b-charger",
		.of_match_table = pm8150b_charger_of_match,
		.pm = pm_sleep_ptr(&pm8150b_pm_ops),
	},
};
module_platform_driver(pm8150b_charger_driver);

MODULE_DESCRIPTION("Qualcomm PM8150B (SMB5) battery charger driver");
MODULE_LICENSE("GPL");
