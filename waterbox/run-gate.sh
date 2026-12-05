#!/bin/sh
# The core's test script. Each test says what it compared and ends "ok",
# "FAILED" or "SKIP" with the reason; the script ends with the counts and
# fails when any test failed.
#
#   waterbox/run-gate.sh [--teeth]
#
# Content: ODIN_ROMS names a folder that holds the shared sets the Hikaru
# needs (hikaru.zip and mie.zip, MAME's), and the games' sets. Nothing of
# it is in this repository; without it the tests that need it SKIP.
# ODIN_GAMES lists the sets to run (default: bootrom, the Hikaru's own
# program, which needs only hikaru.zip and mie.zip).
#
# --teeth breaks each comparison on purpose (another input, another clock,
# the state of another frame) and expects it to FAIL: run it after
# changing a test, as docs/PLAN.md says.
set -u
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"
reference="$root/build/meson-native/run-reference"
native="$root/build/meson-native/run-native"
runwbx="$root/build/meson-native/run-wbx"
wbx="$root/build/meson-guest/core.wbx"
work="${ODIN_WORK:-$root/build/gate}"
teeth=0
[ "${1:-}" = "--teeth" ] && teeth=1

ok=0 failed=0 skipped=0
pass() { echo "ok      $1"; ok=$((ok + 1)); }
fail() { echo "FAILED  $1"; failed=$((failed + 1)); }
skip() { echo "SKIP    $1"; skipped=$((skipped + 1)); }
# a test whose comparison is expected to differ under --teeth
judge() { # judge <name> <0 when the two agreed>
	if [ "$teeth" -eq 1 ]; then
		if [ "$2" -eq 0 ]; then fail "$1 (with teeth: the two agreed, the test cannot see the break)"; else pass "$1 (with teeth: told apart)"; fi
	else
		if [ "$2" -eq 0 ]; then pass "$1"; else fail "$1"; fi
	fi
}

mkdir -p "$work"
for f in "$reference" "$native" "$runwbx" "$wbx"; do
	[ -f "$f" ] || { echo "no $f: see docs/BUILDING.md (build/meson-native and build/meson-guest)" >&2; exit 1; }
done

# the frame lines only, and only the columns given (f2 = frame, t, mem, snd, pic, polls, samples)
frames() { grep '^frame ' "$1" | cut -d' ' -f"$2"; }
# lines from frame a to frame b
range() { awk -v a="$2" -v b="$3" '$1 == "frame" && $2 >= a && $2 <= b' "$1"; }

roms="${ODIN_ROMS:-}"
games="${ODIN_GAMES:-bootrom}"
if [ -z "$roms" ] || [ ! -f "$roms/hikaru.zip" ] || [ ! -f "$roms/mie.zip" ]; then
	skip "every machine test: ODIN_ROMS does not name a folder with hikaru.zip and mie.zip"
	echo "$ok ok, $failed failed, $skipped skipped"
	[ "$failed" -eq 0 ]
	exit
fi

for game in $games; do
	n=1800 k=900
	run() { # run <out> <args...>
		out="$1"; shift
		"$reference" --roms "$roms" --game "$game" --test 400:420 "$@" > "$out" 2> "$out.err"
	}
	seed=7
	alt_seed=7 alt_clock=946684800 alt_k=$k
	if [ "$teeth" -eq 1 ]; then alt_seed=8 alt_clock=1262304000 alt_k=$((k - 1)); fi

	# ---- A. Odin itself (run-reference): the board and its renderer driven
	# directly, with Odin's own states ----
	# The reference run: drawn, the controls of seed 7, a state at frame k
	run "$work/$game-a.txt" --frames $n --render --seed $seed --save "$k:$work/$game-$k.state" ||
		{ fail "$game: the reference run did not finish ($(tail -1 "$work/$game-a.txt.err"))"; continue; }
	[ -s "$work/$game-$k.state" ] || { fail "$game: no state at frame $k"; continue; }
	echo "        $game: $(frames "$work/$game-a.txt" 2 | tail -1 | cut -d' ' -f2) frames, last: $(frames "$work/$game-a.txt" 2- | tail -1)"

	# 1. The same input twice gives the same machine, sound and pictures
	run "$work/$game-b.txt" --frames $n --render --seed $alt_seed
	cmp -s "$work/$game-a.txt" "$work/$game-b.txt"
	judge "repeat: $game, $n frames twice, every frame's clock, memory, sound, picture and polls" $?

	# 2. The renderer does not touch the machine
	run "$work/$game-c.txt" --frames $n --seed $alt_seed
	frames "$work/$game-a.txt" 1-5,7- > "$work/$game-a.m"
	frames "$work/$game-c.txt" 1-5,7- > "$work/$game-c.m"
	cmp -s "$work/$game-a.m" "$work/$game-c.m"
	judge "renderer: $game, drawn against not drawn, every frame's clock, memory, sound and polls" $?

	# 3. The recompilers do what the interpreters do
	ODIN_SH4_TRANSLATE=0 ODIN_ARM7_TRANSLATE=0 run "$work/$game-i.txt" --frames $n --seed $alt_seed
	frames "$work/$game-a.txt" 1-5,7- > "$work/$game-a.m"
	frames "$work/$game-i.txt" 1-5,7- > "$work/$game-i.m"
	cmp -s "$work/$game-a.m" "$work/$game-i.m"
	judge "interpreter: $game, the SH-4 and ARM7 recompilers against their interpreters, every frame's clock, memory, sound and polls" $?

	# 4. A state saved and loaded in another process goes on as the run did
	if [ "$teeth" -eq 1 ]; then
		run "$work/$game-x.txt" --frames $alt_k --render --seed $seed --save "$alt_k:$work/$game-alt.state" >/dev/null
		state="$work/$game-alt.state"
	else
		state="$work/$game-$k.state"
	fi
	run "$work/$game-s.txt" --frames $((n - k)) --render --seed $seed --load "$state"
	range "$work/$game-a.txt" $((k + 1)) $n > "$work/$game-a.r"
	range "$work/$game-s.txt" $((k + 1)) $n > "$work/$game-s.r"
	[ -s "$work/$game-s.r" ] && cmp -s "$work/$game-a.r" "$work/$game-s.r"
	judge "state, another process: $game, loaded at frame $k and run to $n, against the run that saved it, every frame including the picture" $?

	# 5. A state saved and loaded before every frame
	m=$((k + 300))
	run "$work/$game-rr.txt" --frames 300 --render --seed $seed --load "$state" --rerecord
	range "$work/$game-a.txt" $((k + 1)) $m > "$work/$game-a.rr"
	range "$work/$game-rr.txt" $((k + 1)) $m > "$work/$game-rr.r"
	[ -s "$work/$game-rr.r" ] && cmp -s "$work/$game-a.rr" "$work/$game-rr.r"
	judge "state, every frame: $game, frames $((k + 1)) to $m saved and loaded before each, against the straight run" $?

	# 6. Taking a state leaves the machine as it was; the RTC's date is pinned
	run "$work/$game-h1.txt" --frames 900 --seed $seed --state-hash 500 --state-hash 700 --state-hash 900
	run "$work/$game-h2.txt" --frames 900 --seed $seed --clock-start $alt_clock --state-hash 500 --state-hash 700 --state-hash 900
	cmp -s "$work/$game-h1.txt" "$work/$game-h2.txt"
	judge "states: $game, the whole state at frames 500, 700 and 900 twice, the RTC started at 2000-01-01 both times" $?
	frames "$work/$game-h1.txt" 1- > "$work/$game-h1.m"
	[ "$teeth" -eq 1 ] && run "$work/$game-h3.txt" --frames 900 --seed $alt_seed && frames "$work/$game-h3.txt" 1- > "$work/$game-h1.m"
	frames "$work/$game-a.txt" 1- | head -900 | cut -d' ' -f1-5,7- > "$work/$game-a60.m"
	cut -d' ' -f1-5,7- "$work/$game-h1.m" > "$work/$game-h1c.m"
	cmp -s "$work/$game-a60.m" "$work/$game-h1c.m"
	judge "observed: $game, 900 frames with three states taken against none taken (and the renderer off)" $?

	# ---- B. The core: the adapter natively (run-native) against core.wbx
	# in miniBox's sandbox (run-wbx), and miniBox's states ----
	wd="$work/$game-wd"
	rm -rf "$wd"; mkdir -p "$wd"
	for z in hikaru.zip mie.zip; do ln -s "$roms/$z" "$wd/$z"; done
	if [ "$game" = bootrom ]; then
		echo '{"romset": ["hikaru.zip"]}' > "$wd/slots"
	else
		ln -s "$roms/$game.zip" "$wd/$game.zip"
		echo "{\"romset\": [\"$game.zip\"]}" > "$wd/slots"
	fi
	echo '{"renderer": "none"}' > "$wd/settings"
	nb=1200 kb=600
	alt_seedb=7
	[ "$teeth" -eq 1 ] && alt_seedb=8
	"$native" "$wd" --frames $nb --seed 7 --test 400:420 > "$work/$game-n.txt" 2> "$work/$game-n.err" ||
		fail "$game: run-native did not finish ($(tail -1 "$work/$game-n.err"))"
	"$runwbx" "$wbx" "$wd" --frames $nb --seed $alt_seedb --test 400:420 --save "$kb:$work/$game-wbx-$kb.state" \
		> "$work/$game-w.txt" 2> "$work/$game-w.err" || fail "$game: run-wbx did not finish ($(tail -1 "$work/$game-w.err"))"
	frames "$work/$game-n.txt" 1- > "$work/$game-n.m"
	frames "$work/$game-w.txt" 1- > "$work/$game-w.m"
	[ -s "$work/$game-n.m" ] && cmp -s "$work/$game-n.m" "$work/$game-w.m"
	judge "sandbox: $game, $nb frames natively and in miniBox's sandbox, every frame's clock, memory, sound and polls" $?
	echo "        $game (core): $(tail -1 "$work/$game-w.m")"

	"$runwbx" "$wbx" "$wd" --frames 900 --seed $alt_seedb --test 400:420 --rerecord > "$work/$game-wr.txt" 2> "$work/$game-wr.err"
	frames "$work/$game-wr.txt" 1- > "$work/$game-wr.m"
	head -900 "$work/$game-n.m" > "$work/$game-n300.m"
	[ -s "$work/$game-wr.m" ] && cmp -s "$work/$game-n300.m" "$work/$game-wr.m"
	judge "sandbox state, every frame: $game, 900 frames with the whole machine saved and loaded before each, against the native run" $?

	state="$work/$game-wbx-$kb.state"
	if [ "$teeth" -eq 1 ]; then
		"$runwbx" "$wbx" "$wd" --frames $((kb - 1)) --seed 7 --test 400:420 --save "$((kb - 1)):$work/$game-wbx-alt.state" >/dev/null 2>&1
		state="$work/$game-wbx-alt.state"
	fi
	"$runwbx" "$wbx" "$wd" --frames $((nb - kb)) --seed 7 --test 400:420 --load "$state" --first $kb > "$work/$game-ws.txt" 2> "$work/$game-ws.err"
	range "$work/$game-n.txt" $((kb + 1)) $nb > "$work/$game-n.r"
	range "$work/$game-ws.txt" $((kb + 1)) $nb > "$work/$game-ws.r"
	[ -s "$work/$game-ws.r" ] && cmp -s "$work/$game-n.r" "$work/$game-ws.r"
	judge "sandbox state, another process: $game, the machine saved at frame $kb, loaded in a new process and run to $nb, against the native run" $?

	echo '{"renderer": "none", "cpu": "interpreter"}' > "$wd/settings"
	"$runwbx" "$wbx" "$wd" --frames 600 --seed $alt_seedb --test 400:420 > "$work/$game-wi.txt" 2> "$work/$game-wi.err"
	frames "$work/$game-wi.txt" 1- > "$work/$game-wi.m"
	head -600 "$work/$game-n.m" > "$work/$game-n600.m"
	[ -s "$work/$game-wi.m" ] && cmp -s "$work/$game-n600.m" "$work/$game-wi.m"
	judge "sandbox interpreter: $game, 600 frames, the interpreters in the sandbox against the recompilers natively" $?
	echo '{"renderer": "none"}' > "$wd/settings"
done

echo "$ok ok, $failed failed, $skipped skipped"
[ "$failed" -eq 0 ]
