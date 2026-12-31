<p align="center">
  <img src="data/mittari.svg" width="96" alt="Mittari icon">
</p>

<h1 align="center">Mittari</h1>

<p align="center">
  A system monitor for Linux in Tokyo Night colours with Material&nbsp;3 Expressive shapes.<br>
  Built with C++, Qt&nbsp;6 and QML.
</p>

<p align="center">
  <a href="https://github.com/Su0pp/mittari/actions/workflows/build.yml"><img src="https://github.com/Su0pp/mittari/actions/workflows/build.yml/badge.svg" alt="Build status"></a>
</p>

![Mittari's overview page](docs/screenshots/overview.png)

Mittari (Finnish for *gauge*) shows what your computer is doing: processor, memory, disks,
network, graphics cards, batteries and every hardware sensor, with live graphs, a process
manager and a page for systemd services.
It reads nearly everything straight from `/proc`, `/sys` and NVIDIA's NVML, without helper daemons,
and it's careful about its own footprint: graphs are drawn directly into Qt's scene graph
and redraw once per sample, and the expensive parts only run while their page is open.

## Features

**Overview.** Processor, memory, graphics, disks, network and battery at a glance, each with
a live graph and the numbers that matter. Choose which cards show, in what order and how
big: compact (one short row), normal or wide.

**Search everything.** Ctrl+K finds pages, open windows, processes, drives and volumes,
network interfaces, graphics cards, sensors, batteries, services and settings, plus actions such as
pausing or switching the power profile. Choosing one opens its page and scrolls to it.

**Processes**
- CPU, memory, disk activity and PID for every process; busy values are highlighted
- Apps shown with their real name and icon from their `.desktop` file, Flatpak apps included
- Gathered by app, with the sum of all its processes (a browser is one row), as a plain list,
  or as a tree. Steam and Wine games get a row of their own instead of adding to their launcher
- Pause, end or kill a whole app at once
- Sort by any column, search (or just start typing), your processes or all users
- Details pane with live CPU and memory graphs, disk I/O, start time, parent, threads,
  program path and full command line
- Pick a window: click any open window to find the process behind it (Hyprland and niri)
- Pause, resume, end or kill; change priority. Other users' processes and raising priority
  ask for permission through polkit (`pkexec`)

**Processor.** Usage history, where the time goes (programs, kernel, waiting for disk,
interrupts), a graph for every thread with Intel performance and efficient cores coloured
apart, cores and caches, frequency range, scaling driver, governor and energy preference,
context switches and interrupts per second, every temperature sensor on the chip, and on
Intel how often it has slowed itself down because of heat.

**Memory.** Usage history, what memory holds (programs, shared, kernel, cache, free),
committed memory, dirty pages and slab, swap devices with zram compression ratio, and zswap.

**Disks.** One card per drive: model, type (NVMe, SSD, HDD, USB), size, temperature,
read and write history, how busy it is, operations per second, totals since boot, and its
volumes, traced through LUKS and LVM to the physical drive. With udisks2 running, each drive
also gets a health check from its SMART data: healthy, keep an eye on it or failing, with the
reasons in plain words, how much of its rated life is used, power-on time and data written.

**Network.** Which programs are using the network, with their download and upload rates and
open connections, and one card per interface: Wi-Fi, Ethernet or VPN, link state and speed,
Wi-Fi signal, IPv4 and IPv6 addresses, traffic history, packets, errors and drops.

**Graphics.** Every GPU in the machine, with a switcher when there's more than one:
- **NVIDIA** (proprietary driver, through NVML): usage, encoder and decoder, video memory,
  temperature, power and limit, fan, core and memory clocks, driver version
- **AMD** (amdgpu): usage, video and shared memory, edge, hotspot and memory temperatures,
  power and cap, fan, clocks
- **Intel** (i915 and xe): usage per engine (3D, video, copy…) from the kernel's DRM usage
  counters, clocks, and on Arc cards temperature, fan and power
- PCIe link speed, and the programs using the GPU with their video memory. Click one to
  jump to it in Processes

**Power.** Battery charge and time left, charge and power-draw history, battery health
(capacity against new), charge cycles and charge limits, and how
its health has changed over the months; the power profile, switchable when
power-profiles-daemon runs; where the power goes (processor package, graphics cards); and the
batteries of wireless mice, keyboards, headsets and controllers. The page only appears when
there's something to show.

**Services.** systemd's services, the system's and your own:
- Search, sort, and filter by running, failed or started at boot
- Start, stop, restart or reload one, and choose whether it starts at boot. System services
  ask for permission through polkit; ones your desktop depends on ask you to confirm first
- Details pane with why it failed in plain words, memory, processor use, main process, what
  starts it, its unit file, and its log, updated live
- The page only appears on systems that run systemd

**Sensors.** Every hwmon chip (processor, graphics, memory modules, NVMe drives,
motherboard, Wi-Fi…) with its temperatures, fans, voltages, power and current, each with a
small history graph. Unconnected motherboard inputs are left out.

**Startup**
- How long the last start of the computer took, split into firmware, boot loader, kernel and
  services, and which services took the longest and held it up
- The programs that start when you log in, each with a switch
- What Hyprland (Lua or the older config) or niri starts from its own config, with the file and line

**Alerts.** A desktop notification when something needs a look, each with its own switch and level:
- A program that keeps the processor busy for minutes (games are left out unless you want them)
- Memory almost full, and what uses the most of it
- The processor or a graphics card staying hot
- A drive almost full, or its SMART health getting worse
- A systemd service that failed, the system's or your own
- Clicking one opens the right page, and the bell at the top lists the latest

**Everywhere**
- Point at a graph for the exact value and time; drag across a stretch to zoom in on it, and
  double-click to go back to live
- Click on a graph of the processor, memory, disks, network or graphics to see which
  programs were using it most at that moment, up to a week back
- Detail pages look back 2, 10 or 30 minutes, an hour, 24 hours or 7 days. What was
  recorded before a restart is still there, with gaps where nothing was recorded
- An optional recorder keeps that history complete while the window is closed
- Refresh every 0.5, 1, 2 or 5 seconds, or pause
- Adjustable scroll speed for the mouse wheel and touchpad
- Colours that follow your wallpaper (from NewShell or hyprpaper), or plain Tokyo Night
- °C or °F; sizes in KB (1024), kB (1000) or KiB; your own warm and hot temperature levels
- Hide pages, overview cards, drives or network interfaces you don't care about
- Keyboard shortcuts for everything (below)

## Requirements

- Linux
- Qt 6.4 or newer: Qt Base (with Qt Network and Qt D-Bus), Qt Declarative (Qt Quick,
  Quick Controls, Quick Layouts, Quick Shapes)
- CMake 3.21 or newer and a C++17 compiler

Optional, at run time:

| Package | For |
| --- | --- |
| `nvidia-utils` (`libnvidia-ml.so.1`) | NVIDIA graphics. Loaded when present; Mittari runs without it |
| `hwdata` | Graphics card names from the PCI ID database |
| `qt6-svg` | The window icon, and SVG app icons in the process list |
| `polkit`, with an authentication agent running | Managing other users' processes, raising priority and changing system services |
| `udisks2` | Drive health (SMART). Most desktops and file managers already use it |
| `slurp` | Clicking a window to pick it in Hyprland. Without it you choose from a list; niri has its own picker |
| `power-profiles-daemon` | Showing and switching the power profile |
| Sensor drivers such as `nct6775` or `it87` | Motherboard sensors (try `sensors-detect` from lm_sensors) |

## Installing on NixOS

The repository is a flake. To try Mittari without installing it:

```sh
nix run https://github.com/Su0pp/mittari/archive/main.tar.gz
```

To install it, add it to the inputs of your system's `flake.nix`:

```nix
inputs.mittari = {
  url = "https://github.com/Su0pp/mittari/archive/main.tar.gz";
  inputs.nixpkgs.follows = "nixpkgs";
};
```

The address is the one of the archive because this repository uses SHA-256, which Nix can't read
through `github:` or `git+https:` yet.

`follows` makes it use the same Qt and graphics libraries as the rest of the system. Pass the
inputs on to your modules (`specialArgs = { inherit inputs; };` in `nixosSystem`), and then in
`configuration.nix`:

```nix
{ inputs, pkgs, ... }:
{
  environment.systemPackages = [
    inputs.mittari.packages.${pkgs.stdenv.hostPlatform.system}.default
  ];

  # Optional, see Requirements above
  services.udisks2.enable = true;               # drive health
  services.power-profiles-daemon.enable = true; # power profiles
  security.polkit.enable = true;                # other users' processes, system services
}
```

With Home Manager, put it in `home.packages` instead. `nix flake update mittari` and a rebuild
bring the latest version; do the same if Nix reports a "NAR hash mismatch" for it, which means
there is a newer one. `hwdata`, Qt SVG and `slurp` come along by themselves.

What's different on NixOS:

- **NVIDIA:** Mittari finds the driver by itself once `services.xserver.videoDrivers` has
  `"nvidia"` in it. The newest drivers have dropped Maxwell, Pascal and Volta cards (such as the
  GTX 900 and 1000 series and the Quadro M and P series). Those need
  `hardware.nvidia.package = config.boot.kernelPackages.nvidiaPackages.legacy_580;`.
- **Services:** whether a system service starts at boot is part of your configuration, so
  Mittari shows it but can't change it. Starting, stopping and restarting work.
- **Startup:** autostart entries and Hyprland configs that Home Manager made are read-only.
  `programs.hyprland.withUWSM = true;` makes Hyprland start autostart entries.
- **Record in the background** works as elsewhere, and keeps working after updates. Install
  Mittari first: with `nix run`, the recorder stops working when Nix cleans up.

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

### NixOS, or anywhere with Nix

```sh
nix develop path:.
```

opens a shell with everything needed for the steps below. `nix build path:.` makes the package
itself, in `result`.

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
`--sensors`, `--power`, `--services`, `--startup` or `--settings`. That's handy for a key binding, for example in Hyprland:

```lua
hl.bind("CTRL + SHIFT + Escape", hl.dsp.exec_cmd("mittari --processes"))
```

`mittari --pick` lets you click a window first, then opens on its process. Esc cancels
without opening anything:

```lua
hl.bind("SUPER + SHIFT + P", hl.dsp.exec_cmd("mittari --pick"))
```

These use Hyprland's Lua config (0.55 and newer).

### Keyboard shortcuts

| Keys | Action |
| --- | --- |
| Ctrl+K | Search everything |
| Ctrl+1 … Ctrl+8 | Overview, Processes, Processor, Memory, Disks, Network, Graphics, Sensors |
| Ctrl+9 | Power |
| Ctrl+0 or Ctrl+, | Settings |
| Ctrl+Tab, Ctrl+Shift+Tab | Next or previous page |
| Ctrl+P | Pause or resume sampling |
| Ctrl+F, or start typing | Search processes, or services on their page |
| ↑ ↓ PgUp PgDn Home End | Move the selection |
| ← → | Collapse or expand in the tree view |
| Delete, Shift+Delete | End or kill the selected process |
| Esc | Clear the search or the selection |
| Ctrl+Q or Ctrl+W | Quit |

### Configuration

Everything is set on the Settings page and saved to `~/.config/mittari/mittari.conf`.

Wallpaper colours use the same engine as Kansio and Kuva. Mittari looks for the source
colour in this order:

1. `$XDG_STATE_HOME/newshell/palette.json`, as `{"source": "#rrggbb"}`
2. `$XDG_STATE_HOME/newshell/wallpapers`, with lines `MONITOR|/path/to/image`
3. `hyprctl hyprpaper listactive`

It watches these files and re-themes as soon as the wallpaper changes.

### History

Mittari keeps one average per minute for every graph. The 24 h and 7 d views show these, and
the shorter ones start with them, so they reach back to before the window was opened (with
less detail than what's measured live). They're saved to
`~/.local/share/mittari/history` every five minutes and when Mittari closes; what's older
than a week is deleted. That's 1 to 8 MB, depending on how many processor threads, drives and
sensors there are. Each battery's health is noted once a day in `battery.csv` in the same
folder and kept for good.

It also keeps the names of the up to six programs that used most of the processor, memory,
disks, network and graphics in each minute, for a click on a graph to show. *Keep a history*
in Settings turns all of this off, and *Delete history* removes it.

Mittari can only record while it runs. **Record in the background** (Settings, History) keeps
the history going without a window: it writes a systemd user service,
`~/.config/systemd/user/mittari-recorder.service`, that runs `mittari --record` from login to
logout and measures every 10 seconds. It leaves graphics cards that are powered down asleep,
skips NVIDIA cards that are set to power down when unused, and doesn't ask hard drives for
their temperature, which could keep them spinning. Switching it off removes the service. After an update,
opening Mittari once restarts the recorder with the new version.

Before uninstalling Mittari, switch the recorder off.

### Alerts

Alerts come while Mittari is open, or always with **Record in the background** on. When both
run, only one of them sends. Set them up in Settings, Alerts, where *Send a test* shows whether
notifications get through; any notification service works (NewShell, mako, dunst, a desktop's
own…).

Everything has to last a while before it counts: half a minute for memory, a minute for heat,
and as long as you choose for a busy program. The same thing is reported again only after it
has been over, and at most every half an hour. A full or failing drive and a failed service are
reported once, also across restarts. *Not for this program* on a notification keeps that
program out from then on; Settings lists those.

## Troubleshooting

- **No "Slowed down by heat" card:** the counters come from Intel's driver, so AMD processors
  don't have them.
- **Programs on the Startup page don't start:** Hyprland doesn't start autostart entries itself.
  Start it through uwsm, run `dex -a` from its config, or put the programs in the config. Mittari
  says so on the page when that's the case.
- **No firmware or boot loader time:** only UEFI computers tell, and only with a boot loader
  that passes it on, such as systemd-boot or a recent GRUB.
- **No alerts:** *Send a test* in Settings says whether something on the desktop shows
  notifications. NVIDIA cards that power down when unused aren't watched by the recorder, only
  while the window is open.
- **Gaps in the 24 h and 7 d views:** nothing was recorded then, because the computer or Mittari
  was off. Turn on *Record in the background* in Settings to record without the window.
- **Memory differs from other tools:** Mittari shows a program's own memory plus its fair
  share of what several programs use together, such as libraries (the kernel calls this PSS).
  The `RES` column of `top` and `htop` counts all of what's shared in every program; the
  difference is listed as *Shared* in the details pane. For other users' programs the kernel
  doesn't tell the fair share, so only their own memory counts.
- **An app has the wrong name or icon:** they come from the menu entry (`.desktop` file) that
  starts the same program. An entry that starts it with arguments, like a game's shortcut,
  only counts when there's no better one.
- **"Programs weren't recorded for this minute":** Mittari wasn't running then, or it was a
  version before 0.12.
- **A sensor says N/A:** it exists but has nothing to measure, such as a motherboard input
  with nothing connected to it (these read exactly 0 °C) or a Wi-Fi card that's switched off.
- **"Nothing is running that can ask for your password":** changing system services needs a
  polkit authentication agent. Desktops start one; on Hyprland and niri you may have to, for
  example `hyprpolkitagent` or `polkit-gnome`.
- **A service's log stays empty:** reading the system's log takes membership of the group
  `systemd-journal` (or `wheel` on many distributions): `sudo usermod -aG systemd-journal $USER`,
  then log in again.
- **No "Pick a window" button:** it needs Hyprland or niri.
- **Picking a window finds the wrong program:** programs that share one process for all their
  windows, such as some terminals and browsers, are found as that one process.
- **No NVIDIA readings:** check that `nvidia-smi` works. Mittari uses the same library,
  `libnvidia-ml.so.1`.
- **Graphics card shown by PCI ID instead of name:** install `hwdata`.
- **No motherboard fans or voltages:** load the right sensor driver (`sensors-detect` can
  tell you which one).
- **Per-app GPU memory shows "–" on NVIDIA:** the driver doesn't report it for some
  programs, especially on Wayland.
- **Intel GPU usage only counts your own programs:** the kernel only shares other users'
  GPU counters with root.
- **No drive health:** it comes from udisks2 (`systemctl status udisks2`). USB drives often
  don't pass SMART through.
- **A program's network use looks low:** only TCP traffic can be measured per program
  without root. UDP, which includes QUIC (used by browsers for many sites), is listed but
  not measured. Other users' programs (system services) are grouped together, and traffic
  within the computer (loopback) is left out.
- **No processor power on the Power page:** most kernels only let root read the RAPL energy
  counter.

For a bug report, run `mittari --dump`. It prints everything Mittari reads as JSON, without
opening a window, so the output can be attached to an issue.

## Development

```
src/             C++: data collection and the graph item
  systemmonitor  CPU, memory, disks, network, history; the main data source for QML
  processtable   all processes (/proc), what they use and which app they belong to
  processmodel   the process list: sorting, filtering, apps and tree, actions
  appindex       names and icons from .desktop files
  appusage       which programs used most in each minute, for a click on a graph
  gpus, nvml     GPUs: NVML, amdgpu, i915/xe and DRM fdinfo
  sensors        hwmon chips
  power          batteries, RAPL, power profiles (D-Bus)
  smart          drive health through udisks2 (D-Bus)
  throttle       heat slowdowns (Intel thermal_throttle counters)
  netapps        per-program network use (sock_diag netlink)
  history        the week on disk behind the 24 h and 7 d views, battery health, the recorder
  startup        the last boot, from systemd, and what starts with the desktop
  autostart      reads and switches .desktop entries, reads Hyprland's and niri's config
  nix            what's different on NixOS
  alerts         desktop notifications, and the rules for when to send one
  systemd        systemd over D-Bus: listing, starting and stopping services
  journal        one service's log, live, through journalctl
  services       the Services page's list, filters and details
  windows        open windows and picking one (Hyprland and niri IPC, slurp)
  graph          live graphs drawn in Qt's scene graph
  colorscheme    wallpaper colours (OKLCH)
qml/             the interface: pages, cards and controls; Theme.qml holds colours and sizes
data/            app icon
tools/           fakes for trying hardware you don't have
```

To try hardware you don't have:

- `tools/fake_sysfs.sh` builds a fake `/sys` with AMD and Intel GPUs, sensor chips, a laptop
  battery and a wireless mouse; run Mittari with `MITTARI_SYSFS=/tmp/fakesys`.
- `MITTARI_PROC=/path` puts a fake `/proc` in front of the GPU usage counters.
- `tools/fake_udisks.py` serves made-up SMART data on the session bus; run Mittari with
  `MITTARI_UDISKS_BUS=session` (instructions at the top of the script).
- `MITTARI_TIMING=1` prints how long starting took, up to the first frame.
- Pages are built when they're first shown and taken down a minute after they're left
  (`qml/PageLoader.qml`), so keep anything that has to last in C++.
- `tools/fake_systemd.py` stands in for systemd after a slow boot, for the Startup page.
- `tools/fake_notifications.py` prints the alerts it's sent and can press their buttons.
  `MITTARI_ALERT_PACE=30` makes the time things have to last 30 times shorter.
- `tools/fake_compositor.py` stands in for Hyprland's or niri's IPC socket, for window
  picking (instructions at the top of the script).
- `MITTARI_NET_LOOPBACK=1` counts traffic within the computer too, for testing per-program
  network use against a local server.

`tools/fake_history.py` fills a history folder with a made-up week (instructions at the top
of the script).

`tools/check_pages.sh build/mittari` opens every page without a screen, against the fake
`/sys`, and fails on any error. GitHub runs it after building on Arch Linux, Fedora and
Ubuntu for every push and pull request (`.github/workflows/build.yml`).

`MITTARI_SNAPSHOT=out.png` (with `MITTARI_SNAPSHOT_DELAY=ms`) saves a picture of the window
and quits, which is useful for checking layout changes.

## License

Mittari is free software: you can redistribute it and/or modify it under the terms of the
[GNU General Public License](LICENSE) as published by the Free Software Foundation, either
version 3 of the License, or (at your option) any later version.

It is distributed in the hope that it will be useful, but without any warranty; without even
the implied warranty of merchantability or fitness for a particular purpose. See the
[LICENSE](LICENSE) file for details.

The icons in `qml/Icons.qml` come from [Material Design Icons](https://pictogrammers.com/library/mdi/)
by Pictogrammers, under the Apache License 2.0.
