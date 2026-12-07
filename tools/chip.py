"""Shared helpers for backup.py and flash.py: talk to ds2434_tool.ino over serial.
Спільні функції для backup.py і flash.py: обмін зі скетчем ds2434_tool.ino.
"""
import datetime, os, re, sys, time

BAUD = 9600
# "Brand new battery" image from the README / образ "нової батареї" з README
REFERENCE_NV1 = "C8 28 00 00 4C 1D 98 3A 6D 01 38 04 18 0A 08 20 FF FF 4C 1D 14 00 01 01"
NEW_NV2 = "00 00 00 00 00 00 FF 00"   # zero counters, status FF / нульові лічильники, статус FF


def hexstr(data):
    return " ".join(f"{b:02X}" for b in data)


def parse_hex(text, need):
    data = [int(x, 16) for x in text.split()]
    if len(data) != need or any(not 0 <= b <= 255 for b in data):
        raise ValueError(f"expected {need} hex bytes, got: {text!r}")
    return data


class Chip:
    def __init__(self, port):
        import serial
        self.log = []
        self.ser = serial.Serial(port, BAUD, timeout=0.5)
        time.sleep(2.5)                       # opening the port resets the Arduino
        if not any("tool ready" in s for s in self._read(12, ("tool ready",))):
            self.ser.close()
            raise SystemExit("!! no reply from the sketch: wrong port, or ds2434_tool.ino is not flashed")

    def close(self):
        self.ser.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def _read(self, seconds, stops):
        out, t_end = [], time.time() + seconds
        while time.time() < t_end:
            line = self.ser.readline()
            if not line:
                continue
            s = line.decode("utf-8", errors="replace").rstrip("\r\n")
            out.append(s)
            self.log.append(s)
            if any(m in s for m in stops):
                break
        return out

    def cmd(self, text, stops, seconds=15):
        self.ser.reset_input_buffer()
        self.ser.write((text + "\n").encode())
        self.log.append(f">>> {text}")
        return self._read(seconds, stops)

    def read(self):
        """Return (nv1, nv2, locked) read from the chip."""
        lines = self.cmd("d", ("=== end ===",))
        pages, cur = {}, None
        for s in lines:
            if s.startswith("!!"):
                raise SystemExit(s)
            if s.startswith("NV1"): cur = "NV1"
            elif s.startswith("NV2"): cur = "NV2"
            elif s.startswith("SRAM"): cur = None
            m = re.match(r"\s+[0-9A-F]{2}: ((?:[0-9A-F]{2} ){8})", s)
            if m and cur:
                pages.setdefault(cur, []).extend(int(x, 16) for x in m.group(1).split())
        st = next((re.search(r"0x([0-9A-F]+)", s) for s in lines if s.startswith("Status")), None)
        nv1, nv2 = pages.get("NV1", []), pages.get("NV2", [])
        if len(nv1) != 24 or len(nv2) != 8 or not st:
            raise SystemExit("!! could not read the chip: check DQ / pull-up / VDD / GND")
        if all(b == 0xFF for b in nv1 + nv2) or all(b == 0 for b in nv1 + nv2):
            raise SystemExit("!! chip returns all FF / all 00: no chip on the bus, check the wiring")
        return nv1, nv2, bool(int(st.group(1), 16) & 0x04)

    def write(self, nv1, nv2, lock=True):
        """Unlock, write NV1, lock, write NV2; every page is verified by the sketch."""
        self.cmd("u", ("Status", "!!"))
        self._write_page(1, nv1)
        if lock:
            self.cmd("l", ("Status", "!!"))
        self._write_page(2, nv2)
        got1, got2, got_lock = self.read()
        if got1 != list(nv1) or got2 != list(nv2):
            raise SystemExit("!! read-back differs from what was written")
        if got_lock != lock:
            raise SystemExit(f"!! NV1 is {'locked' if got_lock else 'unlocked'}, expected {'locked' if lock else 'unlocked'}")

    def _write_page(self, page, data):
        lines = self.cmd(f"w{page} {hexstr(data)}", ("VERIFY", "!!"))
        if not any("VERIFY OK" in s for s in lines):
            raise SystemExit(f"!! writing page {page} failed:\n" + "\n".join(lines))


def save_backup(chip, nv1, nv2, locked, path=None):
    if path is None:
        os.makedirs("backups", exist_ok=True)
        path = os.path.join("backups", datetime.datetime.now().strftime("%Y%m%d_%H%M%S") + ".txt")
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"NV1: {hexstr(nv1)}\nNV2: {hexstr(nv2)}\nLOCK: {int(locked)}\n\n")
        f.write("".join(f"# {s}\n" for s in chip.log))
    return path


def load_backup(path):
    vals = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r"(NV1|NV2|LOCK):\s*(.+)", line)
            if m:
                vals[m.group(1)] = m.group(2).strip()
    try:
        return parse_hex(vals["NV1"], 24), parse_hex(vals["NV2"], 8), vals.get("LOCK", "1") != "0"
    except (KeyError, ValueError) as e:
        raise SystemExit(f"!! {path} is not a backup file ({e})")


def describe(nv1, nv2):
    w = lambda b, i: b[i] | (b[i + 1] << 8)
    return (f"  lot {w(nv1, 0)}, capacity {w(nv1, 4)} mAh, in service {nv1[20]:02d}{nv1[21]:02d}-{nv1[22]:02d}-{nv1[23]:02d}\n"
            f"  charges {w(nv2, 0)}, minutes {w(nv2, 2)}, days {w(nv2, 4)}, status 0x{nv2[6]:02X}")


for _s in (sys.stdout, sys.stderr):
    _s.reconfigure(encoding="utf-8", errors="replace")
