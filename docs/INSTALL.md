# Installing Ashline

## 1. Copy the files

Unpack the archive for your system into a folder of its own, for example
`/sbbs/xtrn/ashline/` (Linux, FreeBSD, macOS) or `C:\sbbs\xtrn\ashline\` (Windows).

| Archive | Use on |
|---|---|
| `ashline_v1.1.2_linux-x64-static.tar.gz` | 64-bit Linux (any distribution - no libraries needed) |
| `ashline_v1.1.2_linux-arm64-pi.tar.gz` | Raspberry Pi 3 or newer running 64-bit Raspberry Pi OS, other ARM64 Linux |
| `ashline_v1.1.2_win64.zip` | 64-bit Windows |
| `ashline_v1.1.2_win32.zip` | 32-bit Windows, or if the 64-bit one won't start |
| `ashline_v1.1.2_freebsd-x64.tar.gz` | 64-bit FreeBSD 14 or newer (no libraries needed) |
| `ashline_v1.1.2_macos.tar.gz` | macOS 11 or newer, Apple silicon or Intel |

On Linux, make sure the program is executable: `chmod +x ashline`.

The macOS program isn't signed with an Apple developer certificate. If macOS
refuses to open it after a download, run this once in its folder:
`xattr -d com.apple.quarantine ashline`.

The door is best started **in its own folder** (the "start-up directory").
It creates a `data/` folder there for the high scores; the BBS user the door
runs as needs write access to it.

## 2. Add it to your BBS

Ashline reads a **DOOR32.SYS** drop file and talks to the caller's socket
through it. Pass the drop file with `-D`.

### Synchronet

**The quick way:** put the files in `xtrn/ashline`, go to Synchronet's `exec`
directory and run (`./jsexec` on Linux and other Unix systems)

    jsexec install-xtrn.js ../xtrn/ashline

or, as sysop while online, `;exec ?install-xtrn ../xtrn/ashline`. It reads the
door's `install-xtrn.ini`, asks which section you want it in, and adds it with
the settings below. If Ashline is already on your menu you don't need this:
just replace the program.

**By hand**, in SCFG > External Programs > Online Programs:

| Setting | Value |
|---|---|
| Name | `Ashline` |
| Internal Code | `ASHLINE` |
| Start-up Directory | `../xtrn/ashline` |
| Command Line | `ashline%. -D %f` |
| Multiple Concurrent Users | Yes |
| Native Executable/Script | Yes |
| BBS Drop File Type | DOOR32.SYS |
| Place Drop File In | Node Directory |

Synchronet turns `%.` into `.exe` on Windows and into nothing elsewhere.

Either way Synchronet runs a native door works: with the caller's socket
named in DOOR32.SYS, or with the door's standard input/output connected to
the caller (DOOR32.SYS then says comm type 0, handle -1, and Ashline uses
stdio). Leave "Pause After Execution" off.

### Mystic

Menu command `D3` (DOOR32 door), data:
`/mystic/doors/ashline/ashline -D %Pdoor32.sys` (Windows: `ashline.exe -D %Pdoor32.sys`)
with the door's folder as the working directory.

### ENiGMA 1/2

```
ashline: {
    module: abracadabra
    config: {
        name: Ashline
        dropFileType: DOOR32
        cmd: /path/to/ashline/ashline
        args: [ "-D", "{dropFilePath}" ]
        cwd: /path/to/ashline
        io: stdio
    }
}
```

It has to be `io: stdio`: with `io: socket`, callers see a blank screen.

### Other BBS software

Anything that writes DOOR32.SYS (or another drop file OpenDoors reads:
DOOR.SYS, DORINFO1.DEF, CHAIN.TXT, SFDOORS.DAT, ...) will work. Point `-D`
at the drop file. Some systems write DOOR32.SYS with comm type 2 and
handle -1 to mean "use standard input/output"; Ashline recognises that and
uses stdio instead of a socket.

## 3. Try it locally

    ./ashline -L          (Windows: ashline.exe -L)

starts a local session in your own terminal (an 80x24 or larger window).

## Scores

- `data/scores.txt` - the Hall of Wardens, top 25, shared by every node.
- `data/ashline-scores.ans` - top 15 as an ANSI screen, rewritten whenever
  a new score places. Show it from a menu or a logon script if you like.
- If a caller drops or runs out of time in the middle of a patrol, their
  score so far is still recorded.

- `data/today.txt` - Today's Patrol. It starts afresh at midnight UTC.
- `data/players/` - each caller's display, sound and difficulty settings.

Upgrading from 1.0.x: replace the program and the docs, keep `data/`.

### Upgrading from the old A-Net road-combat door

Copy the old door's `data/highscores.dat` into Ashline's `data/` folder
**before** the first run. Its top ten are carried into the Hall of Wardens
once, then the old file is no longer used.

## InterBBS score sharing (optional)

Ashline can share scores with other BBSes through the A-Net Score Hub,
https://scores.a-net.online (the same hub PUMPKO, ANetRACE and ANetFLIGHT use). Two
more pages appear in the Hall of Wardens (Left / Right): the **best patrols**
and **Today's Patrol**, with each warden's BBS beside their name.

**Turn it on** from the door's folder, once:

    ./ashline --enroll "Your BBS Name"     (Windows: ashline.exe --enroll "Your BBS Name")

Use the same 1-20 character BBS name you use everywhere else. This
registers your BBS with the hub and saves a private credential in
`hub/sync.json` (Linux: readable only by you). That's all. Never publish
or share that file.

- **Already enrolled for PUMPKO, ANetRACE or ANetFLIGHT?** The hub won't enroll the
  same BBS name twice. Copy that game's `hub/sync.json` into Ashline's
  `hub/` folder and change `"game"` to `"ashline"`; the same identity
  works for every game.
- **Turn it off:** delete `hub/sync.json`. Nothing is sent without it.

**How scores travel.** When a patrol ends, the door appends its score to
`data/interbbs-outbox.tsv`. When a caller enters and leaves the door,
`ashline --sync` runs in the background: it sends anything new, signed
with your credential, and downloads fresh InterBBS boards. A checkpoint
(`data/interbbs-sync.cursor`) only moves on once the hub has accepted a
score, so a dropped connection or a hub outage just means the next sync
sends it, and nothing can be counted twice. You can also run
`./ashline --sync` from cron or the Windows Task Scheduler.

**Requirements.** Linux and Raspberry Pi: `curl` (for HTTPS, using the
system's certificate store). FreeBSD: `pkg install curl`, and if you run
`--sync` from cron, make sure the crontab's `PATH` includes `/usr/local/bin`.
macOS: nothing extra (`curl` is included). Windows: nothing extra (it uses WinHTTP;
Windows 7 needs TLS 1.2 enabled and current root certificates).

**Diagnostics:** `./ashline --sync` prints what happened;
`./ashline --interbbs-test` only refreshes the boards (sends nothing).
Background syncs print nowhere, so the result of the last one is kept in
`data/interbbs-sync.log`.

## Requirements and notes

- Callers need an ANSI terminal of at least 80x24 with the CP437 character
  set (SyncTERM, NetRunner, Mystic/ENiGMA web clients, PuTTY with CP437...).
  Callers without ANSI are told so and can still choose to try.
- **HD** needs SyncTERM 1.10 or newer, or RGTerm, in an 80-column screen mode with
  8- or 9-pixel wide characters. Music needs SyncTERM 2.0 or RGTerm. Options says so when only the mode is wrong. The pictures are
  sent once per call and take about 380 KB (SyncTERM with JPEG XL; more
  without); the sounds are kept in SyncTERM's cache for the next call.
- While driving, HD sends about 25 KB/s, 16 colors 12-17 KB/s, 256 colors
  50-90 KB/s and 24-bit 75-150 KB/s. On a slower line the door sends fewer
  frames instead of falling behind.
- The caller's time limit and inactivity timeout are enforced by OpenDoors.
- In Windows local mode (`-L`) OpenDoors' status line is turned off so the
  sysop's window shows the same 24 rows the caller sees.
