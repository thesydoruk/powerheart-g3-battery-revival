"""Back up the battery chip (NV1 + NV2) to a text file.
Зберегти вміст чіпа батареї (NV1 + NV2) у текстовий файл.

usage / використання:
  python backup.py <PORT> [file]        # default file: backups/<timestamp>.txt

The battery must be out of the AED. Needs: pip install pyserial.
Батарея має бути вийнята з приладу. Потрібно: pip install pyserial.
Restore later with / відновити потім:  python flash.py <PORT> --restore <file>
"""
import sys
from chip import Chip, save_backup, describe, hexstr

if len(sys.argv) < 2:
    raise SystemExit(__doc__)
chip = Chip(sys.argv[1])
nv1, nv2, locked = chip.read()
chip.close()
path = save_backup(chip, nv1, nv2, locked, sys.argv[2] if len(sys.argv) > 2 else None)
print(f"NV1: {hexstr(nv1)}{'   (locked)' if locked else ''}\nNV2: {hexstr(nv2)}\n{describe(nv1, nv2)}\nsaved: {path}")
