#ifndef _PET_ART_H_
#define _PET_ART_H_

// Pixel-art sprites for the riding pet (Digimon-style growth stages).
// 12x12 maps, rendered at 4x scale onto a 48x48 canvas.
// Legend:  '.' transparent   'd' outline   'b' body   'w' eye white
//          'p' pupil         'a' cheek     'y' crown/star   'g' wing

namespace petart {

constexpr int kW = 12;
constexpr int kH = 12;

// Stage 1 - baby slime 「苗苗」
constexpr const char* kStage1[kH] = {
    "............",
    "....dddd....",
    "...dbbbbd...",
    "..dbbbbbbd..",
    ".dbbbbbbbbd.",
    ".dbwbbbbwbd.",
    ".dbpbbbbpbd.",
    "dbbaabbaabbd",
    "dbbbbbbbbbbd",
    "dbbbbbbbbbbd",
    ".dbbbbbbbbd.",
    "..dddddddd..",
};

// Stage 2 - teen with horn and tail 「风仔」
constexpr const char* kStage2[kH] = {
    ".....yy.....",
    "....yd.d....",
    "....dd......",
    "...dbbbbd...",
    "..dbbbbbbd..",
    ".dbwbbbbwbd.",
    ".dbpbbbbpbd.",
    "dbbaabbaabbd",
    "dbbbbbbbbbbd",
    "dbbbbbbbbdd.",
    ".dbbbbbbbd..",
    "..dddddddd..",
};

// Stage 3 - ultimate with wings and crown 「风仔·完全体」
constexpr const char* kStage3[kH] = {
    "g..yyyyyy..g",
    "gg.dddddd.gg",
    "ggdbbbbbbdgg",
    "ggdbbbbbbdgg",
    ".dbwbbbbwbd.",
    ".dbpbbbbpbd.",
    "dbbaabbaabbd",
    "dbbbbbbbbbbd",
    "dbbbbbbbbbbd",
    ".dbbbbbbbbd.",
    "..dbbbbbbd..",
    "...dddddd...",
};

struct StageStyle {
    uint32_t body;
    uint32_t dark;
    const char* name;  // stage subtitle shown on the pet page
};

// Per-stage palette (body/outline evolve with the pet).
constexpr StageStyle kStages[3] = {
    {0x58C27D, 0x2F7A4F, "幼年期 · 苗苗"},
    {0x5B9CFF, 0x2C5AA0, "成长期 · 风仔"},
    {0xF2F5FA, 0x8A94A6, "完全体 · 风仔"},
};

// Fixed colors for any glyph.
constexpr uint32_t kEyeWhite = 0xFFFFFF;
constexpr uint32_t kPupil = 0x1A2430;
constexpr uint32_t kCheek = 0xF7A8B8;
constexpr uint32_t kGold = 0xF5B94A;
constexpr uint32_t kWing = 0xBFD4FF;

constexpr const char* const* kMaps[3] = {kStage1, kStage2, kStage3};

}  // namespace petart

#endif  // _PET_ART_H_
