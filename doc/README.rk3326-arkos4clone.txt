RK3326 / RK3326S (arkos4clone) 支持
==================================

基于 rockchip-linux/u-boot next-dev, 配置 rk3326_arkos4clone_defconfig。
PX30S (RK3326S) 已在上游: soc_is_px30s(), dmc_fsp, video phy 等; RK3326 与
RK3326S 共用同一套镜像 (DDR v2.12 / BL31 v1.37 / BL32 v2.21)。
DDR FSP (dmc_fsp) 只在 SoC 是 PX30S 时 probe: arkos4clone 的 5.10 DTB 在
所有 RK3326 板子上都带 rockchip,px30s-dmc-fsp 节点, 上游 rk_board_init()
不分芯片, 在普通 RK3326 上会向 ATF 发起 PX30S 的 DDR 训练。

1. 编译与布局

  ../rkbin 需在源码树旁边 (rockchip-linux/rkbin)。
  ./make.sh rk3326_arkos4clone CROSS_COMPILE=<aarch64-linux-gnu- 前缀>
  ./make.sh --idblock

  产物与 RK3326 原厂布局一致, 挂载位置不变:
    idblock.bin  (DDR blob + miniloader)  -> 扇区 64
    uboot.img    (U-Boot 本体, 2MiB x 2)  -> 扇区 16384 (8MiB)
    trust.img    (BL31 + OP-TEE)          -> 扇区 24576 (12MiB)

2. 启动方式

  distro boot 先试 mmc 1, 再试 mmc 0, 读启动分区第一个带 bootable 标志的分区
  (没有标志则为分区 1) 里的 extlinux/extlinux.conf。boot.ini 不再读 (项目里
  也没有了)。这些机型的 DTB 里, 系统的卡在第一个控制器 dwmmc@ff370000
  (5.10 的 DTB 由 alias mmc0 指定; 4.4 的 DTB 没有 alias, 按顺序也是 0),
  和内核的 mmcblk0 一致; 第二个控制器 dwmmc@ff380000 (第二个卡槽或 WiFi)
  是 mmc 1, 它里面没有可启动的卡时才轮到系统的卡。

  extlinux.conf:
    label arkos4clone
      kernel /Image
      initrd /uInitrd
      fdt /consoles/dtb/4.4.189/rk3326-xxx-linux.dtb
                                            # 5.10.252 内核在 dtb/5.10.252/ 里
      fdtoverlays /consoles/dtb/4.4.189/dtbo/xxx.dtbo
                                            # 可选, 可多行/多个; 5.10.252 内核的在
                                            # dtb/5.10.252/dtbo/ 里
      append root=... fbcon=rotate:N ...

  仓库 boot/dArkOS/consoles/ 的布局 (原每个机型一个文件夹, 里面放 extlinux.conf
  和两个 DTB; 现在只有三个文件夹):
    kernel/<版本>/Image                  original、arkos4clone_fix (两个 4.4.189
                                         内核, 按电池驱动)、5.10.252
    dtb/4.4.189/rk3326-<机型>-linux.dtb   两个 4.4.189 内核的 (它们只
                                               差电池驱动, DTB 共用)
    dtb/5.10.252/rk3326-<机型>-linux.dtb  5.10.252 内核的
    dtb/4.4.189/dtbo/, dtb/5.10.252/dtbo/  各内核的覆盖层 (超频电压、eMMC)
    conf/<机型>/extlinux.conf            机型的启动菜单
  <机型> 是 DTB 名去掉 rk3326- 和 -linux.dtb。dtb 下按内核版本分 (4.4.189、
  5.10.252 两个文件夹), 不按机型分两级 (2026-12-13 之前是 dtb/<机型>/ 里放
  4.4 的、它的 5.10/ 子目录里放 5.10 的、覆盖层在 dtb/dtbo/)。dtb_selector 的
  内核菜单是平的三项: "4.4.189 原始电池驱动内核"、"4.4.189 混合算法修正电池
  驱动内核"、"5.10.252 支持 Vulkan 内核" (其它语言的菜单有译文); 它只写根
  目录的 Image 和 extlinux/extlinux.conf ("fdt" 行指向 dtb/<内核版本>/
  里对应的 DTB), 不拷 DTB; DTB 留在原处, U-Boot 从那里加载。系统的
  console_detect 取 "fdt" 值里最后一个斜杠之后的文件名认机型, 所以带目录的
  路径它认得。设备上的 switch-kernel、emmc-boot-files.sh 和 "Install to
  eMMC" 两种布局都认。

  CONFIG_ROCKCHIP_EARLY_DISTRO_DTB_PATH 为空: "fdt" 指定的内核 DTB 同时作为
  U-Boot 的板级 DTB (单 DTB), 在 init_kernel_dtb() 里加载; 之后再为
  distro boot 重新加载一次。DTB 没有空闲空间, 加载后先扩容
  CONFIG_SYS_FDT_PAD。U-Boot 自己读 extlinux.conf 取 "fdt"/"append" 行时
  关键字不分大小写 (fdt 与 devicetree 等价), 和 distro boot 一样。
  找不到时 U-Boot 只剩自己的最小控制 DTB (没有 PMIC/显示/充电), 系统仍能
  经 distro boot 启动, 但没有 logo 和充电灯。

  内核、DTB、ramdisk 的地址是 px30_common.h 的: 内核 0x00280000, DTB
  0x08300000, ramdisk 0x0a200000, 内核镜像最大约 134MiB; booti 把
  text_offset 为 0 的 Image (5.10) 挪到 0x00400000, 不会碰到 DTB。

3. logo (CONFIG_ROCKCHIP_DISTRO_LOGO)

  启动分区根目录下的普通文件, 所有机型共用一份 (dArkOS 一套, ArkOS 的覆盖层
  boot/ArkOS/ 里另有一套), 不再按分辨率各存一张; resource.img 里找不到时读这里:
    logo.bmp          一张 640x480 (4:3) 的 "用户正向" 画。U-Boot 显示: 按
                      fbcon=rotate:N 软件旋转, 再等比缩放到一条边贴住屏幕,
                      居中 (都是软件做的, px30 的 VOP 窗口没有缩放器); 屏幕
                      比例不同时其余部分是黑的。串口里有一行
                      "logo: 640x480 scaled to 宽x高"。logo,mode 为 fullscreen
                      的路线拉满全屏。
                      放大是双线性插值, 权重是两个 16.16 因子的积, 要用 64 位
                      算 (32 位 int 里 65536 x 65536 溢出)。在主机上跑这段代码:
                      溢出时 1024x768 的屏 (Go2, r46h, 放大 1.6 倍) 上的 logo 大
                      部分像素是暗的噪点, 720x1280 的屏 (r50h, 1.5 倍) 上每 3 个
                      像素有 1 条黑线。
    logo_kernel.bmp   内核接管显示时显示, 同样旋转和缩放, 所以交接时不跳;
                      没有时沿用 logo.bmp。
    battery_0.bmp .. battery_5.bmp, battery_fail.bmp
                      充电动画, 440x220 (220p, 由 1408x704 的图等比缩小得来)。
                      和开机 logo 一样转向, 再由 U-Boot 软件缩放 (px30 的 VOP
                      窗口没有缩放器) 到屏幕的 2/5: 宽、高各占 2/5 的框里能放
                      下的最大尺寸, 哪条边先到 2/5 就按哪条边算 (640x480 的屏
                      上是 256x128, 1280x720 的屏上是 512x256, 720x1280 的屏
                      上转向后是 256x512), 居中。帧是一张
                      一张显示的, 缩放后的结果共用一块缓冲区, 不按帧各留一份。

  面板的延时: 面板节点里的 uboot-prepare-delay-ms, uboot-reset-delay-ms,
  uboot-init-delay-ms, uboot-enable-delay-ms, uboot-disable-delay-ms,
  uboot-unprepare-delay-ms 优先于内核的 *-delay-ms (没有时用内核的)。开机时
  面板是从断电起来的, 内核一般遇到的是已经亮着或休眠的面板, 厂家给的
  U-Boot 延时比内核的长得多 (31 个机型的 DTB 带这些属性: a10mini,
  a10mini-v4, r36s-type1/type2 的各面板, dr28s, hg36, k36, mini40, mymini,
  r33s, r36pro, r36ultra, rf35h, rf40h, u8-panel1/2, xf35h, xf40h,
  xgb36)。换 U-Boot 之前的那份也是这样读的。机型名是仓库
  consoles/dtb/4.4.189/ 下的 DTB 文件名去掉 rk3326- 和 -linux.dtb 后的部分。

  面板的电源: 面板节点的 power-supply 和 backlight-supply。电源在设备树里
  固定电压 (最小 = 最大) 时先设到这个电压再开, 所以不总是开着的 vcc_lcd
  也是它该有的电压。backlight-supply 是背光的电源, 有的机型只在面板节点里
  有它, backlight 节点里没有 (28 个机型的 4.4 DTB 是这样: d007, g350,
  o30s, r36s 的 origin panel0~4, r33s, r36h, r36splus, r36xx, r40s,
  r50h, rg351mp, rg351p, rg351v panel1/2, rg36, rg36pro, rgb10, rgb10x,
  rgb20s, rgbv10, rp1, v21 panel4 rumble test, xu10; 它们的 5.10 DTB 把
  电源写在 backlight 节点里): 只认 backlight 节点的话, 4.4 内核下背光的
  电源永远不开。换 U-Boot 之前的那份两个都认。

  旋转: logo,rotate (度, 90 顺时针, 270 逆时针) 取自 extlinux.conf 的
  fbcon=rotate:N, 写进每个带 logo,uboot 的 display-subsystem/route 节点;
  DT 里已写 logo,rotate 的不动。开机 logo 和充电帧都按它转。logo 一律是
  "用户正向" 的画, 不是给面板预转好的。

4. 显示: DSI PHY 与交给内核

  dw_mipi_dsi 上游按 phy-names 里的名字 "dphy" 找 PHY 驱动。这些机型的
  4.4 DTB 把它叫 "mipi_dphy" (5.10 的叫 "dphy"), 找不到时走 DSI 主控
  自己写 PHY 的老路: 只给 PLL 分频, 不开 bandgap (arch_cpu_init() 关掉了
  它), DSI 没有输出。现在按名字找不到时取 "phys" 的第一项 (仅
  CONFIG_ROCKCHIP_PX30)。

  PHY 是否锁定 (DSI_PHY_STATUS) 是 DSI 输出活着的唯一依据。没锁定的路线
  返回错误, 这一路显示不算初始化。display_logo() 里 set_plane 失败时
  同样。

  交给内核 (CONFIG_ROCKCHIP_DISTRO_LOGO_HANDOVER, 默认做): 把显示状态写进
  DTB (logo,offset, video,...), 内核保持面板和背光不动, 只把画面换成
  logo_kernel.bmp (U-Boot 先把它按开机 logo 的办法转向和缩放)。没有
  logo_kernel.bmp 时交过去的还是 logo.bmp。只交 U-Boot 完全点亮的那一路
  (面板、电源、背光都没有报错, is_lit); 没亮起来的显示被内核当成 "已经亮
  着" 接过去会一直黑到一次完整的 modeset (休眠唤醒), 所以这种情况不交,
  内核自己初始化。extlinux.conf 的 append 行里写 uboot.fixup=nohandover
  就不交: 内核自己把面板带起来, 不显示 logo_kernel.bmp。disp_info 没有
  baseparameter 时是空的, 这里不再解引用 (上游的交接代码会)。

  两个内核显示完 logo_kernel.bmp 后紧接着就初始化Framebuffer 控制台
  (rockchip_drm_fbdev_init), 控制台原来用的是一块新建的空缓冲区: logo
  出现约 30ms 后就被换成黑屏 (Go2 + 5.10 的 dmesg: 4.477s 绑定 DSI,
  4.508s 控制台接管)。仓库里两个内核的源码已改成控制台的缓冲区从 logo 的
  拷贝开始 (rockchip_drm_fb.c 的 rockchip_drm_fb_copy_logo(), 在
  rockchip_drm_fbdev_create() 里调用); original/Image 没有这段代码, 用它
  时 logo_kernel.bmp 一闪就被黑屏替换。

  只拷贝还不够: 注册 framebuffer 时 fbcon 接管终端, 马上把整屏文本重画
  一遍 (redraw_screen -> do_update_region), 这里就是黑底加最开头的几行
  内核信息, 拷贝进去的图几毫秒后又被盖掉 (r46h + 5.10: 3.004s 拷贝,
  3.007s 文本控制台)。两个内核现在都告诉 fbcon "屏幕上已经是 logo":
  fbcon.c 的 fbcon_handover_logo(), 由 rockchip_drm_fbdev_create() 在拷贝
  成功后调用。图一直留到有人往这个控制台写字、切换控制台或者图形程序
  接管屏幕; 改字体 (console-setup 的 setfont) 触发的重画不换掉它。
  r46h + 5.10 实测: 3.003s 保留, 10.9s 被 /usr/local/bin/perfnorm 开头的
  printf "\033c" > /dev/tty1 换掉 (root 的 crontab 里 @reboot 跑的), 10.12s
  从机器上导出的 fb0 和 logo_kernel.bmp 逐像素一致 (99.98% 的像素偏差
  在 8 级以内)。
  4.4 内核里拷贝和控制台之间还多一步: 它的 vc_do_resize() 末尾会
  update_screen(), fbcon_init() 里调整控制台大小时就把文本屏盖到了拷贝
  上, 这时 fbcon 还不知道屏幕上是 logo (r46h 上: 3.082s 拷贝完好,
  3.152s 缓冲区全 0)。4.4 里改成在 vc_resize() 之前保留 logo, 到第一次
  fbcon_switch() 之前不画任何东西; 之后 7.5s 导出的 fb0 和
  logo_kernel.bmp 一致 (99.98% 的像素偏差在 8 级以内)。
  所以图后面出现的是系统自己往 tty1 写的东西: perfnorm,
  然后 welcome-message.service 的 "Welcome to" (它的
  ConditionKernelCommandLine=!quiet 被注释掉了)。想让图一直留到
  EmulationStation, 开机过程中就不能有东西往 tty1 写。

  日志 (两个内核都有, dmesg 里以 "logo:"、"fbcon:" 和 "backlight:" 开头):
    logo: connector[..] crtc[..], mode .. frame .. kept from the bootloader
         交接时为这一路设了什么 (模式、帧的位置; "set up again" = 模式对不
         上, 内核重新带面板)
    logo: N display(s) handed over by the bootloader, commit done (0)
         交接的提交结果
    logo: the console starts with the boot logo WxH at x,y
         控制台从 logo 的拷贝开始 (没有这一行就是没拷: 前面一行 "no frame
         on the primary plane" 或 "the frame on the plane is ..." 说原因)
    fbcon: keeps the logo WxH handed over by the bootloader, the text replaces it
         fbcon 接管时保留了图; 之后的 "fbcon: text from <进程> replaces the
         logo" 说明是谁写字换掉了它, "... switches consoles" 和
         "... blanks the screen" 是切换控制台和进图形模式
    backlight: found on/off (..) / starts on/off (..) / on (level ..) / off
         背光驱动探测时看到的状态, 以及每次开、关时的原因 (power、fb blank)
  U-Boot 这边 (uboot.disp): klogo 读 logo_kernel.bmp 的结果, ksize 交给
  内核的帧的大小, handover 交了几路。

  以前默认不交, 因为上机出过问题: Go2 + 5.10 的 logo 颜色不对 (就是第 3
  节的放大溢出, 已修); Go2 + 4.4 和 r46h 的屏幕一直黑到休眠唤醒。r46h 配
  4.4 内核上一共有三个原因: 内核镜像没有 "控制台从 logo 的拷贝开始" 那段
  代码; U-Boot 开背光电源时会把同一寄存器里面板的电源关掉 (第 8 节
  rk8xx); 4.4 内核的面板驱动把面板按在复位里。它的 probe
  (panel-simple.c 的 CONFIG_ARCH_ROCKCHIP_ODROIDGOA 分支) 把复位脚设成输
  出时, 写的是还没从设备树读到的极性, 对低有效的复位脚就是 "复位": 所
  以 /sys/kernel/debug/gpio 里 gpio-112 (reset-gpios) 是 out lo, 一直到面
  板第一次被 prepare, 也就是第一次休眠唤醒。这样的开机里内核一次都没有
  重新点亮显示 (命令行加 drm.debug=0x1e, 整个开机的内核日志里没有任何
  CRTC 的 enable/disable)。现在驱动先读极性, 再把脚留在不复位的电平上,
  之后读到的是 out hi。5.10 内核要这根脚用的是 GPIOD_ASIS。
  这样改过以后 r46h 配 4.4 内核能显示 logo_kernel 了 (上机看过)。
  4.4 内核还在所有面板时序写着 pixelclk-active = <1> 的板子上丢了交接
  (R36S 和从它的 dts 派生出来的机型): 驱动给这种模式的 flags 加了自己的
  DRM_MODE_FLAG_PPIXDATA, 而交接时判断 "U-Boot 的模式和内核的模式是不是
  同一个" 要求 flags 完全相等, U-Boot 写过来的只有同步极性位 (内核的模
  式是 640x480 78 58000 640 940 1140 1440 480 497 502 515, flags
  0x8000000a; 交接过来的是 crtc_hsync_end 1140, crtc_vsync_end 502,
  vrefresh 78, flags 10)。于是内核日志是 "can't not find any loader
  display" 和 "failed to show loader logo", 内核在注册控制台时自己把面板
  带起来, 没有 logo_kernel 可拷 ("logo: no frame on the primary plane"),
  U-Boot 的那一帧在内核启动 60ms 后就变成了文本屏。现在比较时不算驱动
  自己加的 flags (镜像的两位也一样), 两边都从设备树取。5.10 内核的模式
  里没有这个标志, 所以同一份交接一直能对上。
  R36S 配改过的 4.4 内核: "logo: connector[DSI-1] crtc[0], mode 640x480@78
  58000kHz kept from the bootloader", "commit done (0)", "drm: the console
  starts with the boot logo 640x480 at 0,0", 3.076s "fbcon: keeps the logo
  640x480" 一直到 10.78s perfnorm 写字, 7.4s 导出的 fb0 和
  logo_kernel.bmp 有 99.96% 的像素完全相同。
  如果这样还黑, 上面这些日志行和 uboot.log 就是依据, 该机型先在
  extlinux.conf 里写 uboot.fixup=nohandover。

  上一版在 PX30S 上把显示关掉再交给内核, 两个内核都起不来了 (没有手柄
  驱动)。推测是内核把 standby 里的 VOP 当成亮着的接了过去。已经去掉: 旧
  U-Boot 的 lcd_onoff(false) 在正常开机时本来就不执行 (lcd 只在充电动画
  里初始化), 面板是留着不动的。

  RK3326S (PX30S) 的视频 PHY: 上游按新一代 PHY 的办法配 PLL (VCO 1~3 GHz,
  再用后分频器)。内核 5.10 的驱动 (drivers/phy/rockchip/
  phy-rockchip-inno-dsidphy.c, PX30S) 和换下来的那份 U-Boot 里移植的代码
  都是另一种: 分频位 (模拟寄存器 0x08 的 bit5) 永远打开, PLL 按 1GHz PHY
  的公式算 (VCO = 2 x 速率), 不写后分频寄存器, 时序表用 2.5GHz 的。
  lane 速率低于 500Mbps 时 (Pixel2S: 480x640 @25MHz, 2 lane, 约
  300Mbps), 上游的办法给出的 VCO 是内核的两倍 (4 倍对 2 倍速率)。这里改成
  和内核一样。时序上也和内核一样: lpx 取表里的, clk_post 按协议参数算。

5. 充电灯 (CONFIG_LED_ARKOS4CLONE)

  DT 的 arkos4clone-led 节点 (内核 leds-arkos4clone.c 的用法):
    led-gpio  高电平颜色 (led-high-color, 红) = battery_charging,
              低电平颜色 (led-low-color, 蓝) = battery_full
    led-red   battery_charging
    led-blue  battery_full
  充电中 (<100%) 红灯, 100% 蓝灯, 与内核一致。charge-animation 节点的可选
  属性: rockchip,charged-led-min-soc (默认 100),
  rockchip,charge-leds-off-at-full, rockchip,screen-off-at-start。
  插着充电器重启时充电动画因 boot mode 直接退出, 此时会先点一次充电灯。

6. 内核 DTB 的改写 (整体关闭; SCMI 时钟按需)

  上游 px30 在交给内核前改写内核 DTB: PX30S 上把 OPP 表指向 px30s 的,
  用 drive-strength-s 覆盖 drive-strength, 把 CPU 和 GPU 的时钟换成 SCMI
  (/firmware/scmi/protocol@14), 固定 1.0V 的电源改成 0.9V; PX30 上把几路
  电源改成 suspend 时保持开, 加内核的 suspend 配置。
  arkos4clone 的 4.4 内核没有 SCMI 时钟驱动 (没有 drivers/firmware/
  arm_scmi): 换成 SCMI 之后 cpufreq 和 Mali 都拿不到时钟, GPU 不存在。
  换 U-Boot 之前内核 DTB 不被改写也是好的, 所以这个配置关着:
  rk_board_fdt_fixup() 不做上游那些改写。

  按需只做 SCMI 时钟这一项: extlinux.conf 的 append 行里写
  uboot.fixup=scmi 时, PX30S 上交给内核的 DTB 把 CPU 的时钟换成
  <&scmi_clk 0>、GPU 的换成 <&scmi_clk 1> (和上游一样, 由 ATF 改 PLL),
  并关掉 /bus-apll (它按 CRU 里的 CPU 时钟缩放总线时钟)。只对带 SCMI
  时钟协议的 DTB 生效 (/firmware/scmi/protocol@14 有 #clock-cells: 5.10
  的 DTB 有, 4.4 的没有), 所以同一份 extlinux.conf 可以给两个内核用;
  也只改交给内核的那份, U-Boot 自己用的 DTB 不动。内核忽略这个参数,
  串口里有一行 "uboot.fixup=scmi: CPU and GPU clocks through SCMI"。
  用途: 5.10 内核 (有 SCMI 时钟驱动) 经 ATF 改 CPU 频率, 和上游 EVB 的
  做法一样。两个内核不带这个参数时唤醒后也照常调频 (最初 PX30S 支持里
  那个 "唤醒后不再调频" 的冻结已经从两个内核的 PX30S commit 里删掉),
  所以它只是这里跑 5.10 内核的方式。
  仓库的 consoles/conf/pixel2s/extlinux.conf 带这个参数, 写在频率参数前面:
  dtb_selector 替换的是 append 行末尾那一组频率参数。
  上机 (Pixel2S + 5.10 内核 + uboot.fixup=scmi): 串口里有 uboot.fixup=scmi
  那一行, 内核进到登录 (arm-scmi 报 "SCMI Protocol v2.0 'rockchip:'",
  cpufreq 注册)。不冻结调频的内核休眠唤醒一次: 正常, 之后 governor 空闲
  请求 600MHz、满载 1248MHz。

7. 诊断

  没有串口时看内核命令行 (cat /proc/cmdline) 末尾:
    uboot.charge=v1,display:0,enabled:1,...
      充电动画的 display/enabled/mode/online/led-low/led-high/soc/entered
      各阶段和返回值; pmic、gauge、key 是找 PMIC、电量计、电源键的结果
      (0 = 找到了)。enter-ms 和 frame-ms 是按 U-Boot 的时钟进入充电代码、
      显示第一张充电画面的时刻 (ms; U-Boot 时钟启动之前花的时间不在里面);
      soc-ms 是动画循环里第一次问电量计的时刻 (同一个时钟), 用它把 enter-ms
      到 frame-ms 之间分成写 uboot.log、问电量计、读图和显示三段。
      toggles 是电源键短按开关屏幕的次数, minv 是这次充电
      里最低的电池电压 (mV)。chg-init 是第一次问充电器时把 PMIC 按内核的
      做法设置后的返回值 (0 为正常, 见第 8 节的 fg_rk817); detect-ms 是这
      次等了多久 (ms); on-src 和 off-src 是 PMIC 的 ON_SOURCE (bit6 = 插电
      开机) 和 OFF_SOURCE (bit7 = SLEEP 脚关机, bit3 = 写 DEV_OFF) 读回的
      值; sys-sts 是 PMIC 的 SYS_STS (bit6 = USB 插入, bit1 = 电池电压高于
      USB); dc 是 dc_det_gpio 的电平 (1 = 充电器在线, -1 = 没有这个引脚,
      或它不是输入); usb-mv 是 PMIC 量到的 USB 电压 (mV, 设置 PMIC 之后马
      上读的值不可靠, 以 sys-sts 为准); pen3 是 PMIC 的 POWER_EN3 读回
      (bit1 boost, bit2 OTG 5V 输出), chgst 是 PMIC_CHRG_STS (0xeb: bit7
      电池在位, bit6:4 充电状态 000 = 关, bit1 USB 存在, bit0 USB 有效);
      klogo 是读 logo_kernel.bmp 的结果, ksize 是交给内核的帧的大小
      (log、log-ms、klogo、ksize、handover 在下面的 uboot.disp 里)。一次长
      时间充电的记录会比 512 字节装得下的多 (每个新的最低电压一个 minv, 每次
      短按电源键一个 toggles): 从放不下起, 被后面的记录盖掉的最旧一条让位,
      所以一次充电结尾的 lost、return 也记得下。
      uboot.log (启动分区根目录, 2048 字节定长; 系统里 cat /boot/uboot.log,
      读卡器也能看): 第一行是这次开机的记录 "#编号 on=.. off=.. bm=..
      e=.." (bm 是 boot mode; e 是进度: 0 进行中, 1 进了充电动画, 2 启动
      内核, 3 U-Boot 关机; 充电动画里丢过充电器的话, 后面还有丢的那一刻读
      到的 sys (SYS_STS, 十六进制)、d (dc_det_gpio 的电平)、u (USB 电压):
      开机又关机、循环不断的机型, 每一次丢的时候读到什么都留在 hist 里);
      然后 dt (charge-animation 节点各属性的取值),
      dc-det (板子的充电器检测: 设备树的哪个节点写着 dc_det_gpio、是哪个引
      脚、什么极性、第一次问充电器时读到多少, 如 "charger node, GPIO0_B3,
      active-high, level 1"; 没有这个属性、或设备树说忽略它时写明原因),
      chg (充电器在 PMIC 眼里的四个时刻: t0 原样, i0 设置后, i150 和
      i1000 是设置之后 150ms、1 秒的第一次查询 (动画每轮都问, 不为这两个
      时刻等待); 每个是 sys=SYS_STS cs=PMIC_CHRG_STS u=USB 电压
      d=dc_det_gpio 的电平 p3_=POWER_EN3, 十六进制), charge 和 disp (与命
      令行上的相同); 最后
      hist 是之前各次开机的记录, 最近的一次在前。每次开机在
      board_late_init() 一开始就写一次 (没人看见的那次开机, 比如关机状态下
      插上充电器, 会在这里留下它的记录和 on-source), 进充电动画、丢充电
      器、开关屏幕、关机、启动内核时再各写一次。
      文件是 2048 字节的占位文件 (镜像的 boot/dArkOS/ 里有; 旧卡执行一次
      `truncate -s 2048 /boot/uboot.log` 建出来), U-Boot 只原地覆盖它的数据
      簇, 不改 FAT 和目录, 不新建文件 (fat.c 的 fat_overwrite_file(), 主机
      上对一张卡的真实镜像验证过: 只改文件的 4 个簇, fsck 无告警)。不用
      U-Boot 的 FAT 写文件代码 (fat_write.c): 在主机上它对同一张镜像新建、
      覆盖都正常, 在设备上它每次都把数据写进新的簇而目录项丢失 (卡上只剩
      fsck 抢救出来的 FSCK0000.*), 原因没有找到。
    uboot.disp=logo:0,init:0,mode:1024x768@61,...,handover:0
      显示的各步和返回值, 0 为正常。
    uboot.fsp=<atf>.<type>.<ret>.<f0>-<f1>-<f2>-<f3>
      只在 RK3326S 上有: ATF 的版本和 DRAM 类型 (十六进制), DDR 训练的
      返回值 (0 为成功) 和训练的频率表 (MHz, 第一个是训练结束后 DDR 运行
      的频率)。见第 10 节。一步出现多次时 (充电动画重试) 留在原
      位置, 记最后一次的结果。开机 logo 的顺序是:
        log     写 uboot.log 的结果 (0 = 写入并读回一致, -2 = 卡上没有 2048
                字节的 uboot.log, -5 = 读回不一致, -7 = 内容放不下)
        log-ms  这一次写入连同读回所用的时间 (ms)
        logo    读 logo.bmp
        init    display_init()
        mode    分辨率和刷新率
        check   display_check()
        plane   display_set_plane()
        link    <lane Mbps>x<lane 数>, PHY 已锁定
        supply  面板的电源 (power-supply, backlight-supply) 的开: 0 = 开了
                或没有这个电源, 负数是调压器报的错 (串口上有 "failed to
                enable ..." 一行)
        cmds    面板初始化命令的发送
        vop     VOP 读回的位: standby, mipi_en, 窗口使能
        scan    VOP 状态寄存器在 2ms 前后的值 (里面通常有当前行号, 两次
                不变说明没有在扫描), 然后是窗口 0 读的地址
        dsi     DSI 主控的 power, mode (0 = video), PHY 状态
                (bit0 锁定, bit2 时钟 lane、bit4 数据 lane 0 在 stop 状态)
        gpio    面板引脚和电源读回: enable, reset (1 = 开, 0 = 已释放),
                power-supply, backlight-supply (1 = 开, 0 = 关, -1 = 没有或
                读不到); 四个值用 "." 分开
        rail    背光的电源 (backlight 节点的 power-supply) 开了以后读回:
                1 = 开; 背光没有电源时没有这一项
        pwm     背光 PWM 的 ctrl, period, duty 寄存器
        mux     背光引脚的功能 (0 = 还是 GPIO, -1 = 查不到)
        backlight 1 = 找到背光设备
        enable  显示亮了
        handover 1 = 显示交给了内核, 0 = 内核自己初始化
        inits   显示被带起来的次数 (一次开机是 1; 充电动画里关屏再开就更多)
        noframe 充电动画的帧读不出来的次数 (0 为正常)
        frames  充电动画显示出去的帧数
      另外可能有 phy (没锁定时的 PHY 状态寄存器, 然后没有后面的步)。

8. 相对上游的其它改动

  - charge_animation: 默认环境里 preboot 是空串, 原来会被当成 "有 preboot
    命令" 而退出充电; 空串不再算命令。
  - px30: rk_board_init() 仅在 soc_is_px30s() 时 probe dmc_fsp;
    rk_board_late_init() 用过后清除 boot mode 寄存器里的重启原因
    (NORMAL/PANIC/WATCHDOG), 插电开机不会被当成重启。
  - cmd/pxe.c: extlinux.conf 的 fdtoverlays (fdtoverlay_addr_r 加载, 逐个
    fdt_overlay_apply)。
  - rockchip_connector: 连接器的 prepare 失败不再被忽略。
  - rk8xx: RK809/RK817 的 LDO 开关只改这一路的两位 (使能、放电), 和两个
    内核一样。上游写整个 POWER_EN 寄存器 (低 4 位使能, 高 4 位放电, 一个
    寄存器管 4 路 LDO), 按寄存器的定义开一路就把同寄存器的另外 3 路关了。
    r50h 和 r46h 的背光电源 (LDO7) 和面板电源 (LDO8)、vccio_sd、vcc_sd
    (LDO5, LDO6) 在同一个寄存器里, 面板的电源又先于背光的电源开。正常开机
    时内核会把电源重新开一遍, 只有充电动画时没有谁再开。上机待确认。
  - fg_rk817 (充电器检测), 寄存器的含义取自 RK817 Datasheet Rev 2.1:
    PMIC_ON_SOURCE (0xf5): bit7 按电源键开机, bit6 USB 插入开机;
    PMIC_OFF_SOURCE (0xf6): bit7 SLEEP 脚关机, bit3 写 DEV_OFF, bit2 电源键
    长按; PMIC_SYS_STS (0xf0): bit7 电源键没按下, bit6 USB 插入 (下拉 20mA
    后电压 >3.8V), bit1 电池电压高于 USB; PMIC_CHRG_STS (0xeb): bit7 电池
    在位, bit6:4 充电状态 (000 关, 011 CC/CV), bit1 USB 存在, bit0 USB 有
    效; PMIC_POWER_EN3 (0xb4): bit1 BOOST, bit2 OTG (把 5V 输出到 USB 线
    上), bit5、bit6 它们的写掩码。
    上机 (r46h, 插着充电器): on-src 一直是 0x80 (电源键开机, 从来没有 bit6),
    sys-sts 的 bit6 一直是 0, chgst 是 0x80 (USB 不存在、充电关闭), pen3
    是 0x07 (BOOST 和 OTG 都开着: 这些机型的 DT 把 OTG_SWITCH 标成
    regulator-boot-on, 原厂的 regulators_enable_boot_on() 开机就打开);
    板子自己的检测脚 dc_det_gpio (GPIO0_B3) 插着时是 1、不插时是 0 (内核
    的 gpio-11 读数核对过)。内核的 dmesg: "source: on=0x80, off=0x80" (上次
    是系统软关机)。
    手册 4.1.2: PMIC 在 "USB 电压 >3.8V 且 >VBAT 持续 100ms" 时自己开机;
    USB 一直插着时关机则不会再开, 要拔掉重插。关机状态下插电不自动开机,
    对应的是 PMIC 的 USB 输入上电压不够: uboot.log 的 chg 行在 i1000 记到
    3408mV (u3408, 低于检测的 3.8V), 这时检测脚是 1。为什么这个引脚上只有
    这么低, 软件里看不出来: 充电头、线、板子的输入通路要逐个换着试。
    Linux 下插着充电器时 (r46h, 内核 5.10, 读 /sys 和 regmap 0-0020):
    ac online=1 (检测脚), usb online=0, battery 报 "Charging",
    PMIC_SYS_STS 0x82 (bit6 还是 0, bit1 电池高于 USB), PMIC_CHRG_STS 0x80
    (USB 不存在、CHG_STS 000), 和 U-Boot 看到的一样; POWER_EN3 0x61 (BOOST、
    OTG 都关, 掩码位读回 1; 另一次开机后读到 0x43, bit1 又是 1: BOOST 开
    了), PMIC_CHRG_OUT 0xa2, PMIC_CHRG_IN 0xdb, PMIC_CHRG_TERM 0x40
    (CHRG_EN=1)。电池的 "Charging" 不是 PMIC 来的: rk817_battery.c 只要
    power_supply_is_system_supplied() 为真就报它, 也就是检测脚。电池到底
    在不在充, 从这些数里看不出来: 5.10 内核的电量计在这几轮里从 56% 变到
    43%, 4.4 内核在同样的电压下 (4.05V) 读的是 86%, 两个不一致;
    current_now 全程是正的 (+234 到 +530mA), 而 PMIC 报的是充电关闭。
    PMIC 的 USB 检测在 Linux 下同样看不到这个适配器, 内核靠检测脚把
    它当 DC 充电器; "USB 插入开机" 在这块板上因此不会发生, 和 U-Boot 无关。
    换充电头或线以后不用猜: 系统里以 root 读
    /sys/kernel/debug/regmap/0-0020/registers 里的 eb 和 f0, 上面这个适配
    器是 80 和 82; PMIC 认得的充电器 eb 的 bit0 是 1 (0xb1, 充电中是 0xb3:
    011 = CC/CV), f0 的 bit6 是 1 (0xc0 或 0xc2)。
    现在的做法: 第一次问充电器时先按原样记一遍 (t0), 再按内核的做法设置
    PMIC (rk817_charger_init(): 关 OTG; 检测脚说有充电器时再关 BOOST, 对应
    内核的 rk817_charge_pre_init() 和 rk817_charge_dc_det_worker()), 150ms
    和 1 秒之后的第一次查询再各记一遍 (i150、i1000; 动画每轮都问, 不为这两
    个时刻等待), 都写进 uboot.log 的 chg 行: PMIC
    不再自己驱动 USB 线以后有没有认出适配器 (bit6、USB_EXS、CHG_STS) 一看
    便知。POWER_EN3 的使能位只有在写掩码位同时写 1 时才改 (手册): 第一版
    把掩码位清成了 0, 写入无效, 设备上的 uboot.log 显示四个时刻都是 p3_07;
    已改正 (主机上的测试模型也按这条规则改了)。chg 行的 c 是
    PMIC_CHRG_OUT、PMIC_CHRG_IN、PMIC_CHRG_TERM (和 Linux 的 regmap 对照,
    内核留着的是 a2 db 40)。之前充电动画期间电池电压一路下降 (trace 里的
    minv), 因为 PMIC 的 5V 输出开着、报的是 "充电关闭、USB 不存在"。
    判定: PMIC 的插入位, 或 dc_det_gpio = 1 (两者每次查询都看, 拔线哪个先
    掉都能看到)。3 秒的等待只在插电开机 (ON_SOURCE[6] = 1; 插入位在这些开
    机里来得晚, 最多等 rockchip,charger-detect-timeout-ms, 默认 3000, 上限
    10000); 电源键开机不等待; 重启 (boot mode 是 NORMAL) 不等。
    充电器的类型 (USB 还是专用充电口) 来自 USB PHY 的 D+/D- 检测
    (rockchip_chg_get_type()), 它要等自己的定时器: 数据线接触检测 100 到
    600ms, 一次检测和二次检测各 40ms。原来电量计在初始化里问一遍、每更新一
    次问两遍 (每 5 秒一次的电量计算再问一遍, 那时第一张图早就出来了),
    充电动画在 probe 里问一次更新、循环第一轮再问一次: 第一张充电图之前
    有五次检测, 每次 180 到 680ms。插着充电器的机型充电图因此慢。这一版之
    前的 Go2, 插着充电器的两次开机 (插电开机、插着充电器复位): enter-ms
    2606 和 2598, frame-ms 4543 和 4533; R36S 不插充电器时 778ms 进充电
    代码。五次
    里有三次在 enter-ms 之前, 多出的 1.8 秒合每次 600ms 左右, 是接触检测
    超时的时间 (D+/D- 不接的充电器); 另两次在循环的第一轮里, 占到第一张图
    之前的 1.9 秒里的 1.3 秒左右, 剩下的还没有量, soc-ms 和 log-ms 就是
    为此加的。现在只在第一张充电图出来之后检测一次
    (rk817_charger_type_wanted()), 拔掉充电器再插上才再来; 在那之前电量计
    把它当作 DC 充电器, 充电电流保持 PMIC 原来的设置。这一版还没有上过
    设备, 预期: 进充电代码的时刻和不插充电器时差不多 (约 0.8 秒), 第一张
    图紧随其后, 检测在图之后做一次。
    只读 dc_det_gpio, 不申请, 复用到别的功能或被驱动为输出的引脚不算。
    battery 节点的 rockchip,charger-detect-source = "pmic" 忽略这个引脚
    (引脚读数不对的板子用); 内核充电器也用这个引脚
    (rk817_charge_get_dc_state())。
    充电动画里充电器 "丢一次" 不再立刻关机: 连续 3 次查询都没有 (约 3 秒)
    才关机; 丢的那一刻 trace 里记 lost 和当时的 sys-sts/dc/usb-mv。
    充电动画开始前先吃掉那次还挂着的电源键按下 (不插电自启的板子要按住电
    源键才开机, 原来这一下会把动画的屏幕当场关掉): 短按的那一下被忽略, 长
    按仍然是退出充电进系统。
    charge-animation 节点各 rockchip,* 属性的取值写进 uboot.log 的 dt 行
    (uboot-charge-on、exit-soc、screen-on-mv、auto-off-screen 等), 机型
    之间的差异从这里对。
  - 不交接时 rockchip_display_fixup() 仍然把 U-Boot 的 logo 内存写进内核
    DTB 的 rockchip,drm-logo 保留区: 内核接管面板之前 VOP 一直在这块内存
    上扫描。串口日志里的 "The display is not initialized, skip display
    fixup" 不再出现。
  - 读启动分区里的文件 (extlinux.conf, logo.bmp, battery_*.bmp) 先问文件
    大小再读, 串口里不再有 "** xxx shorter than offset + len **"; 读
    extlinux.conf 和 logo 的缓冲区按缓存行对齐, 不再有 "FAT: Misaligned
    buffer address" (不对齐时文件系统一个扇区一个扇区地读, logo 要
    370ms 而不是 40ms)。
  - logo.bmp 和 battery_*.bmp 先按启动分区里的普通文件读, 没有才去
    resource.img 里找; 串口里不再有 "No resource file: logo.bmp"。
  - I2C 总线恢复用的 GPIO 组按设备树节点找 ("gpio<n>@..." 是 pinctrl 的
    子节点), 不再按序号: 内核 DTB 当 U-Boot 的 DTB 时, GPIO 组是按需
    绑定的, 序号不等于组号。串口里不再有 "GPIO bank 0 not found"。

9. DT 里只给 U-Boot 的属性 (uboot_mode 等)

  34 个机型 (a10mini, a10mini-v4, d007, g350, o30s, r36s-panel0~4 (含
  panel4 的 type1/type2), r36s-v21, r33s, r36h, r36hpromax, r36splus,
  r36xx, r40s, r40xx, r40xxpromax, r45h, r46h, r50h, r50s, rg351p,
  rg351mp, rg351v-panel1/2, rg36, rg36pro, rgb10x, rgb20s, rp1, xu10)
  的 DTB (4.4 和 5.10) 在调压器节点里写 uboot_mode, 并给出
  U-Boot 自己的限制:
    regulator-uboot-min-microvolt / regulator-uboot-max-microvolt
              代替内核的 regulator-min/max-microvolt
    regulator-suspend-uboot-microvolt
              代替内核的 regulator-suspend-microvolt (regulator-state-mem 里)
  最要紧的是 vccio_sd (SD 卡的 IO 电压): 给内核的是固定 1.8V (UHS), 给
  U-Boot 的是 1.8~3.3V。上游的代码看到最小 = 最大就在 board_init() 里把
  它设成这个值, 而 MMC 是在那之后才初始化的: 卡上电要先用 3.3V 应答
  CMD0/CMD8/ACMD41, IO 已经是 1.8V 就不应答, 系统的卡读不到, 开不了机。
  r46h 就是这样的 (它的 vccio_sd 固定 1.8V 并带 uboot_mode)。换下来的那份
  U-Boot 认 uboot_mode, 这里补上, 行为与它相同。
  Go2 和 Pixel2S 的 DTB 没有 uboot_mode, 不受影响。

10. RK3326S 的 DDR 训练 (dmc_fsp)

  PX30S 的 DDR 换频由 ATF 完成, ATF 要先在 U-Boot 里按一张频率表训练
  (SIP DRAM_FSP_INIT, 参数来自 DTB 的 dmc-fsp 节点: 它按内存类型引用
  <类型>_params, 类型是 DDR blob 留在 PMUGRF OS_REG2/3 里的。Pixel2S 是
  LPDDR4, 取 lpddr4_params; GameMT E6 是 LPDDR3, 取 lpddr3_params,
  666/194/328。表的第一项是训练结束后 DDR 运行的频率)。这里和上游一样,
  按 DTB 的表训练一次 (Pixel2S: 1440 结束; 192, 786, 1056)。内核的 4.4 和
  5.10 都只请求表里的频率 (两个内核 PX30S commit 的 DDR 路径), 交给 ATF
  的也是按同一个内存类型取的参数 (E6 之前写死 lpddr4_params)。
  换下来的那份 U-Boot 训练了两次, 第二次是 1440, 786, 1200, 1056 (没有
  192); 没有它内核照样换频: Pixel2S 上 5.10 内核启动时把 DDR 从 1440 降到
  1056 (用户看 /sys/class/devfreq/dmc/trans_stat), 按哪张表训练都一样。
  uboot.fsp= 报告这次训练。

11. 验证范围

  编译通过, 并在反汇编里核对了 PHY 回退、锁定检查、不交接、
  rk_board_fdt_fixup() 的返回、uboot_mode 两个分支读的属性名、面板的
  uboot-*-delay-ms 和 backlight-supply、PX30S 的 PLL 路径、RK3326S 的 DDR
  训练 (一次) 和 uboot.fsp 的调用点。
  上机 (用户, 前两版): RK3326 (Go2, r46h) 正常; Pixel2S (RK3326S) 的 5.10
  内核能起来; 4.4 内核有 logo, 但进不了系统。
  Pixel2S + 4.4 的串口 (TTL) 日志: U-Boot 这边正常 (LPDDR4 1024MB, ATF
  0x106, DDR 训练成功, logo 480x640, DSI 336Mbps x 2, extlinux.conf 读到,
  内核启动), 内核里停在 "Waiting for root file system": 内核没有注册 PMU
  时钟控制器 (clk: couldn't get clock 10 for /clock-controller@ff2bc000),
  GPIO0 和 RK817 的电源因此一直没有就绪, SD 卡驱动一直 -517, 根文件系统
  挂不上。原因是 consoles/dtb/pixel2s/ 里给 4.4 内核的 DTB 是 5.10 编出来的
  (pmucru 的 assigned-clocks 里有 4.4 内核没有的时钟 id 90), 与 U-Boot
  无关; 仓库里已经换成 4.4 树编的那份。
  这份日志还带出一个 U-Boot 的错误, 已改: 不交接时 rockchip_display_fixup()
  把显示当成 "没有初始化" (continue 跳过了记标志的那一句), logo 的内存
  从上一版起一直没有在内核里保留。
  上机 (用户, 上一版 + 4.4 的 DTB): Pixel2S 的 4.4 内核进了系统 (串口
  日志: GPIO0 和 RK817 就绪, SD 卡 SDR104, DRM 绑定 DSI, 内核释放
  "drm_logo memory: 2400K")。日志里 U-Boot 还剩三处: logo 读进了没对齐
  的缓冲区 (373ms), "No resource file: logo.bmp", "GPIO bank 0 not
  found"; 这一版都改了 (第 8 节), 并加了按需的 SCMI 时钟 (第 6 节)。
  上机 (用户, 这一版, Pixel2S + 5.10 内核 + uboot.fixup=scmi): 进了系统;
  串口里 logo 42ms, 没有 "No resource file"、"GPIO bank 0 not found"、
  "FAT: Misaligned buffer address", 有 "uboot.fixup=scmi: CPU and GPU
  clocks through SCMI"; 内核里 arm-scmi 起来, cpufreq 注册, 到登录。
  再换上不冻结调频的 5.10 内核休眠唤醒一次: 正常, 之后 governor 空闲
  请求 600MHz、满载 1248MHz (第 6 节)。
  上机 (用户, 这一版, Pixel2S + 4.4 内核): 进系统, DTB 没有 SCMI, U-Boot
  打印 "uboot.fixup=scmi: the DTB has no SCMI clocks, skipped"。休眠唤醒
  两次: 一次带原来的冻结, 一次用唤醒后内核自己改 PLL 的内核, 都正常, 之后
  governor 空闲请求 600MHz、满载 1296MHz。两个内核各一次不带冻结, 当初加
  冻结的那个死机没有再出现, 所以两个内核的冻结都删了 (各自的 PX30S
  commit 重写到最上面, 不含冻结)。那两次测试用的是靠内核命令行参数关掉
  冻结的内核; 现在提交里的内核完全没有冻结, 还没有编过。
  内核吞掉唤醒用的那次电源键按下这个处理还在, 只在 pwrkey 节点带
  rockchip,swallow-wake-press 属性时生效 (不再按机型 compatible 判断);
  仓库里 consoles/dtb/4.4.189/rk3326-pixel2s-linux.dtb 和 consoles/dtb/5.10.252/rk3326-pixel2s-linux.dtb
  的两个 DTB 都带这个属性, 是按这两个 commit
  重新编的。DTB 里没有这个属性时, 驱动会把那次按下报给用户态。
  注意两个内核的 scaling_cur_freq 打印的是 governor 请求的频率
  (policy->cur), 不是时钟实际跑的频率。实际频率看
  /sys/kernel/debug/clk/clk_summary 的 armclk。
  主机上跑 logo 的解码和缩放 (U-Boot 的 libnsbmp、bmp_copy、logo_enlarge):
  640x480 放大到 1024x768、720x960、1280x720、854x480、960x544, 与双精度
  的同一算法相比最大差 1; 改之前 1024x768 的输出是暗的噪点 (权重溢出,
  第 3 节)。rk8xx 的 LDO 开关只改一路 (第 8 节) 和充电显示在这一版还没有
  上机。
  RS16 (RK3326, 只有一个 USB 口, 充电和 USB 设备共用) 上机 (用户, 卡上仍是
  656e11ad 那版 U-Boot + 4.4 内核): 关机插电时开机又关机、循环不断 (uboot.log
  的 hist 里连续十一条 on=40 off=08 bm=11 e=3)。原因在 DTB, 不在 U-Boot 的充
  电代码: RS16 的 DT 从 DC35V 继承了口上 5V 开关 (vbus_host, GPIO3_A4) 的
  regulator-always-on, 而 U-Boot 开机时会把带 regulator-always-on 或
  regulator-boot-on 的固定调压器打开 (regulator_autoset()); 5V 一开, 口上的充
  电器就到不了 PMIC, 动画丢充电器后关机, PMIC 又被 USB 唤醒。DC35V 有独立
  充电口, 常开没有影响; 原厂给 RS16 的 rk3326-evb-lp3-v12-linux.dtb 是由 USB
  PHY 的 otg-port 按 ID 脚开关这路 5V (vbus-supply = <&vbus_host>, 不常开)。
  RS16 的 dts 照原厂改了之后 (两个内核的树), 同一份 U-Boot 插电开机 #104:
  on=40, sys-sts c0, dc 1, usb-mv 4666, chgst b3, 动画正常, 电源键开机。
  4.4 内核里网卡 (ID 接地) 有电并枚举 (extcon USB_HOST=1, vbus_host 由 PHY 持
  有), 开机时线缆在、ID 悬空则 5V 关 (内核日志 "vbus_host: disabling"); 用户
  观察充电正常。5.10 的 DTB 同样改了, 还没有上机。

12. USB 口的 5V 与充电

  2026-12-13 起, 用 GPIO 切换 USB 口 5V 的机型 (vbus_host、vcc_host) 改由 USB
  PHY 的 OTG 口来切: &u2phy 的 otg-port 打开并带 vbus-supply = <&vbus_host>,
  调压器不再写 regulator-always-on / regulator-boot-on, &usb20_otg 里不再写
  vbus-supply。PHY 按 ID 脚切换: 插 OTG 转接头时开, 插充电线时关, 口上的充
  电器因此到得了 PMIC。RS16 原厂的 rk3326-evb-lp3-v12-linux.dtb 就是这么接
  的。
  之前是从 DC35V 继承来的写法: 调压器常开 (或开机即开), otg-port 关闭。只有
  一个口、充电器也插这个口的机型上, 这样充电器到不了 PMIC, 内核和 U-Boot 里
  都一样: U-Boot 开机时会打开带 regulator-always-on 或 regulator-boot-on 的
  固定调压器 (regulator_autoset()), 充电动画跑几秒后丢充电器关机, PMIC 又被
  USB 唤醒。RS16 就是这样循环不断的。
  两个内核的树里各改了 17 份 dts, 连同 include 它们的机型一共这些: dc35v、
  dc40v、rs16、dr28s、h7、go2、hg36、k36、k36s、r36s-type1-panel1、r36pro、
  r36t、r36tmax、mymini、mini40、xgb36、r36max-type1、r36max-type2、
  r36max-type3、t16max、r36s-type2-panel1、r36s-type2-panel1-with-amp、
  r36s-type2-panel2、r36ultra、r36ultrax、r50h、rp1、rx6h、u8-panel1、
  u8-panel2、xf28、xf35h、rf35h、xf40h、xu10。其中 xu10 和
  r36s-type2-panel1-rk809 在自己的 dts 里给控制器写死了 dr_mode = "host",
  PHY 一开始就把 5V 打开, 行为和以前一样。vbus_wifi 是 WiFi 供电的机型
  (r36max2、rf45h、rf55h) 没有动。
  上机: RS16 + 4.4 内核 (见第 11 节)。其它机型还没有上过机。这依赖 USB 口在
  插 OTG 转接头时把 ID 脚接地; 如果哪个机型的口做不到, 它的 USB 设备就没
  有电: 在那个机型自己的 dts 里把 regulator-always-on 加回去、把 otg-port 关
  掉即可。
