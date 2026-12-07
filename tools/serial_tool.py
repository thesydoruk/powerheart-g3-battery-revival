"""Send one command to ds2434_tool.ino and log the reply.

usage:
  python serial_tool.py <PORT> dump                 # full dump (raw scratchpads first)
  python serial_tool.py <PORT> cmd "u"              # any single sketch command
  python serial_tool.py <PORT> cmd "w2 00 00 00 00 00 00 FF 00"
Needs: pip install pyserial.  Output is printed and saved to dumps/<timestamp>_<label>.txt
"""
import sys, time, os, datetime
import serial

sys.stdout.reconfigure(encoding="utf-8", errors="replace")

if len(sys.argv) < 3 or sys.argv[2] not in ("dump", "cmd") or (sys.argv[2] == "cmd" and len(sys.argv) < 4):
    raise SystemExit(__doc__)
port = sys.argv[1]
mode = sys.argv[2]
arg = sys.argv[3] if len(sys.argv) > 3 else ""

os.makedirs("dumps", exist_ok=True)
stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
label = mode if mode == "dump" else arg.split()[0]
path = os.path.join("dumps", f"{stamp}_{label}.txt")

def read_for(ser, seconds, stop_marker=None):
    out = []
    t_end = time.time() + seconds
    while time.time() < t_end:
        line = ser.readline()
        if not line:
            continue
        s = line.decode("utf-8", errors="replace").rstrip("\r\n")
        print(s)
        out.append(s)
        if stop_marker and stop_marker in s:
            break
    return out

with serial.Serial(port, 9600, timeout=0.5) as ser:
    # opening the port resets the Arduino; boot prints a RAW scratchpad read (no recall)
    time.sleep(2.5)
    lines = read_for(ser, 12, stop_marker="tool ready")   # boot: raw scratchpad read only
    if mode == "dump":
        ser.write(b"d\n")
        lines.append(">>> d")
        lines += read_for(ser, 15, stop_marker="=== end ===")
    if mode == "cmd":
        ser.reset_input_buffer()
        ser.write((arg + "\n").encode())
        lines.append(f">>> {arg}")
        lines += read_for(ser, 15, stop_marker="=== end ===" if arg.strip() in ("d", "c", "i") else None)

with open(path, "w", encoding="utf-8") as f:
    f.write("\n".join(lines) + "\n")
print(f"\nsaved: {path}")
