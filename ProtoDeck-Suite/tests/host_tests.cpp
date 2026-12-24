// Host-side tests for the pure parts of the suite: the ToasterPDP battery/fan math
// (ToasterPDP/pdp_math.h) and the ProtoLink packet helpers (protolink.h).
// Build and run:  g++ -std=c++17 -Wall -Wextra -I.. host_tests.cpp -o host_tests && ./host_tests
// (run.sh does exactly that; GitHub Actions runs it on every push)
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../ToasterPDP-Firmware/ToasterPDP/pdp_math.h"
#include "../ProtoLink-Node/src/protolink.h"

static int failures = 0, checks = 0;
#define CHECK(cond)                                                           \
  do {                                                                        \
    checks++;                                                                 \
    if (!(cond)) {                                                            \
      failures++;                                                             \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
    }                                                                         \
  } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((double)(a) - (double)(b)) <= (tol))

using namespace pdpmath;

static void sensorMath() {
  NEAR(vinFromMv(2000, 11.0f, 1.0f), 22.0, 1e-4);                 // 2 V at the pin = 22 V battery
  NEAR(ampsFromMv(500, 500, 400, 1.0f, 1.0f), 0.0, 1e-6);          // ACS724 zero point
  NEAR(ampsFromMv(2500, 500, 400, 1.0f, 1.0f), 5.0, 1e-4);         // 2 V above zero = 5 A
  NEAR(ampsFromMv(500 * 0.6667f + 400 * 0.6667f, 500 * 0.6667f, 400, 0.6667f, 1.0f), 1.0, 1e-3);  // with a divider
  CHECK(ampsFromMv(1000, 500, 0, 1.0f, 1.0f) == 0.0f);             // a zero slope never divides by zero
  float usb = ampsFromMv(470, 500, 400, 1.0f, 1.0f);                // 4.7 V supply moves the zero to 470 mV
  CHECK(usb < 0 && loadAmps(usb) == 0.0f && !zeroDrifted(usb));    // shown as 0 A, and normal
  CHECK(zeroDrifted(ampsFromMv(400, 500, 400, 1.0f, 1.0f)));       // 0.25 A low: worth a "cal zero"
  CHECK(loadAmps(2.5f) == 2.5f);
  CHECK(gainPlausible(1.03f) && !gainPlausible(1.5f) && !gainPlausible(0.1f));
  NEAR(ampsAtLimit(3100, 500, 400, 1.0f, 1.0f), 6.5, 1e-4);        // direct-wired sensor saturates near 6.5 A
}

static void ocvCurves() {
  for (int c = 0; c < N_CHEMS; c++) {
    const Chem &ch = chem(c);
    CHECK(socFromCellV(ch, ch.ocv[0].v - 0.5f) == 0);
    CHECK(socFromCellV(ch, ch.ocv[ch.nOcv - 1].v + 0.5f) == 100);
    float last = -1;
    for (float v = ch.ocv[0].v; v <= ch.ocv[ch.nOcv - 1].v; v += 0.005f) {   // monotonic, no jumps
      float s = socFromCellV(ch, v);
      CHECK(s >= last - 1e-4f);
      last = s;
    }
  }
  NEAR(socFromCellV(chem(0), 3.775f), 47.5, 1e-3);                 // halfway between 3.75 V (43) and 3.80 V (52)
  CHECK(&chem(200) == &chem(0));                                   // a bad stored chemistry falls back to Li-ion
}

static void gauge() {
  const Chem &li = chem(0);
  Gauge g;
  CHECK(g.runtimeMin(6000) == -1);                                 // not initialised yet
  g.begin(li, 6, 6 * 3.80f, 0, 0.15f, -1, 15);
  NEAR(g.soc, 52, 0.01);
  Gauge kept;
  kept.begin(li, 6, 6 * 3.80f, 0, 0.15f, 60, 15);                  // stored value close enough: kept
  NEAR(kept.soc, 60, 0.01);
  Gauge rejected;
  rejected.begin(li, 6, 6 * 3.80f, 0, 0.15f, 95, 15);              // stored value far off: voltage wins
  NEAR(rejected.soc, 52, 0.01);

  // 1 A for an hour from a 6000 mAh pack, voltage held at the same resting point
  for (int i = 0; i < 3600; i++) g.update(li, 6, 6000, 6 * 3.80f - 0.15f, 1.0f, 0.15f, 1.0f);
  NEAR(g.usedMah, 1000, 0.5);
  CHECK(g.soc < 52 && g.soc > 30);                                 // coulombs pulled it down, the curve pulls back
  NEAR(g.avgA, 1.0, 1e-3);
  int32_t rt = g.runtimeMin(6000);
  CHECK(rt > 0 && rt < 6 * 60);

  Gauge empty;
  empty.begin(li, 6, 6 * 3.6f, 0, 0.15f, -1, 15);
  empty.update(li, 6, 6000, 6 * 2.95f, 0.5f, 0.0f, 1.0f);           // a one-second dip isn't an empty battery
  CHECK(empty.soc > 10.0f);
  empty.update(li, 6, 6000, 6 * 3.6f, 0.5f, 0.0f, 1.0f);            // recovered: the timer starts over
  for (int i = 0; i < 2; i++) empty.update(li, 6, 6000, 6 * 2.95f, 0.5f, 0.0f, 1.0f);
  CHECK(empty.soc > 10.0f);
  empty.update(li, 6, 6000, 6 * 2.95f, 0.5f, 0.0f, 1.0f);           // three seconds under the empty voltage
  CHECK(empty.soc <= 1.0f);

  // unplugged at 70 %: VIN passes through "empty" on its way down, and the count to save survives
  Gauge pulled;
  pulled.begin(li, 6, 6 * 3.9f, 0, 0.15f, 70, 15);
  for (float v = 6 * 3.9f; v > 3.0f; v *= 0.96f) pulled.update(li, 6, 6000, v, 0, 0.15f, 0.01f);
  NEAR(pulled.soc, 70, 0.5);

  // swapping the battery restarts the runtime average instead of mixing in the old one
  Gauge swapped;
  swapped.begin(li, 6, 6 * 3.9f, 0, 0.15f, -1, 15);
  swapped.update(li, 6, 6000, 6 * 3.9f, 5.0f, 0.15f, 0.01f);
  swapped.begin(li, 6, 6 * 3.9f, 0, 0.15f, -1, 15);
  swapped.update(li, 6, 6000, 6 * 3.9f, 1.0f, 0.15f, 0.01f);
  NEAR(swapped.avgA, 1.0, 1e-3);
  Gauge idle;
  idle.begin(li, 6, 6 * 3.9f, 0, 0.15f, -1, 15);
  idle.update(li, 6, 6000, 6 * 3.9f, 0.01f, 0.15f, 1.0f);
  CHECK(idle.runtimeMin(6000) == -1);                              // almost no draw: no meaningless estimate
}

static void fan() {
  CHECK(fanAuto(20, 0, 30, 40, 70) == 30);                         // cold and idle: minimum
  CHECK(fanAuto(90, 0, 30, 40, 70) == 100);                        // hot: full
  CHECK(fanAuto(55, 0, 30, 40, 70) == 65);                         // halfway up the ramp
  CHECK(fanAuto(20, 30, 30, 40, 70) == 100);                       // 30 W on the 5 V rail: full
  CHECK(fanAuto(20, 0, 30, 70, 40) == 30);                         // inverted ramp: no divide by zero
  CHECK(fanAuto(90, 0, 150, 40, 70) <= 100);                       // a bad minimum never exceeds 100 %
}

static void debounce() {
  Debounce d;
  CHECK(!d.update(true, 0, 300, 1000));
  CHECK(!d.update(true, 299, 300, 1000));
  CHECK(d.update(true, 300, 300, 1000) && d.state);
  CHECK(!d.update(false, 500, 300, 1000));
  CHECK(!d.update(true, 600, 300, 1000));                          // a blip back resets the off timer
  CHECK(!d.update(false, 1500, 300, 1000));
  CHECK(d.update(false, 2600, 300, 1000) && !d.state);
}

static void protolink() {
  uint8_t buf[PL_MAX_PACKET];
  const char msg[] = "hello";
  size_t n = plBuild(buf, PL_TEXT, 7, msg, sizeof(msg));
  CHECK(n == sizeof(PlHeader) + sizeof(msg));
  PlHeader h;
  const uint8_t *p = plParse(buf, (int)n, &h);
  CHECK(p && h.type == PL_TEXT && h.seq == 7 && h.len == sizeof(msg) && std::strcmp((const char *)p, msg) == 0);
  CHECK(plParse(buf, (int)n - 1, &h) == nullptr);                  // truncated
  uint8_t again[PL_MAX_PACKET];
  size_t m = plBuild(again, PL_TEXT, 7, msg, sizeof(msg));
  CHECK(plSameRequest(buf, (int)n, again, (int)m));                // a retry is recognised
  m = plBuild(again, PL_TEXT, 8, msg, sizeof(msg));
  CHECK(!plSameRequest(buf, (int)n, again, (int)m));               // the same words typed again are a new request
  CHECK(!plSameRequest(buf, 0, again, 0));                         // nothing remembered yet
  buf[0] ^= 0xFF;
  CHECK(plParse(buf, (int)n, &h) == nullptr);                      // wrong magic
  buf[0] ^= 0xFF;
  buf[4] ^= 0x01;
  CHECK(plParse(buf, (int)n, &h) == nullptr);                      // other network id
  uint8_t big[400] = {};
  CHECK(plBuild(buf, PL_LOG, 0, big, sizeof(big)) == PL_MAX_PACKET);  // clamped to one ESP-NOW frame
  CHECK(sizeof(PlHeader) == 8);
  CHECK(sizeof(PlTelemetry) + sizeof(PlHeader) <= PL_MAX_PACKET);
  CHECK(sizeof(PlHello) + sizeof(PlHeader) <= PL_MAX_PACKET);
  CHECK(sizeof(PlLedFx) == 10);
  CHECK(std::strcmp(plFxName(PL_FX_PLASMA), "PLASMA") == 0 && std::strcmp(plFxName(200), "?") == 0);
}

int main() {
  sensorMath();
  ocvCurves();
  gauge();
  fan();
  debounce();
  protolink();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
