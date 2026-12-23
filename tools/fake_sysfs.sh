#!/bin/sh
# Builds a fake /sys in /tmp/fakesys for trying hardware you don't have:
# an AMD RX 7900 XTX, Intel UHD 770, common sensor chips, a laptop battery,
# a charger, a wireless mouse and a RAPL power meter.
# or in the folder given. Use it with:  MITTARI_SYSFS=/tmp/fakesys ./build/mittari
R=${1:-/tmp/fakesys}; rm -rf $R; S=$R/sys
mkdir -p $S/class/drm $S/class/hwmon $S/bus/pci/drivers/amdgpu $S/bus/pci/drivers/i915
w() { mkdir -p "$(dirname "$1")"; printf '%s\n' "$2" > "$1"; }

# AMD dGPU
A=$S/devices/pci0000:00/0000:00:01.0/0000:03:00.0
w $A/vendor 0x1002; w $A/device 0x744c
ln -s $S/bus/pci/drivers/amdgpu $A/driver
w $A/gpu_busy_percent 37; w $A/mem_busy_percent 12
w $A/mem_info_vram_used 3221225472; w $A/mem_info_vram_total 25753026560
w $A/mem_info_gtt_used 268435456; w $A/mem_info_gtt_total 16777216000
w $A/current_link_speed "16.0 GT/s PCIe"; w $A/current_link_width 16
w $A/max_link_speed "16.0 GT/s PCIe"; w $A/max_link_width 16
printf '0: 500Mhz\n1: 1800Mhz *\n2: 2500Mhz\n' > $A/pp_dpm_sclk
printf '0: 96Mhz\n1: 456Mhz\n2: 1249Mhz *\n' > $A/pp_dpm_mclk
H=$A/hwmon/hwmon5
w $H/name amdgpu; w $H/temp1_input 52000; w $H/temp1_label edge; w $H/temp2_input 61000; w $H/temp2_label junction
w $H/temp3_input 58000; w $H/temp3_label mem; w $H/power1_average 87000000; w $H/power1_cap 303000000
w $H/fan1_input 1180; w $H/pwm1 92; w $H/pwm1_max 255; w $H/freq1_input 1800000000; w $H/freq2_input 1249000000
mkdir -p $S/class/drm/card1; ln -s $A $S/class/drm/card1/device
ln -s $H $S/class/hwmon/hwmon5

# Intel iGPU
I=$S/devices/pci0000:00/0000:00:02.0
w $I/vendor 0x8086; w $I/device 0xa780
ln -s $S/bus/pci/drivers/i915 $I/driver
mkdir -p $S/class/drm/card0; ln -s $I $S/class/drm/card0/device
w $S/class/drm/card0/gt_act_freq_mhz 350; w $S/class/drm/card0/gt_RP0_freq_mhz 1650

# CPU
C=$S/devices/platform/coretemp.0/hwmon/hwmon1
w $C/name coretemp
w $C/temp1_input 48000; w $C/temp1_label "Package id 0"; w $C/temp1_crit 100000
i=2; for c in 0 4 8 12 16 20 24 28 32 33 34 35; do w $C/temp${i}_input $((40000 + i*900)); w $C/temp${i}_label "Core $c"; w $C/temp${i}_crit 100000; i=$((i+1)); done
ln -s $C $S/class/hwmon/hwmon1

# Intel's "slowed down by heat" counters; raise package_throttle_count to see it happen
for c in $(seq 0 $(($(nproc) - 1))); do T=$S/devices/system/cpu/cpu$c/thermal_throttle
  w $T/core_throttle_count 41; w $T/package_throttle_count 128
  w $T/core_throttle_total_time_ms 5200; w $T/package_throttle_total_time_ms 17400; done

# NVMe
N=$S/devices/pci0000:00/0000:00:06.0/0000:02:00.0/nvme/nvme0
w $N/model "Samsung SSD 990 PRO 2TB"
w $N/hwmon2/name nvme; w $N/hwmon2/temp1_input 41850; w $N/hwmon2/temp1_label Composite; w $N/hwmon2/temp1_crit 84850
w $N/hwmon2/temp2_input 41850; w $N/hwmon2/temp2_label "Sensor 1"; w $N/hwmon2/temp3_input 48850; w $N/hwmon2/temp3_label "Sensor 2"
ln -s $N/hwmon2/.. $N/hwmon2/device 2>/dev/null; rm -f $N/hwmon2/device; ln -s $N $N/hwmon2/device
ln -s $N/hwmon2 $S/class/hwmon/hwmon2

# Motherboard (nct6798): some unconnected inputs
M=$S/devices/platform/nct6775.656/hwmon/hwmon3
w $M/name nct6798
w $M/temp1_input 34000; w $M/temp1_label SYSTIN; w $M/temp2_input 45500; w $M/temp2_label CPUTIN
w $M/temp3_input 127000; w $M/temp3_label AUXTIN0; w $M/temp4_input -62000; w $M/temp4_label AUXTIN1
w $M/temp5_input 0; w $M/temp5_label "PCH_CHIP_TEMP" # reads 0: shown as N/A
w $M/fan1_input 0; w $M/fan2_input 912; w $M/fan3_input 0; w $M/fan6_input 1543
w $M/in0_input 1032; w $M/in0_label Vcore; w $M/in1_input 1008; w $M/in4_input 3344; w $M/in4_label "+3.3V"
ln -s $M $S/class/hwmon/hwmon3

# DDR5 modules
for k in 4 6; do D=$S/devices/i2c/$k-0051/hwmon/hwmon$k; w $D/name spd5118; w $D/temp1_input $((36000 + k*250)); w $D/temp1_crit 85000; ln -s $D $S/class/hwmon/hwmon$k; done

# Wi-Fi
F=$S/devices/wifi/hwmon/hwmon7; w $F/name iwlwifi_1; w $F/temp1_input 39000; ln -s $F $S/class/hwmon/hwmon7
# Laptop battery, charger and a wireless mouse
P=$S/class/power_supply; mkdir -p $P/BAT0 $P/AC $P/hidpp_battery_0
w $P/BAT0/type Battery; w $P/BAT0/scope System; w $P/BAT0/status Discharging; w $P/BAT0/capacity 64
w $P/BAT0/energy_now 36480000; w $P/BAT0/energy_full 57000000; w $P/BAT0/energy_full_design 70000000
w $P/BAT0/power_now 11400000; w $P/BAT0/voltage_now 11850000; w $P/BAT0/cycle_count 412
w $P/BAT0/manufacturer SMP; w $P/BAT0/model_name 5B10W13930; w $P/BAT0/technology Li-poly
w $P/BAT0/charge_control_start_threshold 75; w $P/BAT0/charge_control_end_threshold 80
w $P/AC/type Mains; w $P/AC/online 0
w $P/hidpp_battery_0/type Battery; w $P/hidpp_battery_0/scope Device; w $P/hidpp_battery_0/model_name "MX Master 3"
w $P/hidpp_battery_0/capacity 85; w $P/hidpp_battery_0/status Discharging

# RAPL (processor package energy, µJ); raise energy_uj over time to see power
w $S/class/powercap/intel-rapl:0/energy_uj 1000000; w $S/class/powercap/intel-rapl:0/max_energy_range_uj 262143328850
echo "fake /sys ready in $R"
