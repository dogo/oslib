#!/usr/bin/env python3
"""Build the device tests and run them on a PSP over USB with PSPLink.

The PSP must be running PSPLink with the cable plugged in (not in USB mode).
PSPLink runs each test from its own directory on host0:, so its result.txt
(and screen.png, if it saves one) lands in tests/device/<test>/ on the PC.
Both are compared with the expected.txt/expected.png recorded on a real PSP;
--update records them instead, after an intended change. Exits non-zero if any
test fails, differs from its expected output, writes no result or hangs.

--headless PPSSPPHeadless runs them in PPSSPP (2.0 or later) instead, no PSP needed. Where the
emulator's output differs from the PSP's, it is recorded next to the PSP's as
expected.headless.txt/.png (--headless --update writes those) and compared with instead.

    tests/device/run.py [--update] [--port 10000 | --headless PATH] [test ...]
"""
import argparse
import difflib
import os
import random
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TIMEOUT = 60  # seconds for one test to finish and PSPLink to reconnect


def compare(t, update, headless=False):
    """Problems with this test's outputs against its expected ones (none if --update)."""
    problems = []
    for out, exp in (("result.txt", "expected.txt"), ("screen.png", "expected.png")):
        out, exp = os.path.join(HERE, t, out), os.path.join(HERE, t, exp)
        if headless:
            emu = exp.replace("expected.", "expected.headless.")
            if update:
                # Record the emulator's output only where it differs from the PSP's
                if os.path.exists(out) and os.path.exists(exp) and open(out, "rb").read() == open(exp, "rb").read():
                    if os.path.exists(emu):
                        os.remove(emu)
                    continue
                exp = emu
            elif os.path.exists(emu):
                exp = emu
        if not os.path.exists(out):
            # A test may write no screenshot, unless one was recorded for it
            if os.path.exists(exp) and not update:
                problems.append(f"no {os.path.basename(out)} to compare with {os.path.basename(exp)}")
            continue
        if update:
            shutil.copyfile(out, exp)
        elif not os.path.exists(exp):
            problems.append(f"no {os.path.basename(exp)} (record one with --update)")
        elif open(out, "rb").read() != open(exp, "rb").read():
            problems.append(f"differs from {os.path.basename(exp)}")
            if out.endswith(".txt"):
                problems += [l.rstrip("\n") for l in difflib.unified_diff(
                    open(exp).readlines(), open(out).readlines(), "expected", "result")]
    return problems


def shell_ready(port):
    """Wait until PSPLink's shell answers: right after a USB (re)connect it can drop commands."""
    end = time.time() + TIMEOUT
    while time.time() < end:
        r = subprocess.run(["pspsh", "-p", str(port), "-e", "ls"], cwd=HERE,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=10)
        if r.returncode == 0 and b"Listing" in r.stdout:
            return True
        time.sleep(0.5)
    return False


def report(t, finished, text, update, headless=False):
    """Print the test's result and return whether it passed."""
    ok = bool(finished and text)
    # A recorded emulator output may hold FAIL lines (PSP behaviour PPSSPP doesn't model), and
    # --headless --update records whatever the emulator gives
    recorded = headless and os.path.exists(os.path.join(HERE, t, "expected.headless.txt"))
    if ok and not recorded and not (headless and update):
        ok = "FAIL" not in text and " NO" not in text
    problems = compare(t, update, headless) if ok else []
    ok = ok and not problems
    print(f"{'PASS' if ok else 'FAIL'} {t}" + ("" if finished else " (timed out)"))
    print("".join("    " + line + "\n" for line in text.splitlines() + problems), end="")
    return ok


def instances(t):
    """How many PSPs the test runs on at once (its `instances` file; 1 without one)."""
    path = os.path.join(HERE, t, "instances")
    return int(open(path).read()) if os.path.exists(path) else 1


def wait_for_server(port=27312, timeout=5.0):
    """Wait until a local server listens, e.g. instance 1's ad hoc server, which the others log in to."""
    end = time.time() + timeout
    while time.time() < end:
        try:
            socket.create_connection(("127.0.0.1", port), timeout=0.1).close()
            return
        except OSError:
            time.sleep(0.01)


def run_instances(emulator, t, ini, n):
    """Run test t on n emulator instances; return whether all exited cleanly, and their output."""
    prx = os.path.join(HERE, t, f"{t}.prx")
    # host0: is tests/device, as with PSPLink, so tests can read each other's files
    base = [emulator, "--root", HERE, f"--appendconfig={ini}", "--timeout", str(TIMEOUT)]
    # A test can script the emulator, e.g. --press to hold buttons at given emulated times
    extra = os.path.join(HERE, t, "headless.args")
    if os.path.exists(extra):
        base += open(extra).read().split()
    sync = None
    if n > 1:
        # As PPSSPP's Tools/adhoc_multi.py: instances at PSP speed, kept in step in emulated time
        # through a shared file, on fresh ports so sockets a previous run left in TIME_WAIT don't
        # matter (10000 and up keeps the PSP's ports above 1024)
        fd, sync = tempfile.mkstemp(prefix="ppsspp-sync-")
        os.write(fd, bytes(4096))
        os.close(fd)
        base += ["--realtime", f"--sync-file={sync}", f"--sync-count={n}",
                 f"--port-offset={random.randrange(10000, 11600)}"]
    procs = []
    try:
        for i in range(n):
            cmd = base + [f"--instance={i + 1}"] + (["--adhoc-server"] if i == 0 else []) + [prx]
            log = tempfile.TemporaryFile()  # not a pipe: a full one would stop an instance, and the sync all
            procs.append((subprocess.Popen(cmd, cwd=os.path.join(HERE, t), stdout=log,
                                           stderr=subprocess.STDOUT), log))
            if i == 0 and n > 1:
                wait_for_server()
        finished, out = True, ""
        for proc, log in procs:
            try:
                finished = proc.wait(timeout=TIMEOUT + 30) == 0 and finished
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
                finished = False
            log.seek(0)
            out += log.read().decode(errors="replace")
            log.close()
        return finished, out
    finally:
        for proc, _ in procs:
            if proc.poll() is None:
                proc.kill()
        if sync:
            os.remove(sync)


def run_headless(tests, emulator, update):
    """Run the tests in PPSSPPHeadless; return the ones that failed."""
    # Ad hoc tests need WLAN and instance 1's built-in server; the emulator doesn't keep appended config
    ini = os.path.join(HERE, "headless.ini")
    with open(ini, "w") as f:
        f.write("[Network]\nEnableWlan = True\nproAdhocServer = 127.0.0.1\n")
    failed = []
    try:
        for t in tests:
            d = os.path.join(HERE, t)
            for f in os.listdir(d):
                if f in ("result.txt", "screen.png") or f.startswith("result-"):
                    os.remove(os.path.join(d, f))
            n = instances(t)
            # A test's server.py answers it on 127.0.0.1:8123 while it runs
            server = None
            try:
                # inside the try, so an interruption while it starts still stops it
                if os.path.exists(os.path.join(d, "server.py")):
                    server = subprocess.Popen([sys.executable, "-I", "server.py", "8123"], cwd=d,
                                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    wait_for_server(8123)
                finished, out = run_instances(emulator, t, ini, n)
            finally:
                if server:
                    server.kill()
                    server.wait()
            if n > 1:
                # Each PSP writes result-<role>.txt; compare them as one
                parts = sorted(f for f in os.listdir(d) if f.startswith("result-"))
                with open(os.path.join(d, "result.txt"), "w") as r:
                    r.write("".join(f"== {f}\n" + open(os.path.join(d, f)).read() for f in parts))
                finished = finished and len(parts) == n
            result = os.path.join(d, "result.txt")
            text = open(result).read() if os.path.exists(result) else ""
            if not report(t, finished, text, update, headless=True):
                failed.append(t)
            if not finished:
                print("".join("    " + line + "\n" for line in out.splitlines()[-15:]), end="")
    finally:
        os.remove(ini)
    return failed


def main():
    # Run the finally below on SIGTERM too (e.g. from timeout), so usbhostfs_pc isn't left holding the port
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=10000, help="usbhostfs_pc/pspsh base port")
    parser.add_argument("--update", action="store_true", help="record the outputs as the expected ones")
    parser.add_argument("--headless", metavar="PATH", help="run in this PPSSPPHeadless instead of on a PSP")
    parser.add_argument("tests", nargs="*", help="test directories (default: all)")
    args = parser.parse_args()
    tests = args.tests or sorted(d for d in os.listdir(HERE) if os.path.exists(os.path.join(HERE, d, "makefile")))
    if not args.headless:
        # PSPLink drives one PSP, presses no buttons, and the PSP here has no Wi-Fi profile
        skip = [t for t in tests if instances(t) > 1 or
                any(os.path.exists(os.path.join(HERE, t, f)) for f in ("headless.args", "server.py"))]
        if skip:
            print(f"skipped (need several PSPs, scripted buttons or networking; run with --headless): {' '.join(skip)}")
            tests = [t for t in tests if t not in skip]

    for t in tests:
        # -B: the makefiles don't depend on libosl.a, so force a relink against the installed one
        if subprocess.run(["make", "-B", "-C", os.path.join(HERE, t)], stdout=subprocess.DEVNULL).returncode:
            sys.exit(f"{t}: build failed")

    if args.headless:
        # Tests run from their own directory: a path with a directory in it is relative to ours,
        # a bare name is looked up in PATH
        emulator = os.path.abspath(args.headless) if os.sep in args.headless else args.headless
        sys.exit(1 if run_headless(tests, emulator, args.update) else 0)

    # Another usbhostfs_pc (e.g. left over from a killed run) can grab the PSP when PSPLink
    # reconnects after a test, and this run then never sees the test end
    if shutil.which("pgrep") and subprocess.run(["pgrep", "-x", "usbhostfs_pc"], stdout=subprocess.DEVNULL).returncode == 0:
        sys.exit("another usbhostfs_pc is running and would compete for the PSP: stop it first")

    hostfs = subprocess.Popen(["stdbuf", "-oL", "usbhostfs_pc", "-b", str(args.port), "."], cwd=HERE,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    connected = threading.Semaphore(0)
    bind_failed = threading.Event()
    start = time.time()
    log = []  # timestamped usbhostfs_pc and pspsh output, shown when a test times out
    # ...and kept in run.log as it happens, in case this run is killed before it can show it
    log_file = open(os.path.join(HERE, "run.log"), "w")

    def note(line):
        log.append(f"    {time.time() - start:7.1f}s {line.rstrip()}")
        log_file.write(log[-1] + "\n")
        log_file.flush()

    def watch():
        for line in hostfs.stdout:
            note(line)
            if "Connected to device" in line:
                connected.release()
            elif line.startswith("bind:"):  # it keeps going without the shell port
                bind_failed.set()
                connected.release()
    threading.Thread(target=watch, daemon=True).start()

    failed = []
    try:
        if not connected.acquire(timeout=TIMEOUT):
            sys.exit("PSP not found: start PSPLink on it with the USB cable plugged in")
        if bind_failed.is_set():
            sys.exit(f"port {args.port} is in use (another usbhostfs_pc?): pass --port")
        for t in tests:
            if not shell_ready(args.port):
                sys.exit("PSPLink's shell does not answer")
            for f in ("result.txt", "screen.png"):
                if os.path.exists(os.path.join(HERE, t, f)):
                    os.remove(os.path.join(HERE, t, f))
            launch = subprocess.run(["pspsh", "-p", str(args.port), "-e", f"./{t}/{t}.prx"], cwd=HERE,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=TIMEOUT)
            note(f"pspsh: {launch.stdout.strip()} (exit {launch.returncode})")
            # sceKernelExitGame resets PSPLink, which reconnects: that's the end of the test.
            finished = connected.acquire(timeout=TIMEOUT)
            result = os.path.join(HERE, t, "result.txt")
            text = open(result).read() if os.path.exists(result) else ""
            if not report(t, finished, text, args.update):
                failed.append(t)
            if not finished:
                print("\n".join(log[-15:]))
                # A crashed test leaves its thread stopped in PSPLink: show why, and reset PSPLink
                # so the next run starts clean
                crash = subprocess.run(["pspsh", "-p", str(args.port), "-e", "exprint"], cwd=HERE,
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=10)
                print("".join("    " + line + "\n" for line in crash.stdout.splitlines()[:9]), end="")
                subprocess.run(["pspsh", "-p", str(args.port), "-e", "reset"], cwd=HERE,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10)
                break  # the rest would run on a PSPLink that is restarting
    finally:
        hostfs.terminate()
        # usbhostfs_pc prints "Exiting" but can stay stuck in a USB call (seen right after
        # PSPLink reconnects); it must be gone, or it holds the ports and the PSP for the next run
        try:
            hostfs.wait(timeout=5)
        except subprocess.TimeoutExpired:
            hostfs.kill()
            hostfs.wait()
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
