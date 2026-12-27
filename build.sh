#!/bin/bash
# Builds the three game modules (platform independent QVM bytecode).
# Needs an ioquake3 build for its q3lcc and q3asm tools: set QTOOLS to that folder.
set -e
cd "$(dirname "$0")"
QTOOLS=${QTOOLS:-/home/claude/build/tools/Release}
mkdir -p obj out/vm

qvm() { # name define syscalls sources...
	local name=$1 def=$2 sys=$3; shift 3
	local list=()
	rm -rf obj/$name; mkdir -p obj/$name
	for src in "$@"; do
		local o=obj/$name/$(basename "${src%.c}").asm
		"$QTOOLS/q3lcc" -DQ3_VM -D$def -S -Wf-target=bytecode -Wf-g -o "$o" "$src"
		list+=("$o")
	done
	"$QTOOLS/q3asm" -o out/vm/$name.qvm "${list[@]}" "$sys" >/dev/null
	echo "built $name.qvm"
}

COMMON="src/shared/hl_weapons.c src/q3/bg_lib.c src/q3/q_math.c src/q3/q_shared.c"
PMOVE="src/shared/bg_pmove.c src/shared/bg_slidemove.c src/shared/hl_bg.c"
qvm qagame QAGAME src/q3/g_syscalls.asm src/game/g_main.c src/game/g_client.c src/game/g_combat.c src/game/g_bot.c $PMOVE $COMMON
[ -f src/cgame/cg_main.c ] && qvm cgame CGAME src/q3/cg_syscalls.asm src/cgame/cg_main.c src/cgame/cg_view.c src/cgame/cg_hud.c $PMOVE $COMMON
[ -f src/ui/ui_main.c ] && qvm ui UI src/q3/ui_syscalls.asm src/ui/ui_entry.c src/ui/ui_main.c $COMMON
exit 0
