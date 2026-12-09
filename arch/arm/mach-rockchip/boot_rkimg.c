/*
 * (C) Copyright 2017 Rockchip Electronics Co., Ltd
 *
 * SPDX-License-Identifier:     GPL-2.0+
 */

#include <common.h>
#include <adc.h>
#include <android_bootloader.h>
#include <android_image.h>
#include <bidram.h>
#include <bootm.h>
#include <boot_rkimg.h>
#include <cli.h>
#include <crypto.h>
#include <dm.h>
#include <fs.h>
#include <linux/libfdt.h>
#include <image.h>
#include <key.h>
#include <mmc.h>
#include <malloc.h>
#include <mp_boot.h>
#include <mtd_blk.h>
#include <nvme.h>
#include <scsi.h>
#include <stdlib.h>
#include <sysmem.h>
#include <asm/io.h>
#include <asm/arch/boot_mode.h>
#include <asm/arch/fit.h>
#include <asm/arch/hotkey.h>
#include <asm/arch/param.h>
#include <asm/arch/resource_img.h>
#include <asm/arch/uimage.h>
#include <asm/arch/mos.h>
#include <dm/ofnode.h>
#include <linux/list.h>
#include <u-boot/sha1.h>
#include <u-boot/sha256.h>
#include <linux/usb/phy-rockchip-usb2.h>

DECLARE_GLOBAL_DATA_PTR;

__weak void board_set_iomux(enum if_type if_type, int devnum, int routing)
{
}

__weak int rk_board_early_fdt_fixup(void *blob)
{
	return 0;
}

__weak int rk_board_scan_bootdev(void)
{
	const char *devtype_num_set = "run rkimg_bootdev";

	return run_command_list(devtype_num_set, -1, 0);
}

int bootdev_init(const char *devtype, const char *devnum)
{
#ifdef CONFIG_MMC
	if (!strcmp("mmc", devtype))
		mmc_initialize(gd->bd);
#endif
#ifdef CONFIG_NVME
	if (!strcmp("nvme", devtype)) {
		pci_init();
		if (nvme_scan_namespace())
			return -ENODEV;
	}
#endif
#if defined(CONFIG_SCSI) && defined(CONFIG_CMD_SCSI) && (defined(CONFIG_AHCI) || defined(CONFIG_UFS))
	if (!strcmp("scsi", devtype)) {
		if (scsi_scan(true))
			return -ENODEV;
	}
#endif
	/* Ok, let's test whether we can get the expected boot device or not */
	if (!blk_get_devnum_by_typename(devtype, atoi(devnum)))
		return -ENODEV;

	env_set("devtype", devtype);
	env_set("devnum", devnum);

	return 0;
}

static void assign_bootdev_set_iomux(char *s_devtype, char *s_devnum, char *s_routing)
{
	enum if_type devtype;
	int devnum;
	int routing;

	devtype = if_typename_to_iftype(s_devtype);
	devnum = atoi(s_devnum);
	routing = atoi(s_routing);

	board_set_iomux(devtype, devnum, routing);
}

/*
 * Priority: configuration > atags > scan list.
 */
static void boot_devtype_init(void)
{
	char *devtype = NULL, *devnum = NULL;
	char *routing = NULL;
	char *src = "scan";
	static int done;	/* static */
	int ret;

	if (done)
		return;

#ifdef CONFIG_MP_BOOT
	mpb_post(0);
#endif

	/* configuration */
	if (!param_parse_assign_bootdev(&devtype, &devnum, &routing)) {
		assign_bootdev_set_iomux(devtype, devnum, routing);
		if (!bootdev_init(devtype, devnum)) {
			src = "assign";
			goto finish;
		}
	}

	/* atags */
#ifdef CONFIG_ROCKCHIP_PRELOADER_ATAGS
	if (!param_parse_atags_bootdev(&devtype, &devnum)) {
		if (!bootdev_init(devtype, devnum)) {
			src = "atags";
			goto finish;
		}
	}
#endif

	/* scan list */
#ifdef CONFIG_MMC
	mmc_initialize(gd->bd);
#endif
	ret = rk_board_scan_bootdev();
	if (ret) {
		/* Set default if all failed */
		devtype = "mmc";
		devnum = "0";
		env_set("devtype", devtype);
		env_set("devnum", devnum);
	}
finish:
	done = 1;
	printf("Bootdev(%s): %s %s\n", src,
	       env_get("devtype"), env_get("devnum"));
}

static int get_bootdev_type(void)
{
	char *boot_media = NULL, *devtype = NULL;
	char boot_options[128] = {0};
	static int appended;
	ulong devnum = 0;
	int type = 0;

	devtype = env_get("devtype");
	devnum = env_get_ulong("devnum", 10, 0);

	/* For current use(Only EMMC support!) */
	if (!devtype) {
		devtype = "mmc";
		printf("Use emmc as default boot media\n");
	}

	if (!strcmp(devtype, "mmc")) {
		type = IF_TYPE_MMC;
		if (devnum == 1)
			boot_media = "sd";
		else
			boot_media = "emmc";
	} else if (!strcmp(devtype, "rknand")) {
		type = IF_TYPE_RKNAND;
		boot_media = "nand";
	} else if (!strcmp(devtype, "spinand")) {
		type = IF_TYPE_SPINAND;
		boot_media = "nand"; /* kernel treat sfc nand as nand device */
	} else if (!strcmp(devtype, "spinor")) {
		type = IF_TYPE_SPINOR;
		boot_media = "nor";
	} else if (!strcmp(devtype, "ramdisk")) {
		type = IF_TYPE_RAMDISK;
		boot_media = "ramdisk";
	} else if (!strcmp(devtype, "mtd")) {
		type = IF_TYPE_MTD;
		boot_media = "mtd";
	} else if (!strcmp(devtype, "scsi")) {
		type = IF_TYPE_SCSI;
		boot_media = "scsi";
	} else if (!strcmp(devtype, "nvme")) {
		type = IF_TYPE_NVME;
		boot_media = "nvme";
	} else {
		/* Add new to support */
	}

	if (!appended && boot_media) {
		appended = 1;

	/*
	 * The legacy rockchip Android (SDK < 8.1) requires "androidboot.mode="
	 * to be "charger" or boot media which is a rockchip private solution.
	 *
	 * The official Android rule (SDK >= 8.1) is:
	 * "androidboot.mode=normal" or "androidboot.mode=charger".
	 *
	 * Now that this U-Boot is usually working with higher version
	 * Android (SDK >= 8.1), we follow the official rules.
	 *
	 * Common: androidboot.mode=charger has higher priority, don't override;
	 */
#ifdef CONFIG_RKIMG_ANDROID_BOOTMODE_LEGACY
		/* rknand doesn't need "androidboot.mode="; */
		if (env_exist("bootargs", "androidboot.mode=charger") ||
		    (type == IF_TYPE_RKNAND) ||
		    (type == IF_TYPE_SPINAND) ||
		    (type == IF_TYPE_SPINOR))
			snprintf(boot_options, sizeof(boot_options),
				 "storagemedia=%s", boot_media);
		else
			snprintf(boot_options, sizeof(boot_options),
				 "storagemedia=%s androidboot.mode=%s",
				 boot_media, boot_media);
#else
		/*
		 * 1. "storagemedia": This is a legacy variable to indicate board
		 *    storage media for kernel and android.
		 *
		 * 2. "androidboot.storagemedia": The same purpose as "storagemedia",
		 *    but the android framework will auto create property by
		 *    variable with format "androidboot.xxx", eg:
		 *
		 *    "androidboot.storagemedia" => "ro.boot.storagemedia".
		 *
		 *    So, U-Boot pass this new variable is only for the convenience
		 *    to Android.
		 */
		if (env_exist("bootargs", "androidboot.mode=charger"))
			snprintf(boot_options, sizeof(boot_options),
				 "storagemedia=%s androidboot.storagemedia=%s",
				 boot_media, boot_media);
		else
			snprintf(boot_options, sizeof(boot_options),
				 "storagemedia=%s androidboot.storagemedia=%s "
				 "androidboot.mode=normal ",
				 boot_media, boot_media);
#endif
		env_update("bootargs", boot_options);
	}

	return type;
}

static struct blk_desc *dev_desc;

struct blk_desc *rockchip_get_bootdev(void)
{
	int dev_type;
	int devnum;

	if (dev_desc)
		return dev_desc;

	boot_devtype_init();
	dev_type = get_bootdev_type();
	devnum = env_get_ulong("devnum", 10, 0);

	dev_desc = blk_get_devnum_by_type(dev_type, devnum);
	if (!dev_desc) {
		printf("%s: Can't find dev_desc!\n", __func__);
		return NULL;
	}

#ifdef CONFIG_MMC
	if (dev_type == IF_TYPE_MMC) {
		struct mmc *mmc;
		const char *timing[] = {
			"Legacy", "High Speed", "High Speed", "SDR12",
			"SDR25", "SDR50", "SDR104", "DDR50",
			"DDR52", "HS200", "HS400", "HS400 Enhanced Strobe"};

		mmc = find_mmc_device(devnum);
		printf("MMC%d: %s, %dMhz\n", devnum,
		       timing[mmc->timing], mmc->clock / 1000000);
	}
#endif

	printf("PartType: %s\n", part_get_type(dev_desc));

#ifdef CONFIG_MTD_BLK
	mtd_blk_map_partitions(dev_desc);
#endif
	return dev_desc;
}

void rockchip_set_bootdev(struct blk_desc *desc)
{
	dev_desc = desc;
}

/*
 * detect download key status by adc, most rockchip
 * based boards use adc sample the download key status,
 * but there are also some use gpio. So it's better to
 * make this a weak function that can be override by
 * some special boards.
 */
#define KEY_DOWN_MIN_VAL	0
#define KEY_DOWN_MAX_VAL	30

__weak int rockchip_dnl_key_pressed(void)
{
#if defined(CONFIG_DM_KEY)
	return key_is_pressed(key_read(KEY_VOLUMEUP));

#elif defined(CONFIG_ADC)
	const void *blob = gd->fdt_blob;
	int node, ret, channel = 1;
	u32 val, chns[2];

	node = fdt_node_offset_by_compatible(blob, 0, "adc-keys");
	if (node >= 0) {
		if (!fdtdec_get_int_array(blob, node, "io-channels", chns, 2))
			channel = chns[1];
	}

	ret = adc_channel_single_shot("saradc", channel, &val);
	if (ret)
		ret = adc_channel_single_shot("adc", channel, &val);
	if (ret) {
		printf("%s: Failed to read saradc, ret=%d\n", __func__, ret);
		return 0;
	}

	return ((val >= KEY_DOWN_MIN_VAL) && (val <= KEY_DOWN_MAX_VAL));
#endif

	return 0;
}

void setup_download_mode(void)
{
	int vbus = 1; /* Assumed 1 in case of no rockusb */

	boot_devtype_init();

	if (rockchip_dnl_key_pressed() || is_hotkey(HK_ROCKUSB_DNL)) {
		printf("download %skey pressed... ",
		       is_hotkey(HK_ROCKUSB_DNL) ? "hot" : "");
#ifdef CONFIG_CMD_ROCKUSB
		vbus = rockchip_u2phy_vbus_detect();
#endif
		if (vbus > 0) {
			printf("%sentering download mode...\n",
			       IS_ENABLED(CONFIG_CMD_ROCKUSB) ?
			       "" : "no rockusb, ");

			/* try rockusb download and brom download */
			run_command("download", 0);
		} else {
			printf("entering recovery mode!\n");
			env_set("reboot_mode", "recovery-key");
		}
	} else if (is_hotkey(HK_FASTBOOT)) {
		env_set("reboot_mode", "fastboot");
	}
}

void board_run_recovery_wipe_data(void)
{
	struct bootloader_message bmsg;
	struct blk_desc *dev_desc;
	disk_partition_t part_info;
#ifdef CONFIG_ANDROID_BOOT_IMAGE
	u32 bcb_offset = android_bcb_msg_sector_offset();
#else
	u32 bcb_offset = BCB_MESSAGE_BLK_OFFSET;
#endif
	int cnt, ret;

	printf("Rebooting into recovery to do wipe_data\n");
	dev_desc = rockchip_get_bootdev();
	if (!dev_desc) {
		printf("%s: dev_desc is NULL!\n", __func__);
		return;
	}

	ret = part_get_info_by_name(dev_desc, PART_MISC, &part_info);
	if (ret < 0) {
		printf("%s: Could not found misc partition, just run recovery\n",
		       __func__);
		goto out;
	}

	memset((char *)&bmsg, 0, sizeof(struct bootloader_message));
	strcpy(bmsg.command, "boot-recovery");
	strcpy(bmsg.recovery, "recovery\n--wipe_data");
	bmsg.status[0] = 0;
	cnt = DIV_ROUND_UP(sizeof(struct bootloader_message), dev_desc->blksz);
	ret = blk_dwrite(dev_desc, part_info.start + bcb_offset, cnt, &bmsg);
	if (ret != cnt)
		printf("Wipe data failed, ret=%d\n", ret);
out:
	/* now reboot to recovery */
	env_set("reboot_mode", "recovery");
	run_command("run bootcmd", 0);
}

#if defined(CONFIG_USING_KERNEL_DTB) || defined(CONFIG_CMD_BOOTM) || \
    defined(CONFIG_CMD_BOOTZ) || defined(CONFIG_CMD_BOOTI)
#ifdef CONFIG_ROCKCHIP_DTB_VERIFY
static int fdt_check_hash(void *fdt_addr, u32 fdt_size,
			  char *hash_cmp, u32 hash_size)
{
	uchar hash[32];
#ifdef CONFIG_ARMV8_CRYPTO
	char *engine = "ce";
#elif defined(CONFIG_DM_CRYPTO)
	char *engine = "c";
#else
	char *engine = "s";
#endif

	if (!hash_size)
		return 0;

	if (hash_size == 20)
		sha1_csum((const uchar *)fdt_addr, fdt_size, hash);
	else if (hash_size == 32)
		sha256_csum((const uchar *)fdt_addr, fdt_size, hash);
	else
		return -EINVAL;

	printf("HASH(%s): ", engine);
	if (memcmp(hash, hash_cmp, hash_size)) {
		printf("error\n");
		return -EBADF;
	}

	printf("OK\n");

	return 0;
}
#endif	/* CONFIG_ROCKCHIP_DTB_VERIFY */

#if defined(CONFIG_ROCKCHIP_EARLY_DISTRO_DTB)
/*
 * 注入失败不能静默: 关机充电依赖这些属性, 写不进去必须在串口上看得到.
 * 内核 DTB 是 dtc 直接输出的, 没有空闲空间, 调用方要先 fdt_open_into 扩容.
 */
static void charge_setprop(void *fdt, int node, const char *name,
			   const void *val, int len)
{
	if (fdt_setprop(fdt, node, name, val, len))
		printf("charge dtb: failed to set %s\n", name);
}

static void charge_setprop_u32(void *fdt, int node, const char *name, u32 val)
{
	fdt32_t v = cpu_to_fdt32(val);

	charge_setprop(fdt, node, name, &v, sizeof(v));
}

/*
 * 单 DTB 方案: extlinux 指定的内核 DTB 同时作为 U-Boot 的板级树, 充电相关的
 * 属性在这里运行时注入, 不再单独维护一份 rk3562-charge.dtb.
 * 内核不认识这些属性, 不影响 Linux; 充电灯由 led-3562 驱动按 label 暴露
 * ("red" -> battery_charging, 其它 -> battery_full).
 */
static void rk3562_charge_dtb_fixup(void *fdt)
{
	int off;

	/*
	 * fan-vcc 带 regulator-boot-on: U-Boot 的 regulators_enable_boot_on()
	 * 会把它打开, 关机充电时风扇就转. 去掉该属性; Linux 侧 pwm-fan 通过
	 * fan-supply 自己 enable, 不受影响.
	 */
	{
		int depth = 0;

		for (off = fdt_next_node(fdt, 0, &depth); off >= 0;
		     off = fdt_next_node(fdt, off, &depth)) {
			const char *name = fdt_get_name(fdt, off, NULL);

			if (name && strstr(name, "fan") &&
			    fdt_getprop(fdt, off, "regulator-boot-on", NULL))
				fdt_delprop(fdt, off, "regulator-boot-on");
		}
	}

	/*
	 * 不注入 rockchip,screen-off-at-start: 单 DTB 路径插电就显示充电动画.
	 * 需要关屏充电的机型在自己的 charge.dtso 里设置, fixup 只加不删.
	 */
	off = fdt_path_offset(fdt, "/charge-animation");
	if (off >= 0) {
		charge_setprop_u32(fdt, off, "rockchip,uboot-charge-on", 1);
		charge_setprop_u32(fdt, off, "rockchip,uboot-exit-charge-auto",
				   0);
		charge_setprop_u32(fdt, off, "rockchip,uboot-exit-charge-level",
				   1);
		charge_setprop_u32(fdt, off,
				   "rockchip,uboot-exit-charge-voltage", 3350);
		charge_setprop_u32(fdt, off, "rockchip,charged-led-min-soc",
				   90);
		charge_setprop_u32(fdt, off, "rockchip,auto-wakeup-interval",
				   5);
		charge_setprop_u32(fdt, off,
				   "rockchip,auto-wakeup-screen-invert", 0);
		charge_setprop_u32(fdt, off, "rockchip,system-suspend", 0);
		charge_setprop(fdt, off, "rockchip,charge-leds-off-at-full",
			       NULL, 0);
	}

	off = fdt_path_offset(fdt, "/i2c@ff200000/pmic@20/battery");
	if (off >= 0) {
		charge_setprop_u32(fdt, off,
				   "rockchip,charger-detect-timeout-ms", 3000);
		charge_setprop(fdt, off, "rockchip,charger-detect-source",
			       "pmic", strlen("pmic") + 1);
		charge_setprop(fdt, off, "rockchip,usb-input-init", NULL, 0);
	}
}

/*
 * logo,rotate 是显示驱动现成的属性 (单位是度, 90 顺时针, 270 逆时针), 开机
 * logo 和充电动画都按它转. 竖屏机型转多少由 extlinux 的 fbcon=rotate:N 决定,
 * 写进每个带 logo,uboot 的路由节点; DT 里显式写了的机型不动.
 */
static void rk3562_logo_rotate_fixup(void *fdt, int rotate)
{
	int routes, off;

	if (!rotate)
		return;

	routes = fdt_path_offset(fdt, "/display-subsystem/route");
	if (routes < 0)
		return;

	fdt_for_each_subnode(off, fdt, routes) {
		const char *status = fdt_getprop(fdt, off, "status", NULL);

		if (!fdt_getprop(fdt, off, "logo,uboot", NULL) ||
		    fdt_getprop(fdt, off, "logo,rotate", NULL) ||
		    (status && !strcmp(status, "disabled")))
			continue;
		if (fdt_setprop_u32(fdt, off, "logo,rotate", rotate))
			printf("dtb: failed to set logo,rotate\n");
		else
			printf("logo,rotate: %d\n", rotate);
	}
}

#define EXTLINUX_CONF_SIZE	(16 * 1024)

/*
 * 竖屏机型在 cmdline 里用 fbcon=rotate:N 转控制台 (1 顺时针 90 度, 2 倒置
 * 180 度, 3 逆时针 270 度), logo 跟着转同样的角度. 返回角度 (度), 没写为 0.
 */
static int extlinux_logo_rotate(const char *line)
{
	const char *p = strstr(line, "fbcon=rotate:");

	while (p) {
		if ((p == line || p[-1] == ' ') &&
		    p[13] >= '0' && p[13] <= '3' &&
		    (p[14] == ' ' || p[14] == '\t' || p[14] == '\r' ||
		     p[14] == '\0'))
			return (p[13] - '0') * 90;
		p = strstr(p + 1, "fbcon=rotate:");
	}

	return 0;
}

/*
 * extlinux.conf 里 "FDT /xxx.dtb" 就是内核 DTB, 复用它; 顺便取出
 * "APPEND ... fbcon=rotate:N" 的角度. 两样都取第一个出现的.
 */
static int read_extlinux_conf(char *path, int size, int *rotate)
{
	struct blk_desc *desc = rockchip_get_bootdev();
	const char *cmd = "part list ${devtype} ${devnum} -bootable devplist";
	char *devplist, *buf, *p, *line;
	loff_t actread = 0;
	int part, ret;

	*path = '\0';
	*rotate = 0;

	if (!desc)
		return -ENODEV;

	if (run_command_list(cmd, -1, 0)) {
		printf("Failed to find -bootable\n");
		return -EINVAL;
	}

	devplist = env_get("devplist");
	/* devplist 是 "part list -bootable" 写入的十六进制分区号列表 */
	part = devplist ? simple_strtoul(devplist, NULL, 16) : 1;
	if (fs_set_blk_dev_with_part(desc, part))
		return -ENODEV;

	buf = malloc(EXTLINUX_CONF_SIZE);
	if (!buf)
		return -ENOMEM;

	ret = fs_read("/extlinux/extlinux.conf", (ulong)buf, 0,
		      EXTLINUX_CONF_SIZE - 1, &actread);
	if (ret) {
		free(buf);
		return ret;
	}
	buf[actread] = '\0';

	for (p = buf; (line = strsep(&p, "\n")); ) {
		char *s = line;
		int n = 0;

		while (*s == ' ' || *s == '\t')
			s++;
		if (!*path && !strncmp(s, "FDT", 3) &&
		    (s[3] == ' ' || s[3] == '\t')) {
			s += 4;
			while (*s == ' ' || *s == '\t')
				s++;
			while (*s && *s != '\r' && *s != ' ' && *s != '\t' &&
			       n < size - 1)
				path[n++] = *s++;
			path[n] = '\0';
		} else if (!*rotate && !strncmp(s, "APPEND", 6) &&
			   (s[6] == ' ' || s[6] == '\t')) {
			*rotate = extlinux_logo_rotate(s);
		}

		if (*path && *rotate)
			break;
	}

	free(buf);

	return *path ? 0 : -ENOENT;
}

/*
 * "part list -bootable" 把所有带 bootable 标志的分区号 (十六进制, 空格分隔)
 * 都写进 devplist, "1:3 5" 不是合法的分区. 只取第一个, distro boot 也是先从
 * 第一个 bootable 分区找 extlinux.
 */
static int distro_first_part_len(const char *devplist)
{
	const char *sp = strchr(devplist, ' ');

	return sp ? sp - devplist : strlen(devplist);
}

static int rockchip_read_distro_dtb(void *fdt_addr)
{
	const char *fixed = CONFIG_ROCKCHIP_EARLY_DISTRO_DTB_PATH;
	char extlinux_path[128];
	const char *path = fixed;
	char *devnum, *devtype, *devplist;
	char devnum_part[12];
	char fdt_hex_str[19];
	char *fs_argv[5];
	int rotate = 0;
	int ret;

	if (!rockchip_get_bootdev() || !fdt_addr)
		return -ENODEV;

	/* 路径为空 -> 用 extlinux 里选中的内核 DTB (单 DTB, 不需要额外文件) */
	if (!path[0]) {
		if (read_extlinux_conf(extlinux_path, sizeof(extlinux_path),
				       &rotate)) {
			printf("Failed to get FDT from extlinux.conf\n");
			return -ENOENT;
		}
		path = extlinux_path;
	}

	if (run_command_list("part list ${devtype} ${devnum} -bootable devplist", -1, 0)) {
		printf("Failed to find -bootable\n");
		return -EINVAL;
	}

	devplist = env_get("devplist");
	if (!devplist)
		devplist = "1";

	devtype = env_get("devtype");
	devnum = env_get("devnum");
	snprintf(devnum_part, sizeof(devnum_part), "%s:%.*s", devnum,
		 distro_first_part_len(devplist), devplist);
	sprintf(fdt_hex_str, "0x%lx", (ulong)fdt_addr);

	fs_argv[0] = "load";
	fs_argv[1] = devtype,
	fs_argv[2] = devnum_part;
	fs_argv[3] = fdt_hex_str;
	fs_argv[4] = (char *)path;

	if (do_load(NULL, 0, 5, fs_argv, FS_TYPE_ANY))
		return -EIO;

	if (fdt_check_header(fdt_addr))
		return -EBADF;

	/*
	 * 内核 DTB 没有空闲空间, 直接注入属性会 FDT_ERR_NOSPACE. 先就地扩容;
	 * rockchip_read_dtb_file() 随后按新的 totalsize 为 FDT 预留
	 * CONFIG_SYS_FDT_PAD, 所以这里最多只能扩这么多.
	 */
	ret = fdt_open_into(fdt_addr, fdt_addr,
			    fdt_totalsize(fdt_addr) + CONFIG_SYS_FDT_PAD);
	if (ret) {
		printf("Failed to resize dtb: %s\n", fdt_strerror(ret));
		return ret;
	}

	rk3562_charge_dtb_fixup(fdt_addr);
	rk3562_logo_rotate_fixup(fdt_addr, rotate);

	printf("DTB(Distro): %s\n", path);

	return 0;
}

/*
 * 从 early distro dtb 所在的 bootable 分区读一个文件. 原厂把 logo.bmp 和充电
 * 动画帧 battery_*.bmp 当普通文件放在那里, 而不是打进 resource.img; resource
 * image 里找不到时走这里. len > 0 时最多读入 len 字节 (调用方缓冲有限).
 */
int rockchip_read_distro_file(void *buf, const char *name, int len)
{
	const char *cmd = "part list ${devtype} ${devnum} -bootable devplist";
	char *devnum, *devtype, *devplist;
	char devnum_part[12];
	char addr_str[19];
	char len_str[12];
	char path[64];
	char *fs_argv[6];
	int argc = 5;

	if (!rockchip_get_bootdev() || !buf || !name)
		return -ENODEV;

	if (run_command_list(cmd, -1, 0)) {
		printf("Failed to find -bootable\n");
		return -EINVAL;
	}

	devplist = env_get("devplist");
	if (!devplist)
		devplist = "1";

	devtype = env_get("devtype");
	devnum = env_get("devnum");
	snprintf(devnum_part, sizeof(devnum_part), "%s:%.*s", devnum,
		 distro_first_part_len(devplist), devplist);
	snprintf(addr_str, sizeof(addr_str), "0x%lx", (ulong)buf);
	snprintf(path, sizeof(path), "/%s", name);

	fs_argv[0] = "load";
	fs_argv[1] = devtype;
	fs_argv[2] = devnum_part;
	fs_argv[3] = addr_str;
	fs_argv[4] = path;
	if (len > 0) {
		snprintf(len_str, sizeof(len_str), "0x%x", len);
		fs_argv[5] = len_str;
		argc = 6;
	}

	if (do_load(NULL, 0, argc, fs_argv, FS_TYPE_ANY))
		return -EIO;

	return env_get_ulong("filesize", 16, 0);
}
#endif

enum {
	LOCATE_DISTRO,
	LOCATE_RESOURCE,
	LOCATE_FIT,
	LOCATE_END,
};

static int dtb_scan(void *fdt, int where)
{
	if (where == LOCATE_DISTRO) {
#ifdef CONFIG_ROCKCHIP_EARLY_DISTRO_DTB
		return rockchip_read_distro_dtb(fdt);
#endif
	} else if (where == LOCATE_RESOURCE) {
#ifdef CONFIG_ROCKCHIP_RESOURCE_IMAGE
		int hash_size = 0;
		char *hash;
		u32 ret;

		ret = rockchip_read_resource_dtb(fdt, &hash, &hash_size);
		if (ret) {
			printf("Failed to load DTB, ret=%d\n", ret);
			return ret;
		}

		if (fdt_check_header(fdt)) {
			printf("Invalid DTB magic !\n");
			return -EBADF;
		}
#ifdef CONFIG_ROCKCHIP_DTB_VERIFY
		if (hash_size && fdt_check_hash(fdt,
			fdt_totalsize(fdt), hash, hash_size)) {
			printf("Invalid DTB hash !\n");
			return -EBADF;
		}
#endif
		return 0;
#endif
	} else if (where == LOCATE_FIT) {
#if defined(CONFIG_ROCKCHIP_FIT_IMAGE) && !defined(CONFIG_ROCKCHIP_RESOURCE_IMAGE)
		return fit_image_read_dtb(fdt);
#endif
	}

	return -EINVAL;
}

int rockchip_read_dtb_file(void *fdt)
{
	int locate, ret;
	int size;

	for (locate = 0; locate < LOCATE_END; locate++) {
		ret = dtb_scan(fdt, locate);
		if (!ret)
			break;
	}
	if (ret) {
		printf("No valid DTB, ret=%d\n", ret);
		return ret;
	}

	/* reserved memory */
	size = fdt_totalsize(fdt);
	if (!sysmem_alloc_base(MEM_FDT, (phys_addr_t)fdt,
		ALIGN(size, RK_BLK_SIZE) + CONFIG_SYS_FDT_PAD))
		return -ENOMEM;

	/* fixup/overlay */
	rk_board_early_fdt_fixup(fdt);
#if defined(CONFIG_ANDROID_BOOT_IMAGE) && defined(CONFIG_OF_LIBFDT_OVERLAY)
	android_fdt_overlay_apply((void *)fdt);
#endif
#ifdef CONFIG_MOS_SUPPORT
	mos_fdt_overlay((void *)fdt);
#endif
	return 0;
}
#endif

int rockchip_ram_read_dtb_file(void *img, void *fdt)
{
	int format;
	int ret;

	format = (genimg_get_format(img));
#ifdef CONFIG_ANDROID_BOOT_IMAGE
	if (format == IMAGE_FORMAT_ANDROID) {
		struct andr_img_hdr *hdr = img;
		struct blk_desc *dev_desc;
		ulong offset;

		dev_desc = rockchip_get_bootdev();
		if (!dev_desc)
			return -ENODEV;

		offset = hdr->page_size + ALIGN(hdr->kernel_size, hdr->page_size) +
			ALIGN(hdr->ramdisk_size, hdr->page_size);
#ifdef CONFIG_ROCKCHIP_RESOURCE_IMAGE
		ret = resource_setup_ram_list(dev_desc, (void *)hdr + offset);
		if (ret)
			return ret;

		return rockchip_read_dtb_file((void *)fdt);
#else
		if (fdt_check_header((void *)offset))
			return -EINVAL;

		memcpy(fdt, (char *)offset, fdt_totalsize(offset));
		if (!sysmem_alloc_base(MEM_FDT, (phys_addr_t)fdt,
			ALIGN(fdt_totalsize(fdt), RK_BLK_SIZE) + CONFIG_SYS_FDT_PAD))
			return -ENOMEM;

		return 0;
#endif
	}
#endif
#if IMAGE_ENABLE_FIT
	if (format == IMAGE_FORMAT_FIT) {
		const void *data;
		size_t size;
		int noffset;
#ifdef CONFIG_ROCKCHIP_RESOURCE_IMAGE
		const char *path = "/images/resource";
#else
		const char *path = "/images/fdt";
#endif

		noffset = fdt_path_offset(img, path);
		if (noffset < 0)
			return noffset;

#ifdef CONFIG_ROCKCHIP_RESOURCE_IMAGE
		ret = fit_image_get_data(img, noffset, &data, &size);
		if (ret < 0)
			return ret;

		dev_desc = rockchip_get_bootdev();
		if (!dev_desc)
			return -ENODEV;

		ret = resource_setup_ram_list(dev_desc, (void *)data);
		if (ret) {
			printf("resource_setup_ram_list fail, ret=%d\n", ret);
			return ret;
		}

		return rockchip_read_dtb_file((void *)fdt);
#else

		ret = fit_image_get_data(img, noffset, &data, &size);
		if (ret)
			return ret;

		if (fdt_check_header(data))
			return -EINVAL;

		memcpy(fdt, data, size);
		if (!sysmem_alloc_base(MEM_FDT, (phys_addr_t)fdt,
			ALIGN(fdt_totalsize(fdt), RK_BLK_SIZE) + CONFIG_SYS_FDT_PAD))
			return -ENOMEM;

		printf("Load DTB from 'images/fdt'\n");

		return 0;
#endif
	}
#endif

	return -EINVAL;
}
