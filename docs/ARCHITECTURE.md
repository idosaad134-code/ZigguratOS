# How ZigguratOS works inside

ZigguratOS is Linux with a desktop of its own on top. The kernel, the drivers and Firefox come from Ubuntu and Mozilla. Everything you see is made here: the start-up, the desktop, the apps, the programming language and the package manager.

- [From power on to desktop](#from-power-on-to-desktop)
- [Where your files go](#where-your-files-go)
- [The desktop](#the-desktop)
- [How a window is drawn](#how-a-window-is-drawn)
- [Colours and letters](#colours-and-letters)
- [Ziggurat Script](#ziggurat-script)
- [Packages](#packages)
- [Security](#security)

## From power on to desktop

```mermaid
flowchart TD
    A[PC starts from the stick] --> B[GRUB: the first menu]
    B -->|Start| C[Linux kernel + a small system in memory]
    B -->|Test this PC| C
    B -->|Recovery| C
    C --> D[scripts/ziggurat]
    D --> D1[find the stick]
    D1 --> D2[switch every other disk to read only]
    D2 --> D3[mount the compressed system]
    D3 --> D4[open the save area, ask for the password if there is one]
    D4 --> E[systemd]
    E --> F{which start?}
    F -->|normal| G[greetd: signs in, or shows the login screen]
    F -->|test| H[test-menu]
    F -->|recovery| I[recovery-menu]
    G --> J[ziggurat-start: starts the screen, tries 3 ways]
    J --> K[ziggurat-session: background, bars, windows, sound]
```

| Step | File |
|---|---|
| First menu | `boot/grub.cfg` |
| Temple that builds itself | `overlay/etc/initramfs-tools/scripts/init-top/ziggurat-banner` |
| Finding the stick, saving, encryption | `overlay/etc/initramfs-tools/scripts/ziggurat` |
| Test and recovery | `overlay/usr/local/lib/ziggurat/test-menu`, `recovery-menu` |
| Starting the screen | `overlay/usr/local/bin/ziggurat-start` |
| The session | `overlay/usr/local/bin/ziggurat-session` |

The disks inside the PC are switched to read only (`blockdev --setro`) before anything else touches them, and a udev rule does the same for disks that show up later. The tests compare a pretend Windows disk byte by byte after every run.

## Where your files go

The system itself is one compressed file that never changes. Whatever you change lands in a second layer on top.

```mermaid
flowchart BT
    S[system.squashfs<br/>compressed, read only] --> O[what you see: /]
    C[changes/<br/>on the stick] --> O
    subgraph stick [The save area on the stick]
        C
    end
```

The very first start makes the save area in the empty space of the stick. It's formatted first and entered in the partition table afterwards, so switching the PC off halfway does no harm: the next start simply begins again.

With a password (Temple Control, Safety), the second layer moves into an encrypted container (LUKS2, Argon2id) on the same stick:

```mermaid
flowchart LR
    P[ZIGSAVE partition] --> L[save.locked<br/>LUKS2 container] --> D["/dev/mapper/zigsave"] --> C[changes/]
```

Switching this on happens at the next start, before anything uses the files: the container is made, everything is copied and counted, and only then are the old files deleted. If the power goes away in between, the old files are still there and it starts over.

## The desktop

There is no GTK or Qt in our own windows. One small C program, `zigui`, contains every part. Each part runs as its own process, so if one crashes, the rest keeps going.

```mermaid
flowchart LR
    X[X server] --- W[xfwm4<br/>moves windows, draws borders]
    X --- D[zigui desk<br/>background, icons]
    X --- B[zigui bar<br/>top line, task bar, keys]
    X --- N[zigui notes<br/>messages]
    X --- A[zigui scribe, pigment, ...<br/>one process per window]
    B -->|starts| A
    N ---|D-Bus| F[Firefox and others]
    S[(settings file)] --- D & B & A
```

| File in `ui/` | What it is |
|---|---|
| `z16.c` | The toolkit: windows, 16 colours, letters, icons, themes, running programs |
| `kit.c` | Buttons, sliders, text fields, menus, questions, the file window |
| `doc.c` | The text editor inside Nisaba and Studio |
| `bidi.c` | Where letters stand in Hebrew, which runs from right to left |
| `pic.c` | Loading pictures, dithering to 16 colours, the painted backgrounds |
| `wm.c` | Talking to other windows, files, the trash |
| `desk.c` `bar.c` `menu.c` `notes.c` `still.c` | The desktop, the bars, the menu, messages, full-screen parts |
| `zs.c` `zsapi.c` | Ziggurat Script |
| the rest | One file for each app |

Settings are plain `name=value` lines in `~/.config/ziggurat/settings`. Any program can change them with `zigui conf set name value`; all open windows hear about it at once through a property on the root window.

When something crashes, the kernel calls `/usr/local/lib/ziggurat/crashed`. It writes one line into `/var/log/ziggurat-crashes` and opens the "A tablet broke" window.

## How a window is drawn

Windows are drawn at a half, a third or a quarter of the real resolution, one byte per pixel, and then enlarged. That keeps every pixel sharp on every screen.

```mermaid
flowchart LR
    A[event: key, mouse, clock] --> B[the part draws its whole window<br/>into a small picture of colour numbers]
    B --> C[z_present compares it with the last one]
    C -->|only changed rows| D[colour numbers become real colours,<br/>each pixel 2, 3 or 4 times as big]
    D --> E[screen]
```

The toolkit works in "immediate mode": `button(x, y, "Save", ...)` draws the button and says whether it was clicked in the same call. There are no widget objects to keep in sync.

Colour numbers: 0-15 are the window colours of the theme, 16-31 its picture colours, 32-47 the real VGA colours (for painting), 48 and 49 the chosen line in a list, 50 means see-through.

## Colours and letters

```mermaid
flowchart TD
    P[theme/palettes.py] --> H[themes.h: our windows]
    P --> M[mktheme.py: window borders, one set per theme and size]
    P --> T[a small text file with all colours]
    T --> R[recolour: rewrites style sheets]
    R --> F[Firefox] & G[GTK programs] & X[terminals, also those that are open]
```

To add a theme, add it to `theme/palettes.py`: 16 colours for windows, 16 for pictures, and two for the chosen line. Everything else follows.

There are two fonts: **Px IBM CGA**, from old PCs, and **Uruk**, drawn for ZigguratOS in `art/uruk.py`. The icons are text too: `art/icons2.py`.

## Ziggurat Script

`zs.c` reads a program in three steps: text to words (`scan`), words to a tree (`stmt`, `expr`), and then it walks the tree (`run`, `eval`). Variables get a number while reading, so running doesn't look up names. Values count how often they are used and are freed when nobody needs them any more. The guide is in [ZIGGURAT-SCRIPT.md](ZIGGURAT-SCRIPT.md).

Ur Maker writes games as Ziggurat Script: your pictures and levels, followed by [`engine.zs`](../overlay/usr/local/share/ziggurat/ur/engine.zs).

## Packages

```mermaid
sequenceDiagram
    participant U as You
    participant M as Tablet Market
    participant Z as zpm
    participant G as market/ in this repository
    U->>M: Get it
    M->>Z: zpm install twice
    Z->>G: index.txt (once a day)
    Z->>G: twice-1.0.zpk
    Z->>Z: compare the SHA-256 sum
    Z->>U: a new line in the MENU
```

How to make one: [ZPM.md](ZPM.md).

## Security

- **Disks inside the PC** are read only from the first second.
- **Firewall** (`nftables`): nobody on the network can open a connection to this PC. Caravan opens its door only while its window is open.
- **Start-up** works with Secure Boot on: Microsoft's signature covers Ubuntu's shim, which checks GRUB, which checks the kernel.
- **Saved files** can be encrypted (LUKS2). **People** can have passwords, and their folders are closed to each other.
- The first person can use `sudo` without a password, because the stick is made for one owner. Set a login password and protect the files if others can reach it.
