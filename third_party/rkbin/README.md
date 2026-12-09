# Pinned RK3562 rkbin inputs

This directory records the pinned RK3562 rkbin version and checksums. Firmware
archives are local caches and are not committed; the DDR loaders are.

- `rkbin-7e437acd9d911085d2631eca91c196bc75ae28e0.tar.gz` is the complete
  Rockchip rkbin source archive at commit
  `7e437acd9d911085d2631eca91c196bc75ae28e0`.
- `rk3562_ddr_920MHz_v1.07.bin` is the official binary from that archive. Its
  58,064 bytes are byte-identical to the non-padding portion extracted from
  the device eMMC RKNS image.
- `SHA256SUMS` records the expected checksums.
- `loader/` holds the RK3562 DDR loaders kept in the tree, taken unmodified
  from Rockchip's rkbin commit
  `3e288fe814e059dd06833495f845cab04ac20a5c`. `loader/loaders.txt` lists them
  for the menu of `build_16m.sh` and `loader/SHA256SUMS` covers them.

`build_16m.sh` is the one-step build: it lets you pick a loader from that list,
finds a cross compiler and calls `build_uboot_rk3562.sh`, which produces
`rk3562-uboot-16m.bin`.

`build_uboot_rk3562.sh` reuses the local archive when present. Otherwise it
downloads that exact commit from Rockchip's rkbin repository and verifies its
SHA-256 before use. An offline build needs this archive supplied in advance,
or an explicit `RKBIN` directory / `RKBIN_ARCHIVE` path. BL31 and BL32 come
from the pinned archive unless `BL31_BIN` / `BL32_BIN` say otherwise. DDR
comes from `DDR_BIN`: `build_16m.sh` passes the selected loader and
board-profile builds pass the selected board's verified snapshot. Without
`DDR_BIN` or `IDB_IMAGE`, and without the local `rk3562_ddr_920MHz_v1.07.bin`
cache, the loader named in the archive's `RK3562MINIALL.ini` is used.

The cross compiler is intentionally not stored here. `build_16m.sh` looks for
the Linaro GCC 6.3.1 toolchain under `/opt/toolchains`; override `TOOLCHAIN` or
`CROSS_COMPILE` when it lives somewhere else.
