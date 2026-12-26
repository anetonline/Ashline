# ASHLINE v1.0.2

**A highway-combat door game for BBS systems** - by StingRay, A-Net Online BBS
(telnet `bbs.a-net.online:1337`, web `a-net.fyi`)

The fires took the interior years ago. One highway still crosses the burn:
the Ashline. You drive a Warden rig - armored, fast, with a nose cannon - and
keep the road open against the Cinder Gangs.

- Real-time driving at 20 frames a second in 80x24 CP437 ANSI.
- Four sectors, each with its own road: **Dustbowl** (desert), **Rust City**
  (walls and median barriers), **Spillway** (a narrow bridge over water) and
  **Blackpine** (night forest). After the fourth, the run loops one tier hotter.
- Five gang vehicles that each fight differently, plus civilian traffic you
  must not hit, and a **Juggernaut** war-rig boss at the end of every sector.
- Fuel, armor, a heat-limited cannon, airdropped supplies, and four specials:
  homing rockets, caltrops, EMP and nitro. Kill chains multiply points up to x8.
- Easy / Normal / Hard, a shared **Hall of Wardens** high-score board for all
  nodes, and an ANSI bulletin of the top scores for your menus.
- Only the parts of the screen that change are sent, so it runs smoothly over
  telnet: typically 6-13 KB/s while driving.
- Built on [OpenDoors](https://github.com/RealDeuce/OpenDoors): DOOR32.SYS and
  every other drop file OpenDoors understands. Linux x86-64 and Raspberry Pi
  (ARM64) builds are fully static; Windows builds come in 32- and 64-bit.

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

OpenDoors is licensed under the GNU LGPL 2.1 (see
`docs/OPENDOORS-LICENSE.txt` in each release); the full source of Ashline and
the OpenDoors copy it was built with is in the `_source.zip` release archive.
