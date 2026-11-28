# cheatER

A PSP cheat plugin ("The NitePR Revamp"). It loads your cheat list for the game, and lets you search memory, view and edit RAM, decode MIPS and find pointers, all from an in-game menu.

## Features

- **Cheat list** per game, loaded from `ms0:/seplugins/cheatER/<GAME ID>.txt`. Toggle cheats on the music button, or set them to always on.
- **Real or cheat-format addresses** in the cheat file. Paste PS2DIS addresses (`0x08AEE3C4`) as they are, or use the old NitePR format (`0x002EE3C4`). One file can mix both.
- **Pointer codes**, including **multi-level** chains. Bad pointers (0 or junk on menus and loading screens) are skipped, so they don't freeze the game.
- **Searcher**: exact value, unknown value (8/16/32-bit: same, different, greater, less, inc/dec by), and text search, with search history and paged results. Results marked **S** are static: a code for them works every boot.
- **Pointer Finder** (Tools tab): says if an address is static or heap, scans RAM for pointers to it, re-checks them after a level change, goes up to 5 levels deep, and adds the result as a cheat.
- **Mem View** (hex/ASCII memory browser and editor) and **Decoder** (MIPS disassembly), with copy/paste of addresses between screens.
- **RAM dumps** to the Memory Stick, **screenshots** to BMP, and **USB** mode to edit cheat files from a PC while the game runs.

## Install

1. Build it (see below), or use a built `cheatER.prx`.
2. Copy `cheatER.prx` to `ms0:/seplugins/`.
3. Add it to your custom firmware's game plugin list. For example, `ms0:/seplugins/cheatER.prx 1` in `game.txt` (PRO/ME), or `game, ms0:/seplugins/cheatER.prx, on` in `PLUGINS.TXT` (ARK).
4. Put your cheats in `ms0:/seplugins/cheatER/<GAME ID>.txt`, e.g. `ULUS-10292.txt`. The game ID is the one shown at the top right of the menu.

## Buttons

| Buttons | Does |
|---|---|
| **Vol+ & Vol−** | Open the menu (in game) |
| **♪ (music note)** | Turn the selected cheats on/off. Press it once in game before using cheats, so cheatER can record the OFF values |
| **Down + □** | Take a screenshot (`ms0:/PICTURE/` or `ms0:/PSP/PHOTO/`) |
| **L / R** | Change tab (in the menu) |
| **○** | Back / close the menu |
| **SELECT** | Copy/paste the address under the cursor (Mem View, Decoder, search results, Tools) |

The first time the menu opens it shows a welcome screen; press **START** to continue.

## Cheat file format

```
#Inf Health             <- cheat name. #! = on with ♪, #!! = always on
;comment                <- comments start with ;
0x08AEE3C4 0x7F000000   <- address value (real address)
0x002EE3C4 0x7F000000   <- the same address in cheat format (real - 0x08800000)
```

- The value's length sets the size: `0x2A` = 8-bit, `0x002A` = 16-bit, `0x0000002A` = 32-bit.
- `0x________` freezes the value that's there when the cheat is turned on.
- **Save cheats** writes each line back in the format it was read. New cheats use real addresses while **Settings → Real Addressing in New Cheats?** is True. Set it to False if the file must also work in NitePR, which only reads cheat format.

### Pointer codes

```
#Ammo (1 level)
0xFFFFFFFF 0x006D1834   <- read the pointer stored at 0x006D1834 (cheat format or real)
0x0000056C 0x00000F0F   <- write at pointer + 0x56C

#Health (2 levels)      <- example offsets
0xFFFFFFFF 0x0044B274   <- read the pointer at 0x0044B274
0xFFFFFFFF 0x00000010   <- straight after a pointer line: add 0x10, read the pointer there
0x000003C4 0x7F000000   <- write at that pointer + 0x3C4
```

`0xFFFFFFFF 0xFFFFFFFF` ends the pointer, so the lines after it are plain addresses again.

## Finding a code that works every boot

1. **Searcher**: find the value (exact or unknown search).
2. Look at the result. An **S** in front means it's static, so add it and you're done.
3. No **S**? On the result, press **SELECT → Copy Address**. Go to **Tools**, select Address, and press **SELECT → Paste Address**.
4. **Scan for pointers**. Static pointers (**S**) are listed first.
5. Change level, die or restart. Find the value again, paste its new address, and pick **Re-check**. Repeat until a few pointers are left.
6. **X** on an **S** row adds it as a pointer cheat. Only **H** (heap) rows left? Press **△** on one to go a level deeper.
7. Edit the new cheat's value in the Cheats List (**△**), then **Settings → Save cheats**.

No pointers found? Make **Max offset** bigger.

## Settings

| Setting | Does |
|---|---|
| Pause Game? | Pause the game while the menu is open |
| Add Empty Cheat? | Add a blank cheat and open it in the editor |
| Reset Codes? Slot #N | Rebuild the OFF values from `ms0:/dumpN.ram` |
| Dump RAM? Slot #N | Save the game's 24MB of RAM to `ms0:/dumpN.ram` (for PS2DIS) |
| Bytes per Line in Browser? | 8 or 16 bytes per Mem View line |
| Real Addressing in Browser / Decoder? | Show real addresses (`0x08...`) instead of cheat format |
| Real Addressing in New Cheats? | Save new cheats with real addresses (on by default) |
| Cheat Hz? | Write cheats again every N/1000 s, for values the game keeps overwriting |
| Save cheats | Write the cheat list back to the `.txt` |
| Enable USB? | Connect to a PC to edit files; cheats reload when the `.txt` changes |
| Reload cheats | Read the `.txt` again (turns cheats off first) |

Settings go back to their defaults when the game restarts.

## Build

Needs the pspdev toolchain in WSL Ubuntu at `~/pspdev`. From this folder in Windows:

```
wsl make clean
wsl make
```

The result is `cheatER.prx`.
