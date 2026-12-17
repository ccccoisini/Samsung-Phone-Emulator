#!/usr/bin/env python3
import argparse
import glob
import os
import signal
import socket
import subprocess
import sys
import time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUN_DIR = os.path.join(REPO, "run-macos")
SCREENSHOT_WAIT_SECONDS = 10
REPLY_TIMEOUT_SECONDS = 600


class Ordered(argparse.Action):
    def __call__(self, parser, namespace, values, option_string=None):
        steps = getattr(namespace, "steps", None) or []
        steps.append((self.dest, values if isinstance(values, list) else [values] if values is not None else []))
        namespace.steps = steps


def stamp():
    return time.strftime("%Y%m%d-%H%M%S")


def live_sockets():
    found = []
    for path in sorted(glob.glob(os.path.join(RUN_DIR, "*.sock"))):
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as probe:
                probe.connect(path)
            found.append(path)
        except OSError:
            pass
    return found


def emulator_pids():
    listing = subprocess.run(["ps", "-axo", "pid=,comm="], capture_output=True, text=True).stdout
    return [int(line.split()[0]) for line in listing.splitlines() if line.strip().endswith("dm2q-emu")]


def pick_socket(requested):
    if requested:
        return os.path.abspath(requested)
    found = live_sockets()
    if len(found) > 1:
        sys.exit("several emulators are listening (%s); choose one with --socket" % ", ".join(found))
    return found[0] if found else None


class Link:
    def __init__(self, path):
        self.connection = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.connection.settimeout(REPLY_TIMEOUT_SECONDS)
        try:
            self.connection.connect(path)
        except OSError:
            sys.exit("no emulator is listening on %s" % path)
        self.buffer = b""

    def send(self, line):
        self.connection.sendall(line.encode() + b"\n")
        output = []
        while True:
            while b"\n" not in self.buffer:
                chunk = self.connection.recv(4096)
                if not chunk:
                    sys.exit("the emulator closed the control socket")
                self.buffer += chunk
            reply, self.buffer = self.buffer.split(b"\n", 1)
            reply = reply.decode()
            if reply == "ok":
                return output
            if reply.startswith("error: "):
                sys.exit("%s: %s" % (line, reply))
            output.append(reply)


def wait_for_file(path):
    deadline = time.time() + SCREENSHOT_WAIT_SECONDS
    while time.time() < deadline:
        if os.path.exists(path):
            return True
        time.sleep(0.1)
    return False


def key_line(name, values):
    return name if not values else "%s %d" % (name, values[0])


def build_line(step, values):
    if step == "pwbtn":
        return key_line("power", values)
    if step in ("volup", "voldown"):
        return key_line(step, values)
    if step in ("tap", "hold", "swipe", "down", "up", "sleep"):
        return " ".join([step] + [str(value) for value in values])
    if step == "sensor":
        return " ".join(values)
    if step == "orientation":
        return "orientation " + values[0]
    if step == "gpu_record":
        return "gpu-record " + os.path.abspath(values[0])
    if step == "gpu_record_stop":
        return "gpu-record-stop"
    if step in ("connect_usb", "disconnect_usb"):
        return step.replace("_", "-")
    if step == "raw":
        return values[0]
    raise ValueError(step)


def run_signal_only(steps):
    pids = emulator_pids()
    if len(pids) != 1:
        sys.exit("no control socket found and %d emulators running; relaunch with tools/macos/run-stock.sh" % len(pids))
    for step, values in steps:
        if step != "pwbtn" or values:
            sys.exit("this emulator was started without a control socket; only a plain --pwbtn works until it is relaunched")
        os.kill(pids[0], signal.SIGUSR2)
        print("power key tapped (SIGUSR2 to pid %d)" % pids[0])


def run(arguments):
    steps = getattr(arguments, "steps", None) or []
    if not steps:
        sys.exit("nothing to do; see --help")
    path = pick_socket(arguments.socket)
    if not path:
        run_signal_only(steps)
        return
    link = Link(path)
    for step, values in steps:
        if step == "ram_dump":
            target = os.path.abspath(values[0] if values else os.path.join(RUN_DIR, "ram-%s.bin" % stamp()))
            print("writing guest ram to %s ..." % target, flush=True)
            link.send("ram-dump " + target)
            print("ram dump written: %s (%.1f GiB)" % (target, os.path.getsize(target) / 2 ** 30))
            continue
        if step == "screenshot":
            target = os.path.abspath(values[0] if values else os.path.join(RUN_DIR, "screenshot-%s.png" % stamp()))
            if os.path.exists(target):
                os.remove(target)
            link.send("screenshot " + target)
            if not wait_for_file(target):
                sys.exit("the window did not write %s" % target)
            print("screenshot saved: %s" % target)
            continue
        if step == "stats":
            for reply in link.send("stats"):
                print(reply if not arguments.stats_table else "\n".join(reply.split()))
            continue
        if step == "layer_dump":
            for reply in link.send("layer-dump " + os.path.abspath(values[0])):
                print(reply)
            continue
        if step == "panel":
            for reply in link.send("panel"):
                print(reply if not arguments.stats_table else "\n".join(reply.split()))
            continue
        if step == "snapshot":
            target = os.path.abspath(values[0])
            link.send("snapshot " + target)
            print("snapshot requested: %s (disk clone at %s.disk)" % (target, target))
            continue
        link.send(build_line(step, values))
        print("ok: %s" % step.replace("_", "-"))


def main():
    parser = argparse.ArgumentParser(
        description="Control a running dm2q emulator. Steps run in the order given, e.g. --pwbtn --sleep 1000 --swipe 540 2000 540 600",
        epilog="Commands go to the control socket that tools/macos/run-stock.sh opens at run-macos/FIRMWARE.sock.")
    parser.add_argument("--socket", help="control socket (default: the only live run-macos/*.sock)")
    keys = parser.add_argument_group("buttons")
    keys.add_argument("--pwbtn", nargs="?", type=int, const=None, action=Ordered, metavar="MS", help="press the power button (hold MS for a long press)")
    keys.add_argument("--volup", nargs="?", type=int, const=None, action=Ordered, metavar="MS", help="press volume up")
    keys.add_argument("--voldown", nargs="?", type=int, const=None, action=Ordered, metavar="MS", help="press volume down")
    touch = parser.add_argument_group("touch (panel pixels, 1080 wide)")
    touch.add_argument("--tap", nargs=2, type=int, action=Ordered, metavar=("X", "Y"))
    touch.add_argument("--hold", nargs=3, type=int, action=Ordered, metavar=("X", "Y", "MS"))
    touch.add_argument("--swipe", nargs="+", type=int, action=Ordered, metavar="N", help="X1 Y1 X2 Y2 [MS]")
    touch.add_argument("--down", nargs=2, type=int, action=Ordered, metavar=("X", "Y"))
    touch.add_argument("--up", nargs=2, type=int, action=Ordered, metavar=("X", "Y"))
    capture = parser.add_argument_group("capture")
    capture.add_argument("--screenshot", nargs="?", const=None, action=Ordered, metavar="PATH", help="save the window as PNG (default run-macos/screenshot-TIME.png)")
    capture.add_argument("--ram-dump", nargs="?", const=None, action=Ordered, metavar="PATH", help="write guest RAM while running (default run-macos/ram-TIME.bin)")
    capture.add_argument("--snapshot", nargs=1, action=Ordered, metavar="PATH", help="save a resumable machine snapshot (and PATH.disk)")
    capture.add_argument("--gpu-record", nargs=1, action=Ordered, metavar="PATH")
    capture.add_argument("--gpu-record-stop", nargs=0, action=Ordered)
    capture.add_argument("--stats", nargs=0, action=Ordered,
                         help="print display latency statistics (touch, irq, commit, done, present) since the previous --stats")
    capture.add_argument("--layer-dump", nargs=1, action=Ordered, metavar="PREFIX",
                         help="write each latched layer's raw colour and UBWC flag planes and decoded pixels to PREFIX-L<n>-*.bin")
    capture.add_argument("--panel", nargs=0, action=Ordered,
                         help="print the panel power state (DCS sleep, display on, idle, brightness), interface enables and panel content")
    capture.add_argument("--stats-table", action="store_true", help="print --stats one key=value per line")
    sensors = parser.add_argument_group("sensors")
    sensors.add_argument("--sensor", nargs="+", action=Ordered, metavar="ARG",
                         help="accel|gyro|mag X Y Z, pressure|light|temperature V, proximity near|far")
    sensors.add_argument("--orientation", nargs=1, action=Ordered,
                         choices=["portrait", "reverse-portrait", "landscape", "reverse-landscape", "flat"])
    usb = parser.add_argument_group("usb")
    usb.add_argument("--connect-usb", nargs=0, action=Ordered, help="plug the usb cable into the emulated host (the default at boot); with usb debugging on, the phone returns to adb as emulator-5554")
    usb.add_argument("--disconnect-usb", nargs=0, action=Ordered, help="unplug the usb cable")
    other = parser.add_argument_group("other")
    other.add_argument("--sleep", nargs=1, type=int, action=Ordered, metavar="MS", help="wait between steps")
    other.add_argument("--raw", nargs=1, action=Ordered, metavar="LINE", help="send one control line as is")
    run(parser.parse_args())


if __name__ == "__main__":
    main()
