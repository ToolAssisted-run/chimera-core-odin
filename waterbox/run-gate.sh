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

ok=0 failed=0 skipped=0 known=0
pass() { echo "ok      $1"; ok=$((ok + 1)); }
# A difference of Odin's own, known and written down in docs/PLAN.md: the
# test still runs and says what it found, and does not fail the script.
# Virtual-On's states of Odin's own (which the core does not use) come back
# with Sound RAM 0 different for 17 frames (owner, 2026-12-07).
known_odin_state="${ODIN_KNOWN_ODIN_STATE-von4}"
judge_odin_state() { # judge_odin_state <name> <0 when the two agreed>
	case " $known_odin_state " in
	*" $game "*)
		if [ "$teeth" -eq 0 ] && [ "$2" -ne 0 ]; then
			echo "known   $1 (differs: a known difference of Odin's own states, docs/PLAN.md)"
			known=$((known + 1))
			return
		fi ;;
	esac
	judge "$1" "$2"
}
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

# ODIN_PARTS: which parts to run (A Odin itself, B the core, C save data,
# D Virtual-On's card); all by default
parts="${ODIN_PARTS:-ABCD}"
has_part() { case "$parts" in *"$1"*) return 0;; esac; return 1; }

for game in $games; do
	# The controls: the BOOTROM's menus opened with TEST and walked with the
	# pattern; a game left in its attract mode, given three coins and START,
	# then played with the pattern (without TEST and SERVICE)
	if [ "$game" = bootrom ]; then
		n=1800 k=900 nb=1200 kb=600
		in_ref="--test 400:420"
		in_wire="--test 400:420"
	else
		n=${ODIN_GAME_FRAMES:-3600} k=$((n - 600)) nb=$n kb=$((n - 600))
		in_ref="--press 2000:1:coin1 --press 2040:1:coin1 --press 2080:1:coin1 --press 2140:8:1start --play 2300"
		in_wire="--press 2000:1:3 --press 2040:1:3 --press 2080:1:3 --press 2140:8:5 --play 2300"
	fi
	s1=$((k - 400)) s2=$((k - 200))
	run() { # run <out> <args...>
		out="$1"; shift
		"$reference" --roms "$roms" --game "$game" $in_ref "$@" > "$out" 2> "$out.err"
	}
	seed=7
	alt_seed=7 alt_clock=946684800 alt_k=$k
	if [ "$teeth" -eq 1 ]; then alt_seed=8 alt_clock=1262304000 alt_k=$((k - 1)); fi

	# The work dir the core is run in (B, C, D): what the sandbox mounts
	alt_seedb=7
	[ "$teeth" -eq 1 ] && alt_seedb=8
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
	if has_part A; then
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
	judge_odin_state "state, another process: $game, loaded at frame $k and run to $n, against the run that saved it, every frame including the picture" $?

	# 5. A state saved and loaded before every frame
	m=$((k + 300))
	run "$work/$game-rr.txt" --frames 300 --render --seed $seed --load "$state" --rerecord
	range "$work/$game-a.txt" $((k + 1)) $m > "$work/$game-a.rr"
	range "$work/$game-rr.txt" $((k + 1)) $m > "$work/$game-rr.r"
	[ -s "$work/$game-rr.r" ] && cmp -s "$work/$game-a.rr" "$work/$game-rr.r"
	judge_odin_state "state, every frame: $game, frames $((k + 1)) to $m saved and loaded before each, against the straight run" $?

	# 6. Taking a state leaves the machine as it was; the RTC's date is pinned
	run "$work/$game-h1.txt" --frames $k --seed $seed --state-hash $s1 --state-hash $s2 --state-hash $k
	run "$work/$game-h2.txt" --frames $k --seed $seed --clock-start $alt_clock --state-hash $s1 --state-hash $s2 --state-hash $k
	cmp -s "$work/$game-h1.txt" "$work/$game-h2.txt"
	judge "states: $game, the whole state at frames $s1, $s2 and $k twice, the RTC started at 2000-01-01 both times" $?
	frames "$work/$game-h1.txt" 1- > "$work/$game-h1.m"
	[ "$teeth" -eq 1 ] && run "$work/$game-h3.txt" --frames $k --seed $alt_seed && frames "$work/$game-h3.txt" 1- > "$work/$game-h1.m"
	frames "$work/$game-a.txt" 1- | head -$k | cut -d' ' -f1-5,7- > "$work/$game-a60.m"
	cut -d' ' -f1-5,7- "$work/$game-h1.m" > "$work/$game-h1c.m"
	cmp -s "$work/$game-a60.m" "$work/$game-h1c.m"
	judge "observed: $game, $k frames with three states taken against none taken (and the renderer off)" $?

	fi
	if has_part B; then
	# ---- B. The core: the adapter natively (run-native) against core.wbx
	# in miniBox's sandbox (run-wbx), and miniBox's states ----
	"$native" "$wd" --frames $nb --seed 7 $in_wire > "$work/$game-n.txt" 2> "$work/$game-n.err" ||
		fail "$game: run-native did not finish ($(tail -1 "$work/$game-n.err"))"
	"$runwbx" "$wbx" "$wd" --frames $nb --seed $alt_seedb $in_wire --save "$kb:$work/$game-wbx-$kb.state" \
		> "$work/$game-w.txt" 2> "$work/$game-w.err" || fail "$game: run-wbx did not finish ($(tail -1 "$work/$game-w.err"))"
	frames "$work/$game-n.txt" 1- > "$work/$game-n.m"
	frames "$work/$game-w.txt" 1- > "$work/$game-w.m"
	[ -s "$work/$game-n.m" ] && cmp -s "$work/$game-n.m" "$work/$game-w.m"
	judge "sandbox: $game, $nb frames natively and in miniBox's sandbox, every frame's clock, memory, sound and polls" $?
	echo "        $game (core): $(tail -1 "$work/$game-w.m")"

	"$runwbx" "$wbx" "$wd" --frames $((nb - kb)) --seed $alt_seedb $in_wire --load "$work/$game-wbx-$kb.state" --first $kb \
		--rerecord > "$work/$game-wr.txt" 2> "$work/$game-wr.err"
	range "$work/$game-n.txt" $((kb + 1)) $nb > "$work/$game-n300.m"
	range "$work/$game-wr.txt" $((kb + 1)) $nb > "$work/$game-wr.m"
	[ -s "$work/$game-wr.m" ] && cmp -s "$work/$game-n300.m" "$work/$game-wr.m"
	judge "sandbox state, every frame: $game, frames $((kb + 1)) to $nb from the state of frame $kb, the whole machine saved and loaded before each, against the native run" $?

	state="$work/$game-wbx-$kb.state"
	if [ "$teeth" -eq 1 ]; then
		"$runwbx" "$wbx" "$wd" --frames $((kb - 1)) --seed 7 $in_wire --save "$((kb - 1)):$work/$game-wbx-alt.state" >/dev/null 2>&1
		state="$work/$game-wbx-alt.state"
	fi
	"$runwbx" "$wbx" "$wd" --frames $((nb - kb)) --seed 7 $in_wire --load "$state" --first $kb > "$work/$game-ws.txt" 2> "$work/$game-ws.err"
	range "$work/$game-n.txt" $((kb + 1)) $nb > "$work/$game-n.r"
	range "$work/$game-ws.txt" $((kb + 1)) $nb > "$work/$game-ws.r"
	[ -s "$work/$game-ws.r" ] && cmp -s "$work/$game-n.r" "$work/$game-ws.r"
	judge "sandbox state, another process: $game, the machine saved at frame $kb, loaded in a new process and run to $nb, against the native run" $?

	echo '{"renderer": "none", "cpu": "interpreter"}' > "$wd/settings"
	"$runwbx" "$wbx" "$wd" --frames 600 --seed $alt_seedb $in_wire > "$work/$game-wi.txt" 2> "$work/$game-wi.err"
	frames "$work/$game-wi.txt" 1- > "$work/$game-wi.m"
	head -600 "$work/$game-n.m" > "$work/$game-n600.m"
	[ -s "$work/$game-wi.m" ] && cmp -s "$work/$game-n600.m" "$work/$game-wi.m"
	judge "sandbox interpreter: $game, 600 frames, the interpreters in the sandbox against the recompilers natively" $?
	echo '{"renderer": "none"}' > "$wd/settings"

	fi
	if has_part C; then
	# ---- C. The save data: the board's EEPROMs and backup RAM, exported
	# and given back ----
	sd="$work/$game-sd"
	rm -rf "$sd"; mkdir -p "$sd/n0" "$sd/n" "$sd/w" "$sd/back"
	"$native" "$wd" --frames 1 --savedata-out "$sd/n0" > /dev/null 2>&1
	"$native" "$wd" --frames $nb --seed 7 $in_wire --savedata-out "$sd/n" > /dev/null 2>&1
	"$runwbx" "$wbx" "$wd" --frames $nb --seed $alt_seedb $in_wire --savedata-out "$sd/w" > /dev/null 2>&1
	names="$(cd "$sd/n" && ls | tr '\n' ' ')"
	same=0
	[ -n "$names" ] && diff -r "$sd/n" "$sd/w" > /dev/null || same=1
	judge "save data, exported: $game, after $nb frames natively and in the sandbox, every file ($names)" $same
	if diff -rq "$sd/n0" "$sd/n" > /dev/null; then
		echo "        $game: the run wrote no save data (the files are what the board starts with)"
	else
		echo "        $game: the run wrote save data: $(diff -rq "$sd/n0" "$sd/n" | sed 's#.*/##; s# differ##' | tr '\n' ' ')"
	fi

	# given back in the slot "savedata": the board starts with them, and
	# exports them again as they were given
	bw="$work/$game-wd-back"
	rm -rf "$bw"; cp -r "$wd" "$bw"
	from="$sd/n"
	[ "$teeth" -eq 1 ] && from="$sd/n0"
	list=""
	for f in "$sd/n"/*; do
		b="$(basename "$f")"
		cp "$from/$b" "$bw/$b"
		list="$list${list:+, }\"$b\""
	done
	if [ "$game" = bootrom ]; then
		echo "{\"romset\": [\"hikaru.zip\"], \"savedata\": [$list]}" > "$bw/slots"
	else
		echo "{\"romset\": [\"$game.zip\"], \"savedata\": [$list]}" > "$bw/slots"
	fi
	"$runwbx" "$wbx" "$bw" --frames 1 --savedata-out "$sd/back" > "$work/$game-back.txt" 2> "$work/$game-back.err"
	same=0
	diff -r "$sd/n" "$sd/back" > /dev/null || same=1
	judge "save data, given back: $game, the files of frame $nb given in the slot savedata, and the board's own at power-on" $same

	# a file the board does not keep is refused, and the machine not started
	if [ "$teeth" -eq 0 ]; then
		cp "$sd/n/nvram.bin" "$bw/nvram2.bin"
		sed -i 's/"savedata": \[/"savedata": ["nvram2.bin", /' "$bw/slots"
		if "$runwbx" "$wbx" "$bw" --frames 1 > /dev/null 2> "$work/$game-refuse.err"; then
			fail "save data, refused: $game, a file called nvram2.bin was taken"
		elif grep -q "error.save_name" "$work/$game-refuse.err"; then
			pass "save data, refused: $game, a file called nvram2.bin stops the machine with why"
		else
			fail "save data, refused: $game, the machine did not start, but not for the name ($(tail -1 "$work/$game-refuse.err"))"
		fi
	fi
	fi

	# ---- D. Virtual-On's card: the card kept in memory, the Card button,
	# card.bin as save data (only a cabinet with the card reader) ----
	if [ "$game" = von4 ] && has_part D; then
		cd_="$work/$game-card"; rm -rf "$cd_"; mkdir -p "$cd_/new" "$cd_/end-n" "$cd_/end-w" "$cd_/back"
		# A new pilot's card in hand (cardName), three coins and START, the
		# card into the slot at the VR select (frame 2250, the game reads it
		# at 2306 and writes it at 2424), a trigger, then nothing: the robot
		# loses, the game writes the card again and pushes it out at frame
		# 14948, and the Card button takes it back at 15100.
		ce=15100 cn=15200
		card_in="--press 2000:1:3 --press 2040:1:3 --press 2080:1:3 --press 2140:8:5 --press 2250:1:29 --press 2400:6:11"
		wc="$work/$game-wd-card"; rm -rf "$wc"; cp -r "$wd" "$wc"
		echo '{"renderer": "none", "cardName": "ODIN"}' > "$wc/settings"
		"$native" "$wc" --frames 1 --savedata-out "$cd_/new" > /dev/null 2>&1
		"$native" "$wc" --frames $cn $card_in --press $ce:1:29 --savedata-out "$cd_/end-n" > "$work/$game-cn.txt" 2> "$work/$game-cn.err"
		take=$ce; [ "$teeth" -eq 1 ] && take=$((ce + 50))
		"$runwbx" "$wbx" "$wc" --frames $cn $card_in --press $take:1:29 --save "14900:$work/$game-card-14900.state" \
			--savedata-out "$cd_/end-w" > "$work/$game-cw.txt" 2> "$work/$game-cw.err"
		frames "$work/$game-cn.txt" 1- > "$work/$game-cn.m"; frames "$work/$game-cw.txt" 1- > "$work/$game-cw.m"
		[ -s "$work/$game-cn.m" ] && cmp -s "$work/$game-cn.m" "$work/$game-cw.m" && cmp -s "$cd_/end-n/card.bin" "$cd_/end-w/card.bin"
		judge "card, native against the sandbox: $game, $cn frames with the card put in, written by the game, pushed out and taken back, every frame and card.bin" $?
		if grep -q "frame 2250, Card: the card put into the slot" "$work/$game-cw.err" &&
			grep -q "frame $ce, Card: the card at the slot taken back" "$work/$game-cw.err"; then r=0; else r=1; fi
		judge "card, the Card button: $game, in at frame 2250 (the slot open) and back at frame $ce (the reader pushed it out)" $r
		# the game wrote the player's card: it is not the new card any more
		end="$cd_/end-n/card.bin"; [ "$teeth" -eq 1 ] && end="$cd_/new/card.bin"
		if [ -s "$cd_/new/card.bin" ] && [ -s "$end" ] && ! cmp -s "$cd_/new/card.bin" "$end"; then r=0; else r=1; fi
		judge "card, written: $game, card.bin at the end is not the new pilot's card it started as" $r
		# given back as save data: in hand at the start, exported as given
		wg="$work/$game-wd-cardgiven"; rm -rf "$wg"; cp -r "$wd" "$wg"
		src="$cd_/end-n/card.bin"; [ "$teeth" -eq 1 ] && src="$cd_/new/card.bin"
		cp "$src" "$wg/card.bin"
		echo '{"romset": ["von4.zip"], "savedata": ["card.bin"]}' > "$wg/slots"
		"$native" "$wg" --frames 1 --savedata-out "$cd_/back" > /dev/null 2>&1
		cmp -s "$cd_/end-n/card.bin" "$cd_/back/card.bin"
		judge "card, given back: $game, card.bin given in the slot savedata, and the board's own at power-on" $?
		# ...and read by the game: the same controls with the new card and
		# with the card it wrote part at the read (frame 2306)
		given="$cd_/end-n/card.bin"; [ "$teeth" -eq 1 ] && given="$cd_/new/card.bin"
		cp "$given" "$wg/card.bin"
		"$native" "$wg" --frames 2400 $card_in > "$work/$game-cg.txt" 2>/dev/null
		head -2400 "$work/$game-cn.m" > "$work/$game-cn2400.m"; frames "$work/$game-cg.txt" 1- > "$work/$game-cg.m"
		first=$(diff "$work/$game-cn2400.m" "$work/$game-cg.m" | sed -n 's/^< frame \([0-9]*\) .*/\1/p' | head -1)
		if [ -n "$first" ] && [ "$first" -ge 2250 ]; then r=0; else r=1; fi
		judge "card, read: $game, the card it wrote against a new one, the same until the card goes in and different from frame ${first:-none}" $r
		# the card in a state: saved at frame 14900, with the card inside
		# after the game wrote it, loaded in another process
		st="$work/$game-card-14900.state"
		if [ "$teeth" -eq 1 ]; then
			"$runwbx" "$wbx" "$wc" --frames 14899 $card_in --save "14899:$work/$game-card-alt.state" > /dev/null 2>&1
			st="$work/$game-card-alt.state"
		fi
		mkdir -p "$cd_/end-s"
		"$runwbx" "$wbx" "$wc" --frames $((cn - 14900)) $card_in --press $ce:1:29 --load "$st" --first 14900 \
			--savedata-out "$cd_/end-s" > "$work/$game-cs.txt" 2> "$work/$game-cs.err"
		range "$work/$game-cn.txt" 14901 $cn > "$work/$game-cn.r"; range "$work/$game-cs.txt" 14901 $cn > "$work/$game-cs.r"
		[ -s "$work/$game-cs.r" ] && cmp -s "$work/$game-cn.r" "$work/$game-cs.r" && cmp -s "$cd_/end-n/card.bin" "$cd_/end-s/card.bin"
		judge "card, in a state: $game, saved at frame 14900 with the card in the reader, loaded in a new process, taken back at $ce, every frame and card.bin" $?
	fi

done

echo "$ok ok, $failed failed, $skipped skipped, $known known"
[ "$failed" -eq 0 ]
