#pragma once
#include <stdint.h>

namespace data {

enum { D_HAN = 0, D_TANG, D_SONG, D_MING, D_CNT };
enum { A_XUE = 0, A_CAI, A_TI, A_MING, A_DE, A_CNT };

// 一生中会留下的印记
enum : uint32_t {
    F_READ     = 1u << 0,
    F_SCHOLAR  = 1u << 1,
    F_JU       = 1u << 2,
    F_JINSHI   = 1u << 3,
    F_OFFICE   = 1u << 4,
    F_HIGH     = 1u << 5,
    F_WAR      = 1u << 6,
    F_MERCHANT = 1u << 7,
    F_RICH     = 1u << 8,
    F_CRAFT    = 1u << 9,
    F_DOCTOR   = 1u << 10,
    F_MONK     = 1u << 11,
    F_MARRY    = 1u << 12,
    F_CHILD    = 1u << 13,
    F_LOVE     = 1u << 14,
    F_WIDOW    = 1u << 15,
    F_EXILE    = 1u << 16,
    F_FAME     = 1u << 17,
    F_POEM     = 1u << 18,
    F_ART      = 1u << 19,
    F_TEACH    = 1u << 20,
    F_BANDIT   = 1u << 21,
    F_TRAVEL   = 1u << 22,
    F_LOSS     = 1u << 23,
    F_COURT    = 1u << 24,
    F_FARM     = 1u << 25,
    F_DEBT     = 1u << 26,
    F_FILIAL   = 1u << 27,
    F_CRIME    = 1u << 28,
    F_IMMORTAL = 1u << 29,
    F_LEGEND   = 1u << 30,
    F_FEM      = 1u << 31,   // 女儿身
};

struct Opt {
    const char* text;
    const char* res;
    int8_t d[A_CNT];   // 才 财 体 名 德
    uint8_t adv;       // 推进年数
    uint32_t set;      // 置位
    uint32_t need;
    uint32_t ban;
    int8_t death;      // 死亡概率（百分比）
};

struct Event {
    uint8_t phase;     // bit0 幼 bit1 少 bit2 青 bit3 壮 bit4 晚
    uint8_t dyn;       // bit per dynasty，0x0F 通用
    uint8_t nopt;
    uint8_t minAge, maxAge;
    uint16_t w;
    uint32_t need, ban;
    int8_t req[A_CNT];
    const char* text;
    Opt opt[3];
};

struct Relic {
    const char* name;
    const char* era;
    const char* museum;
    const char* spec;
    const char* note;
    uint8_t dyn;
    uint32_t tags;
};

struct Title {
    uint32_t need, ban;
    int8_t req[A_CNT];
    const char* name;
    const char* comment;
};

extern const char* const DYNASTY_NAME[D_CNT];
extern const char* const DYNASTY_ERA[D_CNT];
extern const char* const DYNASTY_SEAL[D_CNT];
extern const char* const DYNASTY_FLAVOR[D_CNT];

extern const char* const ORIGIN_NAME[];
extern const char* const ORIGIN_DESC[];
extern const int8_t ORIGIN_BASE[][A_CNT];
extern const uint32_t ORIGIN_FLAGS[];
extern const int ORIGIN_CNT;

extern const char* const SURNAMES[D_CNT];
extern const char* const NAME_M[];
extern const char* const NAME_F[];
extern const int NAME_M_CNT;
extern const int NAME_F_CNT;
extern const char* const PLACES[];
extern const int PLACE_CNT;
extern const char* const OMENS[];      // 出生时的一句谶语
extern const int OMEN_CNT;

extern const Event EVENTS[];
extern const int EVENT_CNT;

extern const Relic RELICS[];
extern const int RELIC_CNT;

extern const Title TITLES[];
extern const int TITLE_CNT;

}  // namespace data
