#!/usr/bin/env python3
# SEIRO FLAG service tool.
# SPDX-License-Identifier: MIT
"""
Service tool for SEIRO FLAG (SimHub must be CLOSED while it runs: the COM port is exclusive).

  python seiro_tool.py list                    list serial ports, mark SEIRO FLAG devices
  python seiro_tool.py identify                SimHub-style identification (what SimHub sees)
  python seiro_tool.py info | stats | get      device state / settings
  python seiro_tool.py arrow                   orientation pattern (arrow must point UP)
  python seiro_tool.py rotate N                N = 0..3 quarter turns clockwise, saved to EEPROM
  python seiro_tool.py set KEY VALUE [--save]  any setting (rot mirror layout maxbr intro limit static chr chg chb timeout)
  python seiro_tool.py calibrate               current calibration with a USB tester (interactive)
  python seiro_tool.py demo                    play racing flags as SimHub would send them
  python seiro_tool.py intro                   replay the welcome animation
  python seiro_tool.py selftest [--json F]     automatic production test (exit code 0 = PASS)
Common option: --port COMx (default: auto-detect by USB VID/PID / name)
"""
import argparse
import json
import sys
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial is required:  python -m pip install pyserial")

USB_IDS = [(0x1209, 0x0001)]          # keep in sync with build_env/.../boards.txt
PRODUCT_MARKERS = ("SEIRO FLAG", "SHD,SEIRO")
SYNC = b"\xff" * 6
TRAILER = b"\xff\xfe\xfd"


# ------------------------------------------------------------------ transport
def find_ports():
    found = []
    for p in serial.tools.list_ports.comports():
        prod = (p.product or "") + " " + (p.description or "")
        if (p.vid, p.pid) in USB_IDS or any(m in prod.upper() for m in PRODUCT_MARKERS):
            found.append(p)
    return found


class Device:
    def __init__(self, port, timeout=1.0):
        self.ser = serial.Serial(port, 115200, timeout=timeout, write_timeout=2)
        self.ser.dtr = True
        self.ser.rts = True
        time.sleep(0.15)
        self.ser.reset_input_buffer()

    def close(self):
        self.ser.close()

    def _readline(self, timeout=1.0):
        end = time.time() + timeout
        buf = b""
        while time.time() < end:
            b = self.ser.read(1)
            if not b:
                continue
            if b == b"\n":
                return buf.decode("ascii", "replace").rstrip("\r")
            buf += b
        raise TimeoutError("no reply from device")

    def cmd(self, name):
        """SimHub standard command with a one-line reply."""
        self.ser.write(SYNC + name.encode("ascii"))
        return self._readline()

    def matrix(self, rgb_bytes, trailer=TRAILER):
        """Send a top-left-first 8x8 frame the way SimHub does (SimHub's pixel order is reversed)."""
        assert len(rgb_bytes) == 192
        px = [bytes(rgb_bytes[i:i + 3]) for i in range(0, 192, 3)]
        self.ser.write(SYNC + b"smatx" + b"".join(reversed(px)) + trailer)

    def vendor(self, text, timeout=2.0):
        data = text.encode("ascii")
        self.ser.write(SYNC + b"vendo" + len(data).to_bytes(2, "big") + data)
        lines = []
        end = time.time() + timeout
        while time.time() < end:
            line = self._readline(timeout=max(0.05, end - time.time()))
            if line == "OK":
                return lines
            if line.startswith("ERR"):
                raise RuntimeError(f"device: {line} (command: {text})")
            lines.append(line)
        raise TimeoutError(f"no OK for '{text}'")

    def kv(self, text):
        out = {}
        for line in self.vendor(text):
            if "=" in line:
                k, v = line.split("=", 1)
                out[k] = int(v) if v.lstrip("-").isdigit() else v
        return out


def open_device(args):
    port = args.port
    if not port:
        ports = find_ports()
        if not ports:
            sys.exit("SEIRO FLAG not found. Is it plugged in? Use --port COMx to force.")
        if len(ports) > 1:
            print("Several devices found, using the first one:", ", ".join(p.device for p in ports))
        port = ports[0].device
    try:
        return Device(port)
    except serial.SerialException as e:
        sys.exit(f"Cannot open {port}: {e}\nClose SimHub (and any serial monitor) and try again.")


# ------------------------------------------------------------------ frames
def solid(r, g, b):
    return bytes([r, g, b]) * 64


def frame_from(fn):
    out = bytearray()
    for y in range(8):
        for x in range(8):
            out += bytes(fn(x, y))
    return bytes(out)


FLAGS = {
    "green":     lambda t: solid(0, 160, 0),
    "yellow":    lambda t: solid(200, 160, 0) if int(t * 4) % 2 == 0 else solid(0, 0, 0),
    "blue":      lambda t: frame_from(lambda x, y: (220, 120, 0) if abs((x - y)) <= 1 else (0, 0, 170)),
    "white":     lambda t: solid(150, 150, 150),
    "red":       lambda t: solid(200, 0, 0),
    "black":     lambda t: frame_from(lambda x, y: (150, 150, 150) if x in (0, 7) or y in (0, 7) else (0, 0, 0)),
    "chequered": lambda t: frame_from(lambda x, y: (170, 170, 170) if ((x >> 1) + (y >> 1) + int(t * 3)) % 2 else (0, 0, 0)),
}


# ------------------------------------------------------------------ commands
def c_list(args):
    for p in serial.tools.list_ports.comports():
        mark = "  <== SEIRO FLAG" if p in find_ports() else ""
        vidpid = f"{p.vid:04X}:{p.pid:04X}" if p.vid is not None else "----:----"
        print(f"{p.device:7} {vidpid}  {p.product or p.description}{mark}")


def identify(dev):
    names = ["proto", "dname", "bname", "dpict", "ddete", "sdete", "dtype", "ulock",
             "snumb", "matxc", "ledsc", "fansc", "motoc"]
    return {n: dev.cmd(n) for n in names}


def c_identify(args):
    dev = open_device(args)
    for k, v in identify(dev).items():
        print(f"{k:6} = {v}")


def c_vendor_print(text):
    def run(args):
        dev = open_device(args)
        for line in dev.vendor(text):
            print(line)
    return run


def c_arrow(args):
    dev = open_device(args)
    dev.vendor("test arrow")
    print("The arrow must point UP; green dot = top-left, red dot = top-right.")
    print("If it does not, run:  seiro_tool.py rotate N   (N = 1, 2 or 3; 'set mirror 1 --save' if mirrored)")
    input("Press Enter to finish...")
    dev.vendor("test end")


def c_rotate(args):
    dev = open_device(args)
    dev.vendor(f"set rot {args.n}")
    dev.vendor("save")
    dev.vendor("test arrow")
    print(f"Rotation set to {args.n * 90} deg and saved. Check the arrow, then press Enter.")
    input()
    dev.vendor("test end")


def c_set(args):
    dev = open_device(args)
    for line in dev.vendor(f"set {args.key} {args.value}"):
        print(line)
    if args.save:
        dev.vendor("save")
        print("saved")


def ask_ma(prompt):
    while True:
        s = input(f"  {prompt} -> current on the USB tester, mA: ").strip().replace(",", ".")
        try:
            return float(s)
        except ValueError:
            print("  enter a number, e.g. 87")


def c_calibrate(args):
    print("Current calibration. Put a USB current tester between the PC and the device.")
    print("Each step waits ~2 s for the reading to settle; type the value you see.\n")
    dev = open_device(args)
    n = 16
    steps = [("all LEDs off", "test raw 0 0 0 0"),
             (f"{n} LEDs red 255", f"test raw 255 0 0 {n}"),
             (f"{n} LEDs green 255", f"test raw 0 255 0 {n}"),
             (f"{n} LEDs blue 255", f"test raw 0 0 255 {n}")]
    readings = []
    for title, cmd in steps:
        dev.vendor(cmd)
        time.sleep(2)
        readings.append(ask_ma(title))
    i0 = readings[0]
    ch = [max(3.0, (r - i0) / n) for r in readings[1:]]
    print(f"\n  static: {i0:.0f} mA;  per LED at 255: R {ch[0]:.2f}  G {ch[1]:.2f}  B {ch[2]:.2f} mA")
    dev.vendor(f"set static {round(i0)}")
    for key, v in zip(("chr", "chg", "chb"), ch):
        dev.vendor(f"set {key} {round(v * 100)}")
    dev.vendor("save")
    print("  saved to the device.\n")
    print("Verification: full white screen, the limiter must keep the device under the budget.")
    st = dev.kv("get")
    lines = dev.vendor("test fill 255 255 255 64")
    est = [l for l in lines if l.startswith("est_ma=")]
    time.sleep(2)
    real = ask_ma("full white (limited)")
    print(f"  budget {st['limit']} mA, firmware estimate {est[0][7:] if est else '?'} mA, measured {real:.0f} mA")
    print("  RESULT:", "PASS" if real <= st["limit"] * 1.05 else "FAIL - check the readings / budget")
    dev.vendor("test end")


def c_demo(args):
    dev = open_device(args)
    print("Playing flags (Ctrl+C to stop):", ", ".join(FLAGS))
    try:
        while True:
            for name, fn in FLAGS.items():
                print("  ", name)
                t0 = time.time()
                while time.time() - t0 < 2.5:
                    dev.matrix(fn(time.time() - t0))
                    time.sleep(1 / 20)
    except KeyboardInterrupt:
        dev.matrix(solid(0, 0, 0))


def c_intro(args):
    dev = open_device(args)
    dev.vendor("test intro")


def c_selftest(args):
    results = []

    def check(name, ok, detail=""):
        results.append({"test": name, "ok": bool(ok), "detail": str(detail)})
        print(f"  [{'PASS' if ok else 'FAIL'}] {name}  {detail}")

    dev = open_device(args)
    port = dev.ser.port
    print(f"Self-test on {port}")
    ident = identify(dev)
    check("protocol SIMHUB_1.4", ident["proto"] == "SIMHUB_1.4", ident["proto"])
    check("device name", ident["dname"] == "FLAG", ident["dname"])
    check("brand", ident["bname"] == "SEIRO", ident["bname"])
    check("device type = matrix (11)", ident["dtype"] == "11", ident["dtype"])
    check("autodetect on", ident["ddete"] == "1", ident["ddete"])
    check("1 matrix, 0 leds/fans/motors",
          (ident["matxc"], ident["ledsc"], ident["fansc"], ident["motoc"]) == ("1", "0", "0", "0"))
    check("serial number", len(ident["snumb"]) == 18 and ident["snumb"].startswith("FL"), ident["snumb"])

    info = dev.kv("info")
    check("firmware version", info.get("fw") == "1.0.0", info.get("fw"))
    dev.vendor("stats reset")

    # frames
    for i in range(10):
        dev.matrix(solid(0, 40 + i * 10, 0))
        time.sleep(0.03)
    st = dev.kv("stats")
    check("10 frames accepted", st["frames"] == 10, f"frames={st['frames']}")
    dev.matrix(solid(50, 0, 0), trailer=b"\xff\xfe\x00")
    time.sleep(0.1)
    st = dev.kv("stats")
    check("corrupted frame rejected", st["bad_frames"] == 1, f"bad={st['bad_frames']}")
    check("state live after frames", dev.kv("info")["state"] == "live")

    # current limiter
    cfg = dev.kv("get")
    lines = dev.vendor("test fill 255 255 255 64")
    est = int([l for l in lines if l.startswith("est_ma=")][0][7:])
    scale = int([l for l in lines if l.startswith("scale=")][0][6:])
    check("limiter: full white within budget", est <= cfg["limit"], f"est={est} mA budget={cfg['limit']} mA scale={scale}")
    check("limiter: full white is dimmed", scale < 255, f"scale={scale}")
    lines = dev.vendor("test fill 0 0 40 4")
    scale = int([l for l in lines if l.startswith("scale=")][0][6:])
    check("limiter: small frame not dimmed", scale == min(255, cfg["maxbr"]), f"scale={scale}")
    dev.vendor("test end")

    # link supervision: timeout
    dev.matrix(solid(0, 0, 60))
    wait = cfg["timeout"] / 1000 + 1.0
    print(f"  ...waiting {wait:.1f} s without data (link timeout test)")
    time.sleep(wait)
    check("matrix off after link timeout", dev.kv("info")["state"] == "idle")
    dev.matrix(solid(0, 0, 60))
    time.sleep(0.1)
    check("auto-recovery on new data", dev.kv("info")["state"] == "live")

    # the brand intro must play to the end even if SimHub sends data meanwhile
    dev.vendor("test intro")
    time.sleep(0.5)
    dev.matrix(solid(0, 0, 60))
    time.sleep(0.3)
    st_during = dev.kv("info")["state"]
    time.sleep(3.2)
    dev.matrix(solid(0, 0, 60))
    time.sleep(0.1)
    st_after = dev.kv("info")["state"]
    check("intro not cut by SimHub data, then live", st_during == "intro" and st_after == "live",
          f"during={st_during} after={st_after}")

    # link supervision: port closed by the PC
    dev.close()
    time.sleep(1.0)
    dev = Device(port)
    check("matrix off after port close", dev.kv("info")["state"] == "idle")
    dev.matrix(solid(0, 0, 0))
    time.sleep(0.05)
    dev.close()

    ok = all(r["ok"] for r in results)
    print("RESULT:", "PASS" if ok else "FAIL")
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump({"port": port, "serial": ident["snumb"], "fw": info.get("fw"),
                       "pass": ok, "results": results, "settings": cfg}, f, ensure_ascii=False, indent=2)
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description="SEIRO FLAG service tool")
    ap.add_argument("--port")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("list").set_defaults(fn=c_list)
    sub.add_parser("identify").set_defaults(fn=c_identify)
    sub.add_parser("info").set_defaults(fn=c_vendor_print("info"))
    sub.add_parser("stats").set_defaults(fn=c_vendor_print("stats"))
    sub.add_parser("get").set_defaults(fn=c_vendor_print("get"))
    sub.add_parser("save").set_defaults(fn=c_vendor_print("save"))
    sub.add_parser("defaults").set_defaults(fn=c_vendor_print("defaults"))
    sub.add_parser("arrow").set_defaults(fn=c_arrow)
    p = sub.add_parser("rotate"); p.add_argument("n", type=int, choices=[0, 1, 2, 3]); p.set_defaults(fn=c_rotate)
    p = sub.add_parser("set"); p.add_argument("key"); p.add_argument("value", type=int)
    p.add_argument("--save", action="store_true"); p.set_defaults(fn=c_set)
    sub.add_parser("calibrate").set_defaults(fn=c_calibrate)
    sub.add_parser("demo").set_defaults(fn=c_demo)
    sub.add_parser("intro").set_defaults(fn=c_intro)
    p = sub.add_parser("selftest"); p.add_argument("--json"); p.set_defaults(fn=c_selftest)
    args = ap.parse_args()
    rc = args.fn(args)
    sys.exit(rc or 0)


if __name__ == "__main__":
    main()
