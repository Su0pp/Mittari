# A fake udisks2 on the session bus with three drives' SMART data (healthy NVMe, worn SATA SSD,
# failing NVMe), mapped to block devices vda, vdb and vdc. Change those names to your own
# drives' (lsblk) to see them on the Disks page. Needs: pip install dbus-next
#
#   dbus-run-session -- sh -c 'python3 tools/fake_udisks.py & sleep 1; MITTARI_UDISKS_BUS=session ./build/mittari --disks'

import asyncio, time
from dbus_next.aio import MessageBus
from dbus_next.service import ServiceInterface, method
from dbus_next import Variant, Message, MessageType

D = '/org/freedesktop/UDisks2/drives/'
B = '/org/freedesktop/UDisks2/block_devices/'
now = int(time.time())

nvme_ok = {'SmartCriticalWarning': Variant('as', []), 'SmartPowerOnHours': Variant('t', 5321),
           'SmartTemperature': Variant('q', 312), 'SmartSelftestStatus': Variant('s', 'success'),
           'SmartUpdated': Variant('t', now)}
nvme_bad = dict(nvme_ok, SmartCriticalWarning=Variant('as', ['spare']), SmartPowerOnHours=Variant('t', 31877))
ata = {'SmartSupported': Variant('b', True), 'SmartEnabled': Variant('b', True), 'SmartFailing': Variant('b', False),
       'SmartPowerOnSeconds': Variant('t', 4210 * 3600), 'SmartTemperature': Variant('d', 309.15),
       'SmartNumAttributesFailing': Variant('i', 0), 'SmartNumBadSectors': Variant('x', 0),
       'SmartSelftestStatus': Variant('s', 'success'), 'SmartUpdated': Variant('t', now)}

def block(dev, drive):
    return {'org.freedesktop.UDisks2.Block': {'Device': Variant('ay', dev.encode() + b'\0'), 'Drive': Variant('o', drive)}}

objects = {
    B + 'vda': block('/dev/vda', D + 'NVME_OK'),
    B + 'vda1': dict(block('/dev/vda1', D + 'NVME_OK'), **{'org.freedesktop.UDisks2.Partition': {'Number': Variant('u', 1)}}),
    B + 'vdb': block('/dev/vdb', D + 'ATA_SSD'),
    B + 'vdc': block('/dev/vdc', D + 'NVME_BAD'),
    D + 'NVME_OK': {'org.freedesktop.UDisks2.Drive': {'Model': Variant('s', 'Fake 990')}, 'org.freedesktop.UDisks2.NVMe.Controller': nvme_ok},
    D + 'NVME_BAD': {'org.freedesktop.UDisks2.Drive': {'Model': Variant('s', 'Old NVMe')}, 'org.freedesktop.UDisks2.NVMe.Controller': nvme_bad},
    D + 'ATA_SSD': {'org.freedesktop.UDisks2.Drive': {'Model': Variant('s', 'Fake 860')}, 'org.freedesktop.UDisks2.Drive.Ata': ata},
}

class Manager(ServiceInterface):
    def __init__(self): super().__init__('org.freedesktop.DBus.ObjectManager')
    @method()
    def GetManagedObjects(self) -> 'a{oa{sa{sv}}}':
        return objects

class Nvme(ServiceInterface):
    def __init__(self, attrs): super().__init__('org.freedesktop.UDisks2.NVMe.Controller'); self.attrs = attrs
    @method()
    def SmartGetAttributes(self, options: 'a{sv}') -> 'a{sv}':
        return self.attrs

class Ata(ServiceInterface):
    def __init__(self): super().__init__('org.freedesktop.UDisks2.Drive.Ata')
    @method()
    def SmartGetAttributes(self, options: 'a{sv}') -> 'a(ysqiiixia{sv})':
        return [[5, 'Reallocated_Sector_Ct', 0x33, 100, 100, 10, 8, 1, {}],
                [12, 'Power_Cycle_Count', 0x32, 99, 99, 0, 850, 1, {}],
                [177, 'Wear_Leveling_Count', 0x13, 94, 94, 0, 312, 1, {}],
                [199, 'UDMA_CRC_Error_Count', 0x3e, 200, 200, 0, 2, 1, {}],
                [241, 'Total_LBAs_Written', 0x32, 99, 99, 0, 40000000000, 1, {}]]

async def main():
    bus = await MessageBus().connect()
    # dbus-next answers GetManagedObjects itself from what's exported; answer it first instead
    def handler(msg):
        if msg.message_type == MessageType.METHOD_CALL and msg.member == 'GetManagedObjects':
            return Message.new_method_return(msg, 'a{oa{sa{sv}}}', [objects])
    bus.add_message_handler(handler)
    bus.export(D + 'NVME_OK', Nvme({'percent_used': Variant('y', 3), 'avail_spare': Variant('y', 100), 'spare_thresh': Variant('y', 10),
        'total_data_written': Variant('t', 21_400_000_000_000), 'total_data_read': Variant('t', 30_100_000_000_000),
        'power_cycles': Variant('t', 1203), 'unsafe_shutdowns': Variant('t', 41), 'media_errors': Variant('t', 0)}))
    bus.export(D + 'NVME_BAD', Nvme({'percent_used': Variant('y', 97), 'avail_spare': Variant('y', 8), 'spare_thresh': Variant('y', 10),
        'total_data_written': Variant('t', 600_000_000_000_000), 'power_cycles': Variant('t', 3100),
        'unsafe_shutdowns': Variant('t', 12), 'media_errors': Variant('t', 4)}))
    bus.export(D + 'ATA_SSD', Ata())
    await bus.request_name('org.freedesktop.UDisks2')
    print('fake udisks2 ready', flush=True)
    await asyncio.Event().wait()

asyncio.run(main())
