# Installing Ashline

## 1. Copy the files

Unpack the archive for your system into a folder of its own, for example
`/sbbs/xtrn/ashline/` (Linux) or `C:\sbbs\xtrn\ashline\` (Windows).

| Archive | Use on |
|---|---|
| `ashline_v1.0.2_linux-x64-static.tar.gz` | 64-bit Linux (any distribution - no libraries needed) |
| `ashline_v1.0.2_linux-arm64-pi.tar.gz` | Raspberry Pi 3 or newer running 64-bit Raspberry Pi OS, other ARM64 Linux |
| `ashline_v1.0.2_win64.zip` | 64-bit Windows |
| `ashline_v1.0.2_win32.zip` | 32-bit Windows, or if the 64-bit one won't start |

On Linux, make sure the program is executable: `chmod +x ashline`.

The door must be started **in its own folder** (the "start-up directory").
It creates a `data/` folder there for the high scores; the BBS user the door
runs as needs write access to it.

## 2. Add it to your BBS

Ashline reads a **DOOR32.SYS** drop file and talks to the caller's socket
through it. Pass the drop file with `-D`.

### Synchronet (SCFG > External Programs > Online Programs)

| Setting | Value |
|---|---|
| Name | `Ashline` |
| Internal Code | `ASHLINE` |
| Start-up Directory | `../xtrn/ashline` |
| Command Line | `ashline -D %f` (Windows: `ashline.exe -D %f`) |
| Multiple Concurrent Users | Yes |
| Native Executable/Script | Yes |
| BBS Drop File Type | DOOR32.SYS |
| Place Drop File In | Node Directory |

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
        io: socket
    }
}
```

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

### Upgrading from the old A-Net road-combat door

Copy the old door's `data/highscores.dat` into Ashline's `data/` folder
**before** the first run. Its top ten are carried into the Hall of Wardens
once, then the old file is no longer used.

## Requirements and notes

- Callers need an ANSI terminal of at least 80x24 with the CP437 character
  set (SyncTERM, NetRunner, Mystic/ENiGMA web clients, PuTTY with CP437...).
  Callers without ANSI are told so and can still choose to try.
- Ashline sends only the screen cells that change, usually 6-13 KB/s while
  driving and far less in the menus.
- The caller's time limit and inactivity timeout are enforced by OpenDoors.
- In Windows local mode (`-L`) OpenDoors' status line is turned off so the
  sysop's window shows the same 24 rows the caller sees.
