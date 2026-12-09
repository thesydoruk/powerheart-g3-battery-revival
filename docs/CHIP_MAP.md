# Battery memory chip map (Powerheart G3 / G3 Plus, AMCO AM9146-2)

Українською: [CHIP_MAP.uk.md](CHIP_MAP.uk.md)

Marks: **✓** confirmed by the AED's own report or by experiment, **~** hypothesis, **?** unknown.
All multi-byte numbers are 16-bit, low byte first.

## The chip

| | |
|---|---|
| Protocol | Dallas **DS2434** battery ID chip (the part in this pack is marked "DS2431") ✓ |
| ROM | none: Read ROM `33h` and Search ROM return all `FF`; function commands follow the reset directly ✓ |
| Package | TO-92: pin 1 GND, pin 2 DQ, pin 3 VDD (DS2434 datasheet). On this board: left to right with the flat marked side facing you, see the [annotated board photo](board-pinout.svg) |
| Power | +5 V supplied by the AED through the fourth battery contact; on the bench the Arduino must supply VDD ✓ |
| ID register `80h–⁠81h` | `53 44` ("DS") ✓ |

DS2434 commands used: `11h` read scratchpad, `17h` write scratchpad, `22h`/`25h`/`28h` copy scratchpad to NV1/NV2/SRAM,
`71h`/`77h`/`7Ah` recall NV1/NV2/SRAM, `43h` lock NV1, `44h` unlock NV1, `B2h` read registers, `D2h` convert temperature.

## NV1: 24 bytes of EEPROM, `00h–17h`, lockable

The AED reads NV1 at every insertion. In normal use it does not write it. After a severe low-voltage event it unlocked
and rewrote bytes `04–05` and `08–0F` by itself ✓.

| Addr | Factory value | Field | | Notes |
|---|---|---|---|---|
| `00–⁠03` | `C8 28 00 00` = 10440 | **Lot Number** | ✓ | shown as "Lot Number". AED default when the chip is unreadable: 20010125 |
| `04–⁠05` | `4C 1D` = 7500 | **12V Initial Battery Capacity, mAh** | ✓ | base of the capacity model. The AED wrote a negative value here when it declared the battery dead |
| `06–⁠07` | `98 3A` = 15000 | ? | ? | 2 × 7500; 30000 changed nothing visible |
| `08–⁠09` | `6D 01` = 365 | **weight for charges** | ✓ | the AED uses its own weights (400 / 900 / 5110) and wrote them here after the low-voltage event |
| `0A–⁠0B` | `38 04` = 1080 | **weight for minutes** | ✓ | |
| `0C–⁠0D` | `18 0A` = 2584 | **weight for days** | ✓ | |
| `0E–⁠0F` | `08 20` = 8200 | **Low Voltage During Charge, mV** | ✓ | lowest voltage recorded by the AED; 8200 is its default. 0, 11500, 12000 made no difference |
| `10–⁠11` | `FF FF` | battery pack identifier? | ~ | MDLink reports "not assigned an identifier" |
| `12–⁠13` | `BD F5` = −2627 | **remaining capacity by the chip's own weights** | ~ | matches `7500 × (1 − 0.5·charges/365 − 0.5·minutes/1080 − 2·days/2584)` for the original counters. In the reference state it is set to 7500 |
| `14–⁠17` | `14 16 07 16` | **Date in Service** | ✓ | bytes: century, year, month, day in plain binary (20 22 07 22 = 2022-07-22). All `FF` is shown as 01.01.2000 |

## NV2: 8 bytes of EEPROM, `20h–27h`

The AED reads NV2 at insertion, keeps a copy in RAM and writes it back on every lid open/close ✓.

| Addr | Field | | Notes |
|---|---|---|---|
| `20–⁠21` | **Shocks Charged** (capacitor charges) | ✓ | |
| `22–⁠23` | **Battery Operation Minutes** | ✓ | |
| `24–⁠25` | **Days In Service** | ✓ | +1 per daily self-test |
| `26` | **Battery Status** | ✓ | **`FF` = accepted**. `10`, `12`, `14`, `18`, `30`, `50`, `64`, `90` = "battery low". `00` = depleted, AED goes silent. `12` is what the AED writes itself as the worst case |
| `27` | seconds of operating time | ✓ | with `22–⁠23` forms a monotonic counter; not a checksum |

Special NV2 contents:
- all `FF` (counters included): the AED rewrites it as 400 / 900 / 5110 with status `12`, i.e. a fully used battery ✓
- all `00`: battery "depleted", AED silent, writes nothing ✓

## Other memory

| Addr | What | |
|---|---|---|
| `40–⁠5F` | SRAM | not read or written by the AED ✓ |
| `60–⁠61` | temperature (`60h` in 0.5 °C steps, `61h` signed whole °C) | read four times at insertion ✓ |
| `62` | status: bit 0 conversion busy, bit 1 NV busy, bit 2 NV1 locked | ✓ |
| `82–⁠83` | cycle counter | not used by the AED ✓ |

## Capacity model (firmware G4.67)

```
Remaining = Initial × (1 − charges/400 − minutes/900 − 2·days/5110)      mAh, clipped at 0
```

400 / 900 / 5110 are firmware constants ("Weight 1/2/3" in the report). Checked on several points, exact to 1 mAh ✓.
The model alone does **not** decide the verdict: with 7500 mAh remaining the AED still failed the battery until the status
byte was `FF` ✓.

## What the AED does on the bus

- **Battery inserted:** a long low pulse (~1.3 ms), Skip ROM `CCh` and Read ROM `33h` (looking for a chip with a ROM; on
  `FF` it falls back to DS2434), then recall + read NV1 twice, recall + read NV2 twice, and four temperature conversions.
- **Lid opened or closed:** write scratchpad 2 with the cached NV2 (updated minutes and seconds), read it back, copy to NV2,
  read the status register.
- It never reads the ID register, the cycle counter or the SRAM.

## AED self-test report (RescueLink → Tools → AED Self-test History)

| Report line | Source |
|---|---|
| Lot Number | NV1 `00–⁠03` |
| Date in Service | NV1 `14–⁠17` |
| Days In Service / Battery Operation Minutes / Shocks Charged | NV2 `24–⁠25` / `22–⁠23` / `20–⁠21` |
| Battery Status | NV2 `26` |
| Battery Type (*Battery Information*) | shows "Extended Life"; where it comes from is unknown ? |
| 12V Initial Battery Capacity | NV1 `04–⁠05` |
| 12V Battery Capacity Remaining | calculated (formula above) |
| Low Voltage During Charge | NV1 `0E–⁠0F` |
| Weight 1/2/3, Low Voltage Trip Counts (2380) | firmware constants |
| Value 1–4 | snapshot of the battery data at the first battery error after the errors were last cleared, also shown in diagnostic mode: Value 1 = sub-code (`0x0003` with `0x32`, `0x0018` with `0x34`), Value 2 = remaining capacity, Value 3 = battery status |
| Value C | `0x50` after lid tests, `0x70` after the monthly test ~ |
| Test 7 | the battery test |

## Error codes

| Code | Meaning | Source |
|---|---|---|
| `0x32` | battery alert. Here: status byte not accepted, or capacity exhausted | RescueLink guide; seen here |
| `0x33`, `0x39` | other battery alerts | RescueLink guide |
| `0x34` | battery memory could not be read; the AED then shows its built-in defaults. Seen with an unpowered Arduino on the data line | seen here |
| `0x40`, `0xE1` | temperature | RescueLink guide |
| `0xE1`, `0xE2` | stored outside 0–50 °C for 1 day / 5 days or more (temperature from the battery chip) | support note |
| `0x55` | electrodes | RescueLink guide |
| `0x5A` | display | RescueLink guide |
| `0x5F` | cable connected during the self-test | RescueLink guide |
| `0x66` | high-voltage test (with `9001 7FFF`) | support note |
| `0x71` | button | RescueLink guide |
| `0x90` | brown-out when the battery is inserted or removed (MSP code `0x24`) | support note |
| `0x93` | watchdog: lid opened less than 5 s after inserting the battery | support note |
| `0xD0` | AED | RescueLink guide |
| `0xE0` | lid | RescueLink guide |

"Support note": *Clear Service Required on 9300 G3*, see the README.

## Background

Two patents describe this battery memory scheme: US 6,366,809 (four contacts +12 V / +5 V / data / GND, a DS2434 in the
pack, the AED keeps usage counters in it and calculates the remaining capacity) and US 6,438,415 (a byte of the lockable
memory identifies the battery type).

## Dumps

Original pack after about four years of standby:

```
NV1: C8 28 00 00 4C 1D 98 3A 6D 01 38 04 18 0A 08 20 FF FF BD F5 14 16 07 16   (locked)
NV2: 36 00 F4 00 DF 05 12 22      54 charges, 244 min, 1503 days, status 12
```

Reference "new battery" state that the AED accepts:

```
NV1: C8 28 00 00 4C 1D 98 3A 6D 01 38 04 18 0A 08 20 FF FF 4C 1D 14 1A 0C 07   (locked)
NV2: 00 00 00 00 00 00 FF 00
```
