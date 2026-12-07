"""Write the patched "new battery" state to the battery chip, or restore a backup.
Записати в чіп батареї пропатчений стан "нової батареї" або відновити бекап.

usage / використання:
  python flash.py <PORT>                    # patch the chip's own content / пропатчити власний вміст чіпа
  python flash.py <PORT> --reference        # write the reference image from the README / еталонний образ з README
  python flash.py <PORT> --restore <file>   # write a backup back / залити бекап назад
options / опції:
  --date YYYY-MM-DD   "date in service" to write, default today / дата введення в експлуатацію, типово сьогодні
  --yes               do not ask for confirmation / не питати підтвердження

Patch = keep NV1 bytes 00-11 (lot number, capacity, weights), set remaining capacity (12-13) to the
initial capacity (04-05), set the date in service (14-17), zero the NV2 counters and set status FF.
Патч = байти NV1 00-11 лишаються (партія, ємність, ваги), залишок (12-13) = початкова ємність (04-05),
дата (14-17), лічильники NV2 в нуль, статус FF.

A backup of the current content is always saved to backups/ first. The battery must be out of the AED.
Перед записом поточний вміст завжди зберігається в backups/. Батарея має бути вийнята з приладу.
"""
import argparse, datetime
from chip import Chip, save_backup, load_backup, describe, hexstr, parse_hex, REFERENCE_NV1, NEW_NV2

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("port")
ap.add_argument("--reference", action="store_true")
ap.add_argument("--restore", metavar="FILE")
ap.add_argument("--date", type=datetime.date.fromisoformat, default=datetime.date.today())
ap.add_argument("--yes", action="store_true")
a = ap.parse_args()
if a.reference and a.restore:
    ap.error("--reference and --restore exclude each other")

with Chip(a.port) as chip:
    old1, old2, old_lock = chip.read()
    print(f"current / зараз:\nNV1: {hexstr(old1)}\nNV2: {hexstr(old2)}\n{describe(old1, old2)}")
    print(f"backup saved / бекап збережено: {save_backup(chip, old1, old2, old_lock)}\n")

    lock = True
    if a.restore:
        new1, new2, lock = load_backup(a.restore)
    else:
        new1 = parse_hex(REFERENCE_NV1, 24) if a.reference else list(old1)
        cap = new1[4] | (new1[5] << 8)
        if not 1000 <= cap <= 20000:
            raise SystemExit(f"!! initial capacity in the chip looks wrong ({cap} mAh); use --reference or --restore")
        new1[0x12:0x14] = new1[4:6]
        new1[0x14:0x18] = [a.date.year // 100, a.date.year % 100, a.date.month, a.date.day]
        new2 = parse_hex(NEW_NV2, 8)

    print(f"to write / буде записано:\nNV1: {hexstr(new1)}\nNV2: {hexstr(new2)}\n{describe(new1, new2)}")
    if not a.yes and input("\nwrite? / записати? [y/N] ").strip().lower() not in ("y", "yes", "т", "так"):
        raise SystemExit("aborted / скасовано")
    chip.write(new1, new2, lock)
print("\nVERIFY OK. Disconnect the Arduino before inserting the battery. / Від'єднайте Arduino перед вставленням батареї.")
