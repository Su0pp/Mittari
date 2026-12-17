<p align="center">
  <img src="data/mittari.svg" width="96" alt="Mittari icon">
</p>

<h1 align="center">Mittari</h1>

<p align="center">
  A system monitor for Linux in Tokyo Night colours with Material&nbsp;3 Expressive shapes.<br>
  Built with C++, Qt&nbsp;6 and QML.
</p>

![Mittari's overview page](docs/screenshots/overview.png)

Mittari (Finnish for *gauge*) shows what your computer is doing: processor, memory, disks,
network, graphics cards and every hardware sensor, with live graphs and a process manager.
It reads everything straight from `/proc`, `/sys` and NVIDIA's NVML, without helper daemons,
and it's careful about its own footprint: graphs are drawn directly into Qt's scene graph
and redraw once per sample, and the expensive parts only run while their page is open.

## Features

**Overview.** Processor, memory, graphics, disks and network at a glance, each with a live
graph and the numbers that matter.

**Processes**
- CPU, memory, disk activity and PID for every process; busy values are highlighted
- Apps shown with their real name and icon from their `.desktop` file, Flatpak apps included
- Sort by any column, search (or just start typing), your processes or all users, and a tree view
- Details pane with live CPU and memory graphs, disk I/O, start time, parent, threads,
  program path and full command line
- Pause, resume, end or kill; change priority. Other users' processes and raising priority
  ask for permission through polkit (`pkexec`)

**Processor.** Usage history, where the time goes (programs, kernel, waiting for disk,
interrupts), a graph for every thread with Intel performance and efficient cores coloured
apart, cores and caches, frequency range, scaling driver, governor and energy preference,
context switches and interrupts per second, and every temperature sensor on the chip.

**Memory.** Usage history, what memory holds (programs, shared, kernel, cache, free),
committed memory, dirty pages and slab, swap devices with zram compression ratio, and zswap.

**Disks.** One card per drive: model, type (NVMe, SSD, HDD, USB), size, temperature,
read and write history, how busy it is, operations per second, totals since boot, and its
volumes, traced through LUKS and LVM to the physical drive.

**Network.** One card per interface: Wi-Fi, Ethernet or VPN, link state and speed, Wi-Fi
signal, IPv4 and IPv6 addresses, traffic history, packets, errors and drops.

**Graphics.** Every GPU in the machine, with a switcher when there's more than one:
- **NVIDIA** (proprietary driver, through NVML): usage, encoder and decoder, video memory,
  temperature, power and limit, fan, core and memory clocks, driver version
- **AMD** (amdgpu): usage, video and shared memory, edge, hotspot and memory temperatures,
  power and cap, fan, clocks
- **Intel** (i915 and xe): usage per engine (3D, video, copy…) from the kernel's DRM usage
  counters, clocks, and on Arc cards temperature, fan and power
- PCIe link speed, and the programs using the GPU with their video memory. Click one to
  jump to it in Processes

**Sensors.** Every hwmon chip (processor, graphics, memory modules, NVMe drives,
motherboard, Wi-Fi…) with its temperatures, fans, voltages, power and current, each with a
small history graph. Unconnected motherboard inputs are left out.

**Everywhere**
- History up to an hour back on the detail pages (2 min, 10 min, 30 min or 1 h)
- Refresh every 0.5, 1, 2 or 5 seconds, or pause
- Colours that follow your wallpaper (from shell-new or hyprpaper), or plain Tokyo Night
- °C or °F; sizes in KB (1024), kB (1000) or KiB; your own warm and hot temperature levels
- Hide pages, drives or network interfaces you don't care about
- Keyboard shortcuts for everything (below)

## Requirements

- Linux
- Qt 6.4 or newer: Qt Base, Qt Declarative (Qt Quick, Quick Controls, Quick Layouts,
  Quick Shapes) and Qt Network
- CMake 3.21 or newer and a C++17 compiler

Optional, at run time:

| Package | For |
| --- | --- |
| `nvidia-utils` (`libnvidia-ml.so.1`) | NVIDIA graphics. Loaded when present; Mittari runs without it |
| `hwdata` | Graphics card names from the PCI ID database |
| `qt6-svg` | The window icon, and SVG app icons in the process list |
| `polkit` | Managing other users' processes and raising priority |
| Sensor drivers such as `nct6775` or `it87` | Motherboard sensors (try `sensors-detect` from lm_sensors) |

## Building

### Arch Linux, CachyOS

```sh
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-declarative qt6-svg hwdata
```

### Debian, Ubuntu (24.04 or newer)

```sh
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev \
    qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
    qml6-module-qtquick-shapes qml6-module-qtquick-window qml6-module-qtquick-templates \
    qml6-module-qtqml-workerscript libqt6svg6 hwdata
```

### Fedora

```sh
sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg hwdata
```

### Build and run

```sh
git clone https://github.com/Su0pp/mittari.git
cd mittari
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/mittari
```

### Install

```sh
sudo cmake --install build
```

This installs the `mittari` binary, its desktop entry and its icon under `/usr/local`
(change it with `-DCMAKE_INSTALL_PREFIX=/usr` when configuring). If your launcher doesn't
show the icon straight away:

```sh
sudo gtk-update-icon-cache -f /usr/local/share/icons/hicolor
```

To uninstall, remove the files listed in `build/install_manifest.txt`.

## Usage

Start Mittari from your app launcher or with `mittari`. To open a particular page, pass
`--overview`, `--processes`, `--cpu`, `--memory`, `--disks`, `--network`, `--gpu`,
`--sensors` or `--settings`. That's handy for a key binding, for example in Hyprland:

```
bind = CTRL SHIFT, Escape, exec, mittari --processes
```

### Keyboard shortcuts

| Keys | Action |
| --- | --- |
| Ctrl+1 … Ctrl+8 | Overview, Processes, Processor, Memory, Disks, Network, Graphics, Sensors |
| Ctrl+9 or Ctrl+, | Settings |
| Ctrl+Tab, Ctrl+Shift+Tab | Next or previous page |
| Ctrl+P | Pause or resume sampling |
| Ctrl+F, or start typing | Search processes |
| ↑ ↓ PgUp PgDn Home End | Move the selection |
| ← → | Collapse or expand in the tree view |
| Delete, Shift+Delete | End or kill the selected process |
| Esc | Clear the search or the selection |
| Ctrl+Q or Ctrl+W | Quit |

### Configuration

Everything is set on the Settings page and saved to `~/.config/mittari/mittari.conf`.

Wallpaper colours use the same engine as Kansio and Kuva. Mittari looks for the source
colour in this order:

1. `$XDG_STATE_HOME/shell-new/palette.json`, as `{"source": "#rrggbb"}`
2. `$XDG_STATE_HOME/shell-new/wallpapers`, with lines `MONITOR|/path/to/image`
3. `hyprctl hyprpaper listactive`

It watches these files and re-themes as soon as the wallpaper changes.

## Troubleshooting

- **No NVIDIA readings:** check that `nvidia-smi` works. Mittari uses the same library,
  `libnvidia-ml.so.1`.
- **Graphics card shown by PCI ID instead of name:** install `hwdata`.
- **No motherboard fans or voltages:** load the right sensor driver (`sensors-detect` can
  tell you which one).
- **Per-app GPU memory shows "–" on NVIDIA:** the driver doesn't report it for some
  programs, especially on Wayland.
- **Intel GPU usage only counts your own programs:** the kernel only shares other users'
  GPU counters with root.

For a bug report, run `mittari --dump`. It prints everything Mittari reads as JSON, without
opening a window, so the output can be attached to an issue.

## Development

```
src/             C++: data collection and the graph item
  systemmonitor  CPU, memory, disks, network, history; the main data source for QML
  processmodel   the process list (/proc), sorting, tree, actions
  gpus, nvml     GPUs: NVML, amdgpu, i915/xe and DRM fdinfo
  sensors        hwmon chips
  graph          live graphs drawn in Qt's scene graph
  colorscheme    wallpaper colours (OKLCH)
qml/             the interface: pages, cards and controls; Theme.qml holds colours and sizes
data/            app icon
```

To try hardware you don't have, point Mittari at a fake tree: `MITTARI_SYSFS=/path`
puts a fake `/sys` in front of the GPU and sensor paths, and `MITTARI_PROC=/path` a fake
`/proc` for GPU usage counters.

`MITTARI_SNAPSHOT=out.png` (with `MITTARI_SNAPSHOT_DELAY=ms`) saves a picture of the window
and quits, which is useful for checking layout changes.
