#!/bin/bash
# Build tools/xpeng-ramoops-6.6 out of tree against the 6.6 kernel in O=$W/out/xpeng-6.6.
# G1 prep (PLAN §3, B4 D1(b)): NOT used at M2; vmlinux keeps the fs/pstore patch until G1.
# Usage: [flock $W/out/xpeng-6.6.lock] build.sh
#   Takes $W/out/xpeng-6.6.lock itself unless an ancestor process (e.g. the flock wrapper) already holds it.
#   ALLOW_NOSYMVERS=1: compile-check before the full kernel build exists ($O/Module.symvers missing):
#   modpost only warns about the unresolved vmlinux symbols; the .ko is NOT for the phone.
# Output: $W/out/ext-modules-6.6/xpeng_ramoops.ko (build dir $W/out/ext-modules-6.6/build/xpeng-ramoops;
# M= writes its objects next to the sources, so the sources are copied there, never built in tools/).
set -e
W=/media/davixpeng/500/claude
LOCK=$W/out/xpeng-6.6.lock
O=$W/out/xpeng-6.6
SRC=$(cd "$(dirname "$0")" && pwd)
OUT=$W/out/ext-modules-6.6
B=$OUT/build/xpeng-ramoops

held_by_ancestor() {
	local ino pid p
	[ -e "$LOCK" ] || return 1
	ino=$(stat -c %i "$LOCK")
	for pid in $(awk -v i=":$ino" '$2=="FLOCK" && substr($6,length($6)-length(i)+1)==i {print $5}' /proc/locks); do
		p=$$
		while [ -n "$p" ] && [ "$p" -gt 1 ]; do
			[ "$p" = "$pid" ] && return 0
			p=$(awk '/^PPid:/{print $2}' /proc/$p/status 2>/dev/null)
		done
	done
	return 1
}
if ! held_by_ancestor; then
	exec flock "$LOCK" "$0" "$@"
fi

[ -f "$O/.config" ] || { echo "no $O/.config: run build-xpeng66.sh config first" >&2; exit 1; }
EXTRA=
if [ ! -f "$O/Module.symvers" ]; then
	if [ "$ALLOW_NOSYMVERS" = 1 ]; then
		echo "WARNING: no $O/Module.symvers: compile check only (KBUILD_MODPOST_WARN=1)" >&2
		EXTRA=KBUILD_MODPOST_WARN=1
		# M= needs the prepared tree (scripts/mod/modpost, generated headers)
		$W/build-xpeng66.sh modules_prepare
	else
		echo "no $O/Module.symvers: build the kernel + modules first (or ALLOW_NOSYMVERS=1)" >&2
		exit 1
	fi
fi
mkdir -p "$B"
cp -f "$SRC"/*.c "$SRC"/*.h "$SRC/Makefile" "$B/"
$W/build-xpeng66.sh M="$B" $EXTRA modules
KO=$OUT/xpeng_ramoops.ko
# a compile-check .ko has no symbol CRCs: never ship it
[ -n "$EXTRA" ] && KO=$OUT/xpeng_ramoops.nosymvers.ko
cp -f "$B/xpeng_ramoops.ko" "$KO"
echo "built $KO"
modinfo "$KO" | grep -E '^(vermagic|depends|name|parm):' || true
