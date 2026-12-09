# 🔋 Powerheart G3 battery revival

How to bring a Cardiac Science **Powerheart G3 / G3 Plus** AED battery pack back to life after replacing its cells:
the memory chip inside the pack is rewritten with an Arduino so that the AED accepts the pack again.

Replacement packs now cost about as much as the AED itself did a few years ago. The cells inside are ordinary; what makes
the AED reject a rebuilt pack is a few bytes in a small memory chip. This repository documents those bytes.

Українською: [README.uk.md](README.uk.md)

> ⚠️ **Read this first.** An AED is a life-saving device. A rebuilt battery is not certified by anyone, and a mistake with
> lithium cells can start a fire. Everything here is the result of experiments on **one** unit and is shared as-is,
> with no guarantee. Use it at your own risk, test the device after the rebuild, and keep checking its self-test results.
>
> This is a description of a personal experiment, not a repair manual, not medical advice and not a substitute for a
> certified battery. The author accepts no liability for any damage, injury, death, fire or failure of the device that
> results from using this information, including a failure during a rescue. Relying on a device with a rebuilt battery
> is your own decision. Selling rebuilt batteries or rebuilding them for others makes you the maker of a medical device;
> any certification and liability that comes with that is entirely yours. Check the laws of your country.
> See also the [LICENSE](LICENSE) (MIT, provided "as is", without warranty of any kind).

## 🧪 What this was tested on

| | |
|---|---|
| AED | Powerheart G3 Plus, model 9390, firmware G4.67 |
| Battery | AMCO AM9146-2 (replacement for Cardiac Science 9146), 12 V 7.5 Ah LiSO₂ |
| Chip in the pack | TO-92, marked "DS2431", but it speaks the **Dallas DS2434** protocol (no 64-bit ROM) |
| New cells | 9 × Sony US18650VTC6 (3000 mAh, 15 A), 3S3P: 9.0–12.6 V, 9 Ah |
| BMS | 3S 20 A Li-ion board with balancing (WH-375 type), **charge path only** |
| Fuse | 15 A mini blade fuse (automotive, 32 V), soldered in at B+ |
| Charger | 12.6 V 2 A CC/CV, 5.5 × 2.1 mm plug |
| Room for the cells | about 205 × 63 × 31 mm inside the case |

<img src="docs/photos/battery-label.jpg" width="640" alt="Label of the AMCO AM9146-2 pack: LiSO2, 12 V, 7.5 Ah, replacement for Cardiac Science 9146-002">

Other packs may carry a different chip. The AED first probes for a chip with a 64-bit ROM and only then falls back to the
DS2434 protocol, so newer original packs probably use another chip type. Run the `o` command of the sketch: if you get a
valid ROM code instead of `FF FF FF FF FF FF FF FF`, your chip is not a DS2434 and this recipe does not apply as written.
The bus sniffer ([Watching the bus](#-watching-the-bus)) shows what your AED reads and writes; that is how the bus
protocol in the chip map was worked out.

## ✅ What is verified and what is not

- Verified: with the chip state below the AED stops reporting "battery low" (error `0x32`, "Test 7 failed" in the
  self-test report) at lid-open self-tests, with the pack at 12.0 V and at 12.6 V. The AED also starts with the pack
  at 9 V, so the whole Li-ion capacity is usable.
- Verified: the capacity model, the field meanings marked ✓ in [docs/CHIP_MAP.md](docs/CHIP_MAP.md).
- Not yet observed: the weekly and monthly self-tests (which charge the capacitor) with the new chip state, and long-term
  behaviour. Check the AED self-test history after a week and after a month.

## 🔑 The key finding

Page NV2 of the chip holds three usage counters and a **battery status byte** (address `26h`).
The AED accepted the pack only with **status = `0xFF`** and zeroed counters. With `0x10`, `0x12`, `0x14`, `0x18`, `0x30`,
`0x50`, `0x64`, `0x90` it kept reporting "battery low" even though it calculated 100 % remaining capacity; with `0x00` it treats
the battery as fully depleted and goes silent.

## 🛠️ Recipe

### 1. 🔋 Replace the cells

Open the pack and replace the cells. Either fit four fresh LiSO₂ D cells (as original, non-rechargeable), or build a
rechargeable pack. The example used here is nine Sony US18650VTC6 cells in 3S3P with a 3S 20 A balancing BMS (WH-375 type).
The AED is powered **straight from the cells through a 15 A fuse**; the BMS sits only in the charge path, where it guards
against overcharge and balances the groups. Why not through the BMS is explained in *Things that will bite you*.

The original pack opened: four LiSO₂ D cells in foam spacers, and the battery board on the lid. The cells connect to
the board with two wires only: red to J1 (+12 V) and black to J3 (GND). Everything else on the board stays as it is.

<img src="docs/photos/battery-opened.jpg" width="420" alt="Opened AM9146-2 pack: four LiSO2 D cells and the battery board">

> 🔥 **Primary cells (LiSO₂) must never be charged.** If you fit LiSO₂ cells, do not install a charge socket and never
> connect a charger: charging a primary lithium cell can make it vent, burst or catch fire. The charger, the BMS, the
> charge socket and the fuse belong to the Li-ion build only.

Example Li-ion pack:

![Li-ion pack](docs/pack-li-ion.svg)

Keep the original battery board with its chip and contacts. How the board talks to the AED:

![Battery signals](docs/battery-board.svg)

### 2. 🔌 Connect the Arduino

Uno or Nano, 5 V. Install the **OneWire** library and flash [arduino/ds2434_tool](arduino/ds2434_tool/ds2434_tool.ino).
The battery must be **out of the AED**. In the AED the chip is powered by the +5 V the AED puts on the fourth contact;
on the bench the Arduino has to supply those 5 V to the chip (VDD, pin 3).

Where to connect: the chip sits on a small green board next to the contacts. Clip onto its legs, or use the matching
JP1 pads (check which is which with continuity).

![Battery board, annotated](docs/board-pinout.svg)

![Arduino wiring](docs/wiring-arduino.svg)

### 3. 💾 Back up the chip

Open the serial monitor at **9600 baud** (line ending: newline) and send `d`. Save the whole output: it is your only way back.
Send `o` as well: a DS2434 answers the ROM probe with all `FF`.

With Python and `pyserial` (`pip install pyserial`) a script does it for you. It saves NV1, NV2 and the full log to
`backups/<timestamp>.txt`:

```
python tools/backup.py COM7
```

### 4. ✍️ Write the "new battery" state

Send these four commands one by one. Each write prints the page it read back and `VERIFY OK`.

```
u
w1 C8 28 00 00 4C 1D 98 3A 6D 01 38 04 18 0A 08 20 FF FF 4C 1D 14 1A 0C 07
l
w2 00 00 00 00 00 00 FF 00
```

- `u` unlocks page NV1, `l` locks it again.
- `w1` writes NV1. The last four bytes are the "date in service": `14` = century 20, then year, month, day as plain
  binary bytes (`14 1A 0C 07` = 2026-12-07). Put your own date there. If your backup shows different values in bytes
  `00–0F`, keeping your own factory values there is reasonable; what matters is described in the chip map.
- `w2` writes NV2: zero charges, zero minutes, zero days, **status `FF`**, zero seconds.

The same with a script. It reads the chip, saves a backup, shows what it is going to write, asks for confirmation,
writes and verifies:

```
python tools/flash.py COM7
```

By default it patches the chip's own content: bytes `00–11` stay as they are, remaining capacity becomes the initial
capacity, the date in service becomes today, NV2 becomes zero counters with status `FF`. Other modes:

```
python tools/flash.py COM7 --reference
python tools/flash.py COM7 --restore backups/20261207_120000.txt
```

`--reference` writes the exact image shown above with today's date. `--restore` writes a backup back.
`--date 2026-12-07` sets another date, `--yes` skips the question.

### 5. 🩺 Test

Disconnect the Arduino wires, insert the battery, wait a few seconds and open the lid. The AED should run its self-test
without "battery low". With RescueLink (free from ZOLL) and the service cable you can read *Tools → Battery Information*
and *Tools → AED Self-test History* to see what the AED thinks of the battery. More on the indicators, diagnostic
mode and RescueLink: [Reading the AED's verdict](#-reading-the-aeds-verdict).

## 🚦 Reading the AED's verdict

### 💡 On the device

- **Smartgauge** (the LEDs under the lid) and **Rescue Ready** (on the handle). With a rejected battery no Smartgauge LED
  was ever green, only the red one, and Rescue Ready was red. With the reference state from step 4 the Smartgauge LEDs
  are green.
- **Beeping.** If a scheduled self-test finds "battery low", the AED beeps every 30 seconds according to the manual.
- **Diagnostic mode.** Open the lid and, while the Smartgauge LEDs are still running (before the voice prompt), press and
  release the shock button. The display then shows the error code at the top and a 16-bit engineering code with extended
  values at the bottom right. Here it showed `0x32` with `0003 1AD2 0010 0000`: the same fields as Value 1–4 in the
  RescueLink report (see [docs/CHIP_MAP.md](docs/CHIP_MAP.md)).
- **Clearing errors.** In diagnostic mode hold the shock button until the lights go out, then close the lid. If the cause
  is still there, the error comes back at the next lid test, which makes this a quick check after changing something.

Diagnostic mode and both ways of clearing errors come from the support note *Clear Service Required on 9300 G3*
(found on frankshospitalworkshop.com). By that note only a few minor errors are meant to be cleared this way
(`0xE1`, `0xE2`, `0x93`, `0x90`, `0x66`); the rest should go to service. `0x32` is not on the list.

### 📅 Self-test schedule (from the G3 manual)

| Test | What it covers |
|---|---|
| Daily | battery, electrodes, electronics |
| Weekly | the daily test plus a partial charge of the capacitor |
| Monthly (every 28 days) | battery under load and a full charge of the capacitor |
| Lid opened or closed | a quick test without load |

### 💻 With RescueLink and MDLink

- **Software.** RescueLink and MDLink v12.0 for the G3 family are free on ZOLL's
  [product materials page](https://www.zoll.com/en-us/education-and-resources/product-materials)
  (Material Type: Software, Product: Powerheart Software). Direct downloads:
  [RescueLink v12.0](https://www.zoll.com/-/media/product-materials/product-software/400058101rbrescuelinkv120g3familyaedswinexeappfiles.ashx) (ZIP, 36 MB),
  [MDLink v12.0](https://www.zoll.com/-/media/product-materials/product-software/400058001rbmdlinkv120g3familyaedswinexeappfiles.ashx) (ZIP, 43 MB),
  user guides [RescueLink 70-02084-01](https://www.zoll.com/-/media/product-materials/product-manuals/rescue-link-and-aed-manager/01/70-02084-01-sf_b.ashx) and
  [MDLink 70-02082-01](https://www.zoll.com/-/media/product-materials/product-manuals/rescue-link-and-aed-manager/01/70-02082-01-sf_b.ashx) (PDF).
- **Cable.** The AED service cable 170-2120 (RS-232) and a USB-RS232 adapter; a Prolific PL2303 adapter worked here.
- **COM port.** RescueLink and MDLink offer only COM1–COM8 (in MDLink tick *More Com Ports* for COM5–COM8). If Windows
  gave the adapter a higher number, change it: Device Manager → Ports → the adapter → Properties → Port Settings →
  Advanced → COM Port Number.
- **Password.** MDLink's default password is `rescue`.
- **What to read.** *Tools → Battery Information*: battery type, date of installation, counters, remaining capacity.
  *Tools → AED Self-test History*: the last 20 self-tests with error codes, Test 1–16 and the battery data block; the
  field meanings are in [docs/CHIP_MAP.md](docs/CHIP_MAP.md).
- **Clearing errors.** By the same support note, pressing **Ctrl+F8** after the Self-test History has loaded clears the
  AED's errors. Then disconnect the cable and close the lid.

## 🔎 Watching the bus

To see what your AED reads from the chip and writes to it (for example if your pack has a different chip), flash
[arduino/ds2434_sniff](arduino/ds2434_sniff/ds2434_sniff.ino) and listen to the bus with the battery **in the AED**.
Connect only D2 to DQ and GND to GND: no pull-up, no +5V. Thin wires soldered to the board and led out of the case
do the job. Keep the Arduino powered over USB the whole time it is connected: an unpowered Arduino on DQ makes the AED
fail to read the chip (`0x34`).

![Arduino as a bus sniffer](docs/wiring-sniffer.svg)

```
python tools/sniff.py listen COM7
python tools/sniff.py decode sniffs/20261207_003355_sniff_raw.txt
```

A lid event as the decoder prints it:

```
RESET 574us presence 116us 17 Write Scratchpad @20[SP2/NV2] -> 00 00 07 00 00 00 10 32
RESET 574us presence 116us 11 Read Scratchpad @20[SP2/NV2] <- 00 00 07 00 00 00 10 32
RESET 574us presence 115us 25 Copy SP2->NV2
RESET 574us presence 116us B2 Read Registers @62[status] <- FC
```

The sniffer was used on a 20 MHz Arduino. Its timing is derived from the clock frequency, so a standard 16 MHz board
should work too, but that has not been tried.

## 🪤 Things that will bite you

- **Write the chip only with the battery out of the AED.** The AED reads the chip once when the battery is inserted,
  keeps NV2 in RAM and writes it back on every lid open/close, overwriting your changes.
- **Remove the Arduino when done.** An unpowered Arduino left on the data line makes the AED fail to read the chip
  (error `0x34`); it then shows its built-in defaults.
- **Do not let the pack voltage collapse.** At about 7 V the AED marked the battery as depleted by itself: it rewrote
  NV1 and set status `0x00`. Recovery is to write the state from step 4 again. This happened with a lab supply during
  experiments; for real cells 7 V is already far beyond sensible limits.
- **A lab supply is fine for testing** (12.0 V, current limit 6–8 A) instead of cells.
- **Do not power the AED through the BMS.** When the pack voltage sags (a discharged pack, or the current peak while
  the capacitor charges), the BMS cuts its output completely. The AED then goes dark silently and cannot beep
  "battery low", which is the one thing it must still be able to do. Powered straight from the cells, the AED measures
  the voltage itself and warns you through its self-tests. Keep the BMS in the charge path only.
- **Put a fuse on B+.** Without the BMS in the discharge path, the fuse is the only short-circuit protection. Three
  paralleled 18650s deliver well over 100 A into a short: thin wires glow and the insulation burns right next to the
  cells, inside a closed case. Use a **15 A** automotive blade fuse (mini or ATO, 32 V): they are moderately slow and
  break short-circuit currents cleanly. The AED draws an estimated 4–6 A while charging the capacitor (290 shocks or
  16 h of operation per 7.5 Ah pack and about 10 s per full charge, by the battery specification in the 9146 manual), so 10 A leaves too little margin against repeated
  pulses. Solder the fuse in (no holder with spring contacts), as close to B+ as possible, wire of 0.75–1 mm² or
  thicker, and insulate it with heat shrink. Avoid fast glass 5×20 fuses.
- **With the BMS bypassed nothing stops a deep discharge.** Once the AED starts beeping "battery low", it keeps draining
  the pack, faster than in standby. Recharge within days. If a group has dropped below about 2.5 V, do not fast-charge
  it; replacing the cells is the safer option.
- **The AED may warn too late.** With zeroed counters and status `FF`, the AED's capacity model reaches "battery low"
  only after about four years of normal use (the original pack: 54 charges, 244 minutes and 1503 days brought the
  model to zero, and the AED started beeping), and the AED keeps working down to 9 V. A Li-ion pack at 9 V is practically empty:
  a rescue (about 10 shocks and half an hour of operation) needs roughly 0.5 Ah, which means at least about 10.5 V at
  rest. Between that point and the first beep the AED can look fine for months. Recharge on a schedule (once a year
  is plenty for a 9 Ah pack) instead of waiting for the beep.
  *Untested idea:* write non-zero starting counters to NV2 so that the capacity model itself reaches "battery low"
  about a year after charging, turning the AED's own warning into a recharge reminder. It is not yet known whether the
  AED warns from the capacity model while the status byte is `FF`, nor at what threshold; do not rely on it until
  tested. This README will be updated with the results once it is tested.
- **Do not charge Li-ion below 0 °C.** If the AED is kept somewhere cold, bring the battery to room temperature before
  charging it.
- **Check the pack voltage every few months.** The AED may warn too late (see above), so a periodic check with a
  multimeter (battery out of the AED) shows the real self-discharge and tells you when to recharge before it beeps.

## 📁 Files

| Path | What |
|---|---|
| [docs/CHIP_MAP.md](docs/CHIP_MAP.md) | Memory map, capacity formula, AED protocol, error codes |
| [arduino/ds2434_tool](arduino/ds2434_tool/ds2434_tool.ino) | Arduino sketch: dump, unlock/lock, write pages |
| [tools/backup.py](tools/backup.py) | Saves NV1 and NV2 to a backup file |
| [tools/flash.py](tools/flash.py) | Writes the patched state or restores a backup, always backs up first |
| [tools/serial_tool.py](tools/serial_tool.py) | Sends any single sketch command and logs the reply |
| [arduino/ds2434_sniff](arduino/ds2434_sniff/ds2434_sniff.ino) | Passive bus sniffer: logs what the AED reads and writes |
| [tools/sniff.py](tools/sniff.py) | Logs the sniffer's output and decodes it into chip commands |
| [docs/](docs) | Diagrams (SVG), English and Ukrainian (`*.uk.svg`) |
| [docs/photos/](docs/photos) | Photos of the original pack: label, opened pack |

## 📄 License

MIT, see [LICENSE](LICENSE). Not affiliated with Cardiac Science, ZOLL, AMCO or Analog Devices; all trademarks belong to
their owners.
