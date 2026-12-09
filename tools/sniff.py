"""Log and decode the 1-Wire traffic between the AED and the battery chip.
Записати і розібрати обмін 1-Wire між приладом і чіпом батареї.

Needs arduino/ds2434_sniff flashed and wired as described in its header.
Потрібен скетч arduino/ds2434_sniff, підключений, як описано в його шапці.

usage / використання:
  python sniff.py listen <PORT> [seconds]   # log to sniffs/<timestamp>_sniff_raw.txt
                                            # stops after <seconds> (default 1200), Ctrl+C,
                                            # or when the file sniffs/sniff.stop appears
  python sniff.py decode <raw file>         # print the transactions
Needs: pip install pyserial (for listen).
"""
import datetime, os, sys, time

for _s in (sys.stdout, sys.stderr):
    _s.reconfigure(encoding="utf-8", errors="replace")

CMDS = {   # DS2434 function commands and the ROM commands the AED sends first
    0x11: ("Read Scratchpad", True, "read"),
    0x17: ("Write Scratchpad", True, "write"),
    0x22: ("Copy SP1->NV1", False, None),
    0x25: ("Copy SP2->NV2", False, None),
    0x28: ("Copy SP3->SRAM", False, None),
    0x43: ("Lock NV1", False, None),
    0x44: ("Unlock NV1", False, None),
    0x71: ("Recall NV1->SP1", False, None),
    0x77: ("Recall NV2->SP2", False, None),
    0x7A: ("Recall SRAM->SP3", False, None),
    0xB2: ("Read Registers", True, "read"),
    0xB5: ("Increment Cycle", False, None),
    0xB8: ("Reset Cycle", False, None),
    0xD2: ("Convert T", False, None),
    0x33: ("ROM: Read ROM", False, "read"),
    0xCC: ("ROM: Skip ROM", False, None),
    0xF0: ("ROM: Search ROM", False, "read"),
    0x55: ("ROM: Match ROM", False, "write"),
}
REGS = {0x60: "temp", 0x61: "temp", 0x62: "status", 0x80: "ID", 0x81: "ID", 0x82: "cycles", 0x83: "cycles"}
PAGES = {0x00: "SP1/NV1", 0x20: "SP2/NV2", 0x40: "SP3/SRAM"}


def code_us(c):
    """width code -> microseconds (lower bound for codes >= 238)"""
    return c * 0.8 if c <= 237 else 190 + (c - 238) * 64


def listen(port, seconds):
    import serial
    os.makedirs("sniffs", exist_ok=True)
    stop = os.path.join("sniffs", "sniff.stop")
    if os.path.exists(stop):
        os.remove(stop)
    path = os.path.join("sniffs", datetime.datetime.now().strftime("%Y%m%d_%H%M%S") + "_sniff_raw.txt")
    t_end = time.time() + seconds
    with serial.Serial(port, 115200, timeout=0.5) as ser, open(path, "w", encoding="utf-8") as f:
        f.write(f"# sniff started {datetime.datetime.now().isoformat(timespec='seconds')}\n")
        print("logging to", path, "(Ctrl+C to stop)", flush=True)
        try:
            while time.time() < t_end and not os.path.exists(stop):
                line = ser.readline()
                if not line:
                    continue
                s = line.decode("ascii", errors="replace").rstrip("\r\n")
                stamp = datetime.datetime.now().strftime("%H:%M:%S")
                if s.startswith("B "):
                    f.write(f"# pc {stamp}\n")
                    print(f"[{stamp}] burst: {s}", flush=True)
                f.write(s + "\n")
                f.flush()
        except KeyboardInterrupt:
            pass
    print("stopped, raw log:", path, flush=True)
    return path


def parse(path):
    bursts, cur, pc = [], None, None
    for line in open(path, encoding="utf-8"):
        s = line.strip()
        if s.startswith("# pc "):
            pc = s[5:]
        elif s.startswith("B "):
            p = s.split()
            cur = {"ms": int(p[1]), "n": int(p[2]), "stats": [int(x) / 10 for x in p[3:7]],
                   "flags": p[7:], "pc": pc, "hex": ""}
        elif s == "E" and cur is not None:
            data = bytes.fromhex(cur["hex"])
            recs, i = [], 0
            while i + 6 <= len(data):
                rc, gc, pcode, rep = data[i], data[i + 1], data[i + 2], data[i + 3]
                bc = data[i + 4] | (data[i + 5] << 8)
                body = data[i + 6:i + 6 + (bc + 7) // 8]
                bits = [(body[k // 8] >> (k % 8)) & 1 for k in range(min(bc, len(body) * 8))]
                recs.append((rc, gc, pcode, bits, rep))
                i += 6 + (bc + 7) // 8
            cur["recs"] = recs
            bursts.append(cur)
            cur = None
        elif cur is not None and s:
            cur["hex"] += s
    return bursts


def describe(bits):
    by = [sum(bits[k * 8 + j] << j for j in range(8)) for k in range(len(bits) // 8)]
    rest = len(bits) % 8
    if not by:
        return f" ({len(bits)} bits {''.join(map(str, bits))})" if bits else ""
    c = CMDS.get(by[0])
    if not c:
        d = " ?? " + " ".join(f"{x:02X}" for x in by)
    else:
        name, has_addr, kind = c
        d = f" {by[0]:02X} {name}"
        k = 1
        if has_addr and len(by) > 1:
            a = by[1]
            lab = REGS.get(a) if by[0] == 0xB2 else PAGES.get(a)
            d += f" @{a:02X}" + (f"[{lab}]" if lab else "")
            k = 2
        if len(by) > k:
            d += f" {'<-' if kind == 'read' else '->'} " + " ".join(f"{x:02X}" for x in by[k:])
            if by[0] == 0xB2 and by[1] == 0x60 and len(by) >= 4:
                d += f"   (temp {(by[3] if by[3] < 128 else by[3] - 256)} C)"
    if rest:
        d += f" (+{rest} bits {''.join(map(str, bits[-rest:]))})"
    return d


def decode(path):
    bursts = parse(path)
    print(f"bursts: {len(bursts)}")
    for b in bursts:
        m1, x1, m0, x0 = b["stats"]
        print(f"\n=== burst +{b['ms']} ms (PC {b['pc']}), {b['n']} bytes {' '.join(b['flags'])}"
              f"  | '1' slots {m1:.1f}-{x1:.1f} us, '0' slots {m0:.1f}-{x0:.1f} us")
        lines = []
        for rc, gc, pcode, bits, rep in b["recs"]:
            if rc == 0:
                head = "(no reset)"
            else:
                head = f"RESET {code_us(rc):.0f}us"
                if pcode:
                    head += f" presence {code_us(pcode):.0f}us"
                elif gc == 255:
                    head += " (end)"
                else:
                    head += f" NO-PRESENCE(gap {code_us(gc):.0f}us)"
            lines += [head + describe(bits)] * (rep + 1)
        prev, rep = None, 0
        for ln in lines + [None]:                       # collapse identical repeats
            if ln == prev:
                rep += 1
                continue
            if prev is not None:
                print("  " + prev + (f"   x{rep + 1}" if rep else ""))
            prev, rep = ln, 0


if __name__ == "__main__":
    if len(sys.argv) < 3 or sys.argv[1] not in ("listen", "decode"):
        raise SystemExit(__doc__)
    if sys.argv[1] == "listen":
        listen(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 1200)
    else:
        decode(sys.argv[2])
