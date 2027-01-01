<img width="1320" height="703" alt="image" src="https://github.com/user-attachments/assets/c66f76e2-3050-4164-bb6e-db975cb985e5" />

<img width="1316" height="957" alt="image" src="https://github.com/user-attachments/assets/20bec9bd-23b4-47f2-bcb4-60238aa66255" />



# ASHLINE v1.1.2

**A highway-combat door game for BBS systems** - by StingRay, A-Net Online BBS
(telnet `bbs.a-net.online:1337`, web `a-net.fyi`)

The fires took the interior years ago. One highway still crosses the burn:
the Ashline. You drive a Warden rig - armored, fast, with a nose cannon - and
keep the road open against the Cinder Gangs.

- **HD in SyncTERM 1.10 or newer and RGTerm**: smooth scrolling at 30 frames a second, detailed
  vehicles and a real dashboard. 24-bit and 256-color half-block displays, and
  the classic 16-color ANSI for every other terminal.
- Engine, weapons, explosions and seven pieces of music (SyncTERM 2.0 or RGTerm).
- Hold keys down in SyncTERM 2.0 or RGTerm, or use a gamepad in SyncTERM 2.0.
- **Today's Patrol**: one road a day, the same for everyone.
- Four sectors, each with its own road: **Dustbowl** (desert), **Rust City**
  (walls and median barriers), **Spillway** (a narrow bridge over water) and
  **Blackpine** (night forest). After the fourth, the run loops one tier hotter.
- Five gang vehicles that each fight differently, plus civilian traffic you
  must not hit, and a **Juggernaut** war-rig boss at the end of every sector.
- Fuel, armor, a heat-limited cannon, airdropped supplies, and four specials:
  homing rockets, caltrops, EMP and nitro. Kill chains multiply points up to x8.
- Easy / Normal / Hard, a shared **Hall of Wardens** high-score board for all
  nodes, and an ANSI bulletin of the top scores for your menus.
- Optional InterBBS boards through the A-Net Score Hub.
- Only what changes is sent, and a slow line gets fewer frames, not lag.
- Built on [OpenDoors](https://github.com/RealDeuce/OpenDoors): DOOR32.SYS and
  every other drop file OpenDoors understands. Linux x86-64 and Raspberry Pi
  (ARM64) builds are fully static; Windows builds come in 32- and 64-bit; there
  are FreeBSD and macOS builds too.

## What's new in 1.2.2

- HD now works in RGTerm too. In SyncTERM 1.10a you can turn it on yourself; Auto
  stays with 24-bit color there, because moving pictures flicker in HD. SyncTERM 2.0
  is as it was.
- Today's Patrol, when it runs past midnight (UTC), no longer counts as the next
  day's.
- On a slow line a caller no longer misses out on HD, sound and music because the
  terminal's answer came late.

## What's new in 1.2.1

- **Faster:** each screen update goes out at once, instead of waiting for the caller's
  computer to confirm the one before.
- **Windows:** faster for callers. The game no longer draws everything a second time
  in the window on the BBS computer, so that window stays blank during a call.
- If the BBS gave the caller's speed as 0 in DOOR32.SYS, the game ran on the BBS
  computer's own screen and the caller saw nothing. It now goes to the caller.

## What's new in 1.2.0

- **Gamepads work in the menus too**, not only on the road: the stick picks, A
  chooses, B goes back. A stick that is never quite still no longer slows the
  game down. It takes the newest SyncTERM 2.0. Thanks to Deuce, SyncTERM's
  author, for the suggestion.

## What's new in 1.1.2

- **Synchronet sysops can install it with one command**: the package now has an
  `install-xtrn.ini`. See [the install guide](docs/INSTALL.md). Thanks to Rob Swindell for
  suggesting it.

## What's new in 1.1.1

- A line that paused for a second lost the rest of what was on its way: HD could
  switch itself off after a minute of waiting, or the screen was left garbled.
  Now the door waits for the line and carries on.

## What's new in 1.1.0

- HD, 24-bit and 256-color displays, sound and music, held keys and gamepads,
  Today's Patrol, auto-fire, an Options screen, and InterBBS score sharing.
- Two nodes saving a score at the same moment no longer lose one of them, and
  on Windows a failed save can no longer empty the Hall of Wardens.
- Your EMP no longer sends civilians spinning, and a civilian killed by a
  Wasp's mine isn't charged to you.
- The trap bonus is only paid for wrecks that a trap caused.
- Hits match what you see on the screen; vehicles no longer drive through
  each other.
- The boss's attacks and your rate of fire no longer depend on the frame rate.
- Drop files with a path longer than 59 characters work.
- Works when the BBS starts it from another folder.

## What's new in 1.0.2

- On Windows, a DOOR.SYS drop file no longer makes the door quit at once. The fix-up meant for DOOR32.SYS (comm type 0 means a local session, so the baud is zeroed) also matched DOOR.SYS, whose first line "COM0:" reads as 0, and turned it into a broken DOOR32.SYS copy (errorlevel 3). Only a file named DOOR32.SYS is changed now.

## What's new in 1.0.1

- Enter works with one press over telnet. OpenDoors held a carriage return
  back until the next key arrived (waiting to see if a LF or NUL followed),
  so clients that send a bare CR for Enter needed two presses. The bundled
  OpenDoors now delivers it at once (`patches/opendoors-telnet-cr.patch`).

| Document | For |
|---|---|
| [docs/INSTALL.md](docs/INSTALL.md) | Sysops: setting the door up on Synchronet, Mystic, ENiGMA and others |
| [docs/PLAYING.md](docs/PLAYING.md) | Players: controls, enemies, supplies, scoring |
| [docs/BUILDING.md](docs/BUILDING.md) | Building from source |

## License

Ashline is released under the MIT license, copyright (c) 2026 Jerry Reed
(StingRay): see [LICENSE](LICENSE).

The third-party code in `third_party/` keeps its own licenses.

OpenDoors is licensed under the GNU LGPL 2.1 (see
`docs/OPENDOORS-LICENSE.txt` in each release); the full source of Ashline and
the OpenDoors copy it was built with is in the `_source.zip` release archive.
