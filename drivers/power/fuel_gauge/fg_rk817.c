/*
 * (C) Copyright 2018 Rockchip Electronics Co., Ltd
 *
 * SPDX-License-Identifier:     GPL-2.0+
 */
#include <dm.h>
#include <errno.h>
#include <common.h>
#include <malloc.h>
#include <fdtdec.h>
#include <asm/gpio.h>
#include <linux/ctype.h>
#include <common.h>
#include <dt-bindings/gpio/gpio.h>
#include <power/pmic.h>
#include <dm/uclass-internal.h>
#include <power/charge_display.h>
#include <power/charge_animation.h>
#include <power/fuel_gauge.h>
#include <power/rk8xx_pmic.h>
#include <linux/usb/phy-rockchip-usb2.h>
#ifdef CONFIG_RKIMG_BOOTLOADER
#include <boot_rkimg.h>
#endif

DECLARE_GLOBAL_DATA_PTR;

static int dbg_enable;
#define DBG(args...) \
	do { \
		if (dbg_enable) { \
			printf(args); \
		} \
	} while (0)

#define DIV(value)	((value) ? (value) : 1)
#define ENABLE			0x01
#define DISABLE			0x00
#define MAX_INTERPOLATE		1000
#define MAX_PERCENTAGE		100
#define MAX_INT			0x7FFF

#define ADC_CONFIG0		0x0050
#define CUR_ADC_CFG0		0x0051
#define CUR_ADC_CFG1		0x0052
#define VOL_ADC_CFG0		0x0053
#define VOL_ADC_CFG1		0x0054
#define ADC_CONFIG1		0x0055
#define GG_CON			0x0056
#define GG_STS			0x0057
#define RELAX_THRE_H		0x0058
#define RELAX_THRE_L		0x0059
#define RELAX_VOL1_H		0x005a
#define RELAX_VOL1_L		0x005b
#define RELAX_VOL2_H		0x005c
#define RELAX_VOL2_L		0x005d
#define RELAX_CUR1_H		0x005e
#define RELAX_CUR1_L		0x005f
#define RELAX_CUR2_H		0x0060
#define RELAX_CUR2_L		0x0061
#define OCV_THRE_VOL		0x0062
#define OCV_VOL_H		0x0063
#define OCV_VOL_L		0x0064
#define OCV_VOL0_H		0x0065
#define OCV_VOL0_L		0x0066
#define OCV_CUR_H		0x0067
#define OCV_CUR_L		0x0068
#define OCV_CUR0_H		0x0069
#define OCV_CUR0_L		0x006a
#define PWRON_VOL_H		0x006b
#define PWRON_VOL_L		0x006c
#define PWRON_CUR_H		0x006d
#define PWRON_CUR_L		0x006e
#define OFF_CNT			0x006f
#define Q_INIT_H3		0x0070
#define Q_INIT_H2		0x0071
#define Q_INIT_L1		0x0072
#define Q_INIT_L0		0x0073
#define Q_PRES_H3		0x0074
#define Q_PRES_H2		0x0075
#define Q_PRES_L1		0x0076
#define Q_PRES_L0		0x0077
#define BAT_VOL_H		0x0078
#define BAT_VOL_L		0x0079
#define BAT_CUR_H		0x007a
#define BAT_CUR			0x007b
#define BAT_TS_H		0x007c
#define BAT_TS_L		0x007d
#define USB_VOL_H		0x007e
#define USB_VOL_L		0x007f
#define SYS_VOL_H		0x0080
#define SYS_VOL_L		0x0081
#define Q_MAX_H3		0x0082
#define Q_MAX_H2		0x0083
#define Q_MAX_L1		0x0084
#define Q_MAX_L0		0x0085
#define Q_TERM_H3		0x0086
#define Q_TERM_H2		0x0087
#define Q_TERM_L1		0x0088
#define Q_TERM_L0		0x0089
#define Q_OCV_H3		0x008a
#define Q_OCV_H2		0x008b
#define Q_OCV_L1		0x008c
#define Q_OCV_L0		0x008d
#define OCV_CNT			0x008e
#define SLEEP_CON_SAMP_CUR_H	0x008f
#define SLEEP_CON_SAMP_CUR	0x0090
#define CAL_OFFSET_H		0x0091
#define CAL_OFFSET_L		0x0092
#define VCALIB0_H		0x0093
#define VCALIB0_L		0x0094
#define VCALIB1_H		0x0095
#define VCALIB1_L		0x0096
#define IOFFSET_H		0x0097
#define IOFFSET_L		0x0098
#define BAT_R0			0x0099
#define SOC_REG0		0x009a
#define SOC_REG1		0x009b
#define SOC_REG2		0x009c
#define REMAIN_CAP_REG0		0x9d
#define REMAIN_CAP_REG1		0x9e
#define REMAIN_CAP_REG2		0x9f
#define NEW_FCC_REG0		0x00a0
#define NEW_FCC_REG1		0x00a1
#define NEW_FCC_REG2		0x00a2
#define DRV_VERSION		0x00a3
#define DATA7			0x00a4
#define FG_INIT			0x00a5
#define HALT_CNT_REG		0x00a6
#define DATA10			0x00a7
#define DATA11			0x00a8
#define VOL_ADC_B3		0x00a9
#define VOL_ADC_B2		0x00aa
#define VOL_ADC_B1		0x00ab
#define VOL_ADC_B_7_0		0x00ac
#define CUR_ADC_K3		0x00ad
#define CUR_ADC_K2		0x00ae
#define CUR_ADC_K1		0x00af
#define CUR_ADC_K0		0x00b0
#define PMIC_CHRG_STS		0x00eb
#define BAT_DISCHRG		0x00ec
#define BAT_CON			BIT(4)

#define USB_VOL_ADC_EN		BIT(4)
#define SYS_VOL_ADC_EN		BIT(6)

#define PMIC_CHRG_OUT		0x00E4
#define USB_CTRL_REG		0x00E5
#define PMIC_CHRG_IN		0x00E5
#define PMIC_CHRG_TERM		0x00E6
#define BAT_LTS_TS		0x00E9
#define PMIC_SYS_STS		0x00f0
#define PLUG_IN_STS		BIT(6)

/*
 * POWER_EN3 (data sheet 0xb4): the boost converter and the switch that
 * puts its 5V on the USB line, each with a write mask that has to be set
 * to change it; POWER_SLP_EN3 (0xb7) the same for the sleep state.
 */
#define RK817_POWER_EN3		0x00b4
#define RK817_BOOST_EN		BIT(1)
#define RK817_BOOST_EN_MASK	BIT(5)
#define RK817_OTG_EN		BIT(2)
#define RK817_OTG_EN_MASK	BIT(6)
#define RK817_POWER_SLP_EN3	0x00b7
/* ON_SOURCE: the charger switched the PMIC on (data sheet Rev 2.1) */
#define RK817_ON_PLUGIN		BIT(6)
/*
 * How long the plug-in bit of the PMIC may take to come in a boot the
 * charger switched on; rockchip,charger-detect-timeout-ms replaces it.
 */
#define CHARGER_DETECT_TIMEOUT_MS	3000

#define CHRG_TERM_DSOC		90
#define CHRG_TERM_K		650
#define CHRG_FULL_K		400
#define CHARGE_FINISH		(0x04 << 4)

/* CALI PARAM */
#define FINISH_CALI_CURR	1500
#define TERM_CALI_CURR		600
#define VIRTUAL_POWER_VOL	4200
#define VIRTUAL_POWER_CUR	1000
#define VIRTUAL_POWER_SOC	66
#define SECONDS(n)		((n) * 1000)

/* CHRG_CTRL_REG */
#define ILIM_450MA		(0x00)
#define ILIM_2000MA		(0x07)
#define ILIM_1500MA		(0x03)
#define VLIM_4500MV		(0x50)

enum charge_current {
	CHRG_CUR_1000MA,
	CHRG_CUR_1500MA,
	CHRG_CUR_2000MA,
	CHRG_CUR_2500MA,
	CHRG_CUR_2750MA,
	CHRG_CUR_3000MA,
	CHRG_CUR_3500MA,
	CHRG_CUR_500MA,
};

enum charge_voltage {
	CHRG_VOL_4100MV,
	CHRG_VOL_4150MV,
	CHRG_VOL_4200MV,
	CHRG_VOL_4250MV,
	CHRG_VOL_4300MV,
	CHRG_VOL_4350MV,
	CHRG_VOL_4400MV,
	CHRG_VOL_4450MV,
};

/* sample resistor and division */
#define SAMPLE_RES_10mR		10
#define SAMPLE_RES_20mR		20

#define CHRG_CT_EN		BIT(1)
#define MIN_FCC			500
#define CAP_INVALID		BIT(7)
#define DIS_ILIM_EN		BIT(3)

/* USB_CTRL_REG */
#define INPUT_CUR_MSK		0x0f
#define INPUT_VOL_MSK		0xf0
#define CHARGER_CUR_MSK		0x07
#define CHARGER_VOL_MSK		0x70

#define VOL_OUPUT_INSTANT_MODE	0x02

#define ADC_TO_CURRENT(adc_value, samp_res)	\
	(adc_value * 1720 / 1000 / samp_res)
#define CURRENT_TO_ADC(current, samp_res)	\
	(current * 1000 * samp_res / 1720)

#define ADC_TO_CAPACITY(adc_value, samp_res)	\
	(adc_value / 1000 * 1720 / 3600 / samp_res)
#define CAPACITY_TO_ADC(capacity, samp_res)	\
	(capacity * samp_res * 3600 / 1720 * 1000)

#define ADC_TO_CAPACITY_UAH(adc_value, samp_res)	\
	(adc_value / 3600 * 1720 / samp_res)
#define ADC_TO_CAPACITY_MAH(adc_value, samp_res)	\
	(adc_value / 1000 * 1720 / 3600 / samp_res)

enum tscur_sel {
	FLOW_OUT_10UA,
	FLOW_OUT_20UA,
	FLOW_OUT_30UA,
	FLOW_OUT_40UA,
};

/* charger type definition */
enum charger_type {
	NO_CHARGER = 0,
	USB_CHARGER,
	AC_CHARGER,
	DC_CHARGER,
	UNDEF_CHARGER,
};

enum power_supply_type {
	POWER_SUPPLY_TYPE_UNKNOWN = 0,
	POWER_SUPPLY_TYPE_USB,		/* Standard Downstream Port */
	POWER_SUPPLY_TYPE_USB_DCP,	/* Dedicated Charging Port */
	POWER_SUPPLY_TYPE_USB_CDP,	/* Charging Downstream Port */
	POWER_SUPPLY_TYPE_USB_FLOATING,	/* DCP without shorting D+/D- */
};

struct temp_chrg_table {
	int temp_down;
	int temp_up;
	int chrg_current;
	int chrg_voltage;
	int chrg_current_index;
	int chrg_voltage_index;
};

struct rk817_battery_device {
	struct udevice *dev;
	int				res_div;
	bool				is_first_power_on;
	bool				is_initialized;
	bool				bat_first_power_on;
	int				current_avg;
	int				current_pwron;
	int				voltage_usb;
	int				voltage_sys;
	int				voltage_avg;
	int				voltage_k;/* VCALIB0 VCALIB1 */
	int				voltage_b;
	u32				remain_cap;
	int				design_cap;
	int				nac;
	int				fcc;
	int				qmax;
	int				dsoc;
	int				rsoc;
	int				pwron_voltage;
	int				sm_linek;
	int				sm_old_cap;
	int				smooth_soc;
	u8				halt_cnt;
	bool				is_halt;
	int				dbg_pwr_dsoc;
	int				dbg_pwr_rsoc;
	int				dbg_pwr_vol;
	int				adc_allow_update;
	int				pwroff_min;
	int				chrg_cur_input;
	u32				*ocv_table;
	int				ocv_size;
	u32				design_capacity;
	u32				max_soc_offset;
	u32				virtual_power;
	u32				chrg_type;
	ulong				finish_chrg_base;
	ulong				term_sig_base;
	int				contact_res;
	int				ntc_factor;
	u32				bat_res_up;
	u32				bat_res_down;
	u32				variant;
	int				drv_version;
	struct temp_chrg_table		*tc_table;
	int				charge_index;
	int				tc_count;
	u32				*ntc_table;
	u32				ntc_size;
	int				ntc_degree_from;
	int				temperature;
	u32				*ntc_from;
	int				stop_smooth;
	/* the node with "dc_det_gpio", or an invalid node when there is none */
	ofnode				dc_det_node;
	/* the charger switched the PMIC on: only this boot waits for the bit */
	bool				plug_in_wake;
	/* the first query of the charger is over */
	bool				power_checked;
	/* what the previous query said */
	bool				was_online;
	/* rockchip,charger-detect-source = "pmic": the DC pin does not count */
	bool				ignore_dc;
	/* when the PMIC was set up for the charger, and whether it was asked
	 * again a second later
	 */
	ulong				init_time;
	bool				settled;
	/* the marks 150 ms and 1 s after the init are in the log */
	bool				marked_150;
	int				charger_detect_timeout_ms;
	/* what the D+/D- detection of the USB PHY said about the charger that
	 * is on, and whether it said anything about this one
	 */
	bool				usb_type_valid;
	u32				usb_type;
	/* the type is not detected before the charge animation showed its
	 * first frame: a detection blocks for 180 to 680 ms
	 */
	bool				defer_chg_type;
};

static u32 interpolate(int value, u32 *table, int size)
{
	u8 i;
	u16 d;

	for (i = 0; i < size; i++) {
		if (value < table[i])
			break;
	}

	if ((i > 0) && (i < size)) {
		d = (value - table[i - 1]) * (MAX_INTERPOLATE / (size - 1));
		d /= table[i] - table[i - 1];
		d = d + (i - 1) * (MAX_INTERPOLATE / (size - 1));
	} else {
		d = i * ((MAX_INTERPOLATE + size / 2) / size);
	}

	if (d > 1000)
		d = 1000;

	return d;
}

/* (a * b) / c */
static int32_t ab_div_c(u32 a, u32 b, u32 c)
{
	bool sign;
	u32 ans = MAX_INT;
	int tmp;

	sign = ((((a ^ b) ^ c) & 0x80000000) != 0);
	if (c != 0) {
		if (sign)
			c = -c;
		tmp = (a * b + (c >> 1)) / c;
		if (tmp < MAX_INT)
			ans = tmp;
	}

	if (sign)
		ans = -ans;

	return ans;
}

static int rk817_bat_read(struct rk817_battery_device *battery, u8 reg)
{
	return pmic_reg_read(battery->dev->parent, reg);
}

static void rk817_bat_write(struct rk817_battery_device *battery,
			    u8 reg, u8 buf)
{
	pmic_reg_write(battery->dev->parent, reg, buf);
}

static int rk817_bat_get_vaclib0(struct rk817_battery_device *battery)
{
	int vcalib_value = 0;

	vcalib_value |= rk817_bat_read(battery, VCALIB0_H) << 8;
	vcalib_value |= rk817_bat_read(battery, VCALIB0_L);

	return vcalib_value;
}

static int rk817_bat_get_vaclib1(struct rk817_battery_device *battery)
{
	int vcalib_value = 0;

	vcalib_value |= rk817_bat_read(battery, VCALIB1_H) << 8;
	vcalib_value |= rk817_bat_read(battery, VCALIB1_L);

	return vcalib_value;
}

static int rk817_bat_get_bat_ts(struct rk817_battery_device *battery)
{
	int temp_value = 0;

	temp_value = rk817_bat_read(battery, BAT_TS_H) << 8;
	temp_value |= rk817_bat_read(battery, BAT_TS_L);

	return temp_value;
}

static void rk817_bat_init_voltage_kb(struct rk817_battery_device *battery)
{
	int vcalib0, vcalib1;

	vcalib0 = rk817_bat_get_vaclib0(battery);
	vcalib1 =  rk817_bat_get_vaclib1(battery);

	if (battery->variant == RK809_ID) {
		battery->voltage_k = (1050 - 600) * 1000 / DIV(vcalib1 - vcalib0);
		battery->voltage_b = 1050 - (battery->voltage_k * vcalib1) / 1000;
	} else {
		battery->voltage_k = (4025 - 2300) * 1000 / DIV(vcalib1 - vcalib0);
		battery->voltage_b = 4025 - (battery->voltage_k * vcalib1) / 1000;
	}
}

/* power on battery voltage */
static int rk817_bat_get_pwron_voltage(struct rk817_battery_device *battery)
{
	int vol, val = 0, vol_temp;

	val = rk817_bat_read(battery, PWRON_VOL_H) << 8;
	val |= rk817_bat_read(battery, PWRON_VOL_L);
	vol = battery->voltage_k * val / 1000 + battery->voltage_b;
	if (battery->variant == RK809_ID) {
		vol_temp = (vol * battery->bat_res_up / battery->bat_res_down + vol);
		vol = vol_temp;
	}

	return vol;
}

static int rk817_bat_get_USB_voltage(struct rk817_battery_device *battery)
{
	int vol, val = 0, vol_temp;

	val = rk817_bat_read(battery, USB_VOL_L) << 0;
	val |= rk817_bat_read(battery, USB_VOL_H) << 8;

	vol = (battery->voltage_k * val / 1000 + battery->voltage_b) * 60 / 46;
	if (battery->variant == RK809_ID) {
		vol_temp = vol * battery->bat_res_up / battery->bat_res_down + vol;
		vol = vol_temp;
	}

	return vol;
}

static int rk817_bat_get_sys_voltage(struct rk817_battery_device *battery)
{
	int vol, val = 0, vol_temp;

	val = rk817_bat_read(battery, SYS_VOL_H) << 8;
	val |= rk817_bat_read(battery, SYS_VOL_L) << 0;

	vol = (battery->voltage_k * val / 1000 + battery->voltage_b) * 60 / 46;
	if (battery->variant == RK809_ID) {
		vol_temp = vol * battery->bat_res_up / battery->bat_res_down + vol;
		vol = vol_temp;
	}

	return vol;
}

static int rk817_bat_get_battery_voltage(struct rk817_battery_device *battery)
{
	int vol, val = 0, vol_temp;

	val = rk817_bat_read(battery, BAT_VOL_H) << 8;
	val |= rk817_bat_read(battery, BAT_VOL_L) << 0;

	vol = battery->voltage_k * val / 1000 + battery->voltage_b;
	if (battery->variant == RK809_ID) {
		vol_temp = (vol * battery->bat_res_up / battery->bat_res_down + vol);
		vol = vol_temp;
	}
	return vol;
}

static int rk817_bat_get_avg_current(struct rk817_battery_device *battery)
{
	int cur, val = 0;

	val |= rk817_bat_read(battery, BAT_CUR);
	val |= rk817_bat_read(battery, BAT_CUR_H) << 8;

	if (val & 0x8000)
		val -= 0x10000;

	cur = ADC_TO_CURRENT(val, battery->res_div);

	return cur;
}

static int rk817_bat_get_pwron_current(struct rk817_battery_device *battery)
{
	int cur, val = 0;

	val |= rk817_bat_read(battery, PWRON_CUR_L);
	val |= rk817_bat_read(battery, PWRON_CUR_H) << 8;

	if (val & 0x8000)
		val -= 0x10000;
	cur = ADC_TO_CURRENT(val, battery->res_div);

	return cur;
}

static void rk817_bat_calibration(struct rk817_battery_device *battery)
{
	int ioffset_value = 0;
	int temp;
	u8 buf = 0;

	if (rk817_bat_read(battery, ADC_CONFIG1) & 0x80) {
		ioffset_value = rk817_bat_read(battery, IOFFSET_H) << 8;
		ioffset_value |= rk817_bat_read(battery, IOFFSET_L);

		buf = (ioffset_value >> 8) & 0xff;
		rk817_bat_write(battery, CAL_OFFSET_H, buf);
		buf = (ioffset_value >> 0) & 0xff;
		rk817_bat_write(battery, CAL_OFFSET_L, buf);

		rk817_bat_init_voltage_kb(battery);
		temp = rk817_bat_read(battery, ADC_CONFIG1);
		rk817_bat_write(battery, ADC_CONFIG1, temp | 0x80);
	}
}

static void rk817_bat_set_charger_current(struct rk817_battery_device *battery,
					  int charger_current_sel)
{
	u8 charger_current;

	charger_current = rk817_bat_read(battery, PMIC_CHRG_OUT);
	charger_current &= ~CHARGER_CUR_MSK;
	charger_current |= ((charger_current_sel) | 0x08);
	rk817_bat_write(battery, PMIC_CHRG_OUT, charger_current);
}

static void rk817_bat_set_charger_voltage(struct rk817_battery_device *battery,
					  int charger_voltage_sel)
{
	u8 charger_voltage;

	charger_voltage = rk817_bat_read(battery, PMIC_CHRG_OUT);
	charger_voltage &= ~CHARGER_VOL_MSK;
	charger_voltage |= (charger_voltage_sel << 4);
	rk817_bat_write(battery, PMIC_CHRG_OUT, charger_voltage);
}

void rk817_bat_enable_usb2vsys(struct rk817_battery_device *battery)
{
	int usb2sys;

	DBG("enable usb2vsys!!!\n");
	usb2sys = rk817_bat_read(battery, PMIC_CHRG_TERM);
	usb2sys |= (0x01 << 6);
	rk817_bat_write(battery, PMIC_CHRG_TERM, usb2sys);
}

void rk817_bat_disable_usb2vsys(struct rk817_battery_device *battery)
{
	int usb2sys;

	if (battery->voltage_avg < 3800)
		return;
	DBG("disable usb2vsys!!!\n");
	usb2sys = rk817_bat_read(battery, PMIC_CHRG_TERM);
	usb2sys &= ~(0x01 << 6);
	rk817_bat_write(battery, PMIC_CHRG_TERM, usb2sys);
}

void rk817_bat_enable_charge(struct rk817_battery_device *battery)
{
	DBG("enable charge by BAT_LTS_TS\n");
	rk817_bat_write(battery, BAT_LTS_TS, 0xFF);
}

void rk817_bat_disable_charge(struct rk817_battery_device *battery)
{
	DBG("disable charge by BAT_LTS_TS\n");
	rk817_bat_write(battery, BAT_LTS_TS, 0x00);
}

static int rk817_bat_get_nts_res(struct rk817_battery_device *battery)
{
	int temp_value, res;
	int adc_to_vol;
	int bat_current;

	temp_value = rk817_bat_get_bat_ts(battery);
	adc_to_vol = temp_value * 1200 / 65536;
	bat_current = rk817_bat_get_avg_current(battery);
	res = (adc_to_vol * 1000 - bat_current * battery->contact_res) /
		battery->ntc_factor;

	DBG("res: %d,adc_to_vol: %d, bat_current: %d, ntc_factor: %d\n",
	    res, adc_to_vol, bat_current, battery->ntc_factor);

	return res;
}

static void rk817_bat_init_ts_detect(struct rk817_battery_device *battery)
{
	int value;

	/* the adc of ts1 controlled bit: enable */
	value = rk817_bat_read(battery, ADC_CONFIG0);
	rk817_bat_write(battery, ADC_CONFIG0, value | 0x20);

	/* source current to TS pin */
	value = rk817_bat_read(battery, ADC_CONFIG1);
	rk817_bat_write(battery, ADC_CONFIG1, value & 0xf7);

	/* ts pin flow out current in active state */
	value = rk817_bat_read(battery, ADC_CONFIG1);
	value &= 0xcf;
	value |= (FLOW_OUT_20UA << 4);
	rk817_bat_write(battery, ADC_CONFIG1, value);
	battery->ntc_factor = (FLOW_OUT_20UA + 1) * 10;
}

static u8 rk817_bat_decode_chrg_voltage(u32 chrg_voltage)
{
	if (chrg_voltage == 0)
		return 0xff;

	if (chrg_voltage < 4150)
		return CHRG_VOL_4100MV;
	else if (chrg_voltage < 4200)
		return CHRG_VOL_4100MV;
	else if (chrg_voltage < 4250)
		return CHRG_VOL_4200MV;
	else if (chrg_voltage < 4300)
		return CHRG_VOL_4250MV;
	else if (chrg_voltage < 4350)
		return CHRG_VOL_4300MV;
	else if (chrg_voltage < 4400)
		return CHRG_VOL_4350MV;
	else if (chrg_voltage < 4450)
		return CHRG_VOL_4400MV;
	else
		return CHRG_VOL_4450MV;
}

static u8 rk817_bat_decode_chrg_current(struct rk817_battery_device *battery,
					u32 chrg_current)
{
	int val;

	if (chrg_current == 0)
		return 0xff;

	val = chrg_current * battery->res_div / 10;
	if (val < 1000)
		return CHRG_CUR_500MA;
	else if (val < 1500)
		return CHRG_CUR_1000MA;
	else if (val < 2000)
		return CHRG_CUR_1500MA;
	else if (val < 2500)
		return CHRG_CUR_2000MA;
	else if (val < 2750)
		return CHRG_CUR_2500MA;
	else if (val < 3000)
		return CHRG_CUR_2750MA;
	else if (val < 3500)
		return CHRG_CUR_3000MA;
	else
		return CHRG_CUR_3500MA;
}

static void rk817_bat_temperature_chrg(struct rk817_battery_device *battery,
				       int now_temp)
{
	int i, up_temp, down_temp;

	for (i = 0; i < battery->tc_count; i++) {
		up_temp = battery->tc_table[i].temp_up;
		down_temp = battery->tc_table[i].temp_down;

		if (now_temp >= down_temp && now_temp <= up_temp) {
			/* Temp range or charger are not update, return */
			if (battery->charge_index == i) {
				DBG("charger voltage: %d, index: %d\n",
				    battery->tc_table[i].chrg_voltage,
				    battery->tc_table[i].chrg_voltage_index);
				DBG("charger current: %d, index: %d\n",
				    battery->tc_table[i].chrg_current,
				    battery->tc_table[i].chrg_current_index);
				return;
			}

			if (battery->tc_table[i].chrg_current != 0 &&
			    battery->tc_table[i].chrg_current_index != 0xff) {
				if (battery->voltage_avg < 3500)
					rk817_bat_set_charger_current(battery, CHRG_CUR_500MA);
				else
					rk817_bat_set_charger_current(battery,
								      battery->tc_table[i].chrg_current_index);
				DBG("T change: charger current: %d, index: %d\n",
				    battery->tc_table[i].chrg_current,
				    battery->tc_table[i].chrg_current_index);
			}

			if (battery->tc_table[i].chrg_voltage != 0 &&
			    battery->tc_table[i].chrg_voltage_index != 0xff) {
				rk817_bat_disable_usb2vsys(battery);
				rk817_bat_set_charger_voltage(battery,
							      battery->tc_table[i].chrg_voltage_index);
				rk817_bat_enable_usb2vsys(battery);
				DBG("T change: charger voltage: %d, index: %d\n",
				    battery->tc_table[i].chrg_voltage,
				    battery->tc_table[i].chrg_voltage_index);
			}

			battery->charge_index = i;
		}
	}

	if (now_temp <  battery->tc_table[0].temp_down ||
	    now_temp > battery->tc_table[battery->tc_count - 1].temp_up) {
		DBG("now temp: %d, (%d, %d) disable charge\n",
		    now_temp, battery->tc_table[0].temp_down,
		    battery->tc_table[battery->tc_count - 1].temp_up);
		rk817_bat_disable_charge(battery);
	} else {
		rk817_bat_enable_charge(battery);
	}
}

static void rk817_bat_update_temperature(struct rk817_battery_device *battery)
{
	u32 ntc_size, *ntc_table;
	int i = 0, res = 0;

	ntc_table = battery->ntc_table;
	ntc_size = battery->ntc_size;

	if (ntc_size) {
		res = rk817_bat_get_nts_res(battery);
		if (res == 0)
			return;

		DBG("<%d %d %d>\n", ntc_table[0], ntc_table[ntc_size - 1], ntc_size);
		if (res < ntc_table[ntc_size - 1]) {
			battery->temperature = 650;
			DBG("bat ntc upper max degree: r=%d\n", res);
		} else if (res > ntc_table[0]) {
			battery->temperature = (battery->ntc_degree_from) * 10;
			DBG("bat ntc lower min degree: r=%d\n", res);
		} else {
			for (i = 0; i < ntc_size; i++) {
				if (res >= ntc_table[i])
					break;
			}
			if (i <= 0)
				battery->temperature = (battery->ntc_degree_from) * 10;
			else
				battery->temperature = (i + battery->ntc_degree_from) * 10;
		}
		DBG("Temperature: %d\n", battery->temperature);
		rk817_bat_temperature_chrg(battery, battery->temperature / 10);
	}
}

static int rk817_bat_get_rsoc(struct rk817_battery_device *battery);

static void rk817_bat_init_coulomb_cap(struct rk817_battery_device *battery,
				       u32 capacity)
{
	u8 buf;
	u32 cap;
	u32 val;

	cap = CAPACITY_TO_ADC(capacity, battery->res_div);
	do {
		buf = (cap >> 24) & 0xff;
		rk817_bat_write(battery, Q_INIT_H3, buf);
		buf = (cap >> 16) & 0xff;
		rk817_bat_write(battery, Q_INIT_H2, buf);
		buf = (cap >> 8) & 0xff;
		rk817_bat_write(battery, Q_INIT_L1, buf);

		buf = (cap >> 0) & 0xff;
		val = rk817_bat_read(battery, Q_INIT_L0);
		if (val == buf) {
			rk817_bat_write(battery, Q_INIT_L0, buf + 1);
			cap += 1;
		} else {
			rk817_bat_write(battery, Q_INIT_L0, buf);
		}
		val = rk817_bat_read(battery, Q_INIT_H3) << 24;
		val |= rk817_bat_read(battery, Q_INIT_H2) << 16;
		val |= rk817_bat_read(battery, Q_INIT_L1) << 8;
		val |= rk817_bat_read(battery, Q_INIT_L0) << 0;
	} while (cap != val);

	battery->rsoc = rk817_bat_get_rsoc(battery);
	battery->remain_cap = capacity * 1000;
}

static bool rk817_bat_remain_cap_is_valid(struct rk817_battery_device *battery)
{
	return !(rk817_bat_read(battery, Q_PRES_H3) & CAP_INVALID);
}

static u32 rk817_bat_get_capacity_uah(struct rk817_battery_device *battery)
{
	u32 val = 0, capacity = 0;

	if (rk817_bat_remain_cap_is_valid(battery)) {
		val = rk817_bat_read(battery, Q_PRES_H3) << 24;
		val |= rk817_bat_read(battery, Q_PRES_H2) << 16;
		val |= rk817_bat_read(battery, Q_PRES_L1) << 8;
		val |= rk817_bat_read(battery, Q_PRES_L0) << 0;

		capacity = ADC_TO_CAPACITY_UAH(val, battery->res_div);
	}

	return capacity;
}

static int rk817_bat_get_capacity_mah(struct rk817_battery_device *battery)
{
	int val, capacity = 0;

	if (rk817_bat_remain_cap_is_valid(battery)) {
		val = rk817_bat_read(battery, Q_PRES_H3) << 24;
		val |= rk817_bat_read(battery, Q_PRES_H2) << 16;
		val |= rk817_bat_read(battery, Q_PRES_L1) << 8;
		val |= rk817_bat_read(battery, Q_PRES_L0) << 0;
		capacity = ADC_TO_CAPACITY(val, battery->res_div);
	}

	return capacity;
}

static void rk817_bat_save_cap(struct rk817_battery_device *battery,
			       int capacity)
{
	u8 buf;
	static u32 old_cap;

	if (capacity >= battery->qmax)
		capacity = battery->qmax;
	if (capacity <= 0)
		capacity = 0;
	if (old_cap == capacity)
		return;

	old_cap = capacity;
	buf = (capacity >> 16) & 0xff;
	rk817_bat_write(battery, REMAIN_CAP_REG2, buf);
	buf = (capacity >> 8) & 0xff;
	rk817_bat_write(battery, REMAIN_CAP_REG1, buf);
	buf = (capacity >> 0) & 0xff;
	rk817_bat_write(battery, REMAIN_CAP_REG0, buf);
}

static int rk817_bat_get_rsoc(struct rk817_battery_device *battery)
{
	int remain_cap;

	remain_cap = rk817_bat_get_capacity_uah(battery);

	return remain_cap * 100 / DIV(battery->fcc);
}

static int rk817_bat_vol_to_soc(struct rk817_battery_device *battery,
				int voltage)
{
	u32 *ocv_table, temp;
	int ocv_size, ocv_soc;

	ocv_table = battery->ocv_table;
	ocv_size = battery->ocv_size;
	temp = interpolate(voltage, ocv_table, ocv_size);
	ocv_soc = ab_div_c(temp, MAX_PERCENTAGE, MAX_INTERPOLATE);

	return ocv_soc;
}

static int rk817_bat_vol_to_cap(struct rk817_battery_device *battery,
				int voltage)
{
	u32 *ocv_table, temp;
	int ocv_size, capacity;

	ocv_table = battery->ocv_table;
	ocv_size = battery->ocv_size;
	temp = interpolate(voltage, ocv_table, ocv_size);
	capacity = ab_div_c(temp, battery->fcc, MAX_INTERPOLATE);

	return capacity;
}

static void rk817_bat_save_dsoc(struct rk817_battery_device *battery,
				int save_soc)
{
	static int last_soc = -1;

	if (last_soc != save_soc) {
		rk817_bat_write(battery, SOC_REG0, save_soc & 0xff);
		rk817_bat_write(battery, SOC_REG1, (save_soc >> 8) & 0xff);
		rk817_bat_write(battery, SOC_REG2, (save_soc >> 16) & 0xff);

		last_soc = save_soc;
	}
}

static int rk817_bat_get_prev_dsoc(struct rk817_battery_device *battery)
{
	int value;

	value = rk817_bat_read(battery, SOC_REG0);
	value |= rk817_bat_read(battery, SOC_REG1) << 8;
	value |= rk817_bat_read(battery, SOC_REG2) << 16;

	return value;
}

static int rk817_bat_get_prev_cap(struct rk817_battery_device *battery)
{
	int val = 0;

	val = rk817_bat_read(battery, REMAIN_CAP_REG2) << 16;
	val |= rk817_bat_read(battery, REMAIN_CAP_REG1) << 8;
	val |= rk817_bat_read(battery, REMAIN_CAP_REG0) << 0;

	return val;
}

static void rk817_bat_gas_gaugle_enable(struct rk817_battery_device *battery)
{
	int value;

	value = rk817_bat_read(battery, ADC_CONFIG0);
	rk817_bat_write(battery, ADC_CONFIG0, value | 0x80);
}

static bool is_rk817_bat_first_pwron(struct rk817_battery_device *battery)
{
	int value;

	value = rk817_bat_read(battery, GG_STS);

	if (value & BAT_CON) {
		rk817_bat_write(battery, GG_STS, value & (~BAT_CON));
		return true;
	}

	return false;
}

static int rk817_bat_get_off_count(struct rk817_battery_device *battery)
{
	int value;

	value = rk817_bat_read(battery, OFF_CNT);
	rk817_bat_write(battery, OFF_CNT, 0x00);

	return value;
}

static void rk817_bat_update_qmax(struct rk817_battery_device *battery,
				  u32 capacity)
{
	u8 buf;
	u32 cap_adc;

	cap_adc = CAPACITY_TO_ADC(capacity, battery->res_div);
	buf = (cap_adc >> 24) & 0xff;
	rk817_bat_write(battery, Q_MAX_H3, buf);
	buf = (cap_adc >> 16) & 0xff;
	rk817_bat_write(battery, Q_MAX_H2, buf);
	buf = (cap_adc >> 8) & 0xff;
	rk817_bat_write(battery, Q_MAX_L1, buf);
	buf = (cap_adc >> 0) & 0xff;
	rk817_bat_write(battery, Q_MAX_L0, buf);

	battery->qmax = capacity;
}

static void rk817_bat_save_fcc(struct rk817_battery_device *battery, int fcc)
{
	u8 buf;

	buf = (fcc >> 16) & 0xff;
	rk817_bat_write(battery, NEW_FCC_REG2, buf);
	buf = (fcc >> 8) & 0xff;
	rk817_bat_write(battery, NEW_FCC_REG1, buf);
	buf = (fcc >> 0) & 0xff;
	rk817_bat_write(battery, NEW_FCC_REG0, buf);
}

static void rk817_bat_first_pwron(struct rk817_battery_device *battery)
{
	battery->rsoc =
		rk817_bat_vol_to_soc(battery,
				     battery->pwron_voltage) * 1000;/* uAH */
	battery->dsoc = battery->rsoc;
	battery->fcc = battery->design_cap;

	battery->nac = rk817_bat_vol_to_cap(battery,
					    battery->pwron_voltage);

	rk817_bat_update_qmax(battery, battery->qmax);
	rk817_bat_save_fcc(battery, battery->fcc);
	DBG("%s, rsoc = %d, dsoc = %d, fcc = %d, nac = %d\n",
	    __func__, battery->rsoc, battery->dsoc, battery->fcc, battery->nac);
}

static int rk817_bat_get_fcc(struct rk817_battery_device *battery)
{
	u32 fcc = 0;

	fcc = rk817_bat_read(battery, NEW_FCC_REG2) << 16;
	fcc |= rk817_bat_read(battery, NEW_FCC_REG1) << 8;
	fcc |= rk817_bat_read(battery, NEW_FCC_REG0) << 0;

	if (fcc < MIN_FCC) {
		DBG("invalid fcc(%d), use design cap", fcc);
		fcc = battery->design_capacity;
		rk817_bat_save_fcc(battery, fcc);
	} else if (fcc > battery->qmax) {
		DBG("invalid fcc(%d), use qmax", fcc);
		fcc = battery->qmax;
		rk817_bat_save_fcc(battery, fcc);
	}

	return fcc;
}

static void rk817_bat_inc_halt_cnt(struct rk817_battery_device *battery)
{
	u8 cnt;

	cnt =  rk817_bat_read(battery, HALT_CNT_REG);
	rk817_bat_write(battery, HALT_CNT_REG, ++cnt);
}

static bool is_rk817_bat_last_halt(struct rk817_battery_device *battery)
{
	int pre_cap = rk817_bat_get_prev_cap(battery);
	int now_cap = rk817_bat_get_capacity_mah(battery);

	battery->nac = rk817_bat_vol_to_cap(battery,
					    battery->pwron_voltage);

	/* over 10%: system halt last time */
	if (now_cap > pre_cap) {
		if (abs(now_cap - pre_cap) > (battery->fcc / 10)) {
			rk817_bat_inc_halt_cnt(battery);
			return true;
		} else {
			return false;
		}
	} else {
		if (abs(battery->nac - pre_cap) > (battery->fcc / 5)) {
			rk817_bat_inc_halt_cnt(battery);
			return true;
		} else {
			return false;
		}
	}
}

static void rk817_bat_adc_init(struct rk817_battery_device *battery)
{
	int value;

	value = rk817_bat_read(battery, ADC_CONFIG0);
	value |= USB_VOL_ADC_EN | SYS_VOL_ADC_EN;
	rk817_bat_write(battery, ADC_CONFIG0, value);
}

static u8 rk817_bat_get_halt_cnt(struct rk817_battery_device *battery)
{
	return rk817_bat_read(battery, HALT_CNT_REG);
}

static int rk817_bat_is_initialized(struct rk817_battery_device *battery)
{
	u8 val = rk817_bat_read(battery, FG_INIT);

	return (val & 0x80);
}

static void rk817_bat_set_initialized_flag(struct rk817_battery_device *battery)
{
	u8 val = rk817_bat_read(battery, FG_INIT);

	rk817_bat_write(battery, FG_INIT, val | (0x80));
}

static void rk817_bat_not_first_pwron(struct rk817_battery_device *battery)
{
	int now_soc, now_cap, pre_soc, pre_cap;

	battery->fcc = rk817_bat_get_fcc(battery);
	pre_soc = rk817_bat_get_prev_dsoc(battery);
	pre_cap = rk817_bat_get_prev_cap(battery);

	now_cap = rk817_bat_get_capacity_uah(battery) / 1000;
	battery->halt_cnt = rk817_bat_get_halt_cnt(battery);
	battery->nac = rk817_bat_vol_to_cap(battery,
					    battery->pwron_voltage);
	battery->is_halt = is_rk817_bat_last_halt(battery);

	DBG("now_cap: %d, pre_cap: %d\n", now_cap, pre_cap);
	/* determine if there is charging */
	if ((now_cap > 0) && (now_cap > pre_cap + 10)) {
		if (now_cap >= battery->fcc)
			now_cap = battery->fcc;

		now_soc = now_cap * 1000 * 100 / battery->fcc;
		if (pre_soc < 100 * 1000)
			pre_soc += (now_soc - pre_cap * 1000 * 100 / battery->fcc);
		pre_cap = now_cap;

		if (pre_soc >= 100 * 1000)
			pre_soc = 100 * 1000;
		if (now_cap >= battery->fcc)
			pre_soc = 100 * 1000;
	}

	rk817_bat_init_coulomb_cap(battery, pre_cap);

	battery->remain_cap = rk817_bat_get_capacity_uah(battery);

	battery->dsoc = pre_soc;
	if (battery->dsoc > 100000)
		battery->dsoc = 100000;
	battery->nac = pre_cap;
	if (battery->nac < 0)
		battery->nac = 0;

	DBG("dsoc=%d cap=%d v=%d pwron_v =%d min=%d psoc=%d pcap=%d\n",
	    battery->dsoc, battery->nac, rk817_bat_get_battery_voltage(battery),
	    rk817_bat_get_pwron_voltage(battery),
	    battery->pwroff_min, rk817_bat_get_prev_dsoc(battery),
	    rk817_bat_get_prev_cap(battery));
}

static void rk817_bat_rsoc_init(struct rk817_battery_device *battery)
{
	int version, value;

	battery->is_first_power_on = is_rk817_bat_first_pwron(battery);
	battery->pwroff_min = rk817_bat_get_off_count(battery);
	battery->pwron_voltage = rk817_bat_get_pwron_voltage(battery);

	value = rk817_bat_read(battery, DRV_VERSION);
	/* drv_version: bit0~bit3 */
	version = value & 0x0f;
	/* drv_version: [0 15] */
	battery->drv_version &= 0x0f;
	DBG("reg read version:%d dts read version:%d\n", version, battery->drv_version);
	if (battery->drv_version != version) {
		battery->is_first_power_on = 1;
		value &= 0xf0;
		value |= battery->drv_version;
		rk817_bat_write(battery, DRV_VERSION, value);
	}

	DBG("battery = %d\n", rk817_bat_get_battery_voltage(battery));
	DBG("%s: is_first_power_on = %d, pwroff_min = %d, pwron_voltage = %d\n",
	    __func__, battery->is_first_power_on,
	    battery->pwroff_min, battery->pwron_voltage);

	if (battery->is_first_power_on)
		rk817_bat_first_pwron(battery);
	else
		rk817_bat_not_first_pwron(battery);

	battery->smooth_soc = battery->dsoc;
	battery->sm_old_cap = battery->remain_cap;

	rk817_bat_save_dsoc(battery, battery->dsoc);
	rk817_bat_save_cap(battery, battery->nac);
}

static int rk817_bat_calc_linek(struct rk817_battery_device *battery)
{
	int linek;

	linek = MAX_PERCENTAGE * MAX_INTERPOLATE * 1000 /
		(MAX_PERCENTAGE * MAX_INTERPOLATE - battery->rsoc + battery->dsoc);

	return linek;
}

static int rk817_bat_update_get_voltage(struct udevice *dev)
{
	struct rk817_battery_device *battery = dev_get_priv(dev);

	if (!battery->virtual_power && battery->voltage_k)
		return rk817_bat_get_battery_voltage(battery);
	else
		return VIRTUAL_POWER_VOL;
}

static int rk817_bat_update_get_current(struct udevice *dev)
{
	struct rk817_battery_device *battery = dev_get_priv(dev);

	if (!battery->virtual_power && battery->voltage_k)
		return rk817_bat_get_avg_current(battery);
	else
		return VIRTUAL_POWER_CUR;
}

static int rk817_bat_dwc_otg_check_dpdm(struct rk817_battery_device *battery)
{
	if (battery->variant == RK809_ID) {
		if (rk817_bat_read(battery, PMIC_SYS_STS) & PLUG_IN_STS)
			return AC_CHARGER;
		else
			return NO_CHARGER;
	} else {
		return rockchip_chg_get_type();
	}
}

/*
 * The level of "dc_det_gpio" of the board, 1 when the charger is on the
 * line as the flag of the device tree sees it; -1 when the board has no
 * such GPIO, or it is no input. The pin is only read: it is not requested,
 * so a board whose device tree names a pin that has another use keeps it.
 */
static int rk817_dc_det_level(struct rk817_battery_device *battery)
{
	const struct dm_gpio_ops *ops;
	struct ofnode_phandle_args args;
	struct udevice *gpio = NULL;
	int func, val;

	if (!ofnode_valid(battery->dc_det_node))
		return -1;

	if (ofnode_parse_phandle_with_args(battery->dc_det_node, "dc_det_gpio",
					   "#gpio-cells", 0, 0, &args) ||
	    args.args_count < 2 ||
	    uclass_get_device_by_ofnode(UCLASS_GPIO, args.node, &gpio))
		return -1;

	/* what is muxed to something else, or driven out, detects nothing */
	ops = gpio_get_ops(gpio);
	if (!ops->get_function)
		return -1;
	func = ops->get_function(gpio, args.args[0]);
	if (func != GPIOF_INPUT)
		return -1;

	val = ops->get_value(gpio, args.args[0]);
	if (val < 0)
		return -1;

	return args.args[1] & GPIO_ACTIVE_LOW ? !val : val;
}

/*
 * Whether a charger is on the board: the plug-in bit of the PMIC, or the
 * DC detection of the board. Both are checked on every query, so
 * unplugging is seen on either of them going. Some boards never set the
 * bit (the r46h keeps it 0 with the charger on: sys-sts:0 in the trace),
 * and the voltage on the line cannot be the witness there: with the 5V
 * output of the PMIC switched off the r46h measures 2102 mV on the line
 * with the adapter on (the 4728 mV before were the PMIC's own output),
 * so it is only traced. The DC detection is what the charger of the
 * kernel uses on these boards as well (rk817_charge_get_dc_state()).
 * "rockchip,charger-detect-source = "pmic"" on the battery node ignores
 * the pin, for a board whose pin reads wrong.
 */
static bool rk817_bat_power_is_online(struct rk817_battery_device *battery)
{
	int status;

	status = rk817_bat_read(battery, PMIC_SYS_STS);
	if (status >= 0 && (status & PLUG_IN_STS))
		return true;

	/* RK809 boards inherit the RK817 charger node and its DC GPIO. */
	return battery->variant == RK817_ID && !battery->ignore_dc &&
	       rk817_dc_det_level(battery) == 1;
}

/*
 * For the log file (uboot.log): the DC detection of the board. Which node
 * of the device tree names "dc_det_gpio", which pin that is, and what the
 * pin read when the charger was asked for the first time; so that it is
 * in the file where U-Boot takes the charger from.
 */
static char rk817_dc_det_desc[80];

const char *rk817_dc_det_log(void)
{
	return rk817_dc_det_desc;
}

static void rk817_dc_det_log_init(struct rk817_battery_device *battery)
{
	struct ofnode_phandle_args args;
	struct udevice *gpio = NULL;
	char bank[16], *at;
	const char *name = "";
	int offset = -1, flags = 0, level;

	if (battery->ignore_dc) {
		snprintf(rk817_dc_det_desc, sizeof(rk817_dc_det_desc),
			 "ignored: rockchip,charger-detect-source = pmic");
		return;
	}

	if (ofnode_valid(battery->dc_det_node)) {
		name = ofnode_get_name(battery->dc_det_node);
		if (!ofnode_parse_phandle_with_args(battery->dc_det_node,
						    "dc_det_gpio",
						    "#gpio-cells", 0, 0,
						    &args) &&
		    args.args_count >= 2) {
			offset = args.args[0];
			flags = args.args[1];
		}
	}

	if (offset < 0) {
		snprintf(rk817_dc_det_desc, sizeof(rk817_dc_det_desc),
			 "none: no usable dc_det_gpio, the PMIC plug-in bit alone decides");
		return;
	}

	/* the pin as the device trees name it: GPIO0_B3 */
	bank[0] = '\0';
	if (!uclass_get_device_by_ofnode(UCLASS_GPIO, args.node, &gpio) && gpio) {
		strlcpy(bank, gpio->name, sizeof(bank));
		at = strchr(bank, '@');
		if (at)
			*at = '\0';
		for (at = bank; *at; at++)
			*at = toupper(*at);
	}

	level = rk817_dc_det_level(battery);
	snprintf(rk817_dc_det_desc, sizeof(rk817_dc_det_desc),
		 "%s node, %s_%c%d, active-%s, level %d", name, bank,
		 'A' + offset / 8, offset % 8,
		 flags & GPIO_ACTIVE_LOW ? "low" : "high", level);
}

/*
 * For the log file (uboot.log): the charger as the PMIC saw it, step by
 * step. Each step: SYS_STS, CHRG_STS, the USB voltage, the DC detection
 * and POWER_EN3.
 */
static char rk817_chg_log[320];

const char *rk817_charger_log(void)
{
	return rk817_chg_log;
}

static void rk817_chg_log_mark(struct rk817_battery_device *battery,
			       const char *step)
{
	char line[72];

	/*
	 * The charger registers come along: PMIC_CHRG_OUT (0xe4),
	 * PMIC_CHRG_IN (0xe5) and PMIC_CHRG_TERM (0xe6; bit 6 is the
	 * charger on), so that the PMIC can be compared with what the
	 * kernel left in it (the regmap of 0-0020 in Linux).
	 */
	snprintf(line, sizeof(line), "%s:sys%02x cs%02x u%d d%d p3_%02x c%02x%02x%02x | ",
		 step,
		 rk817_bat_read(battery, PMIC_SYS_STS) & 0xff,
		 rk817_bat_read(battery, PMIC_CHRG_STS) & 0xff,
		 rk817_bat_get_USB_voltage(battery),
		 rk817_dc_det_level(battery),
		 rk817_bat_read(battery, RK817_POWER_EN3) & 0xff,
		 rk817_bat_read(battery, PMIC_CHRG_OUT) & 0xff,
		 rk817_bat_read(battery, PMIC_CHRG_IN) & 0xff,
		 rk817_bat_read(battery, PMIC_CHRG_TERM) & 0xff);
	if (strlen(rk817_chg_log) + strlen(line) < sizeof(rk817_chg_log))
		strcat(rk817_chg_log, line);
}

/*
 * As the charger of the kernel does before it looks for a charger
 * (rk817_charge_pre_init() of rk817_charger.c): the 5V output for the USB
 * line off; and, as it does while the DC detection of the board says a
 * charger is on (rk817_charge_dc_det_worker()), the boost converter off.
 * With the output on, the PMIC drives the USB line itself (POWER_EN3 0x07;
 * the kernel has 0x01 there, with the write masks read as 1). The
 * charger itself is on by its reset value; the voltage, current and
 * termination settings are left as they are.
 *
 * An enable bit only changes when its write mask is written 1 at the same
 * time (data sheet, POWER_EN3); writing the mask bits 0 leaves everything
 * as it was, which is what the first version of this did: uboot.log showed
 * POWER_EN3 0x07 after every step.
 */
static int rk817_charger_init(struct rk817_battery_device *battery,
			      bool *dc_powered)
{
	struct udevice *pmic = battery->dev->parent;
	int clear = RK817_OTG_EN, mask = RK817_OTG_EN_MASK;
	int value;

	if (!battery->ignore_dc && rk817_dc_det_level(battery) == 1) {
		clear |= RK817_BOOST_EN;
		mask |= RK817_BOOST_EN_MASK;
	}

	value = pmic_reg_read(pmic, RK817_POWER_EN3);
	if (value < 0)
		return value;

	*dc_powered = (clear & RK817_BOOST_EN) &&
		      (value & (RK817_BOOST_EN | RK817_OTG_EN));

	return pmic_reg_write(pmic, RK817_POWER_EN3,
			      (value & ~clear) | mask);
}

/*
 * The board can drive its own DC detect line until OTG/boost is off.
 * Discard the initial GPIO indication only on three confirmed offline
 * samples. Keep the original decision on read errors or unstable inputs.
 */
static bool rk817_dc_recheck(struct rk817_battery_device *battery)
{
	int status, i;

	mdelay(200);
	for (i = 0; i < 3; i++) {
		if (i)
			mdelay(25);
		status = rk817_bat_read(battery, PMIC_SYS_STS);
		if (status < 0 || (status & PLUG_IN_STS) ||
		    rk817_dc_det_level(battery) != 0)
			return true;
	}

	return false;
}

/*
 * The charger is asked for once at the start, then every second while
 * charging. The first query asks at once, and does what the kernel does
 * to the PMIC for a charger (rk817_charger_init()); the log file has the
 * PMIC before that, right after it, and at the first query 150 ms and a
 * second later, so that it tells whether the PMIC comes to see the
 * adapter once it does not drive the USB line itself.
 *
 * The wait for the plug-in bit of the PMIC is only for the boots the
 * charger switched on (ON_SOURCE bit 6: there the bit is the only signal
 * on the boards without a DC detection, and it comes late). A boot by the
 * power key only needs a settling delay if DC was asserted while the
 * board was driving the line and there was no PMIC plug-in indication.
 */
static bool rk817_bat_update_get_chrg_online(struct udevice *dev)
{
	struct rk817_battery_device *battery = dev_get_priv(dev);
	bool online, wait = true, dc_powered = false;
	int status;
	ulong start;
	int ret;
#ifdef CONFIG_RKIMG_BOOTLOADER
	int mode = rockchip_get_boot_mode();

	wait = mode == BOOT_MODE_UNDEFINE || mode == BOOT_MODE_CHARGING;
#endif

	/*
	 * On RK809, POWER_EN3 bits 1 and 2 control BUCK5 (vcc3v3_sys)
	 * and SW1, not BOOST and OTG. Only sample the plug-in status.
	 */
	if (battery->variant == RK809_ID)
		return rk817_bat_power_is_online(battery);

	if (battery->power_checked) {
		online = rk817_bat_power_is_online(battery);

		/*
		 * For the log: the PMIC 150 ms and 1 s after the init, at
		 * the first query after each. The charger is asked for at
		 * every turn of the charge animation, so nothing waits for
		 * these moments.
		 */
		if (!battery->marked_150 &&
		    get_timer(battery->init_time) >= 150) {
			battery->marked_150 = true;
			rk817_chg_log_mark(battery, "i150");
		}
		/* a second after the init: does the PMIC see the adapter now? */
		if (!battery->settled &&
		    get_timer(battery->init_time) >= SECONDS(1)) {
			battery->settled = true;
			rk817_chg_log_mark(battery, "i1000");
		}

		/*
		 * For the trace of the charge: when the charger is lost
		 * later on, what it was seen on last.
		 */
		if (battery->was_online && !online) {
			charge_display_trace("lost", 0);
			charge_display_trace("sys-sts",
					     rk817_bat_read(battery,
								    PMIC_SYS_STS));
			charge_display_trace("dc", rk817_dc_det_level(battery));
			charge_display_trace("usb-mv",
					     rk817_bat_get_USB_voltage(battery));
		}
		battery->was_online = online;

		return online;
	}
	battery->power_checked = true;

	battery->plug_in_wake = rk817_bat_read(battery, RK817_ON_SOURCE) &
				RK817_ON_PLUGIN;
	wait = wait && battery->plug_in_wake;

	/* For the trace of the charge and for uboot.log: the PMIC as found */
	rk817_dc_det_log_init(battery);
	rk817_chg_log[0] = '\0';
	rk817_chg_log_mark(battery, "t0");
	charge_display_trace("on-src", rk817_bat_read(battery, RK817_ON_SOURCE));
	charge_display_trace("off-src", rk817_bat_read(battery,
							RK817_OFF_SOURCE));
	status = rk817_bat_read(battery, PMIC_SYS_STS);
	charge_display_trace("sys-sts", status);
	charge_display_trace("dc", rk817_dc_det_level(battery));
	charge_display_trace("usb-mv", rk817_bat_get_USB_voltage(battery));
	/*
	 * POWER_EN3: bit 1 the boost converter, bit 2 the switch that puts
	 * its 5V on the USB line; CHRG_STS (0xeb): bit 7 battery present,
	 * bits 6:4 the charging state (000 off, 011 CC/CV), bit 1 USB
	 * present, bit 0 USB effective.
	 */
	charge_display_trace("pen3", rk817_bat_read(battery, RK817_POWER_EN3));
	charge_display_trace("chgst", rk817_bat_read(battery, PMIC_CHRG_STS));

	start = get_timer(0);
	online = rk817_bat_power_is_online(battery);
	while (!online && wait &&
	       get_timer(start) < battery->charger_detect_timeout_ms) {
		mdelay(10);
		online = rk817_bat_power_is_online(battery);
	}
	charge_display_trace("detect-ms", get_timer(start));

	/* the PMIC as the kernel sets it for a charger, then a moment to look */
	ret = rk817_charger_init(battery, &dc_powered);
	charge_display_trace("chg-init", ret);
	battery->init_time = get_timer(0);
	rk817_chg_log_mark(battery, "i0");

	if (!ret && online && dc_powered && !battery->plug_in_wake &&
	    status >= 0 && !(status & PLUG_IN_STS)) {
		online = rk817_dc_recheck(battery);
		charge_display_trace("dc-ms", get_timer(battery->init_time));
		charge_display_trace("dc-ok", online);
		rk817_chg_log_mark(battery, "recheck");
	}

	return online;
}

static int rk817_bat_get_usb_state(struct rk817_battery_device *battery)
{
	int charger_type;

	/* the bit does not come on every board: the detection decided */
	if (!(rk817_bat_read(battery, PMIC_SYS_STS) & PLUG_IN_STS) &&
	    rk817_bat_power_is_online(battery))
		return DC_CHARGER;

	switch (rk817_bat_dwc_otg_check_dpdm(battery)) {
	case POWER_SUPPLY_TYPE_UNKNOWN:
		if ((rk817_bat_read(battery, PMIC_SYS_STS) & PLUG_IN_STS) != 0)
			charger_type = DC_CHARGER;
		else
			charger_type = NO_CHARGER;
		break;
	case POWER_SUPPLY_TYPE_USB:
		charger_type = USB_CHARGER;
		break;
	case POWER_SUPPLY_TYPE_USB_DCP:
	case POWER_SUPPLY_TYPE_USB_CDP:
	case POWER_SUPPLY_TYPE_USB_FLOATING:
		charger_type = AC_CHARGER;
		break;
	default:
		charger_type = NO_CHARGER;
	}

	return charger_type;
}

static int rk817_bat_get_charger_type(struct rk817_battery_device *battery)
{
	struct rk8xx_priv *rk8xx = dev_get_priv(battery->dev->parent);
	u32 chrg_type;
	u8 val;

	/* check by ic hardware: this check make check work safer */
	if (!rk817_bat_power_is_online(battery)) {
		battery->usb_type_valid = false;
		return NO_CHARGER;
	}

	/* virtual or bat not exist */
	if (battery->virtual_power)
		return DC_CHARGER;

	/*
	 * check USB secondly: the D+/D- detection of the USB PHY
	 * (rockchip_chg_get_type()) waits for its timers, 100 to 600 ms for
	 * the data contact check and 40 ms and 40 ms after it. The fuel gauge
	 * ran it once in its init and twice in every update (the smoothing
	 * that comes every 5 s asks a third time, long after the first
	 * image), and the charge animation updates it twice before its first
	 * frame: five detections between plugging the charger in and the
	 * picture. It is done once while the charger stays on, and not
	 * before the charge animation showed its first frame.
	 */
	if (!battery->usb_type_valid) {
		if (battery->defer_chg_type)
			return DC_CHARGER;
		battery->usb_type = rk817_bat_get_usb_state(battery);
		battery->usb_type_valid = true;
	}
	chrg_type = battery->usb_type;
	if (chrg_type != NO_CHARGER && (battery->rsoc + 500) / 1000 >= 100)
		chrg_type = CHARGE_FINISH;

	if (rk8xx->variant == RK817_ID) {
		val = rk817_bat_read(battery, PMIC_CHRG_STS);
		if ((val & 0x70) == CHARGE_FINISH)
			chrg_type = CHARGE_FINISH;
	}

	return chrg_type;
}

static void rk817_bat_set_input_current(struct rk817_battery_device *battery,
					int input_current)
{
	u8 usb_ctrl;

	usb_ctrl = rk817_bat_read(battery, USB_CTRL_REG);
	usb_ctrl &= ~INPUT_CUR_MSK;
	usb_ctrl |= ((input_current) | 0x08);
	rk817_bat_write(battery, USB_CTRL_REG, usb_ctrl);
}

static void rk817_bat_set_input_voltage(struct rk817_battery_device *battery,
					int input_voltage)
{
	u8 usb_ctrl;

	usb_ctrl = rk817_bat_read(battery, USB_CTRL_REG);
	usb_ctrl &= ~INPUT_VOL_MSK;
	usb_ctrl |= ((input_voltage) | 0x80);
	rk817_bat_write(battery, USB_CTRL_REG, usb_ctrl);
}

static void rk817_bat_charger_setting(struct rk817_battery_device *battery,
				      int charger)
{
	DBG("charger setting.....\n");
	if (charger == NO_CHARGER) {
		DBG("NO_CHARGER\n");
		rk817_bat_set_input_current(battery, ILIM_450MA);
	} else if (charger == USB_CHARGER) {
		DBG("USB_CHARGER\n");
		rk817_bat_set_input_current(battery, ILIM_450MA);
	} else if (charger == DC_CHARGER || charger == AC_CHARGER) {
		DBG("DC OR AC CHARGE\n");
		rk817_bat_set_input_current(battery, ILIM_1500MA);
	} else {
		DBG("charger setting error %d\n", charger);
	}
}

static void rk817_bat_smooth_algorithm(struct rk817_battery_device *battery)
{
	int delta_cap, ydsoc, tmp;

	delta_cap = battery->remain_cap - battery->sm_old_cap;
	ydsoc = battery->sm_linek * delta_cap  / DIV(battery->fcc) / 10;
	battery->smooth_soc += ydsoc;
	tmp = battery->smooth_soc / 1000;

	DBG("remain_cap: %d sm_old_cap: %d, delta_cap: %d, ydsoc: %d, tmp: %d smooth_soc: %d, sm_link: %d\n",
	    battery->remain_cap, battery->sm_old_cap, delta_cap, ydsoc, tmp,
	    battery->smooth_soc, battery->sm_linek);

	if (ydsoc >= 0) {
		if (battery->smooth_soc < 0)
			battery->smooth_soc = 0;

		if (tmp != battery->dsoc / 1000) {
			if (battery->smooth_soc < battery->dsoc)
				return;
			if (battery->smooth_soc < battery->dsoc + 1000)
				battery->dsoc = battery->smooth_soc;
			else
				battery->dsoc += 1000;
			if (battery->dsoc <= 0)
				battery->dsoc = 0;
		} else {
			battery->dsoc = battery->smooth_soc;
		}

		battery->sm_old_cap = battery->remain_cap;
	}
}

static void rk817_bat_finish_chrg(struct rk817_battery_device *battery)
{
	u32 tgt_sec = 0;

	if (battery->dsoc / 1000 < 100) {
		tgt_sec = battery->fcc * 3600 / 100 / FINISH_CALI_CURR;
		if (get_timer(battery->finish_chrg_base) > SECONDS(tgt_sec)) {
			battery->finish_chrg_base = get_timer(0);
			battery->dsoc += 1000;
		}
	}
}

static void rk817_bat_debug_info(struct rk817_battery_device *battery)
{
	DBG("debug info:\n");
	DBG("CAL_OFFSET = 0x%x", rk817_bat_read(battery, CAL_OFFSET_H));
	DBG("%x\n", rk817_bat_read(battery, CAL_OFFSET_L));
	DBG("k = %d, b = %d\n", battery->voltage_k, battery->voltage_b);
	DBG("voltage_sys = %d\n", rk817_bat_get_sys_voltage(battery));
	DBG("voltage_usb = %d\n", rk817_bat_get_USB_voltage(battery));
	DBG("current_avg = %d\n", rk817_bat_get_avg_current(battery));
	DBG("fcc = %d\n", battery->fcc);
	DBG("qmax = %d\n", battery->qmax);
}

static void rk817_bat_smooth_charge(struct rk817_battery_device *battery)
{
	u8 chg_st = rk817_bat_get_charger_type(battery);

	rk817_bat_debug_info(battery);
	rk817_bat_calibration(battery);
	/* set terminal charge mode */
	if (battery->term_sig_base &&
	    get_timer(battery->term_sig_base) > SECONDS(1))
		battery->term_sig_base = 0;

	/* not charge mode and not keep in uboot charge: exit */
	if ((battery->chrg_type == NO_CHARGER) ||
	    !rk817_bat_is_initialized(battery)) {
		DBG("chrg=%d\n", battery->chrg_type);
		rk817_bat_set_initialized_flag(battery);
		goto out;
	}

	/* update rsoc and remain cap */
	battery->remain_cap = rk817_bat_get_capacity_uah(battery);
	battery->rsoc = rk817_bat_get_rsoc(battery);
	if (battery->remain_cap / 1000 > battery->fcc) {
		battery->sm_old_cap -=
			(battery->remain_cap - battery->fcc * 1000);
		rk817_bat_init_coulomb_cap(battery, battery->fcc);
	}

	/* finish charge step */
	if (chg_st == CHARGE_FINISH) {
		rk817_bat_finish_chrg(battery);
		rk817_bat_init_coulomb_cap(battery, battery->fcc);
	} else {
		DBG("smooth charge step...\n");
		battery->adc_allow_update = true;
		battery->finish_chrg_base = get_timer(0);
		rk817_bat_smooth_algorithm(battery);
	}

	/* dsoc limit */
	if (battery->dsoc / 1000 > 100)
		battery->dsoc = 100 * 1000;
	else if (battery->dsoc < 0)
		battery->dsoc = 0;

	rk817_bat_save_dsoc(battery, battery->dsoc);
	rk817_bat_save_cap(battery, battery->remain_cap / 1000);
out:
	return;
}

static int rk817_bat_update_get_soc(struct udevice *dev)
{
	struct rk817_battery_device *battery = dev_get_priv(dev);
	static ulong seconds;

	rk817_bat_update_temperature(battery);
	battery->rsoc = rk817_bat_get_rsoc(battery);
	battery->voltage_avg = rk817_bat_get_battery_voltage(battery);
	battery->voltage_sys = rk817_bat_get_sys_voltage(battery);
	battery->voltage_usb = rk817_bat_get_USB_voltage(battery);
	battery->current_avg = rk817_bat_get_avg_current(battery);

	DBG("dsoc: %d, rsoc: %d, voltage: %d, current: %d, remain_cap: %d sm_old_cap: %d, smooth_soc: %d, sm_link: %d\n",
	    battery->dsoc, battery->rsoc, battery->voltage_avg,
	    battery->current_avg, battery->remain_cap,
	    battery->sm_old_cap, battery->smooth_soc,
	    battery->sm_linek);

	/* set charge current (once the type of the charger is known) */
	battery->chrg_type =
		rk817_bat_get_charger_type(battery);
	if (battery->variant == RK817_ID && battery->usb_type_valid)
		rk817_bat_charger_setting(battery, battery->usb_type);

	/* fg calc every 5 seconds */
	if (!seconds)
		seconds = get_timer(0);
	if (get_timer(seconds) >= SECONDS(5)) {
		seconds = get_timer(0);
		rk817_bat_smooth_charge(battery);
	}

	battery->sm_linek = rk817_bat_calc_linek(battery);
	DBG("sm_linek = %d\n", battery->sm_linek);

	/* bat exist, fg init success(dts pass) and uboot charge: report data */
	if (!battery->virtual_power && battery->voltage_k)
		return battery->dsoc / 1000;
	else
		return VIRTUAL_POWER_SOC;
}

static int rk817_is_bat_exist(struct rk817_battery_device *battery)
{
	struct rk8xx_priv *rk8xx = dev_get_priv(battery->dev->parent);

	if (rk8xx->variant == RK817_ID)
		return (rk817_bat_read(battery, PMIC_CHRG_STS) & 0x80) ? 1 : 0;

	return 1;
}

static int rk817_bat_bat_is_exist(struct udevice *dev)
{
	struct rk817_battery_device *battery = dev_get_priv(dev);

	return rk817_is_bat_exist(battery);
}

static struct dm_fuel_gauge_ops fg_ops = {
	.bat_is_exist = rk817_bat_bat_is_exist,
	.get_soc = rk817_bat_update_get_soc,
	.get_voltage = rk817_bat_update_get_voltage,
	.get_current = rk817_bat_update_get_current,
	.get_chrg_online = rk817_bat_update_get_chrg_online,
};

static void parse_temperature_chrg_table(struct rk817_battery_device *battery,
					 struct udevice *dev)
{
	int size, count;
	int i, chrg_current, chrg_voltage;
	const __be32 *list;

	list = dev_read_prop(dev, "temperature_chrg_table", &size);
	size /= sizeof(u32);
	if (!size || (size % 3)) {
		dev_err(battery->dev,
			"invalid temperature_chrg_table: size=%d\n", size);
		return;
	}

	count = size / 4;
	battery->tc_count = count;
	battery->tc_table = devm_kzalloc(battery->dev,
					 count * sizeof(*battery->tc_table),
					 GFP_KERNEL);
	if (!battery->tc_table)
		return;

	for (i = 0; i < count; i++) {
		/* temperature */
		battery->tc_table[i].temp_down = be32_to_cpu(*list++);
		battery->tc_table[i].temp_up = be32_to_cpu(*list++);
		chrg_current = be32_to_cpu(*list++);
		chrg_voltage = be32_to_cpu(*list++);

		/*
		 * because charge current lowest level is 500mA:
		 * higher than or equal 1000ma, select charge current;
		 * lower than 500ma, must select input current.
		 */
		if (chrg_current >= 500) {
			battery->tc_table[i].chrg_current = chrg_current;
			battery->tc_table[i].chrg_current_index =
				rk817_bat_decode_chrg_current(battery, chrg_current);
		} else {
			battery->tc_table[i].chrg_current = 0;
		}

		if (chrg_voltage >= 4100) {
			battery->tc_table[i].chrg_voltage = chrg_voltage;
			battery->tc_table[i].chrg_voltage_index =
				rk817_bat_decode_chrg_voltage(chrg_voltage);
		} else {
			battery->tc_table[i].chrg_voltage = 0;
		}

		DBG("temp%d: [%d, %d], chrg_current=%d, current_index: %d, chrg_voltage: %d, voltage_index: %d\n",
		    i, battery->tc_table[i].temp_down,
		    battery->tc_table[i].temp_up,
		    battery->tc_table[i].chrg_current,
		    battery->tc_table[i].chrg_current_index,
		    battery->tc_table[i].chrg_voltage,
		    battery->tc_table[i].chrg_voltage_index);
	}
}

static int rk817_fg_ofdata_to_platdata(struct udevice *dev)
{
	struct rk8xx_priv *rk8xx = dev_get_priv(dev->parent);
	struct rk817_battery_device *battery = dev_get_priv(dev);
	ofnode node;
	int len, value, size;
	const char *prop;
	int i;

	if ((rk8xx->variant != RK817_ID) && (rk8xx->variant != RK809_ID)) {
		debug("%s: Not support pmic variant: rk%x\n",
		      __func__, rk8xx->variant);
		return -EINVAL;
	}

	battery->dev = dev;
	battery->variant = rk8xx->variant;

	battery->charger_detect_timeout_ms = dev_read_u32_default(dev,
				"rockchip,charger-detect-timeout-ms",
				CHARGER_DETECT_TIMEOUT_MS);
	if (battery->charger_detect_timeout_ms > 10000)
		return -EINVAL;
	battery->ignore_dc =
		ofnode_read_string(dev_ofnode(dev),
				   "rockchip,charger-detect-source") &&
		!strcmp(dev_read_string(dev, "rockchip,charger-detect-source"),
			"pmic");

	/*
	 * The device trees of the boards put "dc_det_gpio" on the battery or
	 * on its charger sibling.
	 */
	node = dev_ofnode(dev);
	if (ofnode_get_property(node, "dc_det_gpio", NULL)) {
		battery->dc_det_node = node;
	} else {
		node = dev_read_subnode(dev->parent, "charger");
		if (ofnode_valid(node) &&
		    ofnode_get_property(node, "dc_det_gpio", NULL))
			battery->dc_det_node = node;
	}

	/* Parse ocv table */
	prop = dev_read_prop(dev, "ocv_table", &len);
	if (!prop) {
		printf("can't find ocv_table prop\n");
		return -EINVAL;
	}

	battery->ocv_table = calloc(len, 1);
	if (!battery->ocv_table) {
		printf("can't calloc ocv_table\n");
		return -ENOMEM;
	}

	battery->ocv_size = len / 4;
	if (dev_read_u32_array(dev, "ocv_table",
			       battery->ocv_table, battery->ocv_size)) {
		printf("can't read ocv_table\n");
		free(battery->ocv_table);
		return -EINVAL;
	}

	/* Parse ntc table */
	prop = dev_read_prop(dev, "ntc_table", &len);
	if (!prop) {
		DBG("can't find %s prop\n", "ntc_table");
	} else {
		battery->ntc_table = calloc(len, 1);
		if (!battery->ocv_table) {
			DBG("can't calloc %s\n", "ntc_table");
			free(battery->ocv_table);
			return -ENOMEM;
		}

		battery->ntc_size = len / 4;
		if (dev_read_u32_array(dev, "ntc_table",
				       battery->ntc_table, battery->ntc_size)) {
			DBG("can't read ntc_table\n");
			free(battery->ocv_table);
			free(battery->ntc_table);
			return -EINVAL;
		}

		parse_temperature_chrg_table(battery, dev);
		/* Parse ntc_degree_from table */
		prop = dev_read_prop(dev, "ntc_degree_from", &len);
		if (!prop) {
			DBG("can't find %s prop\n", "ntc_degree_from");
			free(battery->ocv_table);
			free(battery->ntc_table);
			return -EINVAL;
		}

		battery->ntc_from = calloc(len, 1);
		if (!battery->ntc_from) {
			DBG("can't calloc ntc_degree_from\n");
			free(battery->ocv_table);
			free(battery->ntc_table);
			return -ENOMEM;
		}

		size = len / 4;
		if (dev_read_u32_array(dev, "ntc_degree_from",
				       battery->ntc_from, size)) {
			DBG("can't read %s\n", "ntc_degree_from");
			free(battery->ocv_table);
			free(battery->ntc_table);
			free(battery->ntc_from);
			return -EINVAL;
		}

		battery->ntc_degree_from = battery->ntc_from[1];
		if (battery->ntc_from[0])
			battery->ntc_degree_from = -battery->ntc_degree_from;
	}

	/* Parse neccessay */
	battery->design_cap = dev_read_u32_default(dev, "design_capacity", -1);
	if (battery->design_cap < 0) {
		printf("can't read design_capacity\n");
		return -EINVAL;
	}

	battery->qmax = dev_read_u32_default(dev, "design_qmax", -1);
	if (battery->qmax < 0) {
		printf("can't read design_qmax\n");
		return -EINVAL;
	}

	battery->virtual_power = dev_read_u32_default(dev, "virtual_power", 0);
	if (!rk817_is_bat_exist(battery))
		battery->virtual_power = 1;

	if (rk8xx->variant == RK809_ID) {
		battery->bat_res_up = dev_read_u32_default(dev, "bat_res_up", -1);
		if (battery->bat_res_up < 0) {
			printf("can't read bat_res_up\n");
			return -EINVAL;
		}

		battery->bat_res_down  = dev_read_u32_default(dev, "bat_res_down", -1);
		if (battery->bat_res_down < 0) {
			printf("can't read bat_res_down\n");
			return -EINVAL;
		}
	}

	battery->drv_version = dev_read_u32_default(dev, "drv_version", -1);
	if (battery->drv_version < 0)
		battery->drv_version = 0;

	value = dev_read_u32_default(dev, "sample_res", -1);
	if (value < 0) {
		printf("read sample_res error\n");
		battery->res_div = SAMPLE_RES_10mR;
	} else {
		battery->res_div = value;
	}

	battery->contact_res = dev_read_u32_default(dev, "contact_res", 0);

	DBG("OCV Value:");
	for (i = 0; i < battery->ocv_size; i++)
		DBG("%d ", battery->ocv_table[i]);

	DBG("ntc res Value:");
	if (battery->ntc_table)
		for (i = 0; i < battery->ntc_size; i++)
			DBG("%d ", battery->ntc_table[i]);

	DBG("ocvsize: %d\n", battery->ocv_size);
	DBG("battery->design_cap: %d\n", battery->design_cap);
	DBG("battery->qmax: %d\n", battery->qmax);
	DBG("battery->bat_res_up: %d\n", battery->bat_res_up);
	DBG("battery->bat_res_down: %d\n", battery->bat_res_down);
	DBG("battery->contact_res: %d\n", battery->contact_res);

	return 0;
}

static int rk817_fg_init(struct rk817_battery_device *battery)
{
	int value;

	value = rk817_bat_read(battery, GG_CON);
	rk817_bat_write(battery, GG_CON, value | VOL_OUPUT_INSTANT_MODE);
	if (battery->variant == RK817_ID) {
		value =  rk817_bat_read(battery, BAT_DISCHRG);
		rk817_bat_write(battery, BAT_DISCHRG, value & (~DIS_ILIM_EN));
	}
	rk817_bat_gas_gaugle_enable(battery);
	rk817_bat_init_voltage_kb(battery);
	rk817_bat_calibration(battery);
	rk817_bat_adc_init(battery);
	rk817_bat_rsoc_init(battery);
	rk817_bat_init_coulomb_cap(battery, battery->nac);
	rk817_bat_init_ts_detect(battery);
	rk817_bat_set_initialized_flag(battery);

	battery->voltage_avg = rk817_bat_get_battery_voltage(battery);
	battery->voltage_sys = rk817_bat_get_sys_voltage(battery);
	battery->voltage_usb = rk817_bat_get_USB_voltage(battery);
	battery->current_avg = rk817_bat_get_avg_current(battery);
	battery->current_pwron = rk817_bat_get_pwron_current(battery);
	battery->remain_cap = rk817_bat_get_capacity_uah(battery);
	battery->rsoc = rk817_bat_get_rsoc(battery);
	battery->sm_linek = rk817_bat_calc_linek(battery);
	battery->defer_chg_type = true;
	battery->chrg_type = rk817_bat_get_charger_type(battery);
	battery->finish_chrg_base = get_timer(0);
	battery->term_sig_base = get_timer(0);

	battery->dbg_pwr_dsoc = battery->dsoc;
	battery->dbg_pwr_rsoc = battery->rsoc;
	battery->dbg_pwr_vol = battery->voltage_avg;

	if (battery->variant == RK817_ID) {
		rk817_bat_set_input_voltage(battery, VLIM_4500MV);
		rk817_bat_charger_setting(battery, battery->chrg_type);
	}
	DBG("voltage_k = %d, voltage_b = %d\n",
	    battery->voltage_k, battery->voltage_b);
	DBG("voltage_sys = %d\n", battery->voltage_sys);
	DBG("voltage usb: %d\n", battery->voltage_avg);
	DBG("battery: %d\n", battery->voltage_avg);
	DBG("current_avg = %d\n", battery->current_avg);
	DBG("current_pwron = %d\n", battery->current_pwron);
	DBG("remain_cap = %d\n", battery->remain_cap);
	DBG("fcc = %d\n", battery->fcc);
	DBG("qmax = %d\n", battery->qmax);
	DBG("dsoc = %d\n", battery->dsoc);
	DBG("rsoc = %d\n", battery->rsoc);
	DBG("charge type: %d\n", battery->chrg_type);

	return 0;
}

/*
 * The charge animation calls this once its first frame is on: from here
 * on the fuel gauge detects the type of the charger, which it left out
 * before so that the picture comes up at once.
 */
void rk817_charger_type_wanted(struct udevice *dev)
{
	struct rk817_battery_device *battery;

	if (!dev || !dev->driver || strcmp(dev->driver->name, "rk817_fg"))
		return;

	battery = dev_get_priv(dev);
	battery->defer_chg_type = false;
}

static int rk817_fg_probe(struct udevice *dev)
{
	struct rk8xx_priv *priv = dev_get_priv(dev->parent);
	struct rk817_battery_device *battery = dev_get_priv(dev);

	if ((priv->variant != RK817_ID) && ((priv->variant != RK809_ID))) {
		debug("Not support pmic variant: rk%x\n", priv->variant);
		return -EINVAL;
	}

	return rk817_fg_init(battery);
}

U_BOOT_DRIVER(rk817_fg) = {
	.name = "rk817_fg",
	.id = UCLASS_FG,
	.probe = rk817_fg_probe,
	.ops = &fg_ops,
	.ofdata_to_platdata = rk817_fg_ofdata_to_platdata,
	.priv_auto_alloc_size = sizeof(struct rk817_battery_device),
};
