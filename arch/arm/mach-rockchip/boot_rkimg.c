/*
 * (C) Copyright 2017 Rockchip Electronics Co., Ltd
 *
 * SPDX-License-Identifier:     GPL-2.0+
 */

#include <common.h>
#include <linux/ctype.h>
#include <adc.h>
#include <android_bootloader.h>
#include <android_image.h>
#include <bidram.h>
#include <bootm.h>
#include <boot_rkimg.h>
#ifdef CONFIG_ROCKCHIP_EARLY_DISTRO_DTB
#include <fat.h>
#include <power/charge_display.h>
#include <power/pmic.h>
#include <power/rk8xx_pmic.h>
#include <video_rockchip.h>
#endif
#include <cli.h>
#include <crypto.h>
#include <dm.h>
#include <fs.h>
#include <image.h>
#include <key.h>
#include <linux/libfdt.h>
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
#define EXTLINUX_CONF_PATH	"/extlinux/extlinux.conf"
#define EXTLINUX_CONF_SIZE	(16 * 1024)
#define DISTRO_PART_FALLBACK	"1"
#define DISTRO_PART_MAX		12

static char distro_devtype[8];
static char distro_part[DISTRO_PART_MAX];

static int distro_first_part_len(const char *devplist)
{
	const char *sp = strchr(devplist, ' ');

	return sp ? sp - devplist : strlen(devplist);
}

/*
 * Pick the partition the distro files live in, the same way distro boot
 * does: the first partition flagged bootable, or partition 1 when no
 * partition has the flag (an MBR image whose boot partition was rebuilt).
 * "part list -bootable" writes every flagged partition into devplist as
 * hex numbers ("1:3 5" is not a valid partition), so only the first is
 * taken. The result is found once and reused for the DTB and the logos.
 */
static const char *distro_boot_part(void)
{
	const char *cmd = "part list ${devtype} ${devnum} -bootable devplist";
	const char *devplist, *devnum;
	int len, ret;

	if (distro_part[0])
		return distro_part;

	if (!rockchip_get_bootdev())
		return NULL;

	ret = run_command_list(cmd, -1, 0);
	devplist = env_get("devplist");
	if (ret || !devplist || !*devplist) {
		devplist = DISTRO_PART_FALLBACK;
		printf("No -bootable partition, using partition %s\n",
		       devplist);
	}

	len = distro_first_part_len(devplist);
	devnum = env_get("devnum");
	if (!devnum || len <= 0)
		return NULL;

	ret = snprintf(distro_part, sizeof(distro_part), "%s:%.*s", devnum,
		       len, devplist);
	if (ret < 0 || ret >= sizeof(distro_part)) {
		distro_part[0] = '\0';
		return NULL;
	}

	snprintf(distro_devtype, sizeof(distro_devtype), "%s",
		 env_get("devtype") ? : "mmc");

	return distro_part;
}

/*
 * Read "name" from the distro partition to "buf". At most "len" bytes
 * when len > 0 (the caller's buffer is limited). Returns the length read
 * or a negative error.
 */
static int distro_read_file(void *buf, const char *name, int len)
{
	char *fs_argv[6];
	char addr_str[19];
	char len_str[12];
	char path[128];
	int argc = 5;
	loff_t size = 0;

	if (!distro_boot_part() || !buf || !name)
		return -ENODEV;

	snprintf(path, sizeof(path), "/%s", name);
	snprintf(addr_str, sizeof(addr_str), "0x%lx", (ulong)buf);

	fs_argv[1] = distro_devtype;
	fs_argv[2] = distro_part;
	fs_argv[3] = path;

	/*
	 * Ask for as many bytes as the file has, at most "len": a load
	 * that asks for more than the file has reports
	 * "shorter than offset + len". Without a size (the file system
	 * can't tell) "len" is asked for as before.
	 */
	fs_argv[0] = "size";
	if (!do_size(NULL, 0, 4, fs_argv, FS_TYPE_ANY))
		size = env_get_ulong("filesize", 16, 0);
	if (len > 0 && (size > len || !size))
		size = len;

	fs_argv[0] = "load";
	fs_argv[3] = addr_str;
	fs_argv[4] = path;
	if (size) {
		snprintf(len_str, sizeof(len_str), "0x%llx", size);
		fs_argv[5] = len_str;
		argc = 6;
	}

	if (do_load(NULL, 0, argc, fs_argv, FS_TYPE_ANY))
		return -EIO;

	return env_get_ulong("filesize", 16, 0);
}

/*
 * logo,rotate is an existing property of the display driver (degrees,
 * 90 clockwise, 270 counter-clockwise); the boot logo and the charge
 * animation are rotated by it. How far a portrait model rotates is decided
 * by fbcon=rotate:N in extlinux.conf, written into every route node with
 * logo,uboot. A model that states the angle in its DT is left alone.
 */
static void distro_logo_rotate_fixup(void *fdt, int rotate)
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

/*
 * Portrait models turn the console with fbcon=rotate:N (1 clockwise
 * 90 degrees, 2 upside down, 3 counter-clockwise 90 degrees); the logo
 * turns by the same angle. Returns the angle in degrees, 0 when absent.
 * Only the line [from, end) is looked at.
 */
static int extlinux_logo_rotate(const char *from, const char *end)
{
	const char *p;

	for (p = from; end - p > 13; p++) {
		if ((p == from || p[-1] == ' ') &&
		    !strncmp(p, "fbcon=rotate:", 13) &&
		    p[13] >= '0' && p[13] <= '3' &&
		    (p + 14 == end || p[14] == ' ' || p[14] == '\t' ||
		     p[14] == '\r'))
			return (p[13] - '0') * 90;
	}

	return 0;
}

/*
 * Keyword match on the first word [key, key_end) of a line, case-insensitive
 * like the keywords of distro boot.
 */
static int extlinux_keyword(const char *key, const char *key_end,
			    const char *name)
{
	while (key < key_end && *name &&
	       tolower((unsigned char)*key) == *name)
		key++, name++;

	return key == key_end && !*name;
}

/*
 * "fdt /xxx.dtb" in extlinux.conf is the kernel DTB, reused for U-Boot;
 * the angle of "append ... fbcon=rotate:N" is taken on the way. The first
 * occurrence of each wins, as in distro boot's first label.
 */
/*
 * The value of "uboot.fixup=<requests>" in [from, end), the append line:
 * comma separated requests of what U-Boot has to rewrite in the kernel
 * DTB or hand over; see fixup_requested(). The kernel ignores the
 * parameter. An empty string if absent.
 */
static void extlinux_uboot_fixup(const char *from, const char *end,
				 char *value, int size)
{
	const char *key = "uboot.fixup=";
	const char *p, *v;
	int klen = strlen(key);
	int n = 0;

	*value = '\0';

	for (p = from; p < end; p++) {
		if (p != from && p[-1] != ' ' && p[-1] != '\t')
			continue;

		if (end - p > klen && !strncmp(p, key, klen)) {
			for (v = p + klen;
			     v < end && *v != ' ' && *v != '\t' && *v != '\r' &&
			     n < size - 1; v++)
				value[n++] = *v;
			value[n] = '\0';
			return;
		}
	}
}

/*
 * Whether "request", the comma separated requests of "uboot.fixup=", has
 * "token" among them:
 *   scmi         rk_board_fdt_fixup() of the SoC switches the CPU and GPU
 *                clocks to SCMI
 *   handover     the running display is handed over to the kernel
 *                (rockchip_display_fixup())
 *   nohandover   it is not
 */
static int fixup_requested(const char *request, const char *token)
{
	const char *p = request;
	int len = strlen(token);

	while (*p) {
		const char *next = strchr(p, ',');

		if ((next ? next - p : (int)strlen(p)) == len &&
		    !memcmp(p, token, len))
			return 1;
		if (!next)
			break;
		p = next + 1;
	}

	return 0;
}

static int parse_extlinux_conf(const char *buf, char *path, int size,
			       int *rotate, char *fixup, int fixup_size)
{
	const char *p, *end, *key, *key_end, *arg;
	int n;

	*path = '\0';
	*rotate = 0;
	*fixup = '\0';

	/* One line at a time: [p, end), with CR LF endings too */
	for (p = buf; *p; p = *end ? end + 1 : end) {
		end = strchrnul(p, '\n');

		key = p;
		while (key < end && (*key == ' ' || *key == '\t'))
			key++;
		key_end = key;
		while (key_end < end && *key_end != ' ' && *key_end != '\t' &&
		       *key_end != '\r')
			key_end++;
		if (key_end == key)
			continue;	/* blank line */

		arg = key_end;
		while (arg < end && (*arg == ' ' || *arg == '\t'))
			arg++;

		if (!*path && (extlinux_keyword(key, key_end, "fdt") ||
			       extlinux_keyword(key, key_end, "devicetree"))) {
			for (n = 0; arg < end && *arg != '\r' && *arg != ' ' &&
				    *arg != '\t' && n < size - 1; arg++)
				path[n++] = *arg;
			path[n] = '\0';
		} else if (extlinux_keyword(key, key_end, "append")) {
			if (!*rotate)
				*rotate = extlinux_logo_rotate(arg, end);
			if (!*fixup)
				extlinux_uboot_fixup(arg, end, fixup, fixup_size);
		}

		if (*path && *rotate && *fixup)
			break;
	}

	if (!*path) {
		*rotate = 0;
		return -ENOENT;
	}

	return 0;
}

static int read_extlinux_conf(char *path, int size, int *rotate,
			      char *fixup, int fixup_size)
{
	char *buf;
	int len, ret;

	buf = memalign(ARCH_DMA_MINALIGN, EXTLINUX_CONF_SIZE);
	if (!buf)
		return -ENOMEM;

	len = distro_read_file(buf, EXTLINUX_CONF_PATH, EXTLINUX_CONF_SIZE - 1);
	if (len < 0) {
		ret = len;
	} else {
		buf[len] = '\0';
		ret = parse_extlinux_conf(buf, path, size, rotate, fixup,
					  fixup_size);
	}

	free(buf);

	return ret;
}

static int rockchip_read_distro_dtb(void *fdt_addr)
{
	const char *path = CONFIG_ROCKCHIP_EARLY_DISTRO_DTB_PATH;
	char extlinux_path[128];
	char fixup[16];
	int rotate = 0;
	int ret;

	if (!fdt_addr)
		return -ENODEV;

	/*
	 * The running display is handed over to the kernel, which then
	 * shows logo_kernel.bmp in place of the boot logo; "uboot.fixup=
	 * nohandover" in extlinux.conf forbids it and the kernel brings the
	 * panel up itself. ("uboot.fixup=handover" is still accepted and
	 * says nothing new.)
	 */
	env_set("uboot_handover", "1");

	/* An empty path -> the kernel DTB chosen by extlinux.conf (one DTB) */
	if (!path[0]) {
		if (read_extlinux_conf(extlinux_path, sizeof(extlinux_path),
				       &rotate, fixup, sizeof(fixup))) {
			printf("Failed to get FDT from extlinux.conf\n");
			return -ENOENT;
		}
		path = extlinux_path;
		if (fixup[0]) {
			if (fixup_requested(fixup, "scmi"))
				env_set("uboot_fixup", "scmi");
			if (fixup_requested(fixup, "nohandover"))
				env_set("uboot_handover", "0");
			printf("uboot.fixup: %s\n", fixup);
		}
	}

	ret = distro_read_file(fdt_addr, path, 0);
	if (ret <= 0)
		return ret ? ret : -EIO;

	if (fdt_check_header(fdt_addr))
		return -EBADF;

	/*
	 * A kernel DTB is dtc's output and has no spare room, so properties
	 * can't be added to it as it is: grow it in place. The FDT gets
	 * totalsize + CONFIG_SYS_FDT_PAD reserved right after this, so that
	 * pad is the most it can grow here.
	 */
	ret = fdt_open_into(fdt_addr, fdt_addr,
			    fdt_totalsize(fdt_addr) + CONFIG_SYS_FDT_PAD);
	if (ret) {
		printf("Failed to resize dtb: %s\n", fdt_strerror(ret));
		return ret;
	}

	distro_logo_rotate_fixup(fdt_addr, rotate);

	printf("DTB(Distro): %s\n", path);

	return 0;
}

/*
 * Read a file from the distro partition, the one the kernel DTB came from.
 * Some devices keep logo.bmp and the charge animation frames battery_*.bmp
 * there as plain files instead of the resource image.
 */
int rockchip_read_distro_file(void *buf, const char *name, int len)
{
	return distro_read_file(buf, name, len);
}

/*
 * uboot.log in the root of the boot partition: what U-Boot found, for a
 * card reader or the running system (cat /boot/uboot.log). It is a file
 * of DISTRO_LOG_SIZE bytes that is on the card already (boot/dArkOS/
 * uboot.log of the image; on an older card: truncate -s 2048
 * /boot/uboot.log). U-Boot only overwrites it where it is, with the
 * code that reads files looking its clusters up: the FAT code that
 * writes files lost the new directory entries it made on the device.
 *
 * The first line is the stamp of this boot: its number, the reason the
 * PMIC was switched on and off last (RK817 0xf5 and 0xf6), the boot mode
 * and how far the boot got. The stamps of the boots before follow at the
 * end, so that a boot nobody saw (the charger plugged into the switched
 * off device) can be told from one that never was. Between them: what
 * the device tree says about charging, the charger as the PMIC saw it,
 * and the two traces that the kernel command line carries as well.
 */
#define DISTRO_LOG_NAME		"uboot.log"
#define DISTRO_LOG_SIZE		2048
#define DISTRO_LOG_HIST		11

/* what the fuel gauge and the charge code have for the log */
__weak const char *rk817_charger_log(void)
{
	return "";
}

__weak const char *rk817_dc_det_log(void)
{
	return "";
}

__weak const char *charge_dt_props(void)
{
	return "";
}

/* 0: the file was not read yet, 1: there is one, -1: there is none to use */
static int distro_log_state;
static int distro_log_seq;
static enum rockchip_log_end distro_log_end = ROCKCHIP_LOG_RUNNING;
static int distro_log_on = -1, distro_log_off = -1;
static char distro_log_hist[DISTRO_LOG_HIST][44];

static const char *distro_log_hex(int value, char *text)
{
	if (value < 0)
		return "--";
	snprintf(text, 3, "%02x", value & 0xff);

	return text;
}

/* why the PMIC was switched on, and why it was switched off before */
static void distro_log_sources(void)
{
	struct udevice *pmic;
	int value;

	if (uclass_get_device(UCLASS_PMIC, 0, &pmic))
		return;
	if (!device_is_compatible(pmic, "rockchip,rk817") &&
	    !device_is_compatible(pmic, "rockchip,rk809"))
		return;

	value = pmic_reg_read(pmic, RK817_ON_SOURCE);
	if (value >= 0)
		distro_log_on = value & 0xff;
	value = pmic_reg_read(pmic, RK817_OFF_SOURCE);
	if (value >= 0)
		distro_log_off = value & 0xff;
}

static int distro_log_add(char *buf, int size, int len, const char *fmt, ...)
{
	va_list args;
	int n;

	va_start(args, fmt);
	n = vsnprintf(buf + len, size - len, fmt, args);
	va_end(args);
	if (n < 0 || n >= size - len)
		return -ENOSPC;

	return len + n;
}

static int distro_log_compose(char *buf, int size)
{
	const char *charge = env_get("charge_trace");
	char on[3], off[3];
	int boot_mode = -1;
	int i, len;

	/* -ENOSPC ends the text as it is: the rest does not fit */
#define ADD(...)							\
	do {							\
		len = distro_log_add(buf, size, len, __VA_ARGS__);	\
		if (len < 0)					\
			return len;				\
	} while (0)

#ifdef CONFIG_RKIMG_BOOTLOADER
	boot_mode = rockchip_get_boot_mode();
#endif
	len = 0;
	ADD("#%03d on=%s off=%s bm=%d e=%d", distro_log_seq,
	    distro_log_hex(distro_log_on, on),
	    distro_log_hex(distro_log_off, off), boot_mode, distro_log_end);
	/*
	 * The charger lost in the charge animation: what the PMIC, the DC pin
	 * and the USB voltage read then. The stamps of the boots before stay
	 * under "hist", so that a console that boots and switches off without
	 * end leaves in every one of them what it saw when it switched off.
	 */
	{
		int sys, dc, mv;

		if (charge_display_charge_lost(&sys, &dc, &mv) > 0)
			ADD(" sys%02x d%d u%d", sys, dc, mv);
	}
	ADD("\n");
	ADD("dt: %s\n", charge_dt_props());
	/* the DC detection of the board: where the device tree names it */
	if (*rk817_dc_det_log())
		ADD("dc-det: %s\n", rk817_dc_det_log());
	ADD("chg: %s\n", rk817_charger_log());
	ADD("charge: %s\n", charge ? : "");
	ADD("disp: %s\n", rockchip_display_trace_str());
	ADD("hist:\n");
	for (i = 0; i < DISTRO_LOG_HIST; i++)
		if (distro_log_hist[i][0])
			ADD("%s\n", distro_log_hist[i]);
#undef ADD

	return len;
}

static void distro_log_read(void)
{
	char *old, *line, *next;
	int i, max = 0, num = 0;

	distro_log_state = -1;
	old = malloc(DISTRO_LOG_SIZE);
	if (!old)
		return;
	if (rockchip_read_distro_file(old, DISTRO_LOG_NAME,
				      DISTRO_LOG_SIZE) != DISTRO_LOG_SIZE)
		goto out;

	old[DISTRO_LOG_SIZE - 1] = '\0';

	/*
	 * Only a file that U-Boot wrote before (its first line is the
	 * stamp of a boot) or a placeholder (nothing but blanks) is
	 * taken for the log; any other file of this name is left alone.
	 */
	if (!(old[0] == '#' && isdigit(old[1]))) {
		for (next = old; *next; next++)
			if (!isspace(*next))
				goto out;
	}

	/* the stamps of the boots before, the latest first */
	for (line = old; line && *line; line = next) {
		next = strchr(line, '\n');
		if (next)
			*next++ = '\0';
		/* a stamp: '#' and its number, and nothing longer than a line */
		if (line[0] != '#' || !isdigit(line[1]) ||
		    strlen(line) >= sizeof(distro_log_hist[0]))
			continue;
		i = simple_strtoul(line + 1, NULL, 10);
		if (i > max)
			max = i;
		if (num < DISTRO_LOG_HIST)
			strcpy(distro_log_hist[num++], line);
	}
	distro_log_seq = max + 1;
	distro_log_state = 1;
out:
	free(old);
}

int rockchip_write_distro_log(enum rockchip_log_end end)
{
	char *buf, *back;
	ulong start;
	int len, ret;

	start = get_timer(0);
	if (!distro_log_state) {
		distro_log_sources();
		distro_log_read();
	}
	if (distro_log_state < 0)
		return -ENOENT;

	distro_log_end = end;
	buf = memalign(ARCH_DMA_MINALIGN, DISTRO_LOG_SIZE);
	if (!buf)
		return -ENOMEM;

	len = distro_log_compose(buf, DISTRO_LOG_SIZE - 1);
	if (len < 0) {
		ret = -ENOSPC;
		goto out;
	}
	memset(buf + len, '\n', DISTRO_LOG_SIZE - len - 1);
	buf[DISTRO_LOG_SIZE - 1] = '\0';

	if (fs_set_blk_dev(distro_devtype, distro_part, FS_TYPE_FAT)) {
		ret = -ENODEV;
		goto out;
	}
	ret = fat_overwrite_file("/" DISTRO_LOG_NAME, buf, DISTRO_LOG_SIZE);

	/*
	 * The write is not trusted on its word alone: the file is read
	 * back and compared, so that the trace says what the partition
	 * holds.
	 */
	if (!ret) {
		back = malloc(DISTRO_LOG_SIZE);
		if (!back) {
			ret = -ENOMEM;
		} else {
			if (rockchip_read_distro_file(back, DISTRO_LOG_NAME,
						      DISTRO_LOG_SIZE) !=
			    DISTRO_LOG_SIZE ||
			    memcmp(back, buf, DISTRO_LOG_SIZE))
				ret = -EIO;
			free(back);
		}
	}
out:
	free(buf);
	rockchip_display_trace("log", ret);
	/* and how long it took: it is written before the charge logo */
	rockchip_display_trace("log-ms", (int)get_timer(start));

	return ret;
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
