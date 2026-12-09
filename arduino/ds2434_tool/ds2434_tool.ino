/*
 * DS2434 battery-memory tool for Cardiac Science Powerheart G3 / G3 Plus
 * battery packs (tested on AMCO AM9146-2, chip marked "DS2431" that behaves
 * as a Dallas DS2434).
 *
 * Board: Arduino Uno / Nano (5 V). Library: OneWire (Library Manager).
 * Tested on a 20 MHz board (built with the matching F_CPU); a standard
 * 16 MHz board should work too, since OneWire timing follows F_CPU, but
 * that has not been tried.
 *
 * Wiring (battery OUT of the AED):
 *   +5V -> VDD of the chip (pin 3, the "+5V" contact of the pack);
 *          in the AED this supply comes from the AED itself
 *   D2  -> DQ  of the chip, plus a 4.7 kOhm pull-up from D2 to +5V
 *   GND -> battery minus (GND)
 * Disconnect the Arduino wires when done: an unpowered Arduino left on DQ
 * blocks the AED from reading the chip (AED error 0x34).
 *
 * The DS2434 has NO 64-bit ROM: after reset/presence the function command
 * goes straight on the bus. Only one chip may be on the bus.
 *
 * Memory:
 *   00h..17h  NV1  EEPROM 24 bytes (lockable)   factory data, see docs/CHIP_MAP.md
 *   20h..27h  NV2  EEPROM  8 bytes              counters + battery status
 *   40h..5Fh  SRAM 32 bytes                     not used by the AED
 *   60h,61h   temperature, 62h status register (bit2 = NV1 locked)
 *   80h,81h   ID ("DS"), 82h,83h cycle counter
 *
 * Serial 9600 baud, one command per line:
 *   (at power-up the sketch prints the raw scratchpads, without recall)
 *   d            dump everything
 *   r            raw scratchpad read (no recall)
 *   o            Read ROM / Search ROM probe (a real DS2434 answers FF)
 *   m            DS2431-style memory read probe
 *   t            convert and read temperature
 *   s            read status register
 *   u            unlock NV1 (44h)
 *   l            lock NV1   (43h)
 *   c            reset cycle counter (B8h)
 *   i            increment cycle counter (B5h)
 *   w1 <24 hex>  write NV1 (send "u" first when it is locked)
 *   w2 <8 hex>   write NV2
 *   w3 <32 hex>  write SRAM
 *
 * ALWAYS run "d" and save the output before any write.
 *
 * ---------------------------------------------------------------------------
 * Українською. Інструмент для чіпа пам'яті батарей Powerheart G3 / G3 Plus
 * (перевірено на AMCO AM9146-2; чіп з написом "DS2431" працює як DS2434).
 * Плата: Arduino Uno / Nano (5 В, 16 МГц). Бібліотека: OneWire.
 * Підключення (батарея ВИЙНЯТА з приладу):
 *   +5V -> VDD чіпа (вивід 3, контакт "+5V" батареї);
 *          у приладі це живлення подає сам прилад
 *   D2  -> DQ чіпа, плюс підтяжка 4,7 кОм від D2 до +5V
 *   GND -> мінус батареї
 * Після роботи зніміть дроти: знеструмлений Arduino на DQ не дає приладу
 * прочитати чіп (помилка 0x34).
 * Монітор порту 9600, по одній команді в рядку:
 *   d дамп | r сирий скретчпад | o пошук ROM | t температура | s статус
 *   u зняти блокування NV1 | l заблокувати NV1
 *   w1 <24 байти> запис NV1 | w2 <8 байтів> запис NV2 | w3 <32 байти> запис SRAM
 * ЗАВЖДИ спершу зробіть "d" і збережіть вивід.
 */

#include <OneWire.h>

OneWire ow(2);

// ---- DS2434 function commands ----
const uint8_t CMD_READ_SP      = 0x11; // + address
const uint8_t CMD_WRITE_SP     = 0x17; // + address
const uint8_t CMD_COPY_SP1_NV1 = 0x22;
const uint8_t CMD_COPY_SP2_NV2 = 0x25;
const uint8_t CMD_COPY_SP3_RAM = 0x28;
const uint8_t CMD_LOCK_NV1     = 0x43;
const uint8_t CMD_UNLOCK_NV1   = 0x44;
const uint8_t CMD_RECALL_NV1   = 0x71;
const uint8_t CMD_RECALL_NV2   = 0x77;
const uint8_t CMD_RECALL_RAM   = 0x7A;
const uint8_t CMD_READ_REG     = 0xB2; // + address
const uint8_t CMD_INC_CYCLE    = 0xB5;
const uint8_t CMD_RESET_CYCLE  = 0xB8;
const uint8_t CMD_CONVERT_T    = 0xD2;

bool presence() {
  if (!ow.reset()) {
    Serial.println(F("!! no presence pulse: check DQ / pull-up / VDD / GND"));
    return false;
  }
  return true;
}

bool simpleCmd(uint8_t cmd) {
  if (!presence()) return false;
  ow.write(cmd);
  return true;
}

// recall page from NV/SRAM into scratchpad, then read it
bool readPage(uint8_t recallCmd, uint8_t addr, uint8_t *buf, uint8_t len) {
  if (!simpleCmd(recallCmd)) return false;
  delay(10);
  if (!presence()) return false;
  ow.write(CMD_READ_SP);
  ow.write(addr);
  for (uint8_t i = 0; i < len; i++) buf[i] = ow.read();
  return true;
}

bool readReg(uint8_t addr, uint8_t *buf, uint8_t len) {
  if (!presence()) return false;
  ow.write(CMD_READ_REG);
  ow.write(addr);
  for (uint8_t i = 0; i < len; i++) buf[i] = ow.read();
  return true;
}

// write scratchpad, verify, then copy to NV/SRAM
bool writePage(uint8_t addr, const uint8_t *data, uint8_t len, uint8_t copyCmd) {
  if (!presence()) return false;
  ow.write(CMD_WRITE_SP);
  ow.write(addr);
  for (uint8_t i = 0; i < len; i++) ow.write(data[i]);

  // verify scratchpad
  if (!presence()) return false;
  ow.write(CMD_READ_SP);
  ow.write(addr);
  for (uint8_t i = 0; i < len; i++) {
    uint8_t b = ow.read();
    if (b != data[i]) {
      Serial.print(F("!! scratchpad verify failed at offset "));
      Serial.print(i);
      Serial.print(F(": wrote "));
      Serial.print(data[i], HEX);
      Serial.print(F(" read "));
      Serial.println(b, HEX);
      return false;
    }
  }
  if (!simpleCmd(copyCmd)) return false;
  delay(50); // EEPROM write time
  Serial.println(F("copy command sent"));
  return true;
}

void printHex(const uint8_t *buf, uint8_t len, uint8_t baseAddr) {
  for (uint8_t i = 0; i < len; i++) {
    if (i % 8 == 0) {
      Serial.print(F("  "));
      if (baseAddr + i < 0x10) Serial.print('0');
      Serial.print(baseAddr + i, HEX);
      Serial.print(F(": "));
    }
    if (buf[i] < 0x10) Serial.print('0');
    Serial.print(buf[i], HEX);
    Serial.print(' ');
    if (i % 8 == 7) {
      Serial.print(F("  | "));
      for (uint8_t j = i - 7; j <= i; j++) {
        Serial.print(buf[j] >= 32 && buf[j] < 127 ? (char)buf[j] : '.');
      }
      Serial.print(F(" | dec: "));
      for (uint8_t j = i - 7; j <= i; j++) {
        Serial.print(buf[j]);
        Serial.print(' ');
      }
      Serial.println();
    }
  }
}

void dumpAll() {
  uint8_t buf[32];
  Serial.println(F("=== DS2434 dump ==="));

  if (readPage(CMD_RECALL_NV1, 0x00, buf, 24)) {
    Serial.println(F("NV1 (EEPROM, 24 bytes, 00h-17h):"));
    printHex(buf, 24, 0x00);
  }
  if (readPage(CMD_RECALL_NV2, 0x20, buf, 8)) {
    Serial.println(F("NV2 (EEPROM, 8 bytes, 20h-27h):"));
    printHex(buf, 8, 0x20);
  }
  if (readPage(CMD_RECALL_RAM, 0x40, buf, 32)) {
    Serial.println(F("SRAM (32 bytes, 40h-5Fh):"));
    printHex(buf, 32, 0x40);
  }
  readStatus();
  readTemp();
  if (readReg(0x80, buf, 2)) {
    Serial.print(F("ID (80h,81h): "));
    Serial.print(buf[0], HEX); Serial.print(' '); Serial.print(buf[1], HEX);
    Serial.print(F("  = "));
    Serial.println((uint16_t)buf[0] | ((uint16_t)buf[1] << 8));
  }
  if (readReg(0x82, buf, 2)) {
    Serial.print(F("Cycle counter (82h,83h): "));
    Serial.print(buf[0], HEX); Serial.print(' '); Serial.print(buf[1], HEX);
    Serial.print(F("  = "));
    Serial.println((uint16_t)buf[0] | ((uint16_t)buf[1] << 8));
  }
  Serial.println(F("=== end ==="));
}

void readStatus() {
  uint8_t s;
  if (readReg(0x62, &s, 1)) {
    Serial.print(F("Status (62h): 0x"));
    Serial.print(s, HEX);
    Serial.print(F("  bits: "));
    for (int8_t b = 7; b >= 0; b--) Serial.print((s >> b) & 1);
    Serial.println();
  }
}

void readTemp() {
  uint8_t t[2];
  if (!simpleCmd(CMD_CONVERT_T)) return;
  delay(1000);
  if (readReg(0x60, t, 2)) {
    Serial.print(F("Temp raw (60h,61h): "));
    Serial.print(t[0], HEX); Serial.print(' '); Serial.print(t[1], HEX);
    // DS2434: 60h = low byte (bit7 = 0.5 C), 61h = signed integer part
    int8_t whole = (int8_t)t[1];
    float temp = whole + ((t[0] & 0x80) ? 0.5 : 0.0);
    Serial.print(F("  ~ "));
    Serial.print(temp, 1);
    Serial.println(F(" C"));
  }
}

// parse "w1 AA BB ..." into bytes
uint8_t parseHex(const String &s, uint8_t *out, uint8_t maxLen) {
  uint8_t n = 0;
  int i = 0;
  while (i < (int)s.length() && n < maxLen) {
    while (i < (int)s.length() && s[i] == ' ') i++;
    if (i >= (int)s.length()) break;
    String tok;
    while (i < (int)s.length() && s[i] != ' ') tok += s[i++];
    out[n++] = (uint8_t)strtoul(tok.c_str(), NULL, 16);
  }
  return n;
}

void handleWrite(const String &line) {
  uint8_t page = line.charAt(1) - '0';
  uint8_t data[32];
  uint8_t n = parseHex(line.substring(2), data, 32);
  uint8_t need, addr, copyCmd;
  switch (page) {
    case 1: need = 24; addr = 0x00; copyCmd = CMD_COPY_SP1_NV1; break;
    case 2: need = 8;  addr = 0x20; copyCmd = CMD_COPY_SP2_NV2; break;
    case 3: need = 32; addr = 0x40; copyCmd = CMD_COPY_SP3_RAM; break;
    default: Serial.println(F("!! page must be 1, 2 or 3")); return;
  }
  if (n != need) {
    Serial.print(F("!! expected "));
    Serial.print(need);
    Serial.print(F(" bytes, got "));
    Serial.println(n);
    return;
  }
  Serial.print(F("writing page "));
  Serial.println(page);
  if (writePage(addr, data, need, copyCmd)) {
    Serial.println(F("re-reading page for verification:"));
    uint8_t buf[32];
    uint8_t recall = (page == 1) ? CMD_RECALL_NV1 : (page == 2) ? CMD_RECALL_NV2 : CMD_RECALL_RAM;
    if (readPage(recall, addr, buf, need)) {
      printHex(buf, need, addr);
      bool ok = true;
      for (uint8_t i = 0; i < need; i++) if (buf[i] != data[i]) ok = false;
      Serial.println(ok ? F("VERIFY OK") : F("!! VERIFY FAILED (NV1 locked? run 'u' then retry)"));
    }
  }
}


// Read scratchpads WITHOUT recall: shows what the bus master (the AED) last
// wrote into SP1/SP2/SP3, even if the following Copy failed (e.g. NV1 locked).
void rawScratch() {
  uint8_t buf[32];
  Serial.println(F("=== RAW scratchpad (no recall) ==="));
  if (!presence()) return;
  ow.write(CMD_READ_SP); ow.write(0x00);
  for (uint8_t i = 0; i < 24; i++) buf[i] = ow.read();
  Serial.println(F("SP1 (00h-17h):")); printHex(buf, 24, 0x00);
  if (!presence()) return;
  ow.write(CMD_READ_SP); ow.write(0x20);
  for (uint8_t i = 0; i < 8; i++) buf[i] = ow.read();
  Serial.println(F("SP2 (20h-27h):")); printHex(buf, 8, 0x20);
  if (!presence()) return;
  ow.write(CMD_READ_SP); ow.write(0x40);
  for (uint8_t i = 0; i < 32; i++) buf[i] = ow.read();
  Serial.println(F("SP3 (40h-5Fh):")); printHex(buf, 32, 0x40);
  readStatus();
  Serial.println(F("=== end raw ==="));
}


// ---- read-only probes for other 1-Wire chip types ----
void romProbe() {
  uint8_t rom[8];
  Serial.println(F("=== Read ROM (33h) ==="));
  if (!presence()) return;
  ow.write(0x33);
  for (uint8_t i = 0; i < 8; i++) rom[i] = ow.read();
  printHex(rom, 8, 0);
  Serial.print(F("family 0x")); Serial.print(rom[0], HEX);
  Serial.print(F("  CRC ")); Serial.println(OneWire::crc8(rom, 7) == rom[7] ? F("OK") : F("BAD"));
  Serial.println(F("=== Search ROM ==="));
  ow.reset_search();
  uint8_t a[8]; uint8_t cnt = 0;
  while (ow.search(a) && cnt < 4) { printHex(a, 8, 0); cnt++; }
  Serial.print(F("devices found by search: ")); Serial.println(cnt);
}

void ds2431Read() {   // Skip ROM + Read Memory F0h from 0000h, 144 bytes
  uint8_t b[32];
  Serial.println(F("=== DS2431-style Read Memory (CC F0 00 00) ==="));
  if (!presence()) return;
  ow.write(0xCC); ow.write(0xF0); ow.write(0x00); ow.write(0x00);
  for (uint8_t blk = 0; blk < 5; blk++) {
    uint8_t n = (blk < 4) ? 32 : 16;
    for (uint8_t i = 0; i < n; i++) b[i] = ow.read();
    printHex(b, n, blk * 32);
  }
}

void setup() {
  Serial.begin(9600);
  delay(500);
  rawScratch();   // must run before any recall
  Serial.println(F("DS2434 tool ready. Commands: d r t s u l c i w1 w2 w3"));
  // no automatic dumpAll(): its recall commands would overwrite the scratchpads
}

void loop() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;
  char c = line.charAt(0);
  switch (c) {
    case 'd': dumpAll(); break;
    case 'r': rawScratch(); break;
    case 'o': romProbe(); break;
    case 'm': ds2431Read(); break;
    case 't': readTemp(); break;
    case 's': readStatus(); break;
    case 'u': if (simpleCmd(CMD_UNLOCK_NV1)) { delay(20); Serial.println(F("unlock NV1 sent")); readStatus(); } break;
    case 'l': if (simpleCmd(CMD_LOCK_NV1))   { delay(20); Serial.println(F("lock NV1 sent"));   readStatus(); } break;
    case 'c': if (simpleCmd(CMD_RESET_CYCLE)) { delay(20); Serial.println(F("cycle counter reset sent")); dumpAll(); } break;
    case 'i': if (simpleCmd(CMD_INC_CYCLE))   { delay(20); Serial.println(F("cycle counter increment sent")); dumpAll(); } break;
    case 'w': handleWrite(line); break;
    default: Serial.println(F("unknown command"));
  }
}
