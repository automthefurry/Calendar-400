# Calendar/400 — V1R1M0

A full-screen, multi-user office calendar for **IBM i (OS/400) V6R1 and later**,
written in ILE C++ against DDS display files, launched with `GO CALENDAR`,
and supervised by an animated cat.

```
   /\_/\
  ( o.o )        C A L E N D A R  / 4 0 0
  =( - )=
  /     \        keeping the office on schedule
 |       |  /    since 2026
 (__)_(__)_/
```

No PC clients. No web server. No database product. One display file, one
program, one CL shell, and a 5250 session — the way office software shipped
when the AS/400 was young.

## Features

**Views**
- Month view with an event grid, today marker (`>`), and event flags (`*`)
- Week-at-a-glance (F9) and half-year view (F11)
- Day view with a CUA-style `Opt` column (`4=Delete`)
- **Cursor-select**: put the cursor on any day in the grid and press Enter
  to open it (via `RTNCSRLOC`)

**Events**
- Recurrence: **O**nce, **D**aily, wor**K**days (Mon–Fri), **W**eekly,
  **M**onthly, **Y**early — each with an optional repeat-until date
- Short months handled sanely (an event on the 31st lands on the 30th in
  September; Feb 29 falls back to Feb 28 off-leap)
- Full-text search across all events (F4)
- **Send a date** to any user profile's message queue (F9 on a day view),
  delivered via `SNDMSG` — the recipient needs nothing installed

**Multi-user**
- Personal events live in each user's own IFS file (`<home>/calendar.dat`)
- **Office-wide events** live in one shared file every user reads and
  writes; they appear tagged `(office)` everywhere
- Launch from any profile with `GO CALENDAR` via a `TYPE(*PGM)` menu object

**Printing (F12)**
- Print Options screen: any date range up to a year, centered month grids
  (one per month spanned), office/personal filters, and a cat-banner toggle
- Standard spool-report headers: system name, qualified job, date, time,
  page numbers, paginated to 66-line pages
- Output is an ordinary `QSYSPRT` spooled file — view it with `WRKSPLF`,
  print it, or export it from ACS

**The cat**
- Sits beside the grid; **wags its tail on its own** every few seconds while
  the screen is idle (`INVITE` + `WAITRCD` timed reads)
- Blinks every 7th frame, flicks an ear every 11th; the combined cycle does
  not repeat for ~15 minutes
- Repaints via `PUTOVR`/`OVRDTA`, so wags never move your cursor or disturb
  typed input (~90 bytes per wag)
- After ~30 idle wags it curls into a loaf and naps, and the screen goes
  quiet until the next keystroke
- Type `MEOW` in the date field. Type `CATDEBUG` for its vital signs.

## Requirements

| Component | Why |
| --- | --- |
| IBM i V6R1 or later | Target release; nothing newer is assumed |
| 5761-WDS option 52 (ILE C++) | Compiles `calfull.cpp` via `CRTBNDCPP` |
| 5761-SS1 option 13 (System Openness Includes) | `QSYSINC` headers — without it no C/C++ compiles at all |
| Base OS CL compiler | `CRTBNDCL` for the ten-line menu shell |
| A 5250 session | 24×80; color optional (attributes degrade gracefully) |

The terminal art assumes **CCSID 37** (or another code page where `\`, `|`,
and `=` render as themselves). On other EBCDIC variants the cat may grow
exotic ears; the calendar itself is unaffected.

## Repository contents

| File | What it is |
| --- | --- |
| `caldsp.dds` | The display file: eight record formats, machine-generated to exact DDS columns |
| `calfull.cpp` | The program: date engine, event store, screens, printing, cat (~1,900 lines, C++98) |
| `calmenu.clle` | CL program-menu shell so `GO CALENDAR` launches and exits cleanly |
| `INSTALL.md` | Step-by-step installation, upgrade procedure, and a troubleshooting table earned the hard way |
| `LICENSE` | The Unlicense (public domain) |

## Data format

Plain pipe-delimited text, one event per line, editable with `EDTF`:

```
YYYYMMDD|HHMM|F|UNTIL|description
20260825|930|W|20260930|Weekly standup
20261225|-1|Y|0|Company holiday
```

- `HHMM` — 24-hour time, or `-1` for all-day
- `F` — `O` `D` `K` `W` `M` `Y` (once, daily, workdays, weekly, monthly, yearly)
- `UNTIL` — `YYYYMMDD` repeat-until, or `0` for no end
- The older 4-field format from early versions loads transparently and is
  rewritten on first save

**Locations** — personal: `<user's home>/calendar.dat` (falls back to
`/tmp/cal_<USER>.dat` if no home directory); office:
`/home/calshared/office.dat`. Environment variables `CALFILE` and
`CALSHARE` override either (`ADDENVVAR`), enabling per-department calendars
off one program object.

## Architecture notes for the curious

- **Record-level I/O throughout** (`_Ropen`/`_Rwrite`/`_Rreadn`/`_Rreadindv`
  from `<recio.h>`), for both the display and the printer file. Note that
  ILE C++ defaults stdio to the IFS, so `fopen("QSYSPRT")` creates a stream
  file, not a spool — record I/O sidesteps that entirely.
- **Buffer contract**: C++ structs of plain `char` arrays mirror each record
  format's field order exactly. Compile-time size asserts guard the totals;
  cross-check against `DSPFFD JOHNLIB/CALDSP` (output/input): `MAIN`
  1094/36, `DAYVW` 1030/20, `ADDEV` 321/91, `YEARVW` 1253/1, `WEEKVW`
  1253/1, `SRCH` 1208/30, `SENDU` 364/60, `PRTMNU` 258/28.
- **Idle animation** is the classic green-screen clock technique: the MAIN
  record carries `INVITE`; the file is created with `WAITRCD(3)`; the main
  read is `_Rreadindv`, which returns empty on timeout. Each timeout
  repaints only the cat via an indicator-conditioned `PUTOVR` write. The
  loop is bounded by the nap, self-disables on unexpected I/O errors, and
  can be compiled out entirely (`#define IDLE_CAT 0`).
- **EBCDIC discipline**: letters are not contiguous in EBCDIC, so the code
  uses `isalpha()`/`string::find()` and never `c - 'A'` arithmetic.
- Dates use the days-from-civil algorithm (proleptic Gregorian), verified by
  round-tripping every day from 1800 to 2200 with zero failures.

## Deliberate limitations

- The office file is **communal trust**: anyone can add or delete shared
  events. Access control would be a V1R2 feature.
- Fixed capacity of 1,000 events (recurrence makes this go far; raise
  `MAXEVENTS` if your office out-schedules it).
- Whole-file rewrite on save — correct and instant at this scale, wrong at
  a million events.
- Last-writer-wins on concurrent shared-file saves.
- One known cosmetic bug: the printed header's **System name is blank**
  (`QWCRNETA` receiver decoding under investigation; `CATDEBUG` reports its
  status as `neta=N`). The job, user, date, time, and pages are all correct.
- Because ILE C programs carry no record-format level IDs, `LVLCHK` cannot
  protect you: **the display file and program must always be deployed as a
  matched pair** (see `INSTALL.md`), or the screen renders as abstract art.

## Version history

- **V1R1M0** — first public release: all of the above.

## Authorship and license

This software was written entirely by an AI assistant (Claude, by
Anthropic) over the course of an interactive session, and was compiled,
deployed, and debugged on a real IBM i V6R1 system by a human operator
who claims **no authorship whatsoever** and asks for none.

It is released into the **public domain** under The Unlicense (see
`LICENSE`). Use it, sell it, fork it, ship it, tattoo the cat on your
release notes — no permission needed, no credit required, from anyone,
ever.
