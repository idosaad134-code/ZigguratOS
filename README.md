# ZigguratOS

**A Linux desktop in 16 colours that runs from a USB stick.** It looks like a computer from 1990, but it has WiFi, sound and Firefox, and it plays YouTube.

Inspired by [TempleOS](https://templeos.org/), the operating system that Terry A. Davis wrote on his own.

![The ZigguratOS desktop with the menu open and a video playing in Firefox](docs/images/desktop.png)

### [⬇ Download ZigguratOS](../../releases/latest)

Your computer isn't changed: ZigguratOS starts from the stick, keeps your files on the stick, and switches the disks inside your PC to read-only while it runs.

## What's in it

- **Its own desktop**, written from scratch in C: status line, task bar, menu, WiFi, sound, calculator and Snake, all drawn in the 16 classic VGA colours
- **Firefox** with a matching pixel look. Websites themselves look normal
- **WiFi, wired internet, sound**, volume keys, USB sticks, screenshots
- **Drivers** for Intel, AMD and NVIDIA graphics (GTX 16 series, RTX and newer)
- **Files**, a **text editor**, a music and video player, and a terminal with a `C:/Home>` prompt
- **Your files stay**: documents, bookmarks and WiFi passwords are saved on the stick
- **Works with Secure Boot on**, and on older PCs without UEFI
- Room for more: `sudo apt install` works, because it's built from Ubuntu 26.04 packages

## Pictures

| | |
|:---:|:---:|
| ![The first menu](docs/images/boot-menu.png)<br>The first menu | ![Starting up](docs/images/first-start.png)<br>Starting up |
| ![Files](docs/images/files.png)<br>Files | ![Text editor](docs/images/editor.png)<br>Text editor |
| ![WiFi](docs/images/wifi.png)<br>WiFi | ![Speakers and volume](docs/images/sound.png)<br>Speakers and volume |
| ![Calculator and Snake](docs/images/games.png)<br>Calculator and Snake | ![A website in Firefox](docs/images/web.png)<br>A website in Firefox |

---

# How to install it

**You need**

- a PC with a 64-bit Intel or AMD processor and at least 2 GB of memory (4 GB is better)
- a USB stick of 8 GB or more. **Everything on it gets erased**

### Step 1. Download

Get `ZigguratOS-1.0.iso` from the [releases page](../../releases/latest). It's about 1.3 GB.

### Step 2. Put it on the USB stick

**Windows**

1. Download [Rufus](https://rufus.ie) and open it.
2. **Device:** choose your USB stick. Check that it really is the stick.
3. **Boot selection:** click SELECT and choose the ISO file.
4. Click START. If it asks how to write the file, choose **DD Image mode**.
5. Wait for READY. If Windows then says the stick must be formatted, click **Cancel**.

**Mac or Linux**

1. Download [balenaEtcher](https://etcher.balena.io) and open it.
2. Choose the ISO file, choose your USB stick, and click **Flash**.

### Step 3. Start your PC from the stick

1. Leave the stick in and **restart** the PC.
2. Right after the screen goes dark, press the boot menu key again and again:

| PC or mainboard | Key |
|---|---|
| MSI, ASRock | F11 |
| Dell, Lenovo, Acer, Gigabyte | F12 |
| HP | F9 or Esc |
| ASUS | F8 (desktop) or Esc (laptop) |

3. Pick the USB stick. If it's in the list twice, take the one that starts with "UEFI".
4. ZigguratOS starts by itself after 8 seconds. The first start takes a little longer, because it makes room for your files.

You don't have to change anything in the BIOS.

### Step 4. Set it up

1. In the terminal that opens, type `setup` and press Enter. It asks for your **time zone** and your **keyboard language**.
2. **WiFi:** click it in the top right corner, choose your network and type the password. It's remembered.
3. **No sound?** Click the volume in the top bar, then click the speakers or headphones you use.

That's it. Press the **Win** key for the menu.

### Going back to your normal system

MENU, **Turn off**, pull out the stick, and start the PC.

---

# Or try it in VirtualBox

1. In [VirtualBox](https://www.virtualbox.org), click **New**.
2. **ISO Image:** choose the ZigguratOS file. VirtualBox doesn't recognise it, so choose **Linux**, **Ubuntu**, **Ubuntu (64-bit)** yourself.
3. **Base Memory** 4096 MB, **Processors** 4. Leave the rest.
4. **Finish**, then **Start**.

Started like this, nothing is saved when you turn it off. For a machine that keeps your files, turn the ISO into a virtual disk and use that instead of the ISO. (On Windows, `VBoxManage` is in `C:\Program Files\Oracle\VirtualBox`.)

```
VBoxManage convertfromraw ZigguratOS-1.0.iso ZigguratOS.vdi --format VDI
VBoxManage modifymedium disk ZigguratOS.vdi --resize 32768
```

For a bigger screen, type `xrandr -s 1920x1080` in the terminal.

---

# Using it

| Key | What it does |
|---|---|
| **Win** | Menu |
| **Win + arrows** | Half screen, full screen |
| **Win + E / T / W / D** | Files, terminal, Firefox, show the desktop |
| **Alt + Tab** | Next window |
| **Alt + F4** | Close the window |
| **Alt + Shift** | Next keyboard language |
| **PrtSc** | Picture of the screen, saved in Pictures |
| **Ctrl + Alt + Del** | Turn off or restart |

Type `help` in the terminal for the commands. Some examples:

```
web youtube.com        open a site
edit notes.txt         write something. Ctrl+S saves, Ctrl+Q leaves
play song.mp3          music and videos
calc 1920*1080         do a sum
snake                  play Snake
update                 get the newest Firefox and fixes
```

ZigguratOS signs in by itself and has no password, so anyone who has the stick can read what you saved on it.

# If something goes wrong

| What you see | What to do |
|---|---|
| The screen stays black after the first menu | Restart and choose **Start with safe graphics** |
| The stick isn't in the boot list | Try another USB port, best one on the back of the PC |
| "Security Violation" | Turn off Secure Boot in the BIOS settings, and turn it back on afterwards. If your Windows drive uses BitLocker, save its recovery key first |
| "No WiFi card found" | Shut down, unplug the PC for 10 seconds, and start again |
| "Nothing is saved this time" in the terminal | It says why. Usually the stick is full or write-protected |
| Something else | Type `report` and attach `Report.txt` to an [issue](../../issues) |

**How well is it tested?** In virtual PCs with BIOS, UEFI and Secure Boot (QEMU), and in VirtualBox. It hasn't been tested on real hardware yet, so reports are very welcome, good or bad.

---

# How it works

- `boot=ziggurat` runs a small [start-up script](overlay/etc/initramfs-tools/scripts/ziggurat) from memory. It finds the stick, sets every other disk to read-only, mounts the compressed system, and puts a save area on top of it.
- [`zigui`](ui/) is one small C program (plain Xlib, no toolkit) that contains the whole desktop. Everything is drawn in a 16-colour picture at a half, a third or a quarter of the screen's resolution and then enlarged, so pixels stay sharp on any screen.
- Windows are managed by xfwm4 with [borders](theme/mktheme.py) drawn from the same pixel font.
- The background is calculated for your exact screen size when the desktop starts.

| Folder | What's in it |
|---|---|
| `ui/` | The desktop, in C |
| `overlay/` | Settings, commands and start-up scripts that go into the system |
| `theme/`, `art/` | Draws the borders, icons, mouse pointers and boot menu |
| `boot/` | The first menu |
| `build/` | The build steps |
| `tests/` | Starts it in a virtual PC and uses it like a person would |

## Build it yourself

You need Ubuntu, or Windows with WSL and Ubuntu (run it from Git Bash). It downloads about 1.5 GB and needs about 15 GB of space. Everything happens in `/opt/ziggurat-build`; nothing is installed on your system.

```
git clone https://github.com/idosaad134-code/ZigguratOS
cd ZigguratOS
./build.sh
```

Start the result in a virtual PC:

```
./run.sh python3 /src/tests/vm.py /src/tests/vm_first.py
```

The kernel and driver versions are listed in [`build/packages.txt`](build/packages.txt). If Ubuntu has moved on to a newer kernel, change the version there.

# Credits and licences

- **TempleOS** by Terry A. Davis is the inspiration for the look. ZigguratOS contains no TempleOS code and isn't connected to it.
- Built from **Ubuntu** packages. This is not an Ubuntu product, and Canonical has nothing to do with it. The programs keep their own licences; you'll find them in `/usr/share/doc` on the running system, and their source code in Ubuntu's archive (`apt source <name>`).
- **Firefox** is a trademark of the Mozilla Foundation, which isn't connected to this project.
- **NVIDIA's driver** is included unmodified under NVIDIA's own licence.
- The pixel font is **Px IBM CGA** from the [Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/) by VileR, [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- The video in the picture is *Big Buck Bunny*, © Blender Foundation, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/).
