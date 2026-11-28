# cheatER

A PSP cheat plugin ("The NitePR Revamp"). It loads your cheat list for the game, and lets you search memory, view and edit RAM, decode MIPS and find pointers, all from an in-game menu.

## Features

- **Cheat list** per game, loaded from `ms0:/seplugins/cheatER/<GAME ID>.txt`. Toggle cheats on the music button, or set them to always on. Mark cheats with **START** and delete them all at once.
- **Real or cheat-format addresses** in the cheat file. Paste PS2DIS addresses (`0x08AEE3C4`) as they are, or use the old NitePR format (`0x002EE3C4`). One file can mix both.
- **Pointer codes**, including **multi-level** chains. Bad pointers (0 or junk on menus and loading screens) are skipped, so they don't freeze the game.
- **Jokers and "if" lines**: a cheat can run only while you hold buttons (moon jump on ×), or only when a value is (or isn't) something.
- **CWCheat import**: add this game's codes from a CWCheat `cheat.db`.
- **Searcher**: exact value, value between A and B, float rounds to / float between, unknown value (8/16/32-bit: same, different, greater, less, signed greater/less, inc/dec by, moved by at least, float greater/less), and text search, with search history and paged results. Results marked **S** are static: a code for them works every boot.
- **Add many results at once**: mark results (one, a run, or all) and add them as separate cheats or as one cheat.
- **Pointer Finder** (Tools tab): says if an address is static or heap, scans RAM for pointers to it, re-checks them after a level change, goes up to 5 levels deep, and adds the result as a cheat.
- **Find code that writes to an address** (Tools tab), and add a cheat that NOPs it.
- **Watch** tab: up to 16 addresses with live values and names. The names show in Mem View and the Decoder as labels.
- **Mem View** (hex/ASCII memory browser and editor) and **Decoder** (MIPS disassembly), with copy/paste of addresses between screens and **undo** of your edits.
- **RAM dumps** to the Memory Stick, **screenshots** to BMP, and **USB** mode to edit cheat files from a PC while the game runs.
- **Settings are saved** to `ms0:/seplugins/cheatER/settings.txt`.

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
| **L / R** | Change tab (in the menu). In search results they mark results instead |
| **○** | Back / close the menu |
| **SELECT** | Copy, paste or watch the address under the cursor (Mem View, Decoder, search results, Tools, Watch, cheat editor). In Mem View it takes the word under the cursor |

The tabs are **Cheats, Searcher, Mem View, Decoder, Tools, Watch, Settings**. The first time the menu opens it shows a welcome screen; press **START** to continue.

### Cheats tab

| Buttons | Does |
|---|---|
| **×** / **□** | Turn on with the music button / always on |
| **△** | Edit the cheat |
| **START** | Mark the cheat (a yellow **\***) and move down. Hold it to mark a run |
| **SELECT** | Delete the marked cheats, or the one under the cursor if none are marked. **×** says yes, any other button says no. It deletes from the list and from the `.txt` |

In the cheat editor, the bottom of the screen says in words what the selected line does (pointer, joker and its buttons, if, end if).

### Search results

| Buttons | Does |
|---|---|
| **×** | Add the result as a cheat and edit it |
| **START** | Mark the result and move down |
| **R** | Mark everything from the last result you marked to here (like shift-click) |
| **L** | Mark all results (up to 2048), or clear the marks |
| **△** | Add every marked result, each as its own cheat |
| **□** | Add every marked result as lines of one cheat |
| **← →** | Previous / next 100 |

### Search modes

- **Exact value** screen: on the value row, **△** changes the mode: Equal to, Between, Float ~ (rounds to) and Float A-B. These don't need a RAM dump.
- **Unknown value** screen: pick the mode in the Mode column (↑ ↓ while editing). It has every mode, including the four above.
- In a range mode (Between, Float A-B), **START** on the value row swaps to the other end. The line above the help shows both ends.
- Float modes take whole numbers: Float ~ 100 finds 99.5 to 100.5. They need a 32-bit search. On the exact screen, picking one before the first search switches to 32-bit. On the unknown screen they only show up for a 32-bit search.
- For a negative number, step **Value.Dec** down past 0. It wraps to 4294967295, which counts as -1 (4294967291 = -5).
- **Greater/Less (+/-)** treat `0xFF..` as negative, so -1 going up to 1 counts as going up. **Moved >=** finds values that went up or down by at least the number you type.

### Mem View, Decoder, Watch

- **START** in Mem View or the Decoder undoes your last edit (up to 64).
- Watch tab: **×** rename, **□** size (8/16/32-bit), **△** remove, **START** add as a cheat. **SELECT → Paste Address** watches a copied address.
- A watched address's name shows under Mem View and the Decoder when the cursor's row has it.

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

### Jokers and "if" lines

```
#Moon jump (hold X)
0xFFFFFFFE 0x00004000   <- joker: the lines below only run while X is held
0x0016EEBC 0x4080       <- the write
0xFFFFFFFC 0x00000000   <- end if: lines after this always run (optional)
```

| Address column | Does |
|---|---|
| `0xFFFFFFFE` | Joker: run the lines below only while all the buttons in the value are held |
| `0xFFFFFFFD` | Run them only while those buttons are **not** all held |
| `0xDAAAAAAA` | If the value at `AAAAAAA` = the value (size from the value's digits) |
| `0xEAAAAAAA` / `0xBAAAAAAA` / `0xCAAAAAAA` | If it's not equal / less than / greater than |
| `0xFFFFFFFC` | End if |

Button values are the `PSP_CTRL_*` bits: × `0x4000`, □ `0x8000`, △ `0x1000`, ○ `0x2000`, L `0x100`, R `0x200`, START `0x8`, SELECT `0x1`, up `0x10`, down `0x40`, left `0x80`, right `0x20`. Add them for combos (L+R = `0x300`). The `if` address can be real or cheat format, and is an offset after a pointer line, the same as a write line.

Cheats with jokers or ifs are checked about every frame, so they don't need Cheat Hz. Lines under a joker or if aren't put back when the cheat turns off.

### Importing CWCheat codes

Put a CWCheat `cheat.db` in `ms0:/seplugins/cheatER/` or `ms0:/seplugins/cwcheat/`, then **Settings → Import CWCheat codes**. cheatER adds this game's codes, then **Save cheats** writes them in cheatER format. It converts 8/16/32-bit writes, multi-writes (type 4), one-level pointers (type 6), code stoppers (C), jokers and tests (D, E). Codes with other types are skipped (increment, copy, boolean, type 8, delay, address-vs-address tests, a test inside a test), and so are codes whose name is already in the list.

Not checked on a device yet: a CWCheat joker `0xD00000dd` is read as covering the next `dd + 1` lines. If an imported joker acts on one line too many or too few, that's why (`cw_convert_code_to_cheat_lines` in `src/cwcheat.c`).

## Finding a code that works every boot

1. **Searcher**: find the value (exact or unknown search).
2. Look at the result. An **S** in front means it's static, so add it and you're done.
3. No **S**? On the result, press **SELECT → Copy Address**. Go to **Tools**, select Address, and press **SELECT → Paste Address**.
4. **Scan for pointers**. Static pointers (**S**) are listed first.
5. Change level, die or restart. Find the value again, paste its new address, and pick **Re-check**. Repeat until a few pointers are left.
6. **X** on an **S** row adds it as a pointer cheat. Only **H** (heap) rows left? Press **△** on one to go a level deeper.
7. Edit the new cheat's value in the Cheats tab (**△**), then **Settings → Save cheats**.

No pointers found? Make **Max offset** bigger.

## Stopping the game from changing a value

1. Put the address in **Tools → Address** (copy/paste it from a search result).
2. Heap address? **Scan for pointers** first, so cheatER knows the value's offset inside its struct.
3. **Find code that writes to Address**. **S** rows are sure: the code writes exactly there. **?** rows only use the same offset, so test them.
4. **△** shows the instruction in the Decoder. **×** adds a cheat that writes `0x00000000` (a NOP) over it. Turn it on and see if the value stops changing.

cheatER can't watch the game write (there's no debugger on the PSP), so it reads the code instead. A write it can't work out from the code just before it isn't found.

## Settings

| Setting | Does |
|---|---|
| Pause Game? | Pause the game while the menu is open |
| Add Empty Cheat? | Add a blank cheat and open it in the editor |
| Reset Codes? Slot #N | Rebuild the OFF values from `ms0:/dumpN.ram` |
| Dump RAM? Slot #N | Save the game's 24MB of RAM to `ms0:/dumpN.ram` (for PS2DIS) |
| Bytes per Line in Browser? | 8 or 16 bytes per Mem View line |
| Real Addressing in Browser / Decoder? | Show real addresses (`0x08...`) instead of cheat format |
| Real Addressing in New Cheats? | Show search results and save new cheats with real addresses (on by default) |
| Cheat Hz? | Write cheats again every N/1000 s, for values the game keeps overwriting |
| Save cheats | Write the cheat list back to the `.txt` |
| Enable USB? | Connect to a PC to edit files; cheats reload when the `.txt` changes |
| Reload cheats | Read the `.txt` again (turns cheats off first) |
| Import CWCheat codes | Add this game's codes from `cheat.db` (see above) |

Settings are saved to `ms0:/seplugins/cheatER/settings.txt` when the menu closes (not while USB is on), so they're the same next time. The Watch list is saved per game to `ms0:/seplugins/cheatER/<GAME ID>.wch`.

## Build

Needs the pspdev toolchain in WSL Ubuntu at `~/pspdev`. From this folder in Windows:

```
wsl make clean
wsl make
```

The result is `cheatER.prx`.

### Tests

The search modes and the CWCheat import have tests that run on a PC (WSL's `gcc`), not the PSP:

```
wsl bash tests/host/run.sh
```

They compile `src/search.c` and `src/cwcheat.c` against stand-in PSP headers in `tests/host/stubs/`.
