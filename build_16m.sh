#!/usr/bin/env bash
# One-step build of the RK3562 combined 16 MiB image.
#
# Picks a DDR loader from third_party/rkbin/loader, finds a cross compiler and
# leaves the real work to build_uboot_rk3562.sh, which writes
# rk3562-uboot-16m.bin and the other images plus manifest.txt into OUT_DIR.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LOADER_DIR="${ROOT_DIR}/third_party/rkbin/loader"
MANIFEST="${LOADER_DIR}/loaders.txt"

log() {
	printf '[rk3562] %s\n' "$*"
}

die() {
	printf '[rk3562] ERROR: %s\n' "$*" >&2
	exit 1
}

usage() {
	cat <<EOF
Usage: $(basename "$0") [LOADER | list]

Builds rk3562-uboot-16m.bin with build_uboot_rk3562.sh.

  LOADER   a loader file name from third_party/rkbin/loader, or its number
  list     print the loaders and exit
  (none)   print the loaders and ask; Enter takes the default one

Environment:
  OUT_DIR        where the images go (default: build-16m/<loader>)
  DDR_BIN        build with a loader of your own instead of one from the list
  TOOLCHAIN, CROSS_COMPILE   cross compiler; found automatically if unset
  BL31_BIN, BL32_BIN, DEFCONFIG, JOBS, KEEP_WORK   passed on unchanged
EOF
}

loader_names() {
	awk -F'\t' '!/^[[:space:]]*#/ && NF { print $1 }' "${MANIFEST}"
}

loader_desc() {
	awk -F'\t' -v f="$1" '$1 == f { print $2 }' "${MANIFEST}"
}

show_loaders() {
	local i=0 name

	while IFS= read -r name; do
		i=$((i + 1))
		printf '  %2d) %-48s %s\n' "${i}" "${name}" "$(loader_desc "${name}")"
	done < <(loader_names)
	printf '  Default: 1)\n'
}

# Turn the user's answer (a number or a file name) into a loader file name.
resolve_loader() {
	local want="$1" all name

	all="$(loader_names)"
	if [[ "${want}" =~ ^[0-9]+$ ]]; then
		name="$(sed -n "${want}p" <<<"${all}")"
		[ -n "${name}" ] || die "There is no loader number ${want}."
	else
		grep -qx "${want}" <<<"${all}" || die "'${want}' is not in ${MANIFEST##*/}."
		name="${want}"
	fi
	printf '%s\n' "${name}"
}

# Find an aarch64 compiler: the documented Linaro GCC 6.3.1 first, then the
# ROCKNIX toolchain the packaging script expects, then whatever is in PATH.
find_cross_compile() {
	local toolchain prefix

	for toolchain in "${TOOLCHAIN:-}" \
			/opt/toolchains/gcc-linaro-6.3.1-2017.05-x86_64_aarch64-linux-gnu \
			/home/ubuntu/distribution/build.ROCKNIX-RK3326.aarch64/toolchain; do
		[ -n "${toolchain}" ] || continue
		for prefix in aarch64-linux-gnu- aarch64-rocknix-linux-gnu-; do
			if [ -x "${toolchain}/bin/${prefix}gcc" ]; then
				printf '%s/bin/%s\n' "${toolchain}" "${prefix}"
				return 0
			fi
		done
	done
	if command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
		log "Linaro GCC 6.3.1 not found, using aarch64-linux-gnu-gcc from PATH"
		printf 'aarch64-linux-gnu-\n'
		return 0
	fi
	return 1
}

main() {
	local choice="" loader cross

	case "${1:-}" in
	-h|--help)
		usage
		return
		;;
	list)
		show_loaders
		return
		;;
	"")
		;;
	-*)
		die "Unknown option: $1"
		;;
	*)
		choice="$1"
		;;
	esac

	(cd "${LOADER_DIR}" && sha256sum --check --quiet SHA256SUMS) ||
		die "A loader in ${LOADER_DIR#"${ROOT_DIR}/"} does not match its SHA256SUMS entry."

	if [ -n "${DDR_BIN:-}" ]; then
		[ -f "${DDR_BIN}" ] || die "DDR_BIN: no such file: ${DDR_BIN}"
		loader="$(basename "${DDR_BIN}")"
	elif [ -n "${choice}" ]; then
		loader="$(resolve_loader "${choice}")"
	else
		show_loaders
		# Ask on the terminal, so the menu also works with stdin redirected.
		if read -r -p "Loader [1]: " choice </dev/tty 2>/dev/null; then
			loader="$(resolve_loader "${choice:-1}")"
		else
			loader="$(loader_names | head -1)"
			log "No console to ask on, using ${loader}"
		fi
	fi
	if [ -z "${DDR_BIN:-}" ]; then
		DDR_BIN="${LOADER_DIR}/${loader}"
	fi
	[ -f "${DDR_BIN}" ] || die "Loader not found: ${DDR_BIN}"

	if [ -z "${CROSS_COMPILE:-}" ]; then
		cross="$(find_cross_compile)" ||
			die "No aarch64 compiler found; set TOOLCHAIN or CROSS_COMPILE."
		CROSS_COMPILE="${cross}"
	fi

	OUT_DIR="${OUT_DIR:-${ROOT_DIR}/build-16m/${loader%.bin}}"
	# The packaging script unpacks a copy of the whole tree into TMPDIR; keep
	# that on a disk instead of a RAM-backed /tmp.
	if [ -z "${TMPDIR:-}" ] && [ "$(df --output=fstype /tmp | tail -1)" = "tmpfs" ]; then
		TMPDIR="${ROOT_DIR}/build-16m/tmp"
		mkdir -p "${TMPDIR}"
	fi

	log "Loader:        ${loader}"
	log "Cross compiler: ${CROSS_COMPILE}gcc"
	log "Output:        ${OUT_DIR#"${ROOT_DIR}/"}"

	DDR_BIN="${DDR_BIN}" CROSS_COMPILE="${CROSS_COMPILE}" OUT_DIR="${OUT_DIR}" \
		"${ROOT_DIR}/build_uboot_rk3562.sh"

	log "Image:   ${OUT_DIR}/rk3562-uboot-16m.bin"
	log "SHA-256: $(sha256sum "${OUT_DIR}/rk3562-uboot-16m.bin" | awk '{ print $1 }')"
	log "Write it to the boot disk at byte offset 0x8000 (sector 64)."
}

main "$@"
