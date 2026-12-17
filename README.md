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

`mittari --processes` opens straight on the process page (also `--cpu`, `--memory`,
`--disks`, `--network`), handy for a key binding:

```
bind = CTRL SHIFT, Escape, exec, mittari --processes
```

### Keys

| Key | Does |
| --- | --- |
| Ctrl+1 … Ctrl+6 | Overview, Processes, Processor, Memory, Disks, Network |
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
sudo pacman -S --needed qt6-base qt6-declarative cmake ninja
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/mittari
```

Install (binary and desktop entry): `sudo cmake --install build`
