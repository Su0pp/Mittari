#!/usr/bin/env python3
"""Fills a history folder with a made-up week, to look at the 24 h and 7 d views.

  mittari --dump >/dev/null; tools/fake_history.py ~/.local/share/mittari/history KEY[:min:max]...

Keys are the names graphs have in the files: cpu, memory, disk:nvme0n1:read, core:0…
(run Mittari for five minutes and look with `strings`). The computer is "off" at night.
The programs behind it (what a click on a graph shows) are made up too.
Also writes 200 days of battery health for BAT0. Don't point it at a history you want to keep.
"""
import datetime as dt, math, os, random, struct, sys, time

folder, keys = sys.argv[1], []
for a in sys.argv[2:]:
    p = a.rsplit(":", 2)
    numeric = len(p) == 3 and all(x.replace(".", "", 1).isdigit() for x in p[1:])
    keys.append((p[0], float(p[1]), float(p[2])) if numeric else (a, 0, 100))
os.makedirs(folder, exist_ok=True)
now, days = int(time.time() // 60) - 1, {}
level = [random.random() for _ in keys]
for m in range(now - 7 * 1440 - 30, now + 1):
    if dt.datetime.fromtimestamp(m * 60).hour < 7 and m < now - 600:
        continue
    row = b"M" + struct.pack("=IH", m, len(keys))
    for i, (_, lo, hi) in enumerate(keys):
        level[i] = min(1, max(0, level[i] + random.gauss(0.004 * (0.3 + 0.2 * math.sin(m / 90) - level[i]) * 10, 0.05)))
        row += struct.pack("=Hf", i, lo + (hi - lo) * level[i])
    days.setdefault(time.strftime("%Y-%m-%d", time.gmtime(m * 60)), []).append(row)
head = b"MITTARI1" + b"".join(b"K" + struct.pack("=HB", i, len(k)) + k.encode() for i, (k, _, _) in enumerate(keys))
for day, rows in days.items():
    open(f"{folder}/{day}.minutes", "wb").write(head + b"".join(rows))

# The programs: a few of each kind per minute, sharing what the graph shows
apps = [("Zen Browser", "zen-browser"), ("Steam", "steam"), ("Kitty", "kitty"), ("Spotify", "spotify"), ("Hyprland", ""), ("cargo", "")]
groups = {}
for i, (k, lo, hi) in enumerate(keys):
    if k in ("cpu", "memory") or (k.startswith("gpu:") and k.endswith(":usage")):
        groups[k] = 8e9 / 100 if k == "memory" else 1
names = list(groups) + [n for n, _ in apps]
head = b"MITTARIA"
for i, n in enumerate(names):
    icon = dict(apps).get(n, "").encode()
    head += b"N" + struct.pack("=HB", i, len(n.encode())) + n.encode() + struct.pack("=B", len(icon)) + icon
index = {k: i for i, (k, _, _) in enumerate(keys)}
for day, rows in days.items():
    out = head
    for row in rows:
        m = struct.unpack_from("=I", row, 1)[0]
        for g, scale in groups.items():
            total = struct.unpack_from("=f", row, 7 + index[g] * 6 + 2)[0] * scale
            share = [0.55, 0.2, 0.12, 0.08, 0.05]
            who = random.Random(m // 40 + len(g)).sample(range(len(apps)), len(share))
            out += b"A" + struct.pack("=IHB", m, names.index(g), len(share))
            out += b"".join(struct.pack("=Hf", len(groups) + w, total * x) for w, x in zip(who, share))
    open(f"{folder}/{day}.apps", "wb").write(out)
with open(f"{folder}/battery.csv", "w") as f:
    f.write("date,battery,health %,cycles,capacity Wh,design capacity Wh\n")
    for d in range(200, 0, -1):
        if d % 7 < 5:
            f.write(f"{dt.date.today() - dt.timedelta(d)},BAT0,{87 + d * 0.03 + random.random() * 0.3:.2f},{312 - d // 2},44.1,50.5\n")
