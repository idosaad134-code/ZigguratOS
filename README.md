# ZigguratOS

**A Linux desktop in 16 colours that runs from a USB stick.** It looks like a computer from 1990, but it has WiFi, sound and Firefox, and it plays YouTube. It comes with its own apps, its own programming language and its own game maker.

Inspired by [TempleOS](https://templeos.org/), the operating system that Terry A. Davis wrote on his own.

![The ZigguratOS desktop in the Babylon colours: a program running, a painting of the Ishtar Gate, the system monitor, and the right-click menu](docs/images/desktop.png)

### [⬇ Download ZigguratOS 2.0 "Uruk"](../../releases/latest)

Your computer isn't changed: ZigguratOS starts from the stick, keeps your files on the stick, and switches the disks inside your PC to read-only while it runs.

## New in 2.0

- **A real desktop:** icons you can drag, right-click menus, four workspaces, windows that snap to the edges, messages in the corner
- **Six colour themes** and nine painted wallpapers. Everything changes at once, even open terminals
- **15 new apps**, drawn pixel by pixel: files, writing, paint, pictures, music, clock, archives, system monitor, settings and more
- **[Ziggurat Script](docs/ZIGGURAT-SCRIPT.md)**, a small programming language, with an editor to write and run programs
- **Ur Maker:** draw your own pictures, build levels, press Play
- **Tablet Market** and the package manager **[ZPM](docs/ZPM.md)**: games and apps, and big programs like LibreOffice and GIMP
- **Safer:** a password for your files (encryption), a firewall, backups, a recovery menu, a login screen for several people

## Pictures

| | |
|:---:|:---:|
| ![Files](docs/images/scribe.png)<br>**Scribe**, your files | ![Ziggurat Studio](docs/images/studio.png)<br>**Ziggurat Studio**, write a program and press F5 |
| ![Paint](docs/images/pigment.png)<br>**Pigment**, paint in 16 colours | ![Game maker](docs/images/ur-maker.png)<br>**Ur Maker**, make your own game |
| ![System monitor](docs/images/watchtower.png)<br>**Watchtower**, what the PC is doing | ![Settings](docs/images/control.png)<br>**Temple Control**, all settings |
| ![App store](docs/images/market.png)<br>**Tablet Market**, more apps and games | ![Royal Game of Ur](docs/images/ur-game.png)<br>The **Royal Game of Ur**, 4500 years old |
| ![YouTube in Firefox](docs/images/web.png)<br>**Firefox** with YouTube | ![Login screen](docs/images/login.png)<br>The login screen |
| ![The first menu](docs/images/boot-menu.png)<br>The first menu | ![Starting up](docs/images/first-start.png)<br>Starting up |

![The six colour themes](docs/images/themes.png)

<p align="center">Temple, Babylon, Clay tablet, Night of Ur, Amber and Green screen</p>

## The apps

| App | What it does |
|---|---|
| **Scribe** | Files and folders, with a trash |
| **Nisaba** | Write and edit text, also Hebrew from right to left |
| **Ziggurat Shell** | The terminal, with a `C:/Home>` prompt |
| **Pigment** | Paint. Opens any photo and turns it into 16 colours |
| **Seer** | Look at pictures, in full colour or in 16 |
| **Lyre** | Play music, with a lyre whose strings move |
| **Utu** | Clock, world clock, calendar, stopwatch, timer |
| **Abacus** | Calculator, science, graphs |
| **Seal** | Open and make ZIP and TAR files |
| **Ziggurat Studio** | Write programs in Ziggurat Script |
| **Ur Maker** | Make games |
| **Tablet Market** | Get more apps |
| **Caravan** | Send files to another ZigguratOS PC in the same network |
| **Ark** | Backups |
| **Watchtower** | Processor, memory, programs, logs, disk health, hardware |
| **Temple Control** | All settings, in the style of an old BIOS |
| **Enki** | About this PC, and a test of all its parts |

And **Firefox**, a video player, WiFi, sound, volume keys, USB sticks, screenshots. The names come from ancient Mesopotamia: Nisaba was the goddess of writing, Utu the god of the sun.

**Drivers:** Intel, AMD and NVIDIA graphics (GTX 16 series, RTX and newer). **Works with Secure Boot on**, and on older PCs without UEFI. `sudo apt install` works too, because it's built from Ubuntu 26.04 packages.

---

# How to install it

**You need**

- a PC with a 64-bit Intel or AMD processor and at least 2 GB of memory (4 GB is better)
- a USB stick of 8 GB or more. **Everything on it gets erased**

### Step 1. Download

Get `ZigguratOS-2.0.iso` from the [releases page](../../releases/latest). It's about 1.4 GB.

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

A short tour opens by itself. It asks for your **time zone**, your **keyboard language** and your favourite **colours**, and helps you with the **WiFi**.

- **WiFi later:** click it in the top right corner, choose your network and type the password. It's remembered.
- **No sound?** Click the volume in the top bar, then click the speakers or headphones you use.

That's it. Press the **Win** key for the menu, and just type to find anything.

### Coming from 1.0?

A new version needs a freshly written stick, and that erases it. Copy your files to another stick first (open **Files**, or use Firefox to put them online).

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
VBoxManage convertfromraw ZigguratOS-2.0.iso ZigguratOS.vdi --format VDI
VBoxManage modifymedium disk ZigguratOS.vdi --resize 32768
```

For a bigger screen, right-click the desktop and choose **Screen size**.

---

# Using it

| Key | What it does |
|---|---|
| **Win** | The menu. Type to find apps, programs and files |
| **Win + 1 2 3 4** | The four desktops. With Shift, the window comes along |
| **Win + arrows** | Half screen, full screen |
| **Win + E / T / W / I** | Files, terminal, Firefox, settings |
| **Win + L** | Lock the screen |
| **Win + D** | Show the desktop |
| **Alt + Tab**, **Alt + F4** | Next window, close the window |
| **Alt + Shift** | Next keyboard language |
| **PrtSc** | Picture of the screen, saved in Pictures |
| **Ctrl + Alt + Del** | Turn off or restart |
| **Right-click** | Works on the desktop, on files and on the bars |

Type `help` in Ziggurat Shell for the commands. Some examples:

```
web youtube.com        open a site
zs hello.zs            run a Ziggurat Script program
zpm install twice      get a game from the Tablet Market
calc 1920*1080         do a sum
play song.mp3          music and videos
update                 get the newest Firefox and fixes
```

## Your first program

Open **Ziggurat Studio**, type this and press F5:

```
WINDOW(160, 100, "Stars");
LIST stars = [];
REPEAT 60 { PUSH(stars, [RAND(160), RAND(100), RAND(1, 3)]); }
WHILE OPENED() {
    CLS(BLACK);
    FOR s IN stars {
        s[0] = (s[0] + s[2]) % 160;
        PIXEL(s[0], s[1], WHITE);
    }
    SHOW();
}
```

The whole language is explained in [one page](docs/ZIGGURAT-SCRIPT.md).

## Keeping your files private

ZigguratOS signs in by itself and has no password at first, so anyone who has the stick can read it. To change that:

- **Temple Control, Safety, Protect saved files** encrypts everything you save. You type the password at every start. If you forget it, nobody can help you.
- **Temple Control, People** gives everybody their own desktop with a password.

# If something goes wrong

| What you see | What to do |
|---|---|
| The screen stays black after the first menu | Restart and choose **Start with safe graphics** |
| The stick isn't in the boot list | Try another USB port, best one on the back of the PC |
| "Security Violation" | Turn off Secure Boot in the BIOS settings, and turn it back on afterwards. If your Windows drive uses BitLocker, save its recovery key first |
| "No WiFi card found" | Shut down, unplug the PC for 10 seconds, and start again |
| "Nothing is saved this time" in the terminal | It says why. Usually the stick is full or write-protected |
| An app or the desktop acts strangely after a change | Restart and choose **Recovery**. You can start with fresh settings, repair the stick or put a backup back. Your files stay |
| Something else | Type `report` and attach `Report.txt` to an [issue](../../issues) |

**How well is it tested?** In virtual PCs with old and new hardware ([the list](docs/TESTING.md)), with BIOS, UEFI and Secure Boot. Version 2.0 hasn't been tried on real computers yet, so yours may be one of the first. Choose **Test this PC** in the first menu and [tell us how it went](../../issues/new?template=hardware.yml), good or bad: that helps a lot.

---

# How it works

- A small [start-up script](overlay/etc/initramfs-tools/scripts/ziggurat) runs from memory. It finds the stick, sets every other disk to read-only, mounts the compressed system, and puts a save area on top of it.
- [`zigui`](ui/) is one small C program (plain Xlib, no toolkit) that contains the whole desktop and all apps. Everything is drawn in 16 colours at a half, a third or a quarter of the screen's resolution and then enlarged, so pixels stay sharp on any screen.
- Windows are moved around by xfwm4, with [borders](theme/mktheme.py) drawn from the same pixel letters.

There are drawings of all this in **[How ZigguratOS works inside](docs/ARCHITECTURE.md)**.

| Folder | What's in it |
|---|---|
| `ui/` | The desktop, the apps and Ziggurat Script, in C |
| `overlay/` | Settings, commands and start-up scripts that go into the system |
| `market/` | The Tablet Market: list, packages and their source |
| `fs/` | [TabletFS](docs/TABLETFS.md), a small file system that never forgets |
| `theme/`, `art/` | Colours, letters, icons, borders, sounds, mouse pointers |
| `boot/` | The first menu |
| `build/` | The build steps |
| `tests/` | Starts it in virtual PCs and uses it like a person would ([how](docs/TESTING.md)) |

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
- The classic pixel font is **Px IBM CGA** from the [Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/) by VileR, [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- The rules of the **Royal Game of Ur** were read from a clay tablet by Irving Finkel of the British Museum.
- The video in the picture is *Big Buck Bunny*, © Blender Foundation, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/).
