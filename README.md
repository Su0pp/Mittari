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
- Refresh every 0.5 / 1 / 2 / 5 s (remembered); pause with the button or **Space**.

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
