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
import shutil
import signal
import subprocess
import sys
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


def run_headless(tests, emulator, update):
    """Run the tests in PPSSPPHeadless; return the ones that failed."""
    # Ad hoc tests need WLAN and a server; the emulator doesn't keep appended config
    ini = os.path.join(HERE, "headless.ini")
    with open(ini, "w") as f:
        f.write("[Network]\nEnableWlan = True\nEnableAdhocServer = True\nproAdhocServer = 127.0.0.1\n")
    failed = []
    try:
        for t in tests:
            for f in ("result.txt", "screen.png"):
                if os.path.exists(os.path.join(HERE, t, f)):
                    os.remove(os.path.join(HERE, t, f))
            # host0: is tests/device, as with PSPLink, so tests can read each other's files
            cmd = [emulator, "--root", HERE, f"--appendconfig={ini}", "--adhoc-server",
                   "--timeout", str(TIMEOUT), os.path.join(HERE, t, f"{t}.prx")]
            try:
                run = subprocess.run(cmd, cwd=os.path.join(HERE, t), stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, text=True, timeout=TIMEOUT + 30)
                finished, out = run.returncode == 0, run.stdout
            except subprocess.TimeoutExpired as e:
                finished, out = False, e.stdout or ""
                out = out.decode(errors="replace") if isinstance(out, bytes) else out
            result = os.path.join(HERE, t, "result.txt")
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

    for t in tests:
        # -B: the makefiles don't depend on libosl.a, so force a relink against the installed one
        if subprocess.run(["make", "-B", "-C", os.path.join(HERE, t)], stdout=subprocess.DEVNULL).returncode:
            sys.exit(f"{t}: build failed")

    if args.headless:
        sys.exit(1 if run_headless(tests, args.headless, args.update) else 0)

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
