#include <Arduino.h>
#include <NICE_GFX.h>
#include <PNGdec.h>

// Keep the nested View render, JPEG setup and benchmark frames off the default
// small Arduino loop stack on both boards. A/B uses the same task stack.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

void runPjpgBenchmark();
#if NICE_GFX_PJPG_BENCH_KORVO_LCD || NICE_GFX_PJPG_BENCH_P4_LCD
void runPanelBenchmark(bool software);
void dumpPanelFrame();
#if NICE_GFX_PJPG_REDRAW_AB
void runScaledRedrawBenchmark();
#endif
#endif

void setup() {
  Serial.begin(115200);
  delay(1500);
#if NICE_GFX_PJPG_BENCH_KORVO_LCD || NICE_GFX_PJPG_BENCH_P4_LCD
  runPanelBenchmark(false);
#else
  runPjpgBenchmark();
#endif
}

void loop() {
  const int command = Serial.read();
#if NICE_GFX_PJPG_BENCH_KORVO_LCD || NICE_GFX_PJPG_BENCH_P4_LCD
  if (command == 'r') runPanelBenchmark(false);
  if (command == 'p') runPanelBenchmark(true);
  if (command == 'b') runPjpgBenchmark();
  if (command == 'c') dumpPanelFrame();
#if NICE_GFX_PJPG_REDRAW_AB
  if (command == 'a') runScaledRedrawBenchmark();
#endif
#else
  if (command == 'r') runPjpgBenchmark();
#endif
  delay(10);
}
