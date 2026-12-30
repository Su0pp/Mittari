#!/usr/bin/env python3
"""A stand-in for the system's systemd after a slow boot, for trying the Startup page on a
machine without one. Needs: pip install dbus-next, and a /run/systemd/system folder.

  dbus-run-session -- sh -c 'export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS
      python3 tools/fake_systemd.py & sleep 1; build/mittari --startup'
"""
import asyncio, time
from dbus_next import Variant, Message, MessageType
from dbus_next.aio import MessageBus

S = 1_000_000
now = int(time.time() * S)
manager = {"FirmwareTimestampMonotonic": 11.2, "LoaderTimestampMonotonic": 3.1, "InitRDTimestampMonotonic": 1.4,
           "UserspaceTimestampMonotonic": 4.9, "FinishTimestampMonotonic": 19.6}
manager = {k: Variant("t", int(v * S)) for k, v in manager.items()}
manager["KernelTimestamp"] = Variant("t", now - 3 * 3600 * S)
# name: description, started, ready, after
units = {
    "graphical.target": ("Graphical Interface", 19.5, 19.5, ["multi-user.target", "sddm.service"]),
    "multi-user.target": ("Multi-User System", 19.4, 19.4, ["docker.service", "sshd.service", "basic.target"]),
    "sddm.service": ("Simple Desktop Display Manager", 7.0, 7.1, ["basic.target"]),
    "docker.service": ("Docker Application Container Engine", 15.6, 19.3, ["network-online.target"]),
    "network-online.target": ("Network is Online", 15.5, 15.5, ["NetworkManager-wait-online.service"]),
    "NetworkManager-wait-online.service": ("Network Manager Wait Online", 7.4, 15.4, ["NetworkManager.service"]),
    "NetworkManager.service": ("Network Manager", 6.6, 7.3, ["basic.target"]),
    "basic.target": ("Basic System", 6.5, 6.5, ["home.mount"]),
    "home.mount": ("/home", 5.6, 6.0, []),
    "sshd.service": ("OpenSSH Daemon", 6.6, 6.7, ["basic.target"]),
    "bluetooth.service": ("Bluetooth service", 6.6, 6.9, []),
    "udisks2.service": ("Disk Manager", 7.2, 7.6, []),
    "polkit.service": ("Authorization Manager", 6.6, 6.8, []),
    "ldconfig.service": ("Rebuild Dynamic Linker Cache", 5.0, 5.9, []),
    "upower.service": ("Daemon for power management", 8.0, 8.4, []),
    "started-later.service": ("Started an hour later", 3600, 3700, []),
}
path = lambda n: "/org/freedesktop/systemd1/unit/" + "".join(c if c.isalnum() else "_%02x" % ord(c) for c in n)
paths = {path(n): n for n in units}

def handle(m):
    if m.message_type != MessageType.METHOD_CALL or not (m.path or "").startswith("/org/freedesktop/systemd1"):
        return None
    if m.member == "GetAll" and m.path in paths:
        d, a, b, after = units[paths[m.path]]
        return Message.new_method_return(m, "a{sv}", [{"InactiveExitTimestampMonotonic": Variant("t", int(a * S)),
            "ActiveEnterTimestampMonotonic": Variant("t", int(b * S)), "InactiveEnterTimestampMonotonic": Variant("t", 0), "After": Variant("as", after)}])
    if m.member == "GetAll":
        return Message.new_method_return(m, "a{sv}", [manager])
    if m.member in ("ListUnits", "ListUnitsFiltered"):
        rows = [] if m.member != "ListUnits" else [[n, d, "loaded", "active", "running", "", path(n), 0, "", "/"] for n, (d, *_) in units.items()]
        return Message.new_method_return(m, "a(ssssssouso)", [rows])
    return Message.new_error(m, "org.freedesktop.systemd1.NoSuchUnit", "Not in this stand-in")

async def main():
    bus = await MessageBus().connect()
    bus.add_message_handler(handle)
    await bus.request_name("org.freedesktop.systemd1")
    await asyncio.get_running_loop().create_future()

asyncio.run(main())
