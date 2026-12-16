"""Exercise the actual terminal process, even without a window or sound server."""
import base64
import fcntl
import os
from pathlib import Path
import re
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time
import zlib

BEGIN = b"\033[?2026h"
END = b"\033[?2026l"
QUERY = b"\033[?u\033[c"


def resize(fd, cols, rows):
    win = struct.pack("HHHH", rows, cols, cols * 8, rows * 16)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, win)


def exercise(binary, directory, enhanced, delayed=False):
    master, tty = os.openpty()
    old = termios.tcgetattr(tty)
    resize(tty, 80, 25)
    # No audio sink discovery, inherited save directories or graphics devices.
    env = dict(PATH=directory, HOME=directory, TMPDIR=directory, TERM="xterm-kitty",
               PLEB_DRIVER_PROFILE=directory, KITTYFB_SKIP_PROBE="1",
               KITTYFB_TRANSPORT="inline")
    child = subprocess.Popen([binary, "--stats", "--seed", "42", "--no-save"],
                             stdin=tty, stdout=tty, stderr=subprocess.PIPE, env=env)
    stream = bytearray()
    index = 0

    def send(keys):
        assert os.write(master, keys) == len(keys)

    def until(token):
        nonlocal index
        limit = time.monotonic() + 5
        while True:
            pos = stream.find(token, index)
            if pos >= 0:
                start = index
                index = pos + len(token)
                return bytes(stream[start:pos])
            if child.poll() is not None or time.monotonic() >= limit:
                raise RuntimeError(f"Missing {token!r}, exit={child.poll()}, "
                                   f"tail={stream[-96:]!r}")
            if select.select([master], [], [], .1)[0]:
                stream.extend(os.read(master, 65536))

    def frame(measure_boost=False):
        until(BEGIN)
        packet = until(END)
        width, height = re.search(rb",s=(\d+),v=(\d+),", packet).groups()
        chunks = re.findall(rb"\x1b_G[^;\x1b]*;([^\x1b]+)\x1b\\", packet)
        rgb = zlib.decompress(base64.b64decode(b"".join(chunks), validate=True))
        assert len(rgb) == int(width) * int(height) * 3
        if measure_boost:
            # Compare the fill of the boost gauge, tolerating partial cells.
            # Title animation or coasting alone would also change the CRC.
            assert (int(width), int(height)) == (640, 384)
            fill = bytes.fromhex("58ecd7")
            return sum(rgb[(640*y+470)*3:(640*y+607)*3].count(fill)
                       for y in range(326, 338))
        return int(width), int(height), zlib.crc32(rgb)

    def settled(keys):
        send(keys)
        if keys == b"\033":
            time.sleep(.1)  # Allow standalone Escape to disambiguate from Alt.
        last = frame()
        for _ in range(30):
            send(b"x")  # Wake a static page without changing state.
            current = frame()
            if current == last:
                return last
            last = current
        raise RuntimeError("Expected a static menu")

    def resized(size):
        # Discard a straggler from the old window. With no more input,
        # a dropped first repaint must be replaced before the idle heartbeat.
        for _ in range(20):
            first = frame()
            if first[:2] == size:
                start = time.monotonic()
                assert frame() == first
                assert time.monotonic() - start < .85
                return first
        raise RuntimeError(f"Missing resized frame {size!r}")

    try:
        until(QUERY)
        response = (b"\033[?15u" if enhanced else b"") + b"\033[?1;2c"
        if not delayed:
            send(response)
        title = frame()
        if delayed:
            send(response)
        assert title[:2] == (640, 384), title
        assert re.search(rb"\x1b\[>\d+u", stream)
        esc = b"\033[27u" if enhanced else b"\033"
        send(b"\r")
        for _ in range(4):
            frame()
        full = frame(measure_boost=True)
        child.send_signal(signal.SIGINT)
        send(b"\x03\033[99;5u")
        send(b"\033[119;1:1u\033[32;1:1u" if enhanced else b"w ")
        assert frame() != frame()
        stop = time.monotonic() + .85
        while time.monotonic() < stop:
            frame()
        remaining = frame(measure_boost=True)
        assert full > 100 and (remaining < full*.85) == enhanced, (full, remaining)
        if enhanced:
            send(b"\033[32;1:3u\033[119;1:3u")
        paused = settled(esc)
        assert paused != title
        child.send_signal(signal.SIGINT)
        # Neither form of Ctrl+C nor a pasted quit sequence may act as a command.
        assert settled(b"\x03\033[99;5u\033[200~qd\r\033[201~") == paused
        assert settled(b"q") != paused
        assert settled(b"\r") == paused  # Cancel is the default.
        send(esc)
        for _ in range(4):
            frame()
        assert frame() != frame()
        lost = settled(b"\033[O")
        assert settled(esc) == lost
        assert settled(b"\033[I") == lost  # Refocus does not resume.
        send(b"\r")
        for _ in range(4):
            frame()
        resize(tty, 40, 12)
        tiny = resized((320, 176))
        assert settled(esc) == tiny
        assert settled(b"q") != tiny
        assert settled(b"\r") == tiny
        resize(tty, 100, 31)
        resized((800, 480))
        send(b"q")
        frame()
        send(b"d\r")
        until(b"\033[?1049l")
        assert child.wait(timeout=4) == 0
        stats = child.stderr.read().decode()
        assert "Driver inline" in stats and " 0 failed." in stats, stats
        assert ("key events" if enhanced else "press only") in stats, stats
        assert stream.count(BEGIN) == stream.count(END)
        assert b"\033[<u" in stream
        assert b"\033[?25h" in stream and b"\033[?2004l" in stream
        assert termios.tcgetattr(tty) == old
        assert not list(Path(directory).iterdir())
        print("PASS", stats.strip())
    finally:
        if child.poll() is None:
            child.kill()
        child.wait()
        child.stderr.close()
        os.close(tty)
        os.close(master)


if __name__ == "__main__":
    for mode, late in ((True, False), (False, False), (True, True)):
        with tempfile.TemporaryDirectory(dir=".", prefix=".drive-") as temp:
            exercise(sys.argv[1], str(Path(temp).resolve()), mode, late)
