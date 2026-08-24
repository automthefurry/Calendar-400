# Calendar/400 — Installation Guide

Every step below was performed on a live IBM i V6R1 system. Every entry in
the troubleshooting table is an error that actually happened during
development, with the fix that actually worked.

Throughout, `JOHNLIB` is the application library and `/home/JOHN` is the
installing user's home directory — substitute your own.

## 0. Prerequisites

Check installed software with `GO LICPGM`, option 10:

- **5761-SS1 option 13** — System Openness Includes (`QSYSINC`). If absent,
  `CRTBNDCPP` fails with *"Library QSYSINC not found"* and nothing C/C++
  will compile. Install it from OS media (`RSTLICPGM`, no IPL).
- **5761-WDS option 52** — ILE C++. If absent, `CRTBNDCPP` is "command not
  found".

You also need authority to create libraries, compile, and (once) create
objects in `QGPL`.

## 1. Create the library and source files

```
CRTLIB LIB(JOHNLIB) TEXT('Calendar /400')
CRTSRCPF FILE(JOHNLIB/QDDSSRC) RCDLEN(92)  TEXT('DDS source')
CRTSRCPF FILE(JOHNLIB/QCLSRC)  RCDLEN(112) TEXT('CL source')
ADDPFM FILE(JOHNLIB/QDDSSRC) MBR(CALDSP)  SRCTYPE(DSPF)
ADDPFM FILE(JOHNLIB/QCLSRC)  MBR(CALMENU) SRCTYPE(CLLE)
```

## 2. Upload the source to the IFS

Place `caldsp.dds`, `calfull.cpp`, and `calmenu.clle` in `/home/JOHN/`
(FTP, ACS drag-and-drop, or scp).

**CCSID check** — the one thing that silently ruins uploads. For each file,
`WRKLNK OBJ('/home/JOHN/caldsp.dds')`, option 8:

- CCSID **819** or **1208** (file holds ASCII/UTF-8) — fine, the system
  converts on read.
- CCSID **37** (already EBCDIC, e.g. after ASCII-mode FTP) — fine.
- CCSID **65535** (binary, no conversion) — **will fail**. Re-tag with the
  QSH command `setccsid 819 /home/JOHN/caldsp.dds` (tag what the bytes
  actually are; re-tagging converts nothing).

## 3. Copy source into the members

```
CPYFRMSTMF FROMSTMF('/home/JOHN/caldsp.dds') TOMBR('/QSYS.LIB/JOHNLIB.LIB/QDDSSRC.FILE/CALDSP.MBR') MBROPT(*REPLACE)
CPYFRMSTMF FROMSTMF('/home/JOHN/calmenu.clle') TOMBR('/QSYS.LIB/JOHNLIB.LIB/QCLSRC.FILE/CALMENU.MBR') MBROPT(*REPLACE)
```

Type each as **one line** (it wraps on screen; that's fine), or prompt with
**F4** so no parameter is dropped. `MBROPT(*REPLACE)` is not optional: the
default `*NONE` refuses to overwrite the empty member and throws `CPDA089`.
This guide's development history hit that error three separate times.

Verify: `DSPPFM FILE(JOHNLIB/QDDSSRC) MBR(CALDSP)` should show DDS starting
with comment lines and `DSPSIZ(24 80)`.

## 4. Compile the display file

```
CRTDSPF FILE(JOHNLIB/CALDSP) SRCFILE(JOHNLIB/QDDSSRC) SRCMBR(CALDSP) WAITRCD(3)
CHGDSPF FILE(JOHNLIB/CALDSP) DFRWRT(*NO)
```

Both lines matter to the cat:

- **`WAITRCD(3)`** is a *command* parameter, not a DDS keyword (putting it
  in DDS source is a compile error). It sets the idle-animation tick to
  ~3 seconds. Without it the default is `*NOMAX` — the app works perfectly
  and the cat never moves. Adjust taste later with
  `CHGDSPF ... WAITRCD(n)`, no recompile.
- **`DFRWRT(*NO)`** makes each tail-wag write paint immediately instead of
  being buffered. `CRTDSPF` resets this, so re-apply it after every
  display-file recompile.

## 5. Compile the program

```
CRTBNDCPP PGM(JOHNLIB/CALFULL) SRCSTMF('/home/JOHN/calfull.cpp')
```

`SRCSTMF` compiles straight from the IFS; no source member needed (and do
not add `SRCFILE(*NONE)` — V6R1 rejects it).

## 6. Make `GO CALENDAR` work for everyone

```
CRTBNDCL PGM(QGPL/CALMENU) SRCFILE(JOHNLIB/QCLSRC) SRCMBR(CALMENU)
CRTMNU MENU(QGPL/CALENDAR) TYPE(*PGM) PGM(QGPL/CALMENU) TEXT('Calendar /400')
```

The menu and shell live in **QGPL** because QGPL is on every user's default
library list — so plain `GO CALENDAR` resolves for everyone with zero
per-user setup. The shell adds `JOHNLIB` to the library list, calls the
program, and returns `x'FFFF'` ("user pressed F3") so `GO` exits cleanly
instead of looping. If your library differs from `JOHNLIB`, edit the two
references in `calmenu.clle` first.

## 7. Set up the shared office calendar

```
MKDIR DIR('/home/calshared')
CHGAUT OBJ('/home/calshared') USER(*PUBLIC) DTAAUT(*RWX) OBJAUT(*NONE)
```

The program creates `/home/calshared/office.dat` on first shared save and
sets it world-writable itself thereafter.

For each user who should keep a **personal** calendar permanently:

```
MKDIR DIR('/home/THEIRNAME')
```

(Users without a home directory still work — their events land in
`/tmp/cal_USERNAME.dat`, which does not survive an IPL.)

## 8. Smoke test

```
GO CALENDAR
```

Expected: month view, today marked `>`, cat sitting left of the grid.
Then verify, in order:

1. **Hands off the keyboard for ten seconds** — the tail should sweep on
   its own.
2. Cursor onto any day in the grid, Enter — that day opens.
3. F6, add an event with a lowercase description — case survives.
4. F12, Enter — a spooled file appears under your user in `WRKSPLF`.
5. Type `CATDEBUG` in the date field — expect nonzero idle timeouts and
   `fallback=no`.
6. Type `MEOW`. This step is mandatory.

## Upgrading / redeploying

The display file and program share a byte-exact buffer contract, and **C
programs are immune to LVLCHK** — a mismatched pair does not fail, it
scrambles (fields shifted into each other's positions). Therefore:

1. Announce a maintenance window; get everyone out of the app.
2. `WRKOBJLCK OBJ(JOHNLIB/CALDSP) OBJTYPE(*FILE)` until the list is empty
   (a second forgotten emulator session counts).
3. Recompile **both** objects, then re-apply `DFRWRT(*NO)`:

```
CRTDSPF FILE(JOHNLIB/CALDSP) SRCFILE(JOHNLIB/QDDSSRC) SRCMBR(CALDSP) WAITRCD(3)
CRTBNDCPP PGM(JOHNLIB/CALFULL) SRCSTMF('/home/JOHN/calfull.cpp')
CHGDSPF FILE(JOHNLIB/CALDSP) DFRWRT(*NO)
```

Program-only changes may skip the `CRTDSPF` — but when in doubt, ship the
pair. If a screen ever looks shifted, compare `DSPFFD JOHNLIB/CALDSP`
against the expected buffer sizes listed in `README.md`, and check the
creation timestamps of both objects (`DSPFD` / `DSPOBJD`) — they should be
minutes apart.

## Troubleshooting (all field-tested)

| Symptom | Cause | Fix |
| --- | --- | --- |
| `CPDA089 Object already exists and MBROPT is *NONE` | `MBROPT(*REPLACE)` fell off the copy command | Retype as one line or prompt with F4 |
| `No records found in the source file member` | Member exists but the copy never landed | `DSPPFM` to confirm, redo step 3 |
| `Errors in DDS not allowed with specified GENLVL` | Real DDS errors; this message never names them | `WRKSPLF`, open the **newest** `CALDSP` listing, F18 to bottom, read the `CPD`-numbered messages. Do not raise GENLVL |
| `CPF2143 Cannot allocate object CALDSP` | Someone is running the calendar | `WRKOBJLCK`, clear the room, retry |
| `Value '*NONE' for parameter SRCFILE not a valid name` | `SRCFILE(*NONE)` on `CRTBNDCPP` | Remove it; `SRCSTMF` alone is correct |
| `Library QSYSINC not found` | 5761-SS1 opt 13 not installed | Install it; nothing compiles without it |
| Screen renders scrambled — titles in wrong places | Program/display file version mismatch (no LVLCHK for C) | Recompile the matched pair |
| Cat exists but never moves | `WAITRCD` at `*NOMAX` (default) | `DSPFD` to confirm, `CHGDSPF ... WAITRCD(3)` |
| Cat wags but jerkily / cursor jumps during wags | Running a pre-`PUTOVR` build | Deploy current pair |
| Cat frozen, `CATDEBUG` says `fallback=YES` | Timed read returned an error; animation self-disabled | Report the CATDEBUG line; app remains fully usable |
| F9 send always fails | Target profile name wrong, or `SNDMSG` authority | Try a known-good profile; check joblog |
| Printout's System name is blank | Known V1R1 issue (`QWCRNETA` decoding) | Cosmetic; `CATDEBUG` shows `neta=N` for diagnosis |
| Cat's ears are punctuation soup | Session code page is not CCSID 37 | Cosmetic; art uses `\` which varies across EBCDIC variants |

## Uninstall

```
DLTMNU MENU(QGPL/CALENDAR)
DLTPGM PGM(QGPL/CALMENU)
DLTPGM PGM(JOHNLIB/CALFULL)
DLTF FILE(JOHNLIB/CALDSP)
```

Delete `JOHNLIB` entirely with `DLTLIB` if nothing else lives there. User
data is just text files — remove `/home/*/calendar.dat` and
`/home/calshared/` if you truly want the office's schedule gone, or keep
them; they're harmless and human-readable.
