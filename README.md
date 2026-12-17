# Mittari

A system monitor for Linux in Tokyo Night with Material 3 Expressive shapes,
a sibling of Kansio and Kuva (C++ / Qt 6 / QML).

## Stage 1: overview

- **Processor:** total usage graph, a bar per thread (Intel performance cores blue,
  efficient cores purple), temperature, average/max frequency, load, processes and threads.
- **Memory:** usage graph, in use / cache / free meter, swap.
- **Graphics:** NVIDIA through NVML: usage graph, video memory, temperature,
  power against the limit, fan, clock.
- **Disks:** read/write graph (read up, write down), space on each drive.
- **Network:** download/upload graph, the default interface, totals since boot.
- Refresh every 0.5 / 1 / 2 / 5 s (remembered); pause with the button or **Ctrl+P**.

## Stage 2: processes

- Every process with CPU, memory (resident), disk rate and PID; busy cells get a tinted pill.
- Apps show their real name and icon from their `.desktop` file (Flatpak apps too),
  using the GTK/KDE icon theme; others get a cookie-shaped letter icon.
- Sort by any column, search (or just start typing in the list), your processes or
  **All users**, and a **Tree** view of who started what.
- Details pane: live CPU and memory graphs, disk read/write, start time, parent,
  threads, program, full command line, priority.
- Pause/Resume, End (asks politely) and Kill (forces), with a confirmation.
  Someone else's process, or raising priority, asks for permission through `pkexec`.
- The list only reads `/proc` while it's on screen.

## Stage 3: detail pages

- **Processor:** usage over the chosen range, where the time goes (programs, kernel,
  waiting for disk, interrupts…), a graph for every thread (P/E cores coloured),
  cores and caches, frequency range, scaling driver / governor / energy preference,
  context switches, interrupts and new processes per second, every temperature sensor.
- **Memory:** usage over time, what memory holds (programs, shared, kernel, cache, free),
  promised vs limit, dirty pages, slab; swap devices with zram compression ratio, zswap.
- **Disks:** one card per drive: model, type (NVMe/SSD/HDD/USB), size, temperature,
  read/write graph, how busy it is, operations per second, totals, and the volumes on it
  (also through LUKS/LVM).
- **Network:** one card per interface: Wi-Fi/Ethernet/VPN…, connected, link speed,
  Wi-Fi signal, addresses, traffic graph, packets, errors and drops.
- History reaches back up to 1 hour (2 h at 1 s, 1 h at 0.5 s); pick 2 min / 10 min /
  30 min / 1 h at the top of these pages. Long ranges keep each moment's peak.
- `mittari --dump` prints everything Mittari reads as JSON, handy for bug reports.

## Stage 4: graphics and sensors

- **Graphics** works with every GPU in the machine, discrete cards first, with a switcher
  when there's more than one (the choice is remembered and the overview follows it):
  - NVIDIA through NVML: usage, video encoder/decoder, memory controller, video memory,
    temperature, power and limit, fan, core and memory clocks, driver version.
  - AMD through amdgpu's files: usage, memory controller, video memory and shared (GTT)
    memory, edge/hotspot/memory temperatures, power and cap, fan % and RPM, clocks.
  - Intel (i915 and xe): usage per engine (3D, video, copy…) from the DRM counters programs
    expose, clocks, and on Arc cards temperature, fan and power.
  - The PCIe link (now and maximum), the PCI slot, and names from the PCI id database.
  - **Programs using this GPU** with their video memory (and usage on AMD/Intel); click one
    to jump to it in Processes. Only worked out while the page is open.
- **Sensors:** every hwmon chip as a card (processor, graphics, memory modules, NVMe drives,
  motherboard, Wi-Fi…) with temperatures, fans, voltages, power and current, each with a
  small graph over the chosen range. NVIDIA's readings are added from NVML. Motherboard
  inputs that aren't wired up (−128 / 127 °C, empty fan headers) are left out.

For testing hardware you don't have, `MITTARI_SYSFS=/path` and `MITTARI_PROC=/path` put a
fake `/sys` (GPUs, sensors) and `/proc` (GPU usage counters) in front of the real ones.

## Stage 5: settings and wallpaper colours

- **Colours that follow the wallpaper**, with the same engine as Kansio and Kuva
  (shell-new's `palette.json`, its wallpapers file, then hyprpaper), changing when the
  wallpaper does; or plain Tokyo Night.
- **Settings page** (bottom of the rail, Ctrl+, or Ctrl+9):
  - open on a chosen page or where you left off; refresh interval; detail-page range
  - °C or °F; sizes as KB (1024), kB (1000) or KiB; where temperatures turn warm and hot
  - hide pages from the rail, and drives or network interfaces from their pages
    (virtual interfaces can be hidden as a group)
  - ask before ending or killing processes, or not
  - reset everything
- The process list remembers its sort, Tree and All users choices.

Settings live in `~/.config/mittari/mittari.conf`.

`mittari --processes` opens straight on the process page (also `--cpu`, `--memory`,
`--disks`, `--network`, `--gpu`, `--sensors`), handy for a key binding:

```
bind = CTRL SHIFT, Escape, exec, mittari --processes
```

### Keys

| Key | Does |
| --- | --- |
| Ctrl+1 … Ctrl+8 | Overview, Processes, Processor, Memory, Disks, Network, Graphics, Sensors |
| Ctrl+9 or Ctrl+, | Settings |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous page |
| Ctrl+F, or typing | Search |
| ↑ ↓ PgUp PgDn Home End | Move the selection |
| ← → | Collapse / expand in the tree |
| Delete / Shift+Delete | End / Kill the selected process |
| Esc | Clear the search or the selection |
| Ctrl+P | Pause sampling |

Everything comes from `/proc`, `/sys` and NVML. NVML (`libnvidia-ml.so.1`, part of
`nvidia-utils`) is opened at run time, so the app builds and runs without it.
The graphs are drawn straight into Qt's scene graph and only redraw once per sample.

## Build

```sh
sudo pacman -S --needed qt6-base qt6-declarative cmake ninja hwdata
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/mittari
```

Install (binary and desktop entry): `sudo cmake --install build`
