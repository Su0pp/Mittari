#!/usr/bin/env python3
"""Stands in for Hyprland's or niri's IPC socket, to try window picking without either.

  tools/fake_compositor.py hyprland|niri DIR PID [PID...]

Creates the socket below DIR and prints the environment to start Mittari with. Each PID gets
a window: the first on the visible workspace, the second behind a scratchpad, the rest on a
workspace that isn't visible. niri "picks" the first; with PICK=cancel in the environment
nothing, with PICK=old it doesn't know the request. With SWITCH=3 in the environment Hyprland
switches to workspace 3 three seconds after someone starts listening for events.
"""
import json, os, socket, sys, threading, time

kind, base, pids = sys.argv[1], sys.argv[2], [int(p) for p in sys.argv[3:]]
name = lambda p: open(f"/proc/{p}/comm").read().strip()
if kind == "hyprland":
    path = f"{base}/hypr/fake/.socket.sock"
    print(f"XDG_RUNTIME_DIR={base} HYPRLAND_INSTANCE_SIGNATURE=fake", flush=True)
else:
    path = f"{base}/niri.sock"
    print(f"NIRI_SOCKET={path}", flush=True)
os.makedirs(os.path.dirname(path), exist_ok=True)
if os.path.exists(path):
    os.unlink(path)

active = "1"
spaces = ["1", "special:notes"] + ["3"] * len(pids)


def hyprland(req):
    if req == "j/monitors":
        return [{"name": "eDP-1", "activeWorkspace": {"name": active}, "specialWorkspace": {"name": "special:notes" if active == "1" else ""}}]
    if req == "j/clients":
        return [{"address": hex(0x5000 + i), "class": name(p), "title": f"{name(p)} window {i + 1}", "pid": p, "at": [20 + 700 * i, 40],
                 "size": [680, 900], "workspace": {"name": spaces[i]}, "monitor": 0, "mapped": True, "hidden": False,
                 "floating": False, "fullscreen": 0} for i, p in enumerate(pids)]


def window(i):
    return {"id": i + 1, "title": f"{name(pids[i])} window {i + 1}", "app_id": name(pids[i]), "pid": pids[i], "workspace_id": 7 + i}


def niri(req):
    if req == "Windows":
        return {"Ok": {"Windows": [window(i) for i in range(len(pids))]}}
    if req == "Workspaces":
        return {"Ok": {"Workspaces": [{"id": 7 + i, "idx": i + 1, "name": "web" if i == 1 else None} for i in range(len(pids))]}}
    if req == "PickWindow" and os.environ.get("PICK") != "old":
        return {"Ok": {"PickedWindow": None if os.environ.get("PICK") == "cancel" else window(0)}}
    return {"Err": "error parsing request"}


def serve(c):
    data = c.recv(4096).decode()
    print("asked:", data.strip(), file=sys.stderr, flush=True)
    if kind == "hyprland":
        c.sendall(json.dumps(hyprland(data)).encode())
        c.close()
    else:
        c.sendall(json.dumps(niri(json.loads(data))).encode() + b"\n")
        c.recv(1)


def events():
    global active
    e = socket.socket(socket.AF_UNIX)
    p = path.replace(".socket.sock", ".socket2.sock")
    if os.path.exists(p):
        os.unlink(p)
    e.bind(p)
    e.listen()
    while True:
        c = e.accept()[0]
        if "SWITCH" in os.environ:
            time.sleep(3)
            active = os.environ["SWITCH"]
            c.sendall(f"workspace>>{active}\nworkspacev2>>3,{active}\nactivewindow>>x,y\n".encode())


if kind == "hyprland":
    threading.Thread(target=events, daemon=True).start()
s = socket.socket(socket.AF_UNIX)
s.bind(path)
s.listen()
while True:
    threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()
