/*
 * Passive 1-Wire bus sniffer for the battery memory chip (listen only).
 * Shows what the AED reads from and writes to the chip. Decode the log with
 * tools/sniff.py.
 *
 * Board: Arduino Uno / Nano, 5 V (ATmega328P). Tested on a 20 MHz board; the
 * timing below is derived from F_CPU, so a standard 16 MHz board should work
 * as well, but that has not been tried.
 *
 * Wiring (battery IN the AED):
 *   D2  -> DQ of the chip
 *   GND -> battery GND (J3)
 *   nothing else: no pull-up, no +5V. The tap is fully passive.
 * Keep the Arduino powered over USB the whole time it is connected: an
 * unpowered Arduino on DQ makes the AED fail to read the chip (error 0x34).
 *
 * Serial 115200. Each burst of bus activity (followed by ~1 s of silence) is
 * printed as:
 *   B <start_ms> <nbytes> <min1> <max1> <min0> <max0> [OVF] [LOW]
 *   <hex records...>
 *   E
 * min1/max1, min0/max0: shortest/longest low time of '1' and '0' slots, in
 * tenths of a microsecond. Record per reset pulse:
 *   [reset][gap][presence or 0][repeats][bits lo][bits hi][data bytes...]
 * Widths are codes: 0..237 = code * 0.8 us; 238..255 = at least 190 + (code-238) * 64 us.
 * Identical consecutive records are merged (repeats + 1).
 *
 * How it works: falling edges are latched by the INT0 hardware flag
 * (interrupt disabled, flag polled), the rising edge is polled right away,
 * Timer1 runs at F_CPU/8. Low >= 400 us = reset; the first low within 100 us
 * after a reset = presence; low < 14 us = bit 1, otherwise bit 0.
 * Heavy work is done right after the presence pulse, where the master is idle.
 *
 * ---------------------------------------------------------------------------
 * Українською. Пасивний сніфер шини 1-Wire: показує, що прилад читає з чіпа
 * і пише в нього. Лог розбирає tools/sniff.py.
 * Підключення (батарея В ПРИЛАДІ): D2 -> DQ чіпа, GND -> GND батареї (J3),
 * більше нічого: без підтяжки і без +5V. Arduino має бути живлений від USB
 * весь час, поки підключений: знеструмлений Arduino на DQ не дає приладу
 * прочитати чіп (помилка 0x34). Перевірено на платі 20 МГц; часові пороги
 * рахуються від F_CPU, на 16 МГц не перевірялось.
 */

// Timer1 ticks per microsecond = F_CPU / 8 / 1e6 (2.5 at 20 MHz, 2 at 16 MHz)
#define TICKS(us) ((uint32_t)(us) * (F_CPU / 2000000UL) / 4UL)
const uint32_t T_CODE_MAX = TICKS(190);  // below this, widths are coded in 0.8 us steps
const uint32_t T_RESET = TICKS(400);
const uint32_t T_PRESENCE_GAP = TICKS(100);
const uint32_t T_BIT1 = TICKS(14);
const uint16_t IDLE_OVF = 38;            // Timer1 overflows of silence that end a burst (~1 s)

const uint16_t BUF = 1500;
const uint16_t NONE = 0xFFFF;
uint8_t buf[BUF];
uint16_t n, recStart, prevStart, bitCount;
uint8_t acc;
bool recOpen, ovfl, stuckLow;
uint32_t minS, maxS, minL, maxL;

static uint8_t enc(uint32_t ticks) {     // width -> code
  if (ticks < T_CODE_MAX) return (uint8_t)(ticks * 5UL / (F_CPU / 2000000UL));   // 0.8 us steps
  uint32_t us = ticks * 4UL / (F_CPU / 2000000UL);
  uint32_t k = (us - 190) / 64;
  if (k > 17) k = 17;
  return (uint8_t)(238 + k);
}

static uint16_t tenths(uint32_t ticks) { // width -> tenths of a microsecond
  return (uint16_t)(ticks * 40UL / (F_CPU / 2000000UL));
}

inline void put(uint8_t b) { if (n < BUF) buf[n++] = b; else ovfl = true; }

void closeRecord() {
  if (!recOpen) return;
  recOpen = false;
  if (bitCount & 7) put(acc);
  if (recStart + 6 > BUF) return;
  buf[recStart + 4] = bitCount & 0xFF;
  buf[recStart + 5] = bitCount >> 8;
  if (prevStart != NONE && !ovfl) {
    uint16_t len = n - recStart;
    bool same = (recStart - prevStart == len);
    for (uint16_t i = 4; same && i < len; i++)
      if (buf[prevStart + i] != buf[recStart + i]) same = false;
    if (same) {
      if (buf[prevStart + 3] < 255) buf[prevStart + 3]++;
      n = recStart;
      return;
    }
  }
  prevStart = recStart;
}

void beginRecord(uint8_t rc, uint8_t gc, uint8_t pc) {
  closeRecord();
  if (n + 6 > BUF) { ovfl = true; return; }
  recStart = n;
  put(rc); put(gc); put(pc); put(0); put(0); put(0);
  bitCount = 0; acc = 0; recOpen = true;
}

inline void addBit(uint8_t b) {
  if (!recOpen) beginRecord(0, 0, 0);
  if (!recOpen) return;
  if (b) acc |= (uint8_t)(1 << (bitCount & 7));
  bitCount++;
  if ((bitCount & 7) == 0) { put(acc); acc = 0; }
}

void resetStats() {
  n = 0; ovfl = false; stuckLow = false; recOpen = false; prevStart = NONE;
  minS = minL = 0xFFFFFFFFUL; maxS = maxL = 0;
}

void dump(uint16_t startOvf) {
  closeRecord();
  Serial.print(F("B "));
  Serial.print((uint32_t)startOvf * (262144UL / (F_CPU / 2000000UL)) / 1000UL);   // ms
  Serial.print(' '); Serial.print(n);
  Serial.print(' '); Serial.print(minS == 0xFFFFFFFFUL ? 0 : tenths(minS));
  Serial.print(' '); Serial.print(tenths(maxS));
  Serial.print(' '); Serial.print(minL == 0xFFFFFFFFUL ? 0 : tenths(minL));
  Serial.print(' '); Serial.print(tenths(maxL));
  if (ovfl) Serial.print(F(" OVF"));
  if (stuckLow) Serial.print(F(" LOW"));
  Serial.println();
  for (uint16_t i = 0; i < n; i++) {
    if (buf[i] < 16) Serial.print('0');
    Serial.print(buf[i], HEX);
    if ((i & 63) == 63) Serial.println();
  }
  Serial.println();
  Serial.println('E');
  Serial.flush();
}

void setup() {
  Serial.begin(115200);
  pinMode(2, INPUT);               // fully passive tap: no pull-up at all
  EIMSK = 0;
  EICRA = _BV(ISC01);              // INT0 flag on falling edge
  TCCR1A = 0; TCCR1B = _BV(CS11);  // Timer1 at F_CPU / 8
  TIMSK1 = 0;
  delay(200);
  Serial.println(F("SNIFF v4 ready: D2=DQ, GND=GND, passive"));
  Serial.flush();
}

void loop() {
  uint16_t ovf = 0, ovfRise = 0, lastEdgeOvf = 0, startOvf = 0, tRise = 0;
  uint32_t rcTicks = 0, gapTicks = 0;
  uint8_t state = 0;   // 0 normal, 1 after reset (await first fall)
  resetStats();
  TIMSK0 &= ~_BV(TOIE0);           // stop millis() interrupts while sniffing
  noInterrupts();
  EIFR = _BV(INTF0);
  for (;;) {
    if (TIFR1 & _BV(TOV1)) { TIFR1 = _BV(TOV1); ovf++; }
    if (!(EIFR & _BV(INTF0))) {
      if ((n > 0 || recOpen || state == 1) && (uint16_t)(ovf - lastEdgeOvf) >= IDLE_OVF) {
        if (state == 1) { beginRecord(enc(rcTicks), 255, 0); state = 0; }   // trailing reset
        interrupts();
        dump(startOvf);
        noInterrupts();
        resetStats();
        lastEdgeOvf = ovf;
        EIFR = _BV(INTF0);
      }
      continue;
    }
    // ---- falling edge: timestamp, clear flag, wait for rise (no heavy work here)
    uint16_t tf = TCNT1;
    EIFR = _BV(INTF0);
    if ((TIFR1 & _BV(TOV1)) && tf < 0x8000) { TIFR1 = _BV(TOV1); ovf++; }
    uint16_t ovfFall = ovf;
    bool longLow = false;
    while (!(PIND & _BV(2))) {
      if (TIFR1 & _BV(TOV1)) { TIFR1 = _BV(TOV1); ovf++; }
      if ((uint16_t)(ovf - ovfFall) >= IDLE_OVF) { longLow = true; break; }
    }
    uint16_t tr = TCNT1;
    if ((TIFR1 & _BV(TOV1)) && tr < 0x8000) { TIFR1 = _BV(TOV1); ovf++; }
    uint32_t w = ((uint32_t)(uint16_t)(ovf - ovfFall) << 16) + (uint32_t)tr - (uint32_t)tf;
    lastEdgeOvf = ovf;
    if (n == 0 && !recOpen && state == 0) startOvf = ovfFall;

    if (longLow) { stuckLow = true; closeRecord(); state = 0; continue; }

    if (state == 1) {                                  // first fall after a reset
      gapTicks = ((uint32_t)(uint16_t)(ovfFall - ovfRise) << 16) + (uint32_t)tf - (uint32_t)tRise;
      if (gapTicks < T_PRESENCE_GAP) {                 // this pulse is the presence pulse
        beginRecord(enc(rcTicks), enc(gapTicks), enc(w));   // heavy work: master idles now
        state = 0;
        continue;
      }
      beginRecord(enc(rcTicks), enc(gapTicks), 0);     // no presence; this pulse is data
      state = 0;
    }
    if (w >= T_RESET) {
      rcTicks = w; tRise = tr; ovfRise = ovf; state = 1;
      continue;
    }
    uint8_t bit = (w < T_BIT1);
    if (bit) { if (w < minS) minS = w; if (w > maxS) maxS = w; }
    else     { if (w < minL) minL = w; if (w > maxL) maxL = w; }
    addBit(bit);
  }
}
