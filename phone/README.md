# ASUS ZenFone 3 Deluxe (ZS570KL / Z016S): mainline Linux 7.4 without a screen

This branch is Linux 7.4 plus 15 changes for the ASUS ZenFone 3 Deluxe (ZS570KL / Z016S). This folder holds everything else that is needed to run it: configuration, build, install and rescue scripts, the services that keep the phone safe, and the tools for its cameras, light, speakers, microphones and flashlight. The screen of the test phone is broken, so **the screen and touch are not supported here**.

Works: Wi-Fi, Bluetooth, both cameras (rear without autofocus), flashlight, stereo sound, both microphones, vibration, notification light, buttons, GPU, battery limit, network to a computer over USB-C.

**Warning:** speeds, voltages and limits were measured on one single phone. Another one of the same model may need higher values: wrong ones crash it or give wrong results. The voltage tables in `modules/lowvolt/lowvolt.c` belong to the chips of two single phones. Replace them with the values of your own chip (`modules/lowvolt/fuse2.py` reads them), and do not install `lowvolt` before that: the guard loads it by itself. Everything here is at your own risk.

## What is in here
| | |
|---|---|
| `config`, `build.sh`, `pack.sh` | Kernel configuration, build, boot image. Images too big for this bootloader are refused |
| `ramboot.sh`, `install-boot.sh` | Start a kernel from RAM over USB, install one over SSH with a check of what was written |
| `zs570kl-guard` | Service for heat, clock fix, low voltage, battery held at 45-50%, clean shutdown when empty |
| `tools/` | `node-hw`: the commands `flashlight`, `capture`, `led`, `mic`, `speaker`, `vibrate`. `node-ui`: status light and buttons. `node-status`: state of the phone as JSON |
| `camera/` | `snap` takes raw pictures on the phone, `raw2png.py` turns them into PNG. `mkfw.py` makes the program for the lens stabiliser |
| `phone-sound`, `asound.conf` | Start the sound chip, stereo with earpiece and loudspeaker |
| `modules/` | Own kernel modules: `kryo_acd` (clock fix), `lowvolt` (CPU voltage below 0.85 V), `hangguard` (restart after a freeze), `chgstart` (charger), `gpuload` (GPU load), `hangtest` (freezes the phone on purpose) |
| `btop/` | btop with the load of the Adreno GPU. `install.sh` expects a `btop` built with the patch next to it |
| `rootfs/`, `install.list`, `phone-sync` | Settings and services, and the script that installs them or compares them with the phone |
| `tests/`, `gpu-voltage/`, `hangtest/`, `ram-mod/` | Undervolt, speed and stability tests with results. The scripts expect their programs and data in `/root` or `/root/tt` on the phone |
| [PERFORMANCE.md](PERFORMANCE.md) | Measured results |

## Build and install
Needs clang/LLVM, make, bison, flex, bc, openssl headers, `mkbootimg`, python3, and an unlocked bootloader. **First copy all partitions with calibration data off the phone** (`modemst1`, `modemst2`, `fsg`, `persist` and others: nobody can replace them).
1. `cp device.env.example device.env` and fill it in. Add the phone to `~/.ssh/config`.
2. `./build.sh`
3. Put Debian 13 on the `userdata` partition, with your SSH key for `root`, your Wi-Fi, and the firmware below in `/lib/firmware`.
4. `./ramboot.sh IMAGE` starts the kernel once without writing anything. `./install-boot.sh IMAGE` installs it over SSH. Copy `modroot/lib/modules` to the phone.
5. `./phone-sync install`, copy `tools/` to the phone and run `node-hw-setup.sh DIR` there, then enable the services with `systemctl enable`.

The steps on the phone were done by hand over several days and have not been repeated from zero with this list.

## Hardware commands
```
flashlight on [PERCENT] [SECONDS]      capture front|rear [flash] [full] FILE.jpg
led COLOUR [SECONDS]                   mic SECONDS [FILE.wav]
speaker FILE [PERCENT]                 vibrate [SECONDS] [TIMES]
```
Run one without arguments for its help. Light: a short blink every 2 s means the system runs, red means battery below 15%. Hold power for 3 s: clean shutdown.

## Firmware
Vendor firmware may not be shared here. Take it from your own phone's Android partitions or from linux-firmware, into `/lib/firmware`:
- `qcom/msm8996/zs570kl/`: `adsp.*`, `a530_zap*` (signed for this phone), and `qcom/a530_*.fw`, `a530v3_gpmu.fw2` (GPU)
- `brcm/brcmfmac4359c-pcie.*` (Wi-Fi with its settings file), `brcm/BCM4359C0.hcd` (Bluetooth), `regulatory.db*`

## Known limits
- **No rear autofocus:** the lens stays at one distance
- Heat limits long loads: with all CPU cores and the GPU busy the CPU falls to about 0.8-1.0 GHz. Use airflow
- After a restart the charger input can stay off although a charger is connected; the guard reconnects USB-C after a minute
- The battery gauge reads too little after running empty. `zs570kl-guard` then estimates the charge from the voltage
- Bluetooth uses the chip's default address, the same on every such chip. USB Ethernet adapters not tested

## Things that reset or stop the phone
- Reading all of `/sys/bus/nvmem/devices/qfprom0/nvmem`: locked rows reset it. The rows in `modules/lowvolt/fuse2.py` are safe
- CPU below 600 MHz with the droop detector off (`kryo_acd` removes those speeds), or switching the detector off during start-up
- CPU voltage below 850 mV without `lowvolt`
- A kernel larger than about 31 MB: the bootloader overwrites it with the device tree
- kexec
- The stock clock step of the firmware (SMC `0xC4000020`)

## Licence
GPL-2.0 like the kernel. `btop/btop-adreno.diff` changes [btop](https://github.com/aristocratos/btop) and has its licence, Apache-2.0.
