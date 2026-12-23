// 浮生记 · M5StickC Plus 版（135x240）
#include <M5Unified.h>
#include <Preferences.h>
#include <Wire.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "data.h"
#include "game.h"
#include "art_bitmap.h"

using namespace data;

// ------------------------------------------------------------------ 基本
#define SW 135
#define SH 240

static LGFX_Sprite cv(&M5.Display);

static uint16_t C_INK, C_INK2, C_FAINT, C_RED, C_PAPER, C_WASH;

static void mk_colors() {
    C_INK = cv.color565(38, 32, 27);
    C_INK2 = cv.color565(74, 62, 50);
    C_FAINT = cv.color565(96, 82, 64);
    C_RED = cv.color565(168, 52, 40);
    C_PAPER = cv.color565(244, 235, 213);
    C_WASH = cv.color565(219, 206, 178);   // 淡墨，只做底纹
}

// ------------------------------------------------------------------ 随机
static uint32_t s_rng = 0x9E3779B9u;
static inline uint32_t rnd() {
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}
static inline int rr(int n) { return n <= 0 ? 0 : (int)(rnd() % (uint32_t)n); }
static int clamp100(int v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }

// ------------------------------------------------------------------ 一生
struct Life {
    uint8_t dyn, sex, origin;
    char name[24];
    char place[16];
    char omen[96];
    int age;
    int8_t st[A_CNT];
    uint32_t flags;
    uint32_t used[5];
    int lifespan;
    int nevent;
    int relic;
    int title;
    int score;
};

static Life L;
static const Event* g_ev = nullptr;

enum { ST_TITLE = 0, ST_BIRTH, ST_LIFE, ST_RESULT, ST_DEATH, ST_RELIC, ST_PAST, ST_PASTDET, ST_SET };
static int g_state = ST_TITLE;
static int g_menu = 0;          // 标题页光标
static int g_cur = 0;           // 选项光标
static int g_page = 0;          // 正文页
static int g_relic_page = 0;
static int g_past_page = 0;
static int g_past_sel = 0;
static int8_t g_confirm = 0;    // 设置页"清空前世"的二次确认
static int g_pending_death = 0;
static char g_res[192];
static char g_deltas[64];
static char g_deltas2[64];
static int g_scene = -1;        // 当前事件的画面题材（-1 = 回落到朝代景）
static int scene_of(const char* t);

// ------------------------------------------------------------------ 排版缓存
struct Line { uint16_t off; uint16_t len; };
static Line g_lines[48];
static int g_nlines = 0;
static int g_npages = 0;
static const char* g_txt = nullptr;   // 当前排版文本

static int u8len(uint8_t b) {
    if (b < 0x80) return 1;
    if ((b & 0xE0) == 0xC0) return 2;
    if ((b & 0xF0) == 0xE0) return 3;
    if ((b & 0xF8) == 0xF0) return 4;
    return 1;
}

static int u8cp(const char* s) {
    const uint8_t* u = (const uint8_t*)s;
    int n = u8len(u[0]);
    if (n == 1) return u[0];
    if (n == 2) return ((u[0] & 0x1F) << 6) | (u[1] & 0x3F);
    if (n == 3) return ((u[0] & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
    return ((u[0] & 0x07) << 18) | ((u[1] & 0x3F) << 12) | ((u[2] & 0x3F) << 6) | (u[3] & 0x3F);
}

static int char_w(const char* s) {
    char t[5] = {0};
    int n = u8len((uint8_t)s[0]);
    memcpy(t, s, n);
    return cv.textWidth(t);
}

// 按像素宽折行，最多 48 行
static void layout_text(const char* s, int w) {
    g_txt = s;
    g_nlines = 0;
    if (!s) { g_npages = 1; return; }
    int off = 0, len = (int)strlen(s);
    while (off < len && g_nlines < 48) {
        int lineStart = off, lineW = 0;
        while (off < len) {
            if (s[off] == '\n') { off++; break; }
            int cw = char_w(s + off);
            int cp = u8cp(s + off);
            bool nohead = (cp == 0xFF0C || cp == 0x3002 || cp == 0x3001 || cp == 0xFF1B || cp == 0xFF1A ||
                           cp == 0xFF1F || cp == 0xFF01 || cp == 0x300D || cp == 0x300F || cp == 0x300B ||
                           cp == 0x3009 || cp == 0x201D);
            if (lineW + cw > w && off > lineStart && !nohead) break;
            lineW += cw;
            off += u8len((uint8_t)s[off]);
        }
        g_lines[g_nlines].off = (uint16_t)lineStart;
        g_lines[g_nlines].len = (uint16_t)(off - lineStart);
        g_nlines++;
    }
    g_npages = (g_nlines + 3) / 4;
    if (g_npages < 1) g_npages = 1;
}

static void draw_lines_h(int x, int y, uint16_t color, int first, int count, int lh) {
    cv.setTextColor(color);
    for (int i = 0; i < count; i++) {
        int li = first + i;
        if (li >= g_nlines) break;
        char buf[200];
        int n = g_lines[li].len;
        if (n > 190) n = 190;
        memcpy(buf, g_txt + g_lines[li].off, n);
        buf[n] = 0;
        cv.drawString(buf, x, y + i * lh);
    }
}
static void draw_lines(int x, int y, uint16_t color, int first, int count) {
    draw_lines_h(x, y, color, first, count, 21);
}

// 单行居中/左对齐
static void draw_center(const char* s, int y, uint16_t c) {
    cv.setTextColor(c);
    cv.drawString(s, (SW - cv.textWidth(s)) / 2, y);
}
static void draw_right(const char* s, int rightX, int y, uint16_t c) {
    cv.setTextColor(c);
    cv.drawString(s, rightX - cv.textWidth(s), y);
}

static const char* CN_D[10] = {"〇", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
static const char* cn_num(int v) {
    static char b[24];
    if (v < 0) v = 0;
    if (v < 10) return CN_D[v];
    if (v < 20) { if (v == 10) return "十"; snprintf(b, sizeof b, "十%s", CN_D[v % 10]); return b; }
    int t = v / 10, o = v % 10;
    if (o == 0) snprintf(b, sizeof b, "%s十", CN_D[t]);
    else snprintf(b, sizeof b, "%s十%s", CN_D[t], CN_D[o]);
    return b;
}

// ------------------------------------------------------------------ 存档
struct Rec {
    uint8_t dyn, sex, origin, relic, title, age;
    uint16_t score;
    uint32_t flags;
    char name[16];
};
struct Store {
    uint8_t count;
    uint8_t vol;
    uint8_t pad[2];
    Rec recs[12];
};
static Store S;
static Preferences s_pref;
static bool s_pref_ok = false;

static void save_begin() {
    memset(&S, 0, sizeof S);
    S.vol = 3;
    if (s_pref.begin("fusheng", false)) {
        s_pref_ok = true;
        size_t n = s_pref.getBytesLength("store");
        if (n == sizeof(S)) s_pref.getBytes("store", &S, sizeof(S));
        else memset(&S, 0, sizeof S), S.vol = 3;
        if (S.count > 12) S.count = 0;
    }
}
static void save_flush() {
    if (!s_pref_ok) return;
    s_pref.putBytes("store", &S, sizeof(S));
}

// ------------------------------------------------------------------ 声音
static void apply_vol() {
    int base = (int)S.vol * 64;
    if (base > 255) base = 255;
    M5.Speaker.setVolume((uint8_t)base);
}

static void sfx(int freq, int ms, float amp = 1.0f) {
    if (S.vol == 0) return;
    if (amp <= 0.01f) return;
    int v = (int)((float)S.vol * 64.0f * (0.35f + amp));
    if (v > 255) v = 255;
    if (v < 1) v = 1;
    M5.Speaker.setVolume((uint8_t)v);
    M5.Speaker.tone(freq, ms, 0, true);
}
static void sfx_page() { sfx(2400, 25, 0.10f); }
static void sfx_pick() { sfx(440, 70, 0.35f); }
static void sfx_bell() {
    if (S.vol == 0) return;
    sfx(1318, 900, 0.5f);
    delay(120);
    sfx(880, 900, 0.35f);
}

// ------------------------------------------------------------------ 背景音乐（五声音阶，代码生成，不占 flash）
// 每两个数是一个音符：频率、时长(ms)。频率 0 = 休止。
static const uint16_t MEL[] = {
    392, 600,  440, 400,  523, 600,  440, 400,
    392, 600,  330, 600,  294, 900,  330, 500,
    392, 400,  440, 400,  523, 600,  587, 600,
    523, 400,  440, 400,  392, 1100,   0, 700,
};
static const uint8_t MEL_CNT = 16;
static uint8_t  s_mel_i = 0;
static uint32_t s_mel_t = 0;

static void music_restart() {
    s_mel_i = 0;
    s_mel_t = millis();
}

static void music_tick() {
    if (S.pad[0] == 2) return;      // 音乐关
    if (S.vol == 0) return;
    if (s_mel_t == 0) { music_restart(); return; }
    uint32_t now = millis();
    uint16_t dur = MEL[s_mel_i * 2 + 1];
    if (now - s_mel_t < dur) return;
    s_mel_t = now;
    s_mel_i = (uint8_t)((s_mel_i + 1) % MEL_CNT);
    uint16_t f = MEL[s_mel_i * 2];
    uint16_t ms = MEL[s_mel_i * 2 + 1];
    if (f == 0 || ms == 0) return;  // 休止
    int v = (int)S.vol * 38;        // 背景固定偏轻，别盖住音效
    if (v > 150) v = 150;
    if (v < 1) v = 1;
    M5.Speaker.setVolume((uint8_t)v);
    M5.Speaker.tone(f, ms, 1, false);   // 通道 1，不打断音效
}

// ------------------------------------------------------------------ 摇杆（Hat Mini JoyC @ 0x54，HAT 口 G0/G26）
#define JOY_ADDR 0x54
static bool s_joy = false;
static uint8_t s_joy_dir = 0;      // 0 中 1 上 2 下 3 左 4 右
static uint32_t s_joy_t = 0;
static uint32_t s_joy_ready = 0;    // 上电静默期结束时刻

static int joy_read(uint8_t reg, uint8_t* b, uint8_t n) {
    Wire.beginTransmission(JOY_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission() != 0) return -1;
    delay(2);
    int rf = Wire.requestFrom((int)JOY_ADDR, (int)n);
    int i = 0;
    while (Wire.available() && i < n) b[i++] = (uint8_t)Wire.read();
    return (rf == (int)n) ? (int)n : -1;
}

static void joy_begin() {
    M5.Power.setExtOutput(true);    // HAT 口 5V，给摇杆供电
    delay(350);
    Wire.begin(0, 26, 100000);
    delay(60);
    for (int i = 0; i < 12 && !s_joy; i++) {
        Wire.beginTransmission(JOY_ADDR);
        if (Wire.endTransmission() == 0) s_joy = true;
        else delay(100);
    }
    if (s_joy) {                    // 点亮摇杆 LED，表示已连上
        Wire.beginTransmission(JOY_ADDR);
        Wire.write(0x30);
        Wire.write(0x00);
        Wire.write(0x70);
        Wire.write(0x38);
        Wire.endTransmission();
    }
    s_joy_ready = millis() + 700;   // 上电 0.7s 内不响应按键，避开上电抖动
}

// ------------------------------------------------------------------ 一生推进
static uint8_t phase_of(int age) {
    if (age <= 8) return 1;
    if (age <= 17) return 2;
    if (age <= 27) return 4;
    if (age <= 45) return 8;
    return 16;
}

static bool eligible(const Event& e) {
    if (!(e.phase & phase_of(L.age))) return false;
    if (!(e.dyn & (1u << L.dyn))) return false;
    if (L.age < (int)e.minAge || L.age > (int)e.maxAge) return false;
    if (e.need && (L.flags & e.need) != e.need) return false;
    if (e.ban && (L.flags & e.ban)) return false;
    for (int i = 0; i < A_CNT; i++)
        if (e.req[i] > 0 && L.st[i] < e.req[i]) return false;
    return true;
}

static void pick_name(char* out, int n) {
    char buf[128];
    snprintf(buf, sizeof buf, "%s", SURNAMES[L.dyn]);
    const char* parts[16];
    int cnt = 0;
    char* p = strtok(buf, " ");
    while (p && cnt < 16) { parts[cnt++] = p; p = strtok(nullptr, " "); }
    const char* sn = cnt ? parts[rr(cnt)] : "王";
    const char* gn = L.sex ? NAME_F[rr(NAME_F_CNT)] : NAME_M[rr(NAME_M_CNT)];
    snprintf(out, n, "%s%s", sn, gn);
}

static void start_life() {
    memset(&L, 0, sizeof L);
    L.dyn = (uint8_t)rr(D_CNT);
    L.sex = (rr(100) < 52) ? 0 : 1;
    static const int w[8] = {26, 12, 16, 12, 12, 10, 4, 10};
    int tot = 0;
    for (int i = 0; i < 8; i++) tot += w[i];
    int r = rr(tot), acc = 0, oi = 0;
    for (int i = 0; i < 8; i++) { acc += w[i]; if (r < acc) { oi = i; break; } }
    L.origin = (uint8_t)oi;
    pick_name(L.name, sizeof L.name);
    snprintf(L.place, sizeof L.place, "%s", PLACES[rr(PLACE_CNT)]);
    snprintf(L.omen, sizeof L.omen, "%s", OMENS[rr(OMEN_CNT)]);
    for (int i = 0; i < A_CNT; i++) L.st[i] = (int8_t)clamp100(ORIGIN_BASE[oi][i] + rr(9) - 4);
    L.flags = ORIGIN_FLAGS[oi] | (L.sex ? F_FEM : 0);
    L.age = 3;
    L.lifespan = 46 + L.st[A_TI] / 6 + L.st[A_DE] / 8 + rr(14);
    if (L.lifespan < 42) L.lifespan = 42;
    L.nevent = 0;
    L.relic = 0;
    L.title = TITLE_CNT - 1;
}

// 每条事件配的图像题材（0河 1夜 2狗 3书 4病 5战 6酒 7婚 8田 9船 10山 11寺 12市 13丧 14亲 15器）
// 按 EVENTS[] 的顺序一一对应，不再靠关键词猜，避免配错图
static const uint8_t EVENT_ART[] = {
    12, 3, 8, 0, 10, 14, 3, 4, 3, 5, 7, 8, 3, 12, 10, 3,
    3, 3, 7, 13, 4, 12, 3, 12, 12, 4, 11, 9, 3, 5, 12, 12,
    12, 5, 14, 3, 0, 4, 3, 12, 3, 8, 15, 5, 5, 12, 5, 5,
    5, 5, 3, 4, 14, 15, 10, 1, 9, 3, 1, 11, 1, 0, 4, 2,
    14, 3, 12, 3, 6, 12, 3, 12, 7, 3, 4, 10, 3, 4, 5, 6,
    9, 12, 14, 3, 13, 15, 10, 3, 8, 4, 5, 5, 3, 5
};

static const Event FALLBACK = {
    31, 15, 2, 0, 120, 1, 0, 0, {0, 0, 0, 0, 0},
    "日子像水一样漫过去。田里的活、案上的账、门口的人，来而复去，你在其中慢慢老去。",
    {{"就这样过", "一年又一年，你记不清是哪一年开始白的头。", {0, 1, 0, 0, 0}, 5, 0, 0, 0, 0},
     {"想做点什么", "你终究什么也没做，只把这个念头留到了最后。", {0, 0, 0, 2, 0}, 5, 0, 0, 0, 0},
     {"", "", {0, 0, 0, 0, 0}, 0, 0, 0, 0, 0}},
};

static int pick_relic() {
    int best = 0, bs = -9999;
    for (int i = 0; i < RELIC_CNT; i++) {
        int s = __builtin_popcount((unsigned)(RELICS[i].tags & L.flags)) * 5;
        if (RELICS[i].dyn == L.dyn) s += 7;
        s += rr(4);
        if (s > bs) { bs = s; best = i; }
    }
    return best;
}

static void next_event() {
    int total = 0;
    for (int i = 0; i < EVENT_CNT; i++) {
        if (i < 160 && (L.used[i >> 5] & (1u << (i & 31)))) continue;
        if (!eligible(EVENTS[i])) continue;
        total += EVENTS[i].w * ((EVENTS[i].dyn == 15) ? 1 : 3);
    }
    if (total == 0) {
        memset(L.used, 0, sizeof L.used);
        for (int i = 0; i < EVENT_CNT; i++) {
            if (!eligible(EVENTS[i])) continue;
            total += EVENTS[i].w * ((EVENTS[i].dyn == 15) ? 1 : 3);
        }
    }
    if (total <= 0) {
        g_ev = &FALLBACK;
    } else {
        int r = rr(total), acc = 0, pick = -1;
        for (int i = 0; i < EVENT_CNT; i++) {
            if (i < 160 && (L.used[i >> 5] & (1u << (i & 31)))) continue;
            if (!eligible(EVENTS[i])) continue;
            acc += EVENTS[i].w * ((EVENTS[i].dyn == 15) ? 1 : 3);
            if (r < acc) { pick = i; break; }
        }
        if (pick < 0) g_ev = &FALLBACK;
        else {
            g_ev = &EVENTS[pick];
            if (pick < 160) L.used[pick >> 5] |= (1u << (pick & 31));
        }
    }
    g_page = 0;
    g_cur = 0;
    g_state = ST_LIFE;
    if (g_ev == &FALLBACK || g_ev < &data::EVENTS[0] || g_ev >= &data::EVENTS[data::EVENT_CNT])
        g_scene = -1;
    else
        g_scene = EVENT_ART[g_ev - &data::EVENTS[0]];
    cv.setFont(&fonts::efontCN_16);
    layout_text(g_ev->text, SW - 16);
    sfx_page();
}

static void die() {
    L.title = TITLE_CNT - 1;
    for (int i = 0; i < TITLE_CNT; i++) {
        const Title& t = TITLES[i];
        if ((L.flags & t.need) != t.need) continue;
        if (t.ban && (L.flags & t.ban)) continue;
        bool ok = true;
        for (int j = 0; j < A_CNT; j++)
            if (t.req[j] > 0 && L.st[j] < t.req[j]) ok = false;
        if (ok) { L.title = i; break; }
    }
    int sc = L.st[A_XUE] + L.st[A_CAI] / 2 + L.st[A_TI] / 2 + L.st[A_MING] + L.st[A_DE] + L.age;
    if (L.flags & F_JINSHI) sc += 60;
    if (L.flags & F_HIGH) sc += 90;
    if (L.flags & F_LEGEND) sc += 120;
    if (L.flags & F_FAME) sc += 40;
    if (L.flags & F_CRIME) sc -= 30;
    L.score = sc < 0 ? 0 : (sc > 999 ? 999 : sc);
    L.relic = pick_relic();

    Rec r;
    memset(&r, 0, sizeof r);
    r.dyn = L.dyn; r.sex = L.sex; r.origin = L.origin;
    r.relic = (uint8_t)L.relic;
    r.title = (uint8_t)L.title;
    r.age = (uint8_t)(L.age > 120 ? 120 : L.age);
    r.score = (uint16_t)L.score;
    r.flags = L.flags;
    snprintf(r.name, sizeof r.name, "%.15s", L.name);

    int n = S.count;
    if (n > 11) n = 11;
    for (int i = n; i > 0; i--) S.recs[i] = S.recs[i - 1];
    S.recs[0] = r;
    S.count = (uint8_t)(n + 1);
    save_flush();

    g_state = ST_DEATH;
    cv.setFont(&fonts::efontCN_12);
    layout_text(TITLES[L.title].comment, SW - 16);
    sfx_bell();
}

static void after_choice() {
    if (L.age >= L.lifespan || L.nevent >= 15 || (g_pending_death > 0 && rr(100) < g_pending_death)) {
        die();
        return;
    }
    next_event();
}

// ------------------------------------------------------------------ 绘制
static void frame_bg() {
    cv.fillSprite(C_PAPER);
    cv.drawRect(2, 2, SW - 4, SH - 4, C_INK2);
    cv.drawRect(4, 4, SW - 8, SH - 8, C_INK2);
}

// 画面主题：从事件文本里认关键词，让图跟着剧情走
struct ArtKey { const char* kw; int8_t id; };
static const ArtKey ART_KEYS[] = {
    {"婚", 7}, {"嫁", 7}, {"娶", 7}, {"媒人", 7}, {"成亲", 7}, {"庚帖", 7},
    {"丧", 13}, {"棺", 13}, {"坟", 13}, {"白布", 13}, {"送最后", 13},
    {"病", 4}, {"药", 4}, {"疫", 4}, {"热", 4}, {"伤", 4}, {"大夫", 4}, {"郎中", 4},
    {"战", 5}, {"兵", 5}, {"军", 5}, {"寇", 5}, {"征丁", 5}, {"守城", 5},
    {"河", 0}, {"雨", 0}, {"江", 0}, {"水", 0}, {"潮", 0}, {"井", 0},
    {"母亲", 14}, {"娘", 14}, {"祖母", 14}, {"孙子", 14}, {"孩子", 14}, {"襁褓", 14},
    {"榜", 3}, {"书", 3}, {"字", 3}, {"文章", 3}, {"诗", 3}, {"先生", 3}, {"抄", 3},
    {"灯", 1}, {"夜", 1}, {"烛", 1}, {"梦", 1},
    {"酒", 6}, {"宴", 6}, {"喝", 6},
    {"田", 8}, {"耕", 8}, {"米", 8}, {"粮", 8}, {"庄稼", 8}, {"收成", 8}, {"粥", 8},
    {"船", 9}, {"渡", 9},
    {"寺", 11}, {"僧", 11}, {"庙", 11}, {"香", 11},
    {"铺", 12}, {"商", 12}, {"钱", 12}, {"买卖", 12}, {"当铺", 12}, {"掌柜", 12},
    {"狗", 2}, {"追", 2},
    {"刻", 15}, {"器物", 15}, {"绣", 15}, {"手艺", 15},
    {"山", 10}, {"路", 10},
};

static int scene_of(const char* t) {
    if (!t) return -1;
    for (unsigned i = 0; i < sizeof(ART_KEYS) / sizeof(ART_KEYS[0]); i++) {
        if (strstr(t, ART_KEYS[i].kw)) return ART_KEYS[i].id;
    }
    return -1;
}

// 白描小景：改用 135x60 位图（0-15 剧情题材，16-19 朝代）
static void scene(int kind, int y) {
    if (kind < 0 || kind > 3) kind = 0;
    cv.drawBitmap(0, y, ART[16 + kind], ART_W, ART_H, C_INK);
}

static void art_scene(int id, int y) {
    if (id < 0 || id > 15) id = 0;
    cv.drawBitmap(0, y, ART[id], ART_W, ART_H, C_INK);
}

// 24 件文物 → 8 类器型（0鼎 1圆器 2瓶壶 3剑 4钟 5人形 6兽 7卷轴）
static const uint8_t RELIC_ART[24] = {0, 2, 0, 3, 4, 5, 5, 5, 5, 6, 7, 6, 2, 1, 2, 2, 1, 5, 7, 7, 7, 7, 5, 2};

// 文物白描：8 种器型，按 RELIC_ART 映射
static void art_relic(int kind, int cx, int cy, int s) {
    uint16_t c = C_INK2;
    int r = s;
    switch (kind) {
        case 0:   // 鼎：圆腹 + 双耳 + 三足
            cv.drawEllipse(cx, cy, r, r * 3 / 4, c);
            cv.drawLine(cx - r, cy - r / 2, cx - r, cy - r, c);
            cv.drawLine(cx + r, cy - r / 2, cx + r, cy - r, c);
            cv.drawLine(cx - r + 2, cy + r * 3 / 4, cx - r + 4, cy + r * 3 / 4 + 6, c);
            cv.drawLine(cx + r - 2, cy + r * 3 / 4, cx + r - 4, cy + r * 3 / 4 + 6, c);
            cv.drawLine(cx, cy + r * 3 / 4, cx, cy + r * 3 / 4 + 8, c);
            break;
        case 1:   // 圆器：盘 / 囊 / 洗
            cv.drawCircle(cx, cy, r, c);
            cv.drawCircle(cx, cy, r - 4, c);
            cv.drawCircle(cx, cy, r / 3, c);
            cv.drawLine(cx, cy - r, cx, cy - r - 4, c);
            break;
        case 2:   // 瓶 / 壶 / 尊
            cv.drawLine(cx - 4, cy - r, cx + 4, cy - r, c);
            cv.drawLine(cx - 4, cy - r, cx - 4, cy - r + 5, c);
            cv.drawLine(cx + 4, cy - r, cx + 4, cy - r + 5, c);
            cv.drawCircle(cx, cy + 2, r - 3, c);
            cv.drawLine(cx - (r - 3), cy + 4, cx - (r - 3), cy + r, c);
            cv.drawLine(cx + (r - 3), cy + 4, cx + (r - 3), cy + r, c);
            cv.drawLine(cx - (r - 3), cy + r, cx + (r - 3), cy + r, c);
            cv.drawLine(cx - 4, cy - r + 5, cx - (r - 3), cy + 2, c);
            cv.drawLine(cx + 4, cy - r + 5, cx + (r - 3), cy + 2, c);
            break;
        case 3:   // 剑
            cv.drawLine(cx - r, cy - r, cx + r, cy + r, c);
            cv.drawLine(cx - r + 2, cy - r - 2, cx + r + 2, cy + r - 2, c);
            cv.drawLine(cx - r - 3, cy + r + 3, cx + r + 3, cy + r + 3, c);
            cv.drawLine(cx - r - 2, cy + r + 4, cx - r - 8, cy + r + 10, c);
            cv.drawLine(cx + r + 2, cy + r + 4, cx + r + 8, cy + r + 10, c);
            break;
        case 4:   // 钟
            cv.drawLine(cx - r, cy + r, cx - r / 2, cy - r, c);
            cv.drawLine(cx - r / 2, cy - r, cx + r / 2, cy - r, c);
            cv.drawLine(cx + r / 2, cy - r, cx + r, cy + r, c);
            cv.drawLine(cx - r, cy + r, cx + r, cy + r, c);
            cv.drawLine(cx - r / 2, cy - r, cx - r / 2, cy - r - 4, c);
            cv.drawLine(cx + r / 2, cy - r, cx + r / 2, cy - r - 4, c);
            cv.drawLine(cx - r / 2, cy - r - 4, cx + r / 2, cy - r - 4, c);
            break;
        case 5:   // 人形：俑 / 衣 / 冠
            cv.drawCircle(cx, cy - r, r / 3, c);
            cv.drawLine(cx, cy - r + r / 3, cx, cy + r, c);
            cv.drawLine(cx - r / 2, cy - r / 2, cx + r / 2, cy - r / 2, c);
            cv.drawLine(cx - r / 2, cy + r, cx + r / 2, cy + r, c);
            cv.drawLine(cx - r / 2, cy - r / 2, cx - r / 2, cy + r, c);
            cv.drawLine(cx + r / 2, cy - r / 2, cx + r / 2, cy + r, c);
            break;
        case 6:   // 兽：马 / 驼
            cv.drawLine(cx - r, cy, cx + r, cy, c);
            cv.drawLine(cx - r, cy, cx - r, cy + r, c);
            cv.drawLine(cx - r + 4, cy, cx - r + 4, cy + r, c);
            cv.drawLine(cx + r, cy, cx + r, cy + r, c);
            cv.drawLine(cx + r - 4, cy, cx + r - 4, cy + r, c);
            cv.drawLine(cx + r, cy, cx + r + 2, cy - r, c);
            cv.drawLine(cx + r + 2, cy - r, cx + r + 8, cy - r + 2, c);
            cv.drawLine(cx - r, cy, cx - r - 4, cy - r / 2, c);
            break;
        default:  // 卷轴 / 纸本
            cv.drawRect(cx - r, cy - r, r * 2, r * 2, c);
            cv.drawFastHLine(cx - r, cy - r + 4, r * 2, c);
            cv.drawFastHLine(cx - r, cy + r - 4, r * 2, c);
            cv.drawLine(cx - r + 4, cy + 4, cx - r + 10, cy - 4, c);
            cv.drawLine(cx - r + 10, cy - 4, cx - r + 16, cy + 4, c);
            cv.drawLine(cx - 2, cy + 4, cx + 6, cy - 3, c);
            cv.drawLine(cx + 6, cy - 3, cx + 14, cy + 4, c);
            break;
    }
}

// 标题页：远山 + 一轮月
static void scene_title() {
    cv.drawCircle(106, 14, 8, C_WASH);
    cv.drawCircle(106, 14, 7, C_WASH);
    cv.drawLine(6, 34, 28, 18, C_WASH);
    cv.drawLine(28, 18, 44, 31, C_WASH);
    cv.drawLine(44, 31, 68, 12, C_WASH);
    cv.drawLine(68, 12, 92, 30, C_WASH);
    cv.drawLine(92, 30, 112, 21, C_WASH);
    cv.drawLine(112, 21, 130, 30, C_WASH);
    cv.drawLine(6, 34, 130, 34, C_WASH);
}

static void hint(const char* s) {    cv.setFont(&fonts::efontCN_12);
    draw_center(s, SH - 15, C_INK2);
    cv.setFont(&fonts::efontCN_16);}

static void draw_title() {
    frame_bg();
    scene_title();
    cv.setFont(&fonts::efontCN_24);
    draw_center("浮生记", 44, C_INK);
    cv.setFont(&fonts::efontCN_12);
    draw_center("去古代，过一生", 84, C_INK2);
    cv.drawFastHLine(35, 106, 65, C_INK2);

    const char* items[3] = {"转世为人", "我的前世", "设置"};
    cv.setFont(&fonts::efontCN_16);
    for (int i = 0; i < 3; i++) {
        int y = 122 + i * 30;
        if (i == g_menu) {
            cv.fillRect(20, y - 5, 96, 26, C_INK);
            cv.fillTriangle(27, y + 3, 27, y + 14, 34, y + 8, C_PAPER);
            cv.setTextColor(C_PAPER);
        } else {
            cv.setTextColor(C_FAINT);
        }
        cv.drawString(items[i], 42, y);
    }
    // 底部水纹，收住画面
    for (int i = 0; i < 4; i++) {
        cv.drawLine(10 + i * 30, 214, 26 + i * 30, 214, C_WASH);
        cv.drawLine(6 + i * 30, 219, 22 + i * 30, 219, C_WASH);
    }
    hint("上下选 M5确认");
}

static void draw_birth() {
    frame_bg();
    char b[64];
    cv.setFont(&fonts::efontCN_12);
    cv.setTextColor(C_INK2);
    cv.drawString("第一声啼哭", 8, 8);

    cv.setFont(&fonts::efontCN_24);
    draw_center(DYNASTY_NAME[L.dyn], 20, C_INK);

    cv.setFont(&fonts::efontCN_16);
    snprintf(b, sizeof b, "%s·%s", DYNASTY_ERA[L.dyn], L.place);
    draw_center(b, 48, C_INK2);

    int sk = (L.dyn >= 0 && L.dyn <= 3) ? L.dyn : 0;
    scene(sk, 66);

    cv.setFont(&fonts::efontCN_24);
    draw_center(L.name, 128, C_INK);

    cv.setFont(&fonts::efontCN_14);
    snprintf(b, sizeof b, "%s·%s", ORIGIN_NAME[L.origin], L.sex ? "女儿身" : "男儿身");
    draw_center(b, 156, C_INK2);

    cv.setFont(&fonts::efontCN_14);
    layout_text(L.omen, SW - 16);
    draw_lines_h(8, 172, C_INK, 0, 3, 17);
    hint("M5开始 侧键返回");
}

static void draw_life() {
    frame_bg();
    char b[64];
    cv.setFont(&fonts::efontCN_12);
    snprintf(b, sizeof b, "%s · %s", DYNASTY_NAME[L.dyn], DYNASTY_ERA[L.dyn]);
    cv.setTextColor(C_INK2);
    cv.drawString(b, 8, 7);
    snprintf(b, sizeof b, "%s岁", cn_num(L.age));
    draw_right(b, SW - 8, 7, C_INK2);
    cv.drawFastHLine(8, 22, SW - 16, C_INK2);

    cv.setFont(&fonts::efontCN_16);
    draw_lines(8, 28, C_INK, g_page * 4, 4);

    int sk = (L.dyn >= 0 && L.dyn <= 3) ? L.dyn : 0;
    if (g_scene >= 0) art_scene(g_scene, 110);
    else scene(sk, 110);

    // 选项：选中 = 实心墨块 + 反白 + 实心三角，不靠颜色区分（红绿色盲可辨）
    if (g_page >= g_npages - 1 && g_ev) {
        cv.setFont(&fonts::efontCN_14);
        for (int i = 0; i < g_ev->nopt; i++) {
            const Opt& o = g_ev->opt[i];
            if (!o.text || !o.text[0]) continue;
            bool on = (o.need == 0 || (L.flags & o.need) == o.need) && !(o.ban && (L.flags & o.ban));
            int y = 178 + i * 20;
            bool sel = (i == g_cur);
            if (sel && on) {
                cv.fillRect(6, y - 3, SW - 12, 19, C_INK);
                cv.fillTriangle(11, y + 2, 11, y + 10, 17, y + 6, C_PAPER);
                cv.setTextColor(C_PAPER);
            } else if (sel) {
                cv.drawRect(6, y - 3, SW - 12, 19, C_INK);
                cv.fillTriangle(11, y + 2, 11, y + 10, 17, y + 6, C_INK);
                cv.setTextColor(C_INK);
            } else {
                cv.drawRect(11, y + 3, 6, 6, on ? C_INK2 : C_FAINT);
                cv.setTextColor(on ? C_INK2 : C_FAINT);
            }
            cv.drawString(o.text, 21, y);
            if (!on) cv.drawLine(21, y + 9, 21 + cv.textWidth(o.text) - 2, y + 9, C_FAINT);
        }
        cv.setFont(&fonts::efontCN_12);
        if (g_confirm == 2) draw_center("再按侧键 弃此世", SH - 15, C_INK);
        return;
    }
    cv.setFont(&fonts::efontCN_12);
    if (g_confirm == 2) {
        draw_center("再按侧键 弃此世", SH - 15, C_INK);
        return;
    }
    snprintf(b, sizeof b, "%d/%d 上下翻 M5确认", g_page + 1, g_npages);
    draw_center(b, SH - 15, C_INK2);
}

static void draw_result() {
    frame_bg();
    char b[48];
    cv.setFont(&fonts::efontCN_12);
    snprintf(b, sizeof b, "%s · %s岁", DYNASTY_NAME[L.dyn], cn_num(L.age));
    cv.setTextColor(C_INK2);
    cv.drawString(b, 8, 7);
    cv.drawFastHLine(8, 22, SW - 16, C_INK2);

    cv.fillRect(6, 30, SW - 12, 152, C_PAPER);
    cv.drawRect(6, 30, SW - 12, 152, C_INK2);
    cv.drawRect(9, 33, SW - 18, 146, C_WASH);
    // 四角回纹，木框感
    cv.drawFastHLine(6, 30, 9, C_INK);   cv.drawFastVLine(6, 30, 9, C_INK);
    cv.drawFastHLine(SW - 15, 30, 9, C_INK); cv.drawFastVLine(SW - 7, 30, 9, C_INK);
    cv.drawFastHLine(6, 181, 9, C_INK);  cv.drawFastVLine(6, 173, 9, C_INK);
    cv.drawFastHLine(SW - 15, 181, 9, C_INK); cv.drawFastVLine(SW - 7, 173, 9, C_INK);

    cv.setFont(&fonts::efontCN_12);
    layout_text(g_res, SW - 28);
    draw_lines_h(15, 40, C_INK, 0, 5, 20);

    // 属性变化：黑底白字条，比任何颜色都清楚
    cv.setFont(&fonts::efontCN_12);
    if (g_deltas[0]) {
        cv.fillRect(14, 142, SW - 28, 16, C_INK);
        draw_center(g_deltas, 144, C_PAPER);
    }
    if (g_deltas2[0]) {
        cv.fillRect(14, 159, SW - 28, 16, C_INK);
        draw_center(g_deltas2, 161, C_PAPER);
    }
    if (g_confirm == 2) {
        cv.setFont(&fonts::efontCN_12);
        draw_center("再按侧键 弃此世", SH - 15, C_INK);
    } else {
        hint("M5键 继续");
    }
}

static void draw_death() {
    frame_bg();
    char b[64];
    cv.setFont(&fonts::efontCN_12);
    cv.setTextColor(C_FAINT);
    cv.drawString("浮生一梦", 8, 8);
    snprintf(b, sizeof b, "%s · 寿%s", L.name, cn_num(L.age));
    draw_center(b, 24, C_INK2);

    // 头衔做成一块黑底白字的匾，最醒目，也不依赖颜色
    cv.fillRect(12, 42, SW - 24, 28, C_INK);
    cv.setFont(&fonts::efontCN_24);
    draw_center(TITLES[L.title].name, 45, C_PAPER);
    cv.drawFastHLine(24, 78, 87, C_INK2);

    cv.setFont(&fonts::efontCN_12);
    layout_text(TITLES[L.title].comment, SW - 16);
    draw_lines_h(8, 86, C_INK2, 0, 4, 18);

    cv.setFont(&fonts::efontCN_12);
    snprintf(b, sizeof b, "一生%s事", cn_num(L.nevent));
    draw_center(b, 158, C_FAINT);

    // 牌位 + 一炷香
    cv.drawRect(52, 172, 30, 30, C_INK2);
    cv.drawLine(56, 184, 78, 184, C_WASH);
    cv.drawLine(56, 190, 78, 190, C_WASH);
    cv.drawLine(96, 198, 96, 178, C_INK2);
    cv.drawLine(90, 198, 102, 198, C_INK2);
    cv.drawCircle(96, 174, 2, C_INK2);
    cv.drawLine(96, 169, 99, 165, C_WASH);
    cv.drawLine(99, 165, 96, 161, C_WASH);
    hint("M5键 看那件东西");
}

static void draw_relic() {
    frame_bg();
    const Relic& r = RELICS[L.relic % RELIC_CNT];
    char b[64];
    if (g_relic_page == 0) {
        cv.setFont(&fonts::efontCN_12);
        cv.setTextColor(C_FAINT);
        cv.drawString("与你相认", 8, 8);
        cv.setFont(&fonts::efontCN_16);
        layout_text(r.name, SW - 16);
        draw_lines(8, 24, C_INK, 0, g_nlines > 2 ? 2 : g_nlines);
        int y = 24 + (g_nlines > 2 ? 2 : g_nlines) * 21 + 4;
        cv.setFont(&fonts::efontCN_12);
        snprintf(b, sizeof b, "%s · %s", r.era, r.museum);
        layout_text(b, SW - 16);
        draw_lines(8, y, C_INK2, 0, g_nlines > 2 ? 2 : g_nlines);
        y += (g_nlines > 2 ? 2 : g_nlines) * 15 + 6;
        cv.drawFastHLine(8, y, SW - 16, C_INK2);
        y += 6;
        cv.setFont(&fonts::efontCN_12);
        layout_text(r.spec, SW - 16);
        draw_lines(8, y, C_INK2, 0, 4);
        // 器物白描：让它在纸上有个样子
        art_relic(RELIC_ART[L.relic % RELIC_CNT], 67, 186, 26);
        hint("M5键 听它说话");
    } else {
        cv.setFont(&fonts::efontCN_12);
        cv.setTextColor(C_INK2);
        cv.drawString(r.name, 8, 8);
        cv.setFont(&fonts::efontCN_16);
        layout_text(r.note, SW - 16);
        draw_lines(8, 26, C_INK, 0, 5);
        cv.setFont(&fonts::efontCN_12);
        const char* bond = (r.dyn == L.dyn) ? "你与它，生在同一个朝代。" : "它比你早生了很久。";
        draw_center(bond, 166, C_INK2);
        cv.setFont(&fonts::efontCN_16);
        cv.fillRect(28, 188, SW - 56, 28, C_INK);
        draw_center("收进前世", 193, C_PAPER);
        hint("M5键 收下");
    }
}

static void draw_past() {
    frame_bg();
    char b[64];
    cv.setFont(&fonts::efontCN_16);
    cv.setTextColor(C_INK);
    cv.drawString("我的前世", 8, 8);
    cv.setFont(&fonts::efontCN_12);
    snprintf(b, sizeof b, "共%s世", cn_num(S.count));
    draw_right(b, SW - 8, 12, C_FAINT);
    cv.drawFastHLine(8, 30, SW - 16, C_INK2);

    if (S.count == 0) {
        cv.setFont(&fonts::efontCN_12);
        cv.setTextColor(C_INK2);
        cv.drawString("还没有前世，", 8, 60);
        cv.drawString("去活一次吧。", 8, 80);
    } else {
        int per = 4;
        for (int i = 0; i < per; i++) {
            int idx = g_past_page * per + i;
            if (idx >= S.count) break;
            const Rec* r = &S.recs[idx];
            int y = 38 + i * 44;
            bool sel = (idx == g_past_sel);
            if (sel) cv.fillRect(5, y - 2, 4, 38, C_INK);
            cv.setFont(&fonts::efontCN_12);
            snprintf(b, sizeof b, "%s · %s", DYNASTY_NAME[r->dyn], r->name);
            cv.setTextColor(C_INK);
            cv.drawString(b, 14, y);
            snprintf(b, sizeof b, "寿%s", cn_num(r->age));
            draw_right(b, SW - 8, y, C_FAINT);
            cv.setFont(&fonts::efontCN_12);
            cv.setTextColor(C_FAINT);
            cv.drawString(RELICS[r->relic % RELIC_CNT].name, 14, y + 16);
            cv.drawFastHLine(14, y + 34, SW - 22, C_INK2);
        }
    }
    hint("上下选 M5确认");
}

static void draw_pastdet() {
    if (g_past_sel < 0 || g_past_sel >= S.count) { g_state = ST_PAST; return; }
    frame_bg();
    const Rec* r = &S.recs[g_past_sel];
    char b[64];
    cv.setFont(&fonts::efontCN_12);
    cv.setTextColor(C_INK2);
    snprintf(b, sizeof b, "%s · %s", DYNASTY_NAME[r->dyn], r->name);
    cv.drawString(b, 8, 8);
    cv.setFont(&fonts::efontCN_16);
    cv.fillRect(10, 24, SW - 20, 26, C_INK);
    draw_center(TITLES[r->title % TITLE_CNT].name, 27, C_PAPER);
    cv.setFont(&fonts::efontCN_12);
    snprintf(b, sizeof b, "寿%s · %d 分", cn_num(r->age), (int)r->score);
    draw_center(b, 54, C_INK2);
    cv.drawFastHLine(8, 68, SW - 16, C_INK2);

    const Relic& rl = RELICS[r->relic % RELIC_CNT];
    cv.setFont(&fonts::efontCN_12);
    layout_text(rl.name, SW - 16);
    draw_lines(8, 72, C_INK, 0, 2);
    cv.setFont(&fonts::efontCN_12);
    snprintf(b, sizeof b, "%s · %s", rl.era, rl.museum);
    layout_text(b, SW - 16);
    draw_lines(8, 108, C_FAINT, 0, 2);
    cv.setFont(&fonts::efontCN_12);
    layout_text(TITLES[r->title % TITLE_CNT].comment, SW - 16);
    draw_lines(8, 140, C_INK2, 0, 4);
    hint("M5确认 侧键返回");
}

static void draw_set() {
    frame_bg();
    char b[64];
    cv.setFont(&fonts::efontCN_16);
    cv.setTextColor(C_INK);
    cv.drawString("设置", 8, 8);
    cv.drawFastHLine(8, 32, SW - 16, C_INK2);

    // 四项菜单：选中 = 整行黑底白字，不靠颜色
    const char* nm[4] = {"音量", "音乐", "清空前世", "返回"};
    for (int i = 0; i < 4; i++) {
        int y = 46 + i * 29;
        bool sel = (g_menu == i);
        if (sel) cv.fillRect(4, y - 5, SW - 8, 25, C_INK);
        cv.setFont(&fonts::efontCN_14);
        cv.setTextColor(sel ? C_PAPER : C_INK);
        cv.drawString(nm[i], 14, y);
        if (sel) cv.fillTriangle(6, y + 1, 6, y + 11, 12, y + 6, C_PAPER);
    }

    // 音量：五格，实心=已有，空心=没有
    for (int i = 0; i < 5; i++) {
        int x = 52 + i * 15;
        if (i < S.vol) {
            cv.fillRect(x, 49, 12, 12, (g_menu == 0) ? C_PAPER : C_INK);
        } else {
            cv.drawRect(x, 49, 12, 12, (g_menu == 0) ? C_PAPER : C_FAINT);
        }
    }

    // 音乐：实心块 = 开，空心 = 关
    bool moff = (S.pad[0] == 2);
    uint16_t mfg = (g_menu == 1) ? C_PAPER : C_INK2;
    if (!moff) cv.fillRect(96, 78, 20, 13, mfg);
    else cv.drawRect(96, 78, 20, 13, mfg);
    cv.setFont(&fonts::efontCN_12);
    draw_right(moff ? "关" : "开", 124, 79, mfg);

    snprintf(b, sizeof b, "现存%d世", S.count);
    draw_right(b, SW - 10, 112, (g_menu == 2) ? C_PAPER : C_FAINT);

    cv.drawFastHLine(8, 164, SW - 16, C_INK2);

    cv.setFont(&fonts::efontCN_12);
    if (g_confirm) {
        draw_center("再按一次 清空", 174, C_INK);
        draw_center("上下拨 取消", 192, C_INK2);
    } else {
        draw_center("M5键 切换或执行", 174, C_INK2);
        draw_center("侧键 返回", 192, C_INK2);
    }
}

// ------------------------------------------------------------------ 切页
static void show(int st) {
    g_state = st;
    g_page = 0;
    g_cur = 0;
    if (st == ST_DEATH) { cv.setFont(&fonts::efontCN_12); layout_text(TITLES[L.title].comment, SW - 16); }
    if (st == ST_BIRTH) { cv.setFont(&fonts::efontCN_14); layout_text(L.omen, SW - 16); }
}

static void choose(int oi) {
    if (!g_ev || oi < 0 || oi >= g_ev->nopt) return;
    const Opt& o = g_ev->opt[oi];
    if (!o.text || !o.text[0]) return;
    if (o.need && (L.flags & o.need) != o.need) return;
    if (o.ban && (L.flags & o.ban)) return;
    for (int i = 0; i < A_CNT; i++) L.st[i] = (int8_t)clamp100(L.st[i] + o.d[i]);
    L.flags |= o.set;
    L.nevent++;
    L.age += o.adv;

    char d[64], d2[64];
    d[0] = 0;
    d2[0] = 0;
    const char* nm[A_CNT] = {"才", "财", "体", "名", "德"};
    int cnt = 0;
    for (int i = 0; i < A_CNT; i++) {
        if (o.d[i] == 0) continue;
        char t[20];
        snprintf(t, sizeof t, "%s%s%d ", nm[i], o.d[i] > 0 ? "+" : "-", o.d[i] > 0 ? o.d[i] : -o.d[i]);
        if (cnt < 3) strncat(d, t, sizeof d - strlen(d) - 1);
        else strncat(d2, t, sizeof d2 - strlen(d2) - 1);
        cnt++;
    }
    snprintf(g_deltas, sizeof g_deltas, "%s", d);
    snprintf(g_deltas2, sizeof g_deltas2, "%s", d2);
    snprintf(g_res, sizeof g_res, "%s", o.res);
    g_pending_death = o.death;
    g_state = ST_RESULT;
    sfx_pick();
}

// ------------------------------------------------------------------ 摇杆语义
// d = -1 上拨，+1 下拨
static void on_dir(int d) {
    if (g_confirm == 2) g_confirm = 0;
    switch (g_state) {
        case ST_TITLE:
            if (d < 0 && g_menu > 0) g_menu--;
            else if (d > 0 && g_menu < 2) g_menu++;
            else break;
            sfx_page();
            break;
        case ST_LIFE:
            if (g_page < g_npages - 1) {
                if (d > 0 && g_page < g_npages - 1) g_page++;
                else if (d < 0 && g_page > 0) g_page--;
                sfx_page();
            } else if (g_ev && g_ev->nopt > 0) {
                g_cur = (g_cur + g_ev->nopt + d) % g_ev->nopt;
                sfx_page();
            }
            break;
        case ST_SET:
            if (g_confirm) { g_confirm = 0; sfx_page(); break; }
            if (d < 0 && g_menu > 0) g_menu--;
            else if (d > 0 && g_menu < 3) g_menu++;
            else break;
            sfx_page();
            break;
        case ST_PAST:
            if (S.count > 0) {
                int n = (int)S.count;
                g_past_sel = (g_past_sel + n + d) % n;
                g_past_page = g_past_sel / 4;
                sfx_page();
            }
            break;
        default:
            break;
    }
}

// d = -1 左拨，+1 右拨
static void on_page(int d) {
    if (g_confirm == 2) g_confirm = 0;
    if (g_state == ST_LIFE) {
        int np = g_page + d;
        if (np >= 0 && np < g_npages) {
            g_page = np;
            sfx_page();
        }
    } else if (g_state == ST_PAST && S.count > 4) {
        g_past_page = (d > 0) ? 1 : 0;
        sfx_page();
    } else if (g_state == ST_RELIC) {
        if (d > 0 && g_relic_page == 0) {
            g_relic_page = 1;
            sfx_page();
        } else if (d < 0 && g_relic_page == 1) {
            g_relic_page = 0;
            sfx_page();
        }
    }
}

// 右侧按键 = 返回（每个页面都有出口；弃掉在世的一世需按两次）
static bool on_back() {
    switch (g_state) {
        case ST_TITLE:
            return false;
        case ST_BIRTH:
            g_menu = 0;
            g_state = ST_TITLE;
            sfx_page();
            return true;
        case ST_LIFE:
        case ST_RESULT:
            if (g_confirm == 2) {
                g_confirm = 0;
                g_menu = 0;
                g_state = ST_TITLE;
                sfx_bell();
            } else {
                g_confirm = 2;
                sfx(300, 90, 0.3f);
            }
            return true;
        case ST_DEATH:
            g_menu = 0;
            g_state = ST_TITLE;
            sfx_page();
            return true;
        case ST_RELIC:
            if (g_relic_page > 0) {
                g_relic_page = 0;
            } else {
                g_menu = 0;
                g_state = ST_TITLE;
            }
            sfx_page();
            return true;
        case ST_PAST:
            g_menu = 0;
            g_state = ST_TITLE;
            sfx_page();
            return true;
        case ST_PASTDET:
            g_state = ST_PAST;
            sfx_page();
            return true;
        case ST_SET:
            if (g_confirm == 1) {
                g_confirm = 0;
                sfx_page();
                return true;
            }
            g_confirm = 0;
            g_menu = 0;
            g_state = ST_TITLE;
            sfx_page();
            return true;
        default:
            return false;
    }
}

// ------------------------------------------------------------------ 交互
static void on_b() {
    if (g_confirm == 2) g_confirm = 0;
    switch (g_state) {
        case ST_TITLE:
            sfx_page();
            if (g_menu == 0) {
                start_life();
                show(ST_BIRTH);
            } else if (g_menu == 1) {
                g_past_page = 0;
                g_past_sel = 0;
                g_state = ST_PAST;
            } else {
                g_menu = 0;
                g_confirm = 0;
                g_state = ST_SET;
            }
            break;
        case ST_BIRTH:
            L.nevent = 0;
            memset(L.used, 0, sizeof L.used);
            next_event();
            break;
        case ST_LIFE:
            if (g_page < g_npages - 1) { g_page++; sfx_page(); }
            else choose(g_cur);
            break;
        case ST_RESULT:
            after_choice();
            break;
        case ST_DEATH:
            g_relic_page = 0;
            g_state = ST_RELIC;
            sfx(660, 120, 0.3f);
            break;
        case ST_RELIC:
            if (g_relic_page == 0) {
                g_relic_page = 1;
                layout_text(RELICS[L.relic % RELIC_CNT].note, SW - 16);
                sfx_page();
            } else {
                g_menu = 0;
                g_state = ST_TITLE;
            }
            break;
        case ST_PAST:
            if (S.count > 0) { g_state = ST_PASTDET; sfx_page(); }
            break;
        case ST_PASTDET:
            g_state = ST_PAST;
            break;
        case ST_SET: {
            if (g_confirm) {
                if (g_menu == 2) {
                    S.count = 0;
                    save_flush();
                    sfx_bell();
                }
                g_confirm = 0;
                break;
            }
            if (g_menu == 0) {
                S.vol = (uint8_t)((S.vol + 1) % 5);
                save_flush();
                sfx(520, 50, 0.3f);
            } else if (g_menu == 1) {
                S.pad[0] = (S.pad[0] == 2) ? 1 : 2;
                save_flush();
                if (S.pad[0] != 2) music_restart();
                sfx(660, 60, 0.3f);
            } else if (g_menu == 2) {
                g_confirm = 1;
                sfx(300, 90, 0.3f);
            } else {
                g_menu = 0;
                g_state = ST_TITLE;
            }
            break;
        }
        default:
            break;
    }
}

// ------------------------------------------------------------------ 主循环
static void render() {
    switch (g_state) {
        case ST_TITLE: draw_title(); break;
        case ST_BIRTH: draw_birth(); break;
        case ST_LIFE: draw_life(); break;
        case ST_RESULT: draw_result(); break;
        case ST_DEATH: draw_death(); break;
        case ST_RELIC: draw_relic(); break;
        case ST_PAST: draw_past(); break;
        case ST_PASTDET: draw_pastdet(); break;
        case ST_SET: draw_set(); break;
        default: draw_title(); break;
    }
    cv.pushSprite(0, 0);
}

// 轮询摇杆：只做方向，55ms 一次边沿触发。摇杆按下（中键）不承担任何功能
static bool joy_poll() {
    if (!s_joy) return false;
    uint32_t now = millis();
    if (now < s_joy_ready) return false;     // 上电静默期

    bool changed = false;

    // ---- 方向：每 55ms 采一次
    if (now - s_joy_t >= 55) {
        s_joy_t = now;
        uint8_t b[2];
        if (joy_read(0x00, b, 2) < 0) { s_joy = false; return changed; }
        int ax = b[0] | (b[1] << 8);
        if (joy_read(0x02, b, 2) < 0) { s_joy = false; return changed; }
        int ay = b[0] | (b[1] << 8);

        const int DZ = 550;
        uint8_t dir = 0;
        if (ay > 2048 + DZ) dir = 1;        // 上
        else if (ay < 2048 - DZ) dir = 2;   // 下
        else if (ax > 2048 + DZ) dir = 4;   // 右
        else if (ax < 2048 - DZ) dir = 3;   // 左

        if (dir != s_joy_dir) {
            if (dir != 0) {
                if (dir == 1) on_dir(-1);
                else if (dir == 2) on_dir(+1);
                else if (dir == 3) on_page(-1);
                else on_page(+1);
                changed = true;
            }
            s_joy_dir = dir;
        }
    }
    return changed;
}

void game_begin() {
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Display.setRotation(0);
    M5.Display.setBrightness(200);
    cv.setColorDepth(16);
    cv.createSprite(SW, SH);
    cv.setFont(&fonts::efontCN_16);
    mk_colors();
    s_rng = (uint32_t)esp_random();
    save_begin();
    apply_vol();
    music_restart();
    g_state = ST_TITLE;
    g_menu = 0;
    joy_begin();
    render();
}

void game_tick() {
    M5.update();
    music_tick();
    bool rd = false;
    if (M5.BtnA.wasClicked()) { on_b(); rd = true; }   // M5 正面大键 = 确认
    if (M5.BtnB.wasClicked()) { on_back(); rd = true; } // 右侧按键 = 返回
    if (joy_poll()) rd = true;
    if (rd) render();
    delay(10);
}
