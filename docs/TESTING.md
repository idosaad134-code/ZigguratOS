# How ZigguratOS is tested

## By itself, on every change

[GitHub runs these](../.github/workflows/check.yml): the desktop compiles without a warning, Ziggurat Script gives the right answers and the right error messages, every example program and game is free of mistakes, the demo game can be finished, the calculator is right, TabletFS survives crashes, and the market's list matches its packages.

## In virtual PCs

`tests/vm.py` starts the finished image in a virtual PC (QEMU) and uses it like a person would: it looks at the screen, presses keys and moves the mouse. Next to the stick there is always a pretend Windows disk, and after every test it's compared byte by byte.

```
./build.sh
./run.sh bash /src/tests/all-vms.sh              everything, three at a time
./run.sh bash /src/tests/all-vms.sh use web      only some
```

| Test | What happens |
|---|---|
| `first`, `setup` | The very first start, the welcome tour, time zone and keyboards |
| `save` | Files and settings survive a restart and a power cut |
| `protect` | Encryption: switching it on, a wrong password, a new one, a power cut, switching it off |
| `people` | A second person, the login screen, the lock screen, closed folders |
| `devices` | Volume keys, screenshots, USB sticks, music, the crash window |
| `cut` | The power fails four times while the stick prepares itself; it must still save files afterwards |
| `battery` | A pretend battery: in use, almost empty with a warning, charging |
| `use` | Two keyboard languages, writing, four desktops, video, updates |
| `web` | A YouTube video in Firefox, and whether its sound comes out |
| `wifi` | A simulated radio and router: wrong password, right password |
| `caravan` | Two PCs on one cable send each other a file |
| `ark` | Backup, disaster, restore |
| `modes`, `safe`, `cd`, `fat`, `bios`, `two` | Test and recovery menus, safe graphics, a disc, a stick made by copying files, an old PC, two graphics chips |
| `matrix` | Six PCs with different hardware, see below |

The six PCs of `matrix`:

| | Start | Processor | Memory | Screen | Network | Sound |
|---|---|---|---|---|---|---|
| Old PC | BIOS | Core i7 from 2008 | 1.2 GB | 1024 x 768 | Realtek 8139 | AC'97 |
| Laptop size | UEFI | Ryzen 5 | 1.5 GB | 1366 x 768, Virtio | Virtio | Intel HDA |
| Wide | UEFI | Skylake | 1.5 GB | 1920 x 1200, Virtio | VMXNET3 | Ensoniq ES1370 |
| Big | UEFI | EPYC | 2.2 GB | 3840 x 2160 | Intel e1000 | USB |
| Small | UEFI, Secure Boot | Ryzen 5 | **1 GB** | 1280 x 800 | Intel 82576 | Intel HDA |
| Alone | UEFI, Secure Boot | Ryzen 5 | 1.2 GB | 1600 x 900 | none | Intel HDA |

It also runs in VirtualBox 7.2 on Windows, with BIOS and with UEFI, from a disc image and from a virtual hard disk: 24 starts in a row without a single hang. VirtualBox's clocks need some [special settings](../boot/grub.cfg) for that, and the first menu sets them by itself.

`tests/ui.sh` is much faster and doesn't need a virtual PC: it starts the desktop on an invisible screen and runs lists of steps (`tests/*.steps`), with the compiler's memory checker switched on. It also plays every game in the market for a moment.

## On real computers

This is where your help counts. Choose **Test this PC** in the first menu, or **Enki, Test it** on the desktop, and [tell us how it went](../../../issues/new?template=hardware.yml).

| PC | Result |
|---|---|
| *Yours?* | |
