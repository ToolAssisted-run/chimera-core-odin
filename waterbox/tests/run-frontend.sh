#!/bin/bash
# The frontend's test script: the Odin package in Chimera's window, run
# headless (no display needed), a project of the BOOTROM alone with a movie
# that holds TEST and walks the SYSTEM MENU, and the board's Master RAM at
# the end compared with run-native's on the same controls. Then a setting
# that makes the machine (the CPU), and the package's keybinds as the
# machine's. And Chimera's turbo states check on the GPU bridge.
#
# Content: ODIN_ROMS, a folder with hikaru.zip and mie.zip (run-gate.sh says
# more); without it every test says SKIP.
#
# Usage: waterbox/tests/run-frontend.sh [--chimera-root <path>] [--frames N] [--sticks-only]
set -u
here="$(cd "$(dirname "$0")" && pwd)"
wb="$(cd "$here/.." && pwd)"
root="$(cd "$wb/.." && pwd)"
frames=900
chimera_root=""
sticks_only=0
while [ $# -gt 0 ]; do
	case "$1" in
		--chimera-root) chimera_root="$2"; shift ;;
		--frames) frames="$2"; shift ;;
		--sticks-only) sticks_only=1 ;;
		*) echo "unknown option: $1" >&2; exit 2 ;;
	esac
	shift
done
if [ -z "$chimera_root" ]; then
	for candidate in "$root/../chimera" "$HOME/chimera"; do
		[ -d "$candidate" ] && { chimera_root="$candidate"; break; }
	done
fi
[ -n "$chimera_root" ] && [ -d "$chimera_root" ] || { echo "Chimera checkout not found; pass --chimera-root <path>" >&2; exit 1; }
chimera_root="$(cd "$chimera_root" && pwd)"
chimera_exe="$chimera_root/build/meson-linux/source/ui/chimera"
crun="$chimera_root/build/meson-linux/chimera-run"
package="$chimera_root/build/Cores/odin.chimeraCore"
rn="$root/build/meson-native/run-native"
for f in "$chimera_exe" "$crun" "$package" "$rn"; do
	[ -f "$f" ] || { echo "missing: $f (docs/BUILDING.md)" >&2; exit 1; }
done

work="$root/build/frontend"
rm -rf "$work"; mkdir -p "$work"
ok=0 failed=0 skipped=0
report() { printf "%-22s %-5s %s\n" "$1" "$2" "$3"; case "$2" in PASS) ok=$((ok+1)) ;; SKIP) skipped=$((skipped+1)) ;; *) failed=$((failed+1)) ;; esac; }

roms="${ODIN_ROMS:-}"
if [ -z "$roms" ] || [ ! -f "$roms/hikaru.zip" ] || [ ! -f "$roms/mie.zip" ]; then
	report "frontend" SKIP "ODIN_ROMS does not name a folder with hikaru.zip and mie.zip"
	report "settings:cpu" SKIP "same content"
	report "keybinds" SKIP "same content"
	report "savedata" SKIP "same content"
	report "turbo-states" SKIP "same content"
	echo; echo "$ok ok, $failed failed, $skipped skipped"; exit 0
fi

export ALSOFT_DRIVERS=null CHIMERA_CORES_DIR="$chimera_root/build/Cores" CHIMERA_QT_CACHE="$work/qt-cache" \
	CHIMERA_QT_RECOVERY="$work/qt-recovery" CHIMERA_QT_HASHES="$work/qt-file-hashes.txt" \
	CHIMERA_QT_CHIMERA_SETTINGS="$work/no-chimera-config.ini" QT_QPA_PLATFORM=offscreen

# The movie: TEST of the I/O board held at frames 400 to 420 (the BOOTROM
# then opens its SYSTEM MENU), SERVICE of player 1 at 600 to 605 and 700 to
# 705 (the cursor moves twice). A line is the console's group (the eight
# axes, then Test, Board Test, Board Service, Coin 1, Coin 2, Card) and each
# player's twelve buttons.
python3 - "$frames" > "$work/menu.txt" <<'PY'
import sys
for n in range(1, int(sys.argv[1]) + 1):
    t = "T" if 400 <= n <= 420 else "."
    s = "s" if 600 <= n < 606 or 700 <= n < 706 else "."
    print("|%s%s.....|.%s..........|............|" % ("    0," * 8, t, s))
PY

fw=(--firmware "hikaru.zip=$roms/hikaru.zip" --firmware "mie.zip=$roms/mie.zip")
# The BOOTROM alone is Odin's set "bootrom": the game slot takes a copy of
# hikaru.zip under that name (the firmware is mounted as hikaru.zip itself)
cp -L "$roms/hikaru.zip" "$work/bootrom.zip"

project() { # tag, settings json
	"$crun" --new-project "$work/$1.chimeraProject" "$package" "$work/bootrom.zip" "$work/menu.txt" \
		--settings "$2" "${fw[@]}" > "$work/$1.make.log" 2>&1
}
frontend() { # tag
	printf 'frames=%s\nout=%s\nmeta=%s\n' "$frames" "$work/$1.ram.bin" "$work/$1.meta.txt" > "$work/$1.job"
	python3 "$here/settings-config.py" "$work/$1.settings.json" '{}' \
		"{\"hikaru.zip\": \"$roms/hikaru.zip\", \"mie.zip\": \"$roms/mie.zip\"}"
	( cd "$chimera_root" && MINIHAWK_JOB="$work/$1.job" timeout 900 "$chimera_exe" --headless \
		"--config=$work/$1.settings.json" "--core=$package" "--lua=$here/frontend-ram.lua" \
		"--project=$work/$1.chimeraProject" ) > "$work/$1.log" 2>&1
	[ -f "$work/$1.meta.txt" ] && grep -q "^status=OK" "$work/$1.meta.txt"
}
native() { # tag, settings json
	local wd="$work/native.$1"
	mkdir -p "$wd"
	ln -s "$roms/hikaru.zip" "$roms/mie.zip" "$wd/"
	cp "$work/bootrom.zip" "$wd/"
	echo '{"romset": ["bootrom.zip"]}' > "$wd/slots"
	echo "$2" > "$wd/settings"
	"$rn" "$wd" --frames "$frames" --test 400:420 --press 600:6:6 --press 700:6:6 \
		--dump-domain "Master RAM" "$work/native.$1.ram.bin" > "$work/native.$1.txt" 2>&1
}

# Each game's analog controls through Chimera (issue 749): a movie that coins
# the game up and, from frame 2300 to the end at 3000, holds the first pad's
# left stick right and up and its right stick left and down, and the second
# pad's left stick right and up, each on the axis the package's default
# bindings put it on (stick-movie.py). Then what the game read of each
# analog channel (check-channels.py) against its cabinet's controls in
# Odin's list (docs/PLAN.md, "The analog controls"):
#   swracer   the left lever (channel 1) is the left stick's up and down,
#             pushed forward: 00; the right lever (2) the right stick's,
#             pulled back: FF. The game's own levers: 0.0 and 1.0.
#   pharrier  the stick's up and down (channel 1, its low end down) is the
#             left stick's up: FF; its left and right (2) the left stick's
#             right: FF; its third channel at rest, 80 (the game keeps
#             only three where the test reads them).
#   braveff   player 1's sight (1, 2) the left stick's: right FF, up 00;
#             player 2's (3, 4) the second pad's: FF, 00.
#   von4      no analog control: every channel at rest, 80.
# A channel no control takes rests at 80.
# --sticks-only runs this alone; STICK_PACKAGE tries another package (the
# one before the fix, to see the test fail).
sticks() {
	local pkg="${STICK_PACKAGE:-$package}" game want levers out
	for game in ${ODIN_GAMES:-}; do
		case "$game" in
			swracer) want="00ff808080808080" levers="0.0 1.0" ;;
			pharrier) want="ffff80----------" levers="" ;;
			braveff) want="ff00ff0080808080" levers="" ;;
			von4) want="8080808080808080" levers="" ;;
			*) continue ;;
		esac
		if [ ! -f "$roms/$game.zip" ]; then report "sticks:$game" SKIP "no $game.zip in ODIN_ROMS"; continue; fi
		ln -sf "$roms/$game.zip" "$work/$game.zip"
		python3 "$here/stick-movie.py" "$pkg" 3000 2300 "X1 LeftThumbX Axis=1" "X1 LeftThumbY Axis=-1" \
			"X1 RightThumbX Axis=-1" "X1 RightThumbY Axis=1" "X2 LeftThumbX Axis=1" "X2 LeftThumbY Axis=-1" \
			> "$work/sticks.$game.txt" 2> "$work/sticks.$game.err" ||
			{ report "sticks:$game" FAIL "$(cat "$work/sticks.$game.err")"; continue; }
		rm -f "$work/sticks.$game.ram.bin"
		"$crun" --new-project "$work/sticks.$game.chimeraProject" "$pkg" "$work/$game.zip" "$work/sticks.$game.txt" \
			"${fw[@]}" > "$work/sticks.$game.make.log" 2>&1 &&
		"$crun" --project "$work/sticks.$game.chimeraProject" "$pkg" --files "$work" "${fw[@]}" --gpu \
			--dump "Master RAM=$work/sticks.$game.ram.bin" > "$work/sticks.$game.log" 2>&1
		if [ ! -s "$work/sticks.$game.ram.bin" ]; then
			report "sticks:$game" FAIL "chimera-run gave no Master RAM (build/frontend/sticks.$game.log)"
		elif out="$(python3 "$here/check-channels.py" "$work/sticks.$game.ram.bin" "$want" $levers 2>&1)"; then
			report "sticks:$game" PASS "3000 frames, the sticks held from 2300 through Chimera: $out"
		else
			report "sticks:$game" FAIL "$out"
		fi
	done
}

if [ "$sticks_only" -eq 1 ]; then
	sticks
	echo; echo "$ok ok, $failed failed, $skipped skipped"
	[ "$failed" -eq 0 ]
	exit
fi

if ! native base '{"renderer": "none"}'; then
	report "frontend" FAIL "run-native failed (build/frontend/native.base.txt)"
elif ! project base '{}'; then
	report "frontend" FAIL "no project made (build/frontend/base.make.log)"
elif ! frontend base; then
	report "frontend" FAIL "the window's run did not report OK (build/frontend/base.log)"
elif cmp -s "$work/native.base.ram.bin" "$work/base.ram.bin"; then
	report "frontend" PASS "$frames frames through Chimera's window: Master RAM identical to run-native's"
else
	report "frontend" FAIL "Master RAM differs from run-native's"
fi

if ! native cpu '{"renderer": "none", "cpu": "interpreter"}'; then
	report "settings:cpu" FAIL "run-native failed"
elif ! project cpu '{"cpu": "interpreter"}' || ! frontend cpu; then
	report "settings:cpu" FAIL "the window's run did not report OK (build/frontend/cpu.log)"
elif ! cmp -s "$work/native.cpu.ram.bin" "$work/cpu.ram.bin"; then
	report "settings:cpu" FAIL "with the interpreters, Master RAM differs from run-native's"
elif ! grep -q "interpreters" "$work/cpu.log"; then
	report "settings:cpu" FAIL "the core did not say it ran the interpreters (build/frontend/cpu.log)"
else
	report "settings:cpu" PASS "cpu=interpreter reaches the core, and its machine is run-native's"
fi

# The save data as Chimera exports it (chimera-run --export-savedata) against
# run-native's after the same frames
mkdir -p "$work/sd-native" "$work/sd-chimera"
"$rn" "$work/native.base" --frames "$frames" --test 400:420 --press 600:6:6 --press 700:6:6 \
	--savedata-out "$work/sd-native" > /dev/null 2>&1
"$crun" --project "$work/base.chimeraProject" "$package" --files "$work" "${fw[@]}" \
	--export-savedata "$work/sd-chimera" > "$work/sd.log" 2>&1
if [ -z "$(ls "$work/sd-native")" ]; then
	report "savedata" FAIL "run-native exported nothing"
elif diff -r "$work/sd-native" "$work/sd-chimera" > /dev/null; then
	report "savedata" PASS "chimera-run's export is run-native's: $(cd "$work/sd-chimera" && ls | tr '\n' ' ')"
else
	report "savedata" FAIL "chimera-run's export differs from run-native's (build/frontend/sd.log)"
fi

# A Turbo seek runs frames without reading the picture out and stores states
# on the way: each must be the same bytes as a state stored after the same
# frames read out (Chimera's turbo states check, chimera-run
# --check-turbo-states), on the GPU bridge (Mesa's llvmpipe where there is no
# card). The BOOTROM's movie opens the SYSTEM MENU at 420 and moves its
# cursor at 600 and 700.
turbo="$((frames * 5 / 9)),$((frames * 7 / 9)),$frames"
"$crun" --project "$work/base.chimeraProject" "$package" --files "$work" "${fw[@]}" --gpu \
	--check-turbo-states "$turbo" > "$work/turbo.log" 2>&1
turbo_rc=$?
if [ "$turbo_rc" -eq 0 ] && [ "$(grep -c '^turbo-states frame [0-9]*: the same' "$work/turbo.log")" -eq 3 ]; then
	report "turbo-states" PASS "states at frames $turbo of the SYSTEM MENU are the same bytes drawn or not (--gpu)"
else
	report "turbo-states" FAIL "$(grep -m1 '^turbo-states frame' "$work/turbo.log") $(grep -m1 '^turbo-states   ' "$work/turbo.log" | cut -c16-100) (build/frontend/turbo.log)"
fi

# Each game of ODIN_GAMES (bootrom aside) in the window: three coins and START
# in its attract mode, then PUSH1 and START now and then, for gframes frames;
# Master RAM against run-native's on the same controls
gframes=${ODIN_GAME_FRAMES:-3600}
python3 - "$gframes" > "$work/game.txt" <<'PY'
import sys
for n in range(1, int(sys.argv[1]) + 1):
    coin = "C" if n in (2000, 2040, 2080) else "."
    start = "S" if 2140 <= n < 2148 or (n >= 2400 and (n - 2400) % 120 >= 60 and (n - 2400) % 120 < 66) else "."
    push = "1" if n >= 2400 and (n - 2400) % 120 < 6 else "."
    print("|%s...%s..|%s.....%s.....|............|" % ("    0," * 8, coin, start, push))
PY
gpress="--press 2000:1:3 --press 2040:1:3 --press 2080:1:3 --press 2140:8:5"
for f in $(seq 2400 120 "$gframes"); do gpress="$gpress --press $f:6:11 --press $((f + 60)):6:5"; done
for game in ${ODIN_GAMES:-}; do
	[ "$game" = bootrom ] && continue
	if [ ! -f "$roms/$game.zip" ]; then report "game:$game" SKIP "no $game.zip in ODIN_ROMS"; continue; fi
	wd="$work/native.$game"; mkdir -p "$wd"
	ln -s "$roms/hikaru.zip" "$roms/mie.zip" "$roms/$game.zip" "$wd/"
	echo "{\"romset\": [\"$game.zip\"]}" > "$wd/slots"
	echo '{"renderer": "none"}' > "$wd/settings"
	"$rn" "$wd" --frames "$gframes" $gpress --dump-domain "Master RAM" "$work/native.$game.ram.bin" > "$work/native.$game.txt" 2>&1 ||
		{ report "game:$game" FAIL "run-native failed (build/frontend/native.$game.txt)"; continue; }
	# the project finds its game beside it, as the BOOTROM's does
	ln -sf "$roms/$game.zip" "$work/$game.zip"
	"$crun" --new-project "$work/$game.chimeraProject" "$package" "$work/$game.zip" "$work/game.txt" \
		"${fw[@]}" > "$work/$game.make.log" 2>&1 || { report "game:$game" FAIL "no project made"; continue; }
	printf 'frames=%s\nout=%s\nmeta=%s\n' "$gframes" "$work/$game.ram.bin" "$work/$game.meta.txt" > "$work/$game.job"
	python3 "$here/settings-config.py" "$work/$game.settings.json" '{}' \
		"{\"hikaru.zip\": \"$roms/hikaru.zip\", \"mie.zip\": \"$roms/mie.zip\"}"
	( cd "$chimera_root" && MINIHAWK_JOB="$work/$game.job" timeout 1800 "$chimera_exe" --headless \
		"--config=$work/$game.settings.json" "--core=$package" "--lua=$here/frontend-ram.lua" \
		"--project=$work/$game.chimeraProject" ) > "$work/$game.log" 2>&1
	if ! grep -q "^status=OK" "$work/$game.meta.txt" 2>/dev/null; then
		report "game:$game" FAIL "the window's run did not report OK (build/frontend/$game.log)"
	elif cmp -s "$work/native.$game.ram.bin" "$work/$game.ram.bin"; then
		report "game:$game" PASS "$gframes frames, coined up and played, through Chimera's window: Master RAM identical to run-native's"
	else
		report "game:$game" FAIL "Master RAM differs from run-native's"
	fi
done

sticks

# Virtual-On's card through Chimera (chimera-run, the engine the window
# uses): a project with a new pilot's card (cardName) and a movie that puts
# the card in at frame 2250 and takes it back at 15100, after the game over
# pushed it out; Chimera's export of card.bin against run-native's
case " ${ODIN_GAMES:-} " in *" von4 "*)
	if [ -f "$roms/von4.zip" ]; then
		python3 - > "$work/card.txt" <<'PY'
for n in range(1, 15201):
    coin = "C" if n in (2000, 2040, 2080) else "."
    card = "K" if n in (2250, 15100) else "."
    start = "S" if 2140 <= n < 2148 else "."
    push = "1" if 2400 <= n < 2406 else "."
    print("|%s...%s.%s|%s.....%s.....|............|" % ("    0," * 8, coin, card, start, push))
PY
		wd="$work/native.card"; mkdir -p "$wd" "$work/card-native" "$work/card-chimera"
		ln -sf "$roms/hikaru.zip" "$roms/mie.zip" "$roms/von4.zip" "$wd/"
		echo '{"romset": ["von4.zip"]}' > "$wd/slots"
		echo '{"renderer": "none", "cardName": "ODIN"}' > "$wd/settings"
		"$rn" "$wd" --frames 15200 --press 2000:1:3 --press 2040:1:3 --press 2080:1:3 --press 2140:8:5 \
			--press 2250:1:29 --press 2400:6:11 --press 15100:1:29 --savedata-out "$work/card-native" > /dev/null 2>&1
		ln -sf "$roms/von4.zip" "$work/von4.zip"
		"$crun" --new-project "$work/card.chimeraProject" "$package" "$work/von4.zip" "$work/card.txt" \
			--settings '{"cardName": "ODIN"}' "${fw[@]}" > "$work/card.make.log" 2>&1
		"$crun" --project "$work/card.chimeraProject" "$package" --files "$work" "${fw[@]}" \
			--export-savedata "$work/card-chimera" > "$work/card.log" 2>&1
		if [ ! -s "$work/card-native/card.bin" ]; then
			report "card" FAIL "run-native kept no card"
		elif ! grep -q "Card: the card at the slot taken back" "$work/card.log"; then
			report "card" FAIL "the card was not taken back through Chimera (build/frontend/card.log)"
		elif cmp -s "$work/card-native/card.bin" "$work/card-chimera/card.bin"; then
			report "card" PASS "15200 frames: the card put in, written, pushed out and taken back; Chimera's card.bin is run-native's"
		else
			report "card" FAIL "Chimera's card.bin differs from run-native's"
		fi
	else
		report "card" SKIP "no von4.zip in ODIN_ROMS"
	fi ;;
esac

printf 'out=%s\nmeta=%s\n' "$work/keys.controls.json" "$work/keys.meta.txt" > "$work/keys.job"
( cd "$chimera_root" && MINIHAWK_JOB="$work/keys.job" timeout 900 "$chimera_exe" --headless \
	"--config=$work/base.settings.json" "--project=$work/base.chimeraProject" "--lua=$here/dump-controls.lua" ) > "$work/keys.log" 2>&1
if [ -f "$work/keys.meta.txt" ] && grep -q "^status=OK" "$work/keys.meta.txt" &&
	out="$(python3 "$here/check-keybinds.py" "$work/keys.controls.json" "$wb/default_keybinds.json" "Hikaru Cabinet" 2>&1)"; then
	report "keybinds" PASS "$out"
else
	report "keybinds" FAIL "${out:-the run did not report OK (build/frontend/keys.log)}"
fi

echo; echo "$ok ok, $failed failed, $skipped skipped"
[ "$failed" -eq 0 ]
