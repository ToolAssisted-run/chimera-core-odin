#!/usr/bin/env python3
# What a game read of the I/O board's analog channels, from its Master RAM:
# the BOOTROM's JVS code keeps the high byte of channel c at 0xD31 + 8 * c
# (found 2026-12-08: a channel held at 1234 in run-native read 12 there, and
# the same in Brave Firefighters, Planet Harriers, Star Wars Racer and
# Virtual-On; Planet Harriers keeps only the first three there, and "--"
# leaves a channel out).
# Checks them against what the test expects, and for Star Wars Racer also
# the game's own two levers (floats at 0xEAFE20, left, and 0xEAFE24, right:
# 0.0 pushed all the way forward, 1.0 pulled all the way back).
#
# Usage: check-channels.py <Master RAM> <8 bytes, hex or --: "00ff80----------"> [<left lever> <right lever>]
import struct
import sys

ram = open(sys.argv[1], "rb").read()
want = [sys.argv[2][2 * c:2 * c + 2] for c in range(8)]
got = ["%02x" % ram[0xD31 + 8 * c] if want[c] != "--" else "--" for c in range(8)]
problems = []
if got != want:
    problems.append("channels read %s, expected %s" % (" ".join(got), " ".join(want)))
if len(sys.argv) > 3:
    levers = struct.unpack_from("<2f", ram, 0xEAFE20)
    expected = (float(sys.argv[3]), float(sys.argv[4]))
    if levers != expected:
        problems.append("levers %.4f %.4f, expected %.4f %.4f" % (levers + expected))
if problems:
    sys.exit("; ".join(problems))
print("channels read " + " ".join(got) + (", levers %.1f %.1f" % levers if len(sys.argv) > 3 else ""))
