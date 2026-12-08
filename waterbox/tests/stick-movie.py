#!/usr/bin/env python3
# The movie of run-frontend.sh's "sticks" test (Chimera issue 749): a game
# coined up and started as the test's game movie does it, then, from frame
# <from> on, the gamepad's sticks held where <hold> says. Each held gamepad
# axis becomes the axis of the package that its default bindings put on it,
# with the value Chimera's bindings give a stick pushed all the way
# (bindings.cpp, analogValue). So the test asks what a person with the
# default bindings gets, whatever the package calls its axes.
#
# Usage: stick-movie.py <package.chimeraCore> <frames> <from> "<host axis>=<-1|1>"...
import json
import sys
import zipfile

package, frames, start = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
with zipfile.ZipFile(package) as z:
    config = json.loads(z.read("waterbox.config"))
    binds = json.loads(z.read("default_keybinds.json"))
axes = config["input"]["axes"]
bound = binds["AllTrollersAnalog"][config["input"]["name"]]

held = [0] * len(axes)
for spec in sys.argv[4:]:
    host, way = spec.rsplit("=", 1)
    names = [a for a, b in bound.items() if b.get("Value") == host]
    if len(names) != 1:
        sys.exit(f"{host}: bound to {len(names)} axes of the package, not one")
    i = next(k for k, a in enumerate(axes) if a["name"] == names[0])
    a = axes[i]
    reach = max(a["neutral"] - a["min"], a["max"] - a["neutral"])
    value = a["neutral"] + int(way) * reach
    held[i] = max(min(a["min"], a["max"]), min(max(a["min"], a["max"]), value))

for n in range(1, frames + 1):
    coin = "C" if n in (2000, 2040, 2080) else "."
    start_ = "S" if 2140 <= n < 2148 else "."
    values = held if n >= start else [0] * len(axes)
    print("|%s...%s..|%s...........|............|" % ("".join("%5d," % v for v in values), coin, start_))
