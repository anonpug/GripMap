# SPDX-License-Identifier: MPL-2.0
"""The desktop build as NBT Manager starts it (the health check without a
window; user launches under Xvfb with a controller socket, a data folder, the
car's readings), the signed package and the notices."""

import hashlib
import io
import os
from pathlib import Path
import re
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
APP = Path(os.environ.get("NBT_GRIPMAP_APP", ROOT / "build/nbt-gripmap-host"))
MGR_DIR = Path(os.environ.get("NBT_MGR_DIR", ROOT.parent / "manager"))
SDK_DIR = Path(os.environ.get("NBT_SDK_DIR", ROOT.parent / "sdk"))

PRESS, BACK = 1 << 0, 1 << 2  # the SDK's nbt/controller_wire.h
PAGE_FD = 11  # where NBT Manager passes the phone's page; kept free here
os.dup2(os.open(os.devnull, os.O_RDWR), PAGE_FD)
HUD_FD = 21  # and the channel to the cluster and the head-up display
os.dup2(os.open(os.devnull, os.O_RDWR), HUD_FD)


def xvfb():
    r, w = os.pipe()
    proc = subprocess.Popen(
        ["Xvfb", "-displayfd", str(w), "-screen", "0", "1280x480x24", "-nolisten", "tcp"],
        pass_fds=(w,), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(w)
    number = b""
    while not number.endswith(b"\n"):
        ready, _, _ = select.select([r], [], [], 10)
        chunk = os.read(r, 1) if ready else b""
        if not chunk:
            break
        number += chunk
    os.close(r)
    return proc, ":" + number.decode().strip()


class App:
    """The application, its log (standard error) read by line."""

    def __init__(self, env, args=(), pass_fds=()):
        full = {k: v for k, v in os.environ.items() if not k.startswith("NBT_") and k != "DISPLAY"}
        full.update(env)
        self.proc = subprocess.Popen([str(APP), *args], stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE, env=full, pass_fds=pass_fds,
                                     # A write past a limit fails instead of ending it.
                                     preexec_fn=lambda: signal.signal(signal.SIGXFSZ, signal.SIG_IGN))
        self.lines, self.seen, self.buf = [], [], b""

    def wait(self, pattern, timeout=20.0):
        regex, deadline = re.compile(pattern), time.monotonic() + timeout
        while True:
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace")
                self.lines.append(line)
                self.seen.append(line)
            for i, line in enumerate(self.lines):
                if regex.search(line):
                    del self.lines[: i + 1]
                    return line
            fd = self.proc.stderr.fileno()
            left = deadline - time.monotonic()
            ready, _, _ = select.select([fd], [], [], max(0.0, left)) if left > 0 else ([], [], [])
            chunk = os.read(fd, 4096) if ready else b""
            if not chunk:
                raise AssertionError(f"no line matching {pattern!r}; saw {self.seen[-30:]!r}")
            self.buf += chunk

    def stop(self, sig=signal.SIGTERM):
        """Sends `sig` (None: only waits for the end) and returns the status."""
        if sig is not None and self.proc.poll() is None:
            self.proc.send_signal(sig)
        _, err = self.proc.communicate(timeout=20)
        self.buf += err
        return self.proc.returncode

    def cpu(self):
        parts = Path(f"/proc/{self.proc.pid}/stat").read_text().rsplit(") ", 1)[1].split()
        return (int(parts[11]) + int(parts[12])) / os.sysconf("SC_CLK_TCK")


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
class CheckLaunchTest(unittest.TestCase):
    def test_reports_ready_and_touches_nothing(self):
        """As NBT Manager runs it after an install or an update: no display,
        ready on --ready-fd, heartbeats, then SIGTERM ends it with status 0.
        A damaged file in the data folder makes no difference to it."""
        with tempfile.TemporaryDirectory() as data:
            (Path(data) / "gripmap.dat").write_bytes(b"not a memory")
            lease = tempfile.TemporaryFile()
            rfd, wfd = os.pipe()
            env = {"NBT_LAUNCH": "check", "NBT_DATA_DIR": data}
            fds = (wfd, lease.fileno())
            app = App(env, ["--ready-fd", str(wfd), "--lease-fd", str(lease.fileno())], fds)
            os.close(wfd)
            try:
                app.wait(r"ready, 1280x480", timeout=5)
                for _ in range(2):  # ready, then a heartbeat
                    readable, _, _ = select.select([rfd], [], [], 5.0)
                    self.assertEqual(os.read(rfd, 1) if readable else b"", b"R")
                self.assertEqual(app.stop(), 0, app.seen[-20:])
                self.assertEqual([p.name for p in Path(data).iterdir()], ["gripmap.dat"])
                self.assertEqual((Path(data) / "gripmap.dat").read_bytes(), b"not a memory")
                self.assertFalse([line for line in app.seen if "memory:" in line or "car data" in line])
            finally:
                if app.proc.poll() is None:
                    app.proc.kill()
                os.close(rfd)


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
@unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
class UserLaunchTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="nbt-gripmap-"))
        self.data, self.cds = self.tmp / "data", self.tmp / "cds"
        self.data.mkdir()
        self.cds.mkdir()
        self.page, self.events = self.tmp / "page", self.tmp / "events"
        self.page.touch()
        self.events.touch()
        self.x, self.display = xvfb()
        self.speed, self.side, self.forward = 0, 0.0, 0.0
        self.quiet, self.feeding = threading.Event(), threading.Event()
        self.feeding.set()
        self.car = threading.Thread(target=self.drive, daemon=True)
        self.car.start()
        self.app_end = self.controller = None

    def tearDown(self):
        self.quiet.set()
        self.car.join()
        self.x.terminate()
        self.x.wait(timeout=5)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def drive(self):
        """The car's values, new every 0.1 s, as NBT Manager writes them."""
        n, due = 0, time.monotonic()
        while True:
            due += 0.1  # on time, however long the writing takes
            if self.quiet.wait(max(0, due - time.monotonic())):
                break
            if not self.feeding.is_set():
                continue
            n += 1
            for name, value in (
                    ("driving.acceleration", '{"acceleration":{"lateral":%.2f,"longitudinal":%.2f}}'
                     % (self.side, self.forward)),
                    ("driving.speedActual", '{"speedActual":%d}' % self.speed),
                    ("navigation.GPSExtendedInfo",
                     # More than the car is known to send: none of it may reach the log.
                     '{"GPSExtendedInfo":{"altitude":7341,"heading":90.0000,"latitude":48.17683,'
                     '"longitude":11.55917,"quality":3,"speed":0}}'),
                    ("vehicle.time", '{"time":{"hour":15,"minute":41,"second":9,"date":23,"month":12,'
                                     '"weekday":3,"year":2026}}')):
                temporary = self.tmp / "cds-new"
                temporary.write_text(f"{n} {value}\n")
                temporary.rename(self.cds / f"nbt-bridge1-cds-{name}")

    def start(self, memory="memory: first run", caps="show,controller,car-data,companion",
              settle=True):
        for end in (self.app_end, self.controller):
            if end:
                end.close()
        self.app_end, self.controller = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(self.app_end.close)
        self.addCleanup(self.controller.close)
        env = {
            "NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
            "NBT_NO_AUDIO": "1", "NBT_DATA_DIR": str(self.data), "NBT_BRIDGE_CAPS": caps,
            "NBT_CONTROLLER_FD": str(self.app_end.fileno()), "NBT_SETTING_DEBUG_LOG": "on",
        }
        if "companion" in caps:
            with open(self.page, "r+b") as page:
                os.dup2(page.fileno(), PAGE_FD)
            env.update(NBT_COMPANION_FD=str(PAGE_FD), NBT_COMPANION_EVENTS=str(self.events))
        if "car-data" in caps:
            env["NBT_CDS_DIR"] = str(self.cds)
        if "hud" in caps:
            theirs, self.hud = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
            theirs.setblocking(False)
            self.hud.settimeout(3)
            self.addCleanup(self.hud.close)
            os.dup2(theirs.fileno(), HUD_FD)
            theirs.close()
            env["NBT_HUD_FD"] = str(HUD_FD)
        app = App(env, pass_fds=(self.app_end.fileno(), PAGE_FD, HUD_FD))
        os.dup2(os.open(os.devnull, os.O_RDWR), HUD_FD)
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(r"ready, 1280x480")
        self.assertRegex("\n".join(app.seen), memory)
        self.sequence, self.rotation = 0, 0
        self.send()
        if settle:
            time.sleep(0.6)  # a push this soon is taken for the entry's second one
        return app

    def send(self, keys=0):
        self.sequence += 1
        self.controller.send(struct.pack("<BBBBIIi", 0x43, 1, 1, 0, self.sequence, keys, self.rotation))

    def tap(self, key, wait=0.2):
        self.send(key)
        time.sleep(0.03)
        self.send()
        time.sleep(wait)

    def turn(self, by, wait=0.1):
        self.rotation += by
        self.send()
        time.sleep(wait)

    def widgets(self):
        return self.page.read_text().splitlines()[1:]

    def until(self, test, message, seconds=8):
        deadline = time.monotonic() + seconds
        while not test():
            self.assertLess(time.monotonic(), deadline, f"{message}: {self.widgets()}")
            time.sleep(0.05)

    def saved(self):
        return (self.data / "gripmap.dat").read_text().splitlines()

    def test_settings_are_kept_and_work_while_moving(self):
        app = self.start()
        app.wait(r"motion: 1")
        self.turn(3)
        self.tap(PRESS)  # Settings
        self.tap(PRESS)  # the next accent color
        app.wait(r"saved in", timeout=8)
        self.assertEqual(self.saved()[:2], ["gripmap 3", "settings 1 0 0 0 0 0"])
        self.speed, self.side = 57, 3.0
        app.wait(r"motion: 2")
        time.sleep(0.2)
        self.tap(PRESS)  # the next color, while it moves
        self.speed = 0
        app.wait(r"motion: 1")
        app.wait(r"feed: .*\"lateral\":3.00.* heading 90, (9\d|10\d) in 10 s", timeout=15)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        log = "\n".join(app.seen) + app.buf.decode(errors="replace")
        self.assertNotRegex(log, r"GPSExtendedInfo|altitude|7341|itude\":4|48\.17|11\.55")
        self.assertEqual(self.saved()[1], "settings 2 0 0 0 0 0")
        app = self.start("memory: loaded")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_the_phone_shows_bests_and_sessions(self):
        app = self.start()
        self.assertIn("phone page on", "\n".join(app.seen))
        app.wait(r"motion: 1")
        self.until(lambda: "text\tAs of 12/23/2026 3:41 PM" in self.widgets(), "no date")
        self.assertIn("text\tBest corner: nothing yet", self.widgets())
        self.speed, self.side = 57, 3.0
        self.until(lambda: any(w.startswith("text\tBest corner: 0.31 g") for w in self.widgets()), "no corner")
        self.assertIn("text\tSome of this is from before the sensor check had passed.", self.widgets())
        self.events.write_text("1\tview\tHistory\n")
        self.until(lambda: any(re.match(r"list\trows\t[^\t]+\t1\t0\t0\tThis session: corner 0.31 [LR], .*not checked", w)
                               for w in self.widgets()), "no history")
        self.events.write_text("1\tview\tHistory\n2\tview\tSensor check\n")
        self.until(lambda: any(re.match(r"text\tGas and brake: \d of 6 speed changes", w) for w in self.widgets()), "no sensor check")
        self.events.write_text("3\tview\tnonsense\n4\treset\t\n5\tview\tAll time\n")
        self.until(lambda: "text\tBest corner: nothing yet" in self.widgets(), "no all time")
        self.assertLessEqual({w.split("\t")[0] for w in self.widgets()}, {"title", "text", "choice"})
        self.speed = 0
        app.wait(r"saved in", timeout=8)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertRegex("\n".join(self.saved()), r"session 20261223 1541 \d+ 0 (306 0|0 306) 0 0")

    def offer(self, features):
        """What NBT Manager says the car's display takes (the SDK's nbt/hud_wire.h)."""
        now = int(time.monotonic() * 1000)
        self.hud.send(struct.pack("<BBBBQI97s", 1, 5, features, 0, now, 0, b""))

    def frame(self):
        """The next drawing: its kind, and its lines and boxes."""
        data = self.hud.recv(5000)
        version, kind, count, zero, at, number, body = struct.unpack("<BBBBQI97s", data)
        self.assertEqual((version, zero, number), (1, 0, 0))
        self.assertLess(abs(time.monotonic() * 1000 - at), 1000)
        self.assertEqual(body[6 * count:].strip(b"\0"), b"")
        return kind, [tuple(body[6 * i:6 * i + 6]) for i in range(count)]

    def test_the_circle_goes_to_the_cluster_when_switched_on(self):
        app = self.start(caps="show,controller,car-data,hud")
        self.assertIn("head-up display granted", "\n".join(app.seen))
        self.speed, self.side = 57, 3.0
        app.wait(r"motion: 2")
        self.offer(31)
        self.hud.settimeout(0.7)
        with self.assertRaises(socket.timeout):  # off until its owner wants it
            self.frame()
        self.hud.settimeout(3)
        self.turn(3)
        self.tap(PRESS)
        self.turn(5)
        self.tap(PRESS)
        self.offer(31)
        def newest():  # past what was sent before the last press
            time.sleep(0.4)
            self.hud.settimeout(0)
            while True:
                try:
                    self.frame()
                except BlockingIOError:
                    break
            self.hud.settimeout(3)
            self.offer(31)
            return self.frame()

        # Grip outline, Ring, Crosshair, Pointer, Number, each a press away.
        for lines, boxes in ((3, 1), (10, 1), (2, 1), (3, 1), (0, 9)):
            kind, shapes = newest()
            self.assertEqual((kind, sum(not s[5] for s in shapes), sum(s[5] for s in shapes)), (7, lines, boxes))
            self.offer(31)
            self.tap(PRESS)
        self.offer(31)
        while self.frame()[0] != 0:  # Off again
            pass
        self.tap(PRESS)
        kind, shapes = newest()
        boxes = [s for s in shapes if s[5]]
        self.assertEqual([(s[4], s[1] + s[3]) for s in boxes], [(3, 94)])  # amber, level
        self.assertEqual(abs((boxes[0][0] + boxes[0][2]) // 2 - 80), 10)  # 0.31 of 1.2 g
        start, count = time.monotonic(), 0
        while time.monotonic() - start < 2:
            self.offer(31)
            self.assertEqual(self.frame()[0], 7)
            count += 1
        self.assertIn(count, range(12, 24))
        self.feeding.clear()  # nothing current any more: taken back at once, and once
        deadline = time.monotonic() + 6
        while self.frame()[0] != 0:
            self.assertLess(time.monotonic(), deadline)
            self.offer(31)
        self.feeding.set()
        self.offer(31)
        self.assertEqual(self.frame()[0], 7)
        self.offer(1)  # a display for text only
        while self.frame()[0] != 0:
            pass
        self.offer(31)
        self.assertEqual(self.frame()[0], 7)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        while self.frame()[0] != 0:
            pass

    def test_back_closes(self):
        app = self.start()
        self.turn(1)
        self.tap(PRESS)
        self.tap(BACK)  # from History to the circle
        self.assertIsNone(app.proc.poll())
        self.tap(BACK)
        app.wait(r"BACK: closing", timeout=3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])
        self.assertEqual(list(self.data.iterdir()), [], "a look around wrote a file")

    def test_a_firm_press_of_back_is_enough(self):
        for seconds in (0.7, 1.1):  # longer than the SDK's tap, shorter than its hold
            app = self.start()
            self.turn(1)
            self.tap(PRESS)
            self.send(BACK)
            time.sleep(seconds)
            self.send()  # one page back, once
            time.sleep(0.5)
            self.assertIsNone(app.proc.poll())
            self.send(BACK)
            time.sleep(seconds)
            self.assertIsNone(app.proc.poll())  # only when it is let go
            self.send()
            app.wait(r"BACK: closing", timeout=3)
            self.assertEqual(app.stop(None), 0, app.seen[-20:])
        app = self.start()  # the link goes while BACK is down: that is no press
        self.send(BACK)
        time.sleep(0.7)
        self.sequence += 1
        self.controller.send(struct.pack("<BBBBIIi", 0x43, 1, 0, 0, self.sequence, 0, self.rotation))
        time.sleep(1)
        self.assertIsNone(app.proc.poll())
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertNotIn("closing", "\n".join(app.seen))
        app = self.start()  # held long, from any page
        self.turn(1)
        self.tap(PRESS)
        self.send(BACK)
        app.wait(r"BACK held: closing", timeout=3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])

    def test_a_second_push_on_the_entry_is_no_press(self):
        """People push an app's entry in iDrive twice. The second push reaches
        the app while it comes up, and would press what the knob is on."""
        app = self.start(settle=False)
        self.tap(PRESS)  # at once: ignored, or this opens Best
        time.sleep(0.6)
        self.turn(3)
        self.tap(PRESS)  # Settings
        self.tap(PRESS)  # the next accent color
        app.wait(r"saved in", timeout=8)
        self.assertEqual(self.saved()[1], "settings 1 0 0 0 0 0")
        app.proc.send_signal(signal.SIGUSR1)  # back from behind iDrive
        time.sleep(0.05)
        self.tap(PRESS)  # the second push again
        time.sleep(0.6)
        self.tap(PRESS)  # one that counts
        app.wait(r"saved in", timeout=8)
        self.assertEqual(self.saved()[1], "settings 2 0 0 0 0 0")
        # A press that waited while NBT Manager had the app stopped is old.
        app.proc.send_signal(signal.SIGSTOP)
        self.send(PRESS)
        self.send()
        time.sleep(3.5)
        app.proc.send_signal(signal.SIGCONT)
        app.proc.send_signal(signal.SIGUSR1)
        time.sleep(0.8)
        self.tap(PRESS)
        app.wait(r"saved in", timeout=8)
        self.assertEqual(self.saved()[1], "settings 3 0 0 0 0 0")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_without_permission_or_with_a_damaged_file(self):
        (self.data / "gripmap.dat").write_bytes(b"gripmap 1\nsettings 9")
        app = self.start("memory: damaged, starting afresh", caps="show,controller")
        self.assertIn("car data not granted", "\n".join(app.seen))
        self.assertEqual([p.name for p in self.data.iterdir()], ["gripmap.bad"])
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_stopped_feed_is_noticed_and_it_rests(self):
        app = self.start()
        app.wait(r"motion: 1")
        self.feeding.clear()
        app.wait(r"motion: 0", timeout=6)
        for lost in (False, True):
            if lost:
                self.app_end.shutdown(socket.SHUT_RDWR)
            start = app.cpu()
            time.sleep(2)
            self.assertLess(app.cpu() - start, 0.4, f"busy while idle (controller lost: {lost})")
        self.assertIsNone(app.proc.poll())
        self.assertEqual(app.stop(), 0, app.seen[-20:])


def manifest(package):
    """The lines a package says of itself: after magic, sizes and version."""
    data = package.read_bytes()
    size = struct.unpack(">8sIIQ", data[:24])[1]
    return data[24:24 + size].decode().splitlines()


def asset(package, name):
    """A file from the package's assets: after the signature the executable's
    zstd frame, then one with the files as a tar archive."""
    data = package.read_bytes()
    size = struct.unpack(">8sIIQ", data[:24])[1]
    says = dict(line.split("=", 1) for line in manifest(package) if "=" in line)
    start = 24 + size + 384 + int(says["executable_stored"])
    archive = subprocess.run(["zstd", "-dc"], input=data[start:], check=True, capture_output=True).stdout
    if len(archive) != int(says["assets_size"]) or hashlib.sha256(archive).hexdigest() != says["assets_sha256"]:
        raise AssertionError("the assets are not what the manifest says")
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        return tar.extractfile(name).read()


class PackageTest(unittest.TestCase):
    def test_make_package_builds_for_each_head_unit(self):
        """The documented command, with this checkout's own modules."""
        verify = MGR_DIR / "build" / "nbt-verify"
        built = {"armle-v7": ("qnx6.5-armv7le", ROOT / "build/nbt-gripmap.so"),
                 "x86": ("qnx6.5-x86", ROOT / "build-x86/nbt-gripmap.so")}
        if not verify.exists() or not all(payload.exists() for _, payload in built.values()):
            if os.environ.get("NBT_REQUIRE_PACKAGES"):
                self.fail("the modules or build/nbt-verify are missing")
            self.skipTest("the modules or the manager's build/nbt-verify are not built")
        with tempfile.TemporaryDirectory() as tmp:
            key, public = Path(tmp) / "app.key", Path(tmp) / "app.pub"
            subprocess.run(["openssl", "genrsa", "-out", key, "3072"], check=True, capture_output=True)
            subprocess.run(["openssl", "rsa", "-in", key, "-pubout", "-out", public], check=True, capture_output=True)
            for cpu, (platform, payload) in built.items():
                out = Path(tmp) / f"{platform}.nbt"
                made = subprocess.run(["make", "package", f"QNX_CPU={cpu}", f"PACKAGE_INPUT={payload}", f"PACKAGE={out}",
                                       f"APP_KEY={key}", "APP_VERSION=0.1.0", "APP_SEQ=1000",
                                       f"NBT_MGR_DIR={MGR_DIR.resolve()}", f"NBT_SDK_DIR={SDK_DIR.resolve()}"],
                                      cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(made.returncode, 0, made.stdout + made.stderr)
                for other in ("qnx6.5-armv7le", "qnx6.5-x86"):
                    code = subprocess.run([str(verify), "--platform", other, str(out), str(public), "gripmap",
                                           "nbt_6.5_armv7"], capture_output=True).returncode
                    self.assertEqual(code == 0, other == platform, f"{platform} package on {other}")

    def test_nbt_manager_takes_the_package(self):
        """Signed with a throw-away key, for both head units; one changed byte
        is refused."""
        verify = MGR_DIR / "build" / "nbt-verify"
        if not (MGR_DIR / "tools/package.py").exists() or not verify.exists():
            self.skipTest("the manager's tools/package.py or build/nbt-verify is missing")
        if not shutil.which("openssl"):
            self.skipTest("openssl is missing")
        built = {"qnx6.5-armv7le": ROOT / "build/nbt-gripmap.so", "qnx6.5-x86": ROOT / "build-x86/nbt-gripmap.so"}
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            key, public = tmp / "app.key", tmp / "app.pub"
            subprocess.run(["openssl", "genrsa", "-out", key, "3072"], check=True, capture_output=True)
            subprocess.run(["openssl", "rsa", "-in", key, "-pubout", "-out", public], check=True, capture_output=True)
            for platform, payload in built.items():
                if not payload.exists():  # a stand-in: an ELF header with the SDK's NBT ABI note
                    elf = bytearray(52)
                    elf[:7] = b"\x7fELF\x01\x01\x01"
                    note = struct.pack("<III", 4, 12, 1) + b"NBT\0" + struct.pack("<III", 1, 1, 1)
                    struct.pack_into("<HHI", elf, 16, 3, 40 if "arm" in platform else 3, 1)
                    struct.pack_into("<I", elf, 28, 52)
                    struct.pack_into("<HHH", elf, 40, 52, 32, 1)
                    payload = tmp / f"{platform}.so"
                    payload.write_bytes(bytes(elf) + struct.pack("<IIIIIIII", 4, 84, 0, 0, len(note), len(note), 4, 4) + note)
                package = tmp / f"{platform}.nbt"
                subprocess.run([sys.executable, "-B", str(MGR_DIR / "tools/package.py"), "@release/package.args",
                                "--version", "0.1.0", "--sequence", "1000", "--platform", platform, "--assets", "legal", "--key", str(key),
                                "--output", str(package), str(payload)], cwd=ROOT, check=True, capture_output=True)
                command = [str(verify), "--platform", platform, str(package), str(public), "gripmap", "nbt_6.5_armv7"]
                out = subprocess.run(command, check=True, capture_output=True, text=True).stdout.splitlines()
                for line in ("app=gripmap", "bridge=1.26", "bridge-uses=show,controller,runner",
                             "bridge-optional=status,live-settings,gamepad,touch,car-data,companion,hud,number-keys",
                             "bridge-cds=driving.acceleration,driving.speedActual,navigation.GPSExtendedInfo,vehicle.time"):
                    self.assertIn(line, out)
                self.assertEqual(asset(package, "NOTICE.txt"), (ROOT / "legal/NOTICE.txt").read_bytes())
                data = bytearray(package.read_bytes())
                data[-1] ^= 1
                package.write_bytes(data)
                self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)


class NoticeTest(unittest.TestCase):
    def test_the_notices_are_current(self):
        if not (SDK_DIR / "tools/third_party_notices.py").exists():
            self.skipTest("no SDK checkout for its notices")
        check = subprocess.run([sys.executable, str(ROOT / "tools/make_notice.py"), "--check"],
                               env=dict(os.environ, NBT_SDK_DIR=str(SDK_DIR)), capture_output=True, text=True)
        if check.returncode and "no picolibc notices" in check.stderr:
            self.skipTest("no NBT toolchain for its notices")
        self.assertEqual(check.returncode, 0, check.stderr)


if __name__ == "__main__":
    unittest.main()
