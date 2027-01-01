#!/usr/bin/env python3
"""Calls the door over a socket, the way a BBS does, and plays it.

    tests/play.py ashline                    plain ANSI, HD in every cell size,
                                             a screen mode without HD, hang-ups
    tests/play.py --soak build-test/ashline  it drives itself through a boss
                                             (needs a build with ASH_TESTING)

HD is tested by answering the way SyncTERM 2.0 does.  Anything before the
program is run as a prefix: tests/play.py arch -x86_64 ./ashline"""
import atexit, os, re, select, shutil, socket, subprocess, sys, tempfile, time

APC, ST = b"\x1b_SyncTERM:", b"\x1b\\"
REV, VER = (b"1;333", b"RGTERM v1.17 (Linux)") if os.environ.get("PLAY_AS") == "rgterm" else (b"1;332", b"SyncTERM 1.10a") if os.environ.get("PLAY_AS") == "1.10" else (b"2;0", b"SyncTERM 2.0")      # who answers


class Call:
    def __init__(self, cmd, hd=None, env=None):
        self.dir = tempfile.mkdtemp(prefix="ash-play-")
        self.cwd = self.dir
        if hd:                                        # and from a long path: OpenDoors has room for 59 characters
            self.cwd = os.path.join(self.dir, "a-folder-with-a-long-name-" * 3)
            os.mkdir(self.cwd)
        self.hd, self.raw, self.new, self.held, self.files = hd, b"", b"", b"", set()
        lis = socket.create_server(("127.0.0.1", 0))
        self.s = socket.create_connection(lis.getsockname())
        door, _ = lis.accept()
        lis.close()
        with open(os.path.join(self.cwd, "door32.sys"), "w") as f:
            f.write("2\n%d\n38400\nTEST\n1\nTester\nTester\n100\n120\n1\n1\n" % door.fileno())
        self.p = subprocess.Popen(cmd + ["-D", "door32.sys"], cwd=self.cwd, pass_fds=(door.fileno(),),
                                  env=dict(os.environ, **(env or {})))
        door.close()

    def answer(self, d):
        """what SyncTERM 2.0 (or, without hd, a plain ANSI terminal) replies"""
        self.held += d
        out = b""
        while True:
            m = re.search(rb"\x1b\[([<>=?]?)([0-9;]*)([a-zA-Z])|\x1b_(.*?)\x1b\\", self.held, re.S)
            a = self.held.find(b"\x1b_")
            if a >= 0 and (not m or a < m.start()):
                self.held = self.held[a:]             # an APC still arriving
                break
            if not m:
                self.held = self.held[-40:]
                break
            pre, arg, end, apc = m.groups()
            self.held = self.held[m.end():]
            if end == b"n" and arg == b"6":
                out += b"\x1b[1;1R"
            elif end == b"n" and arg == b"5":
                out += b"\x1b[0n"
            elif not self.hd:
                continue
            elif end == b"c" and pre == b"":
                out += b"\x1b[=67;84;101;114;109;%sc" % REV
            elif end == b"c" and pre == b"<":
                out += b"\x1b[<0;1;2;3;4;6;7c"
            elif end == b"n" and pre == b"=" and arg == b"3":
                out += b"\x1b[=3;%d;%dn" % (self.hd[1], self.hd[0])
            elif end == b"t" and arg == b"16":
                if VER != b"SyncTERM 1.10a":               # it has no answer to this one
                    out += b"\x1b[6;%d;%dt" % (self.hd[1], self.hd[0])
            elif apc and apc.startswith(b"SyncTERM:"):
                part = apc.split(b";")
                if apc == b"SyncTERM:VER":
                    out += APC + b"VER;" + VER + ST
                elif apc == b"SyncTERM:Q;JXL":
                    out += b"\x1b[=1;1-n"
                elif part[0] == b"SyncTERM:C" and part[1] == b"L":
                    have = [n for n in self.files if n == part[2]]
                    out += APC + b"C;L\n" + b"".join(n + b"\tx\n" for n in have) + ST
                elif part[0] == b"SyncTERM:C" and part[1] == b"S":
                    self.files.add(part[2])
        if out:
            self.s.sendall(out)

    def until(self, want, secs, what):
        """read until want (a regex on the text, or a function) is there"""
        end = time.time() + secs
        while time.time() < end:
            if select.select([self.s], [], [], 0.1)[0]:
                try:
                    d = self.s.recv(65536)
                except OSError:
                    d = b""
                if not d:
                    self.fail("%s: the door hung up" % what)
                self.raw += d
                assert not VER.startswith(b"RGTERM") or b"\x1bP" not in self.raw[-len(d) - 1:], "RGTerm runs a macro by itself: half a command spills on the screen"
                self.new += d
                self.answer(d)
            if want() if callable(want) else re.search(want, self.text()):
                print("  ok:", what, flush=True)
                return
        self.fail("%s: not within %d seconds" % (what, secs))

    def text(self):
        t = re.sub(rb"\x1b_.*?\x1b\\", b"", self.new, flags=re.S)
        return re.sub(r"\s+", " ", re.sub(rb"\x1b\[[0-9;?=<>]*[A-Za-z]", b" ", t).decode("cp437"))

    def key(self, k):
        self.new = b""
        self.s.sendall(k)

    def fail(self, why):
        print("FAILED:", why, "| program:", self.p.poll(), "\n last text:", self.text()[-1500:], flush=True)
        self.p.kill()
        sys.exit(1)

    def hang_up(self):
        self.s.close()
        try:
            rc = self.p.wait(20)
        except subprocess.TimeoutExpired:
            self.fail("still running 20 seconds after the caller hung up")
        if rc < 0:
            self.fail("killed by signal %d after the caller hung up" % -rc)
        print("  ok: ends after a hang-up, exit code", rc, flush=True)
        shutil.rmtree(self.dir, ignore_errors=True)

    def drive(self, item=b"S"):
        self.until("Start a patrol", 30, "title and menu")
        self.key(item)


args = sys.argv[1:]
soak = args[:1] == ["--soak"]
cmd = args[1:] if soak else args
if not cmd:
    sys.exit(__doc__)
home = tempfile.mkdtemp(prefix="ash-home-")              # the door keeps its scores beside the program
atexit.register(shutil.rmtree, home, ignore_errors=True)
cmd[-1] = shutil.copy2(cmd[-1], home)
print(subprocess.run(cmd + ["--version"], check=True, capture_output=True, text=True).stdout.strip(), flush=True)

if soak:
    print("drives itself up to the Juggernaut and past it")
    c = Call(cmd, env={"ASHLINE_BOT": "1", "ASHLINE_GOD": "1", "ASHLINE_BOSS": "1", "ASHLINE_SEED": "5"})
    c.drive()
    c.until("RUST CITY", 240, "the boss beaten, sector 2")
    c.hang_up()
else:
    print("plain ANSI")
    c = Call(cmd)
    c.drive()
    c.until("DUSTBOWL", 20, "on the road")
    c.until(lambda: len(c.new) > 30000, 60, "rolling")
    if b"\x1b_" in c.raw:
        c.fail("sent SyncTERM codes to a plain terminal")
    c.key(b"Q")
    c.until("ABANDON", 10, "asks before it gives up")
    c.key(b"Y")
    c.until("Final score", 10, "the result")
    time.sleep(1.2)
    c.key(b" ")
    c.until("HALL OF WARDENS.*Tester", 10, "and the Hall of Wardens")
    c.key(b"X")
    c.drive(b"T")
    c.until("DUSTBOWL", 20, "Today's Patrol")
    c.until(lambda: len(c.new) > 30000, 60, "some way down the road")
    c.hang_up()                                       # in the middle of it: the score still counts
    today = os.path.join(home, "data", "today.txt")
    if not os.path.exists(today) or "Tester" not in open(today).read():
        sys.exit("FAILED: a patrol cut off by a hang-up was not recorded")
    print("  ok: the patrol cut short was recorded")
    for cell in () if VER == b"SyncTERM 1.10a" else ((8, 16), (9, 16), (8, 14), (8, 8)):      # there HD is only for who picks it
        print("HD, %dx%d characters" % cell)
        c = Call(cmd, hd=cell)
        c.drive()
        c.until(lambda: c.new.count(b"SyncTERM:P;Copy;B=0") > 90, 60, "90 frames of road")
        if b"LoadPBM" not in c.raw:
            c.fail("no mask sent: SyncTERM ignores a JXL's alpha")
        c.hang_up()
    print("a screen mode without HD")
    c = Call(cmd, hd=(16, 16))
    c.until("Start a patrol", 30, "title and menu")
    c.key(b"O")
    c.until("For HD set SyncTERM's Screen Mode", 10, "Options says why there is no HD")
    if b"SyncTERM:P;" in c.raw:
        c.fail("sent HD pictures anyway")
    c.hang_up()
print("all passed")
