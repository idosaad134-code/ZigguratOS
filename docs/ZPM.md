# ZPM and the Tablet Market

The **Tablet Market** is the window, **ZPM** is the command behind it.

```
zpm list               everything there is
zpm search game        look for something
zpm install twice      get it
zpm remove twice       take it away again
zpm upgrade            newer versions of what you have
```

There are two kinds of things: small packages made for ZigguratOS (`.zpk`), and big programs that ZPM gets from Ubuntu.

## Make your own package

1. Make a folder like this:

   ```
   my-game/
     pkg.txt
     files/
       main.zs
       (pictures, levels, anything else)
   ```

2. Write `pkg.txt`:

   ```
   name: my-game
   title: My Game
   version: 1.0
   kind: game
   icon: game
   run: main.zs
   about: One short line about it.
   ```

   | Line | |
   |---|---|
   | `name` | small letters, numbers and `-` |
   | `kind` | `game`, `app` or `tool` |
   | `icon` | one of the names in [`art/icons2.py`](../art/icons2.py) |
   | `run` | what starts: a `.zs` program, a `.ur` game, or any program. Leave it out for things that don't start |

3. Build it and try it:

   ```
   zpm build my-game
   zpm install my-game-1.0.zpk
   ```

You can give the `.zpk` file to friends: opening it in Scribe installs it.

## Put it in the Tablet Market

Add your folder to [`market/src`](../market/src) and send a pull request. The list and the packages are made by [`market/build.sh`](../market/build.sh).

## How it works

- A `.zpk` is a tar file packed with zstd. ZPM refuses packages with links or device files in them.
- [`index.txt`](../market/index.txt) lists everything with its SHA-256 sum. A download with another sum isn't installed.
- Files go to `/usr/local/share/zpm/<name>`, notes about what is installed to `/var/lib/zpm/<name>`. Nothing else on the system is touched, so removing leaves nothing behind.
- `ZPM_SITE=https://example.com/market zpm update` uses another place.
