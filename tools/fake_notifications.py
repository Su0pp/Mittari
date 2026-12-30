#!/usr/bin/env python3
"""A notification service that prints what it's sent, for trying alerts without a desktop.
With an argument it also presses that button on each: "default" is a click, "ignore" is
"Not for this program". Needs: pip install dbus-next

  dbus-run-session -- sh -c 'python3 tools/fake_notifications.py & sleep 1; MITTARI_ALERT_PACE=30 build/mittari'
"""
import asyncio, sys
from dbus_next.aio import MessageBus
from dbus_next.service import ServiceInterface, method, signal

press = sys.argv[1] if len(sys.argv) > 1 else None

class Notifications(ServiceInterface):
    count = 0
    def __init__(self): super().__init__("org.freedesktop.Notifications")
    @method()
    def Notify(self, app: "s", replaces: "u", icon: "s", title: "s", text: "s", actions: "as", hints: "a{sv}", timeout: "i") -> "u":
        self.count += 1
        print(f"[{self.count}] {title} | {text} | icon {icon} | urgency {hints['urgency'].value} | {actions[1::2]}", flush=True)
        if press in actions:
            asyncio.get_running_loop().call_later(1, self.click, self.count)
        return self.count
    def click(self, n):
        self.ActivationToken(n, "token")
        self.ActionInvoked(n, press)
    @signal()
    def ActionInvoked(self, n, key) -> "us": return [n, key]
    @signal()
    def ActivationToken(self, n, token) -> "us": return [n, token]

async def main():
    bus = await MessageBus().connect()
    bus.export("/org/freedesktop/Notifications", Notifications())
    await bus.request_name("org.freedesktop.Notifications")
    await asyncio.get_running_loop().create_future()

asyncio.run(main())
