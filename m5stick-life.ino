// 浮生记 · 去古代，过一生 —— M5StickC Plus 版
// A 键：切换 / 翻页     B 键：确认 / 继续
#include <M5Unified.h>
#include <esp_system.h>
#include "game.h"

void setup() {
    game_begin();
}

void loop() {
    game_tick();
}
