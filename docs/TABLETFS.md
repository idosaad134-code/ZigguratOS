# TabletFS

A small file system that works like a shelf of clay tablets: once something is written, it's never changed or erased. It's a prototype to learn from and play with. It runs as a normal program (FUSE), and the whole thing is [one C file](../fs/tabletfs.c).

```
tabletfs make shelf.tab                 a new shelf
mkdir box
tabletfs mount shelf.tab box            now "box" is a normal folder
fusermount3 -u box                      close it
```

What you get for never erasing anything:

- **You can look into the past.** Every earlier version is still there:

  ```
  tabletfs history shelf.tab /letter.txt
  tabletfs mount shelf.tab box "2026-12-30 14:00"
  ```
- **A crash can't break it.** Only the last record can be incomplete. It's noticed and left out.
- **Damage is noticed.** Every record has a checksum. A damaged file gives an error instead of wrong contents; everything else still works. `tabletfs check shelf.tab` reads it all.

The price: it only grows. `tabletfs compact shelf.tab` writes a new shelf with just the newest version of everything.

## The format

A shelf starts with 16 bytes: `TABLETFS`, the version (1), and four empty bytes. After that comes one record after another, each starting at a multiple of 8 bytes:

| Bytes | |
|---|---|
| 4 | `TBLT` |
| 4 | CRC-32C of the whole record, counted with this field as 0 |
| 2 | kind: 1 name and properties, 2 data, 3 removed |
| 2 | length of the name |
| 4 + 4 + 4 | rights, owner, group |
| 8 + 8 | number of the file, number of the folder it's in |
| 8 + 8 | data: where in the file, and how much |
| 8 | size of the file |
| 8 | time in nanoseconds since 1970 |
| ... | the name, or the data |

Opening a shelf reads all records once and builds a picture of the files in memory. For every piece of a file it remembers where on the shelf the newest version is.

## What it can't do

No hard links, no special files, no extended attributes. Changing a file's date does nothing: a tablet carries the time it was made.

## Tests

`tests/fs.sh` makes 260 random changes on a TabletFS folder and on a normal one and compares them. Then it cuts the shelf off in the middle, flips a bit, travels back in time and compacts it.
