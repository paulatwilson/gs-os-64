/* Rex Rocket's pictures: our own pixel art. Each sprite is rows of
 * letters, one letter a dot, '.' see-through; `palette` says what colour
 * each letter is. Rex faces right; the game mirrors him for left. */

struct sprite {
    int w, h;
    const char *const *rows;
};
#define SPRITE(name, w, h) static const struct sprite name = {w, h, name##_rows}

/* The colours, by letter. 0 means see-through. */
static u32 palette[128];
static void palette_init(void)
{
    static const struct { char c; u32 rgb; } p[] = {
        {'k', 0x16121c}, {'h', 0xffd447}, {'H', 0xd19a1f}, {'s', 0xf3b27f}, {'S', 0xc9794f},
        {'g', 0x23233a}, {'w', 0xffffff}, {'t', 0xeeeef4}, {'v', 0xe0303a}, {'V', 0x9a1c2a},
        {'j', 0x3d6fd0}, {'J', 0x284a94}, {'b', 0x6b4322}, {'m', 0xa9b4c8}, {'M', 0x56607a},
        {'o', 0xffa62b}, {'O', 0xffe08a}, {'a', 0xb8c2d0}, {'A', 0x6c7686}, {'l', 0x474e5e},
        {'e', 0xff2f45}, {'E', 0xffb4bc}, {'y', 0xffcc33}, {'c', 0xffffff}, {'C', 0xc8c8d0},
        {'z', 0xffd860}, {'Z', 0xd9a04a}, {'u', 0x2f6fd6}, {'U', 0x1d4796}, {'q', 0x50e0ff},
        {'r', 0x39c46a}, {'n', 0x8a5cf0},
    };
    for (unsigned i = 0; i < sizeof p / sizeof p[0]; i++)
        palette[(int)p[i].c] = 0xff000000u | p[i].rgb;
}

/* ---- Rex, 16 by 24 ---- */

#define REX_TOP \
    "....kkkkkkk.....", \
    "...khhhhhhhk....", \
    "...khhhhhhhhk...", \
    "...kHHHHHHHHk...", \
    "...kssskggggk...", \
    "...ksssgwgggk...", \
    "...ksssssssSk...", \
    "....kssSSSsk....", \
    ".....kssssk.....", \
    "....kvvtttvk....", \
    "...kvvvtttvvk...", \
    "...kvvvtttvvk...", \
    "...kVvvtttskmmmk", \
    "...kVvvtttsMMMok", \
    "...kskvvvvVkkkk.", \
    "....kVVVVVVk...."

static const char *const rex_stand_rows[] = {
    REX_TOP,
    "....kjjjjjjk....",
    "....kjjJjjjk....",
    "....kjjkJjjk....",
    "....kjjkkjjk....",
    "....kjjk.kjjk...",
    "....kJJk.kJJk...",
    "...kbbbk.kbbbk..",
    "...kkkkk.kkkkk..",
};
SPRITE(rex_stand, 16, 24);

static const char *const rex_run1_rows[] = {
    REX_TOP,
    "....kjjjjjjk....",
    "...kjjjJjjjk....",
    "..kjjjk.kjjjk...",
    ".kjjjk...kjjk...",
    ".kJJk.....kjjk..",
    "kbbbk.....kJJk..",
    "kkkk.....kbbbk..",
    "..........kkkk..",
};
SPRITE(rex_run1, 16, 24);

static const char *const rex_run2_rows[] = {
    REX_TOP,
    "....kjjjjjjk....",
    "....kjjJjjjk....",
    "....kjjkjjk.....",
    ".....kjjjjk.....",
    ".....kjJJk......",
    ".....kJJJk......",
    "....kbbbbk......",
    "....kkkkkk......",
};
SPRITE(rex_run2, 16, 24);

static const char *const rex_run3_rows[] = {
    REX_TOP,
    "....kjjjjjjk....",
    "....kjjjJjjjk...",
    "...kjjjk.kjjjk..",
    "..kjjk....kjjjk.",
    ".kjjk......kJJk.",
    ".kJJk......kbbbk",
    "kbbbk.......kkkk",
    "kkkk............",
};
SPRITE(rex_run3, 16, 24);

static const char *const rex_jump_rows[] = {
    REX_TOP,
    "....kjjjjjjk....",
    "...kjjjjjjjjk...",
    "..kjjJk.kjjjjk..",
    "..kjJk...kJJjk..",
    "..kbbk....kbbbk.",
    "..kkkk....kkkkk.",
    "................",
    "................",
};
SPRITE(rex_jump, 16, 24);

static const char *const rex_duck_rows[] = {
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "....kkkkkkk.....",
    "...khhhhhhhk....",
    "...khhhhhhhhk...",
    "...kHHHHHHHHk...",
    "...kssskggggk...",
    "...ksssgwgggk...",
    "...ksssssssSk...",
    "....kssSSSsk....",
    "....kvvtttvk....",
    "...kvvvtttvvk...",
    "...kVvvtttskmmmk",
    "...kVvvtttsMMMok",
    "...kskvvvvVkkkk.",
    "...kjjjjjjjjjk..",
    "..kjjjJjjjjJjjk.",
    "..kbbbbkkkbbbbk.",
    "..kkkkk...kkkkk.",
};
SPRITE(rex_duck, 16, 24);

/* ---- Robots, 16 by 16 ---- */

#define WALKER_TOP \
    "....kkkkkkk.....", \
    "...kaaaaaaak....", \
    "..kaaaaaaaaak...", \
    "..kaAkkkkkAak...", \
    "..kaAkeeEkAak...", \
    "..kaAkkkkkAak...", \
    "..kaaaaaaaaak...", \
    ".kyykaaaaakyyk..", \
    ".kAAkaAAAakAAk..", \
    "..kkkaaaaakkk...", \
    "...kAAAAAAAk....", \
    "....kkkkkkk....."

static const char *const walker1_rows[] = {
    WALKER_TOP,
    "....klk.klk.....",
    "...kllk.kllk....",
    "..kAAAk.kAAAk...",
    "..kkkkk.kkkkk...",
};
SPRITE(walker1, 16, 16);
static const char *const walker2_rows[] = {
    WALKER_TOP,
    ".....klkklk.....",
    "....kllkllk.....",
    "...kAAAkAAAk....",
    "...kkkkkkkkk....",
};
SPRITE(walker2, 16, 16);

#define DRONE_BODY \
    "..kkkkkkkkkkk...", \
    ".kaaaaaaaaaaak..", \
    "kaaAkkkkkkkAaak.", \
    "kaAkeeeEeeekAak.", \
    "kaaAkkkkkkkAaak.", \
    ".kaaaaaaaaaaak..", \
    "..kAAAAAAAAAk...", \
    "...kkkMMMkkk....", \
    ".....kMMMk......"

static const char *const drone1_rows[] = {
    "kkkkkk...kkkkkk.",
    "....k.....k.....",
    "....k.....k.....",
    DRONE_BODY,
    "......kok.......",
    ".......o........",
    "................",
    "................",
};
SPRITE(drone1, 16, 16);
static const char *const drone2_rows[] = {
    ".kkk.......kkk..",
    "....k.....k.....",
    "....k.....k.....",
    DRONE_BODY,
    "......kOk.......",
    "......oOo.......",
    ".......o........",
    "................",
};
SPRITE(drone2, 16, 16);

static const char *const turret_rows[] = {
    "................",
    "................",
    "................",
    "................",
    ".....kkkkk......",
    "....kaaaaak.....",
    "...kaaekkkkkkkk.",
    "...kaaAkAAAAAAMk",
    "...kaaaakkkkkkk.",
    "....kAAAAk......",
    "...kAAAAAAk.....",
    "..kyykkyykkk....",
    "..kkyykkyykk....",
    "..kAAAAAAAAk....",
    ".kAAAAAAAAAAk...",
    ".kkkkkkkkkkkk...",
};
SPRITE(turret, 16, 16);

/* ---- Things to pick up, 16 by 16 ---- */

static const char *const soda_rows[] = {
    "................",
    "................",
    "......kkkk......",
    ".....kmmmmk.....",
    ".....kvvvvk.....",
    ".....kvvvwk.....",
    ".....kttttk.....",
    ".....kvvvwk.....",
    ".....kvvvvk.....",
    ".....kttttk.....",
    ".....kvvvvk.....",
    ".....kVvvvk.....",
    ".....kmmmmk.....",
    "......kkkk......",
    "................",
    "................",
};
SPRITE(soda, 16, 16);

static const char *const pizza_rows[] = {
    "................",
    "................",
    "..kkkkkkkkkkkk..",
    "..kZZZZZZZZZZk..",
    "..kzzvzzzzvzzk..",
    "...kvvvzzzzzk...",
    "...kzvzzvvzzk...",
    "....kzzzvvzk....",
    "....kzzzzzzk....",
    ".....kzvzzk.....",
    ".....kzzzzk.....",
    "......kzzk......",
    "......kzzk......",
    ".......kk.......",
    "................",
    "................",
};
SPRITE(pizza, 16, 16);

static const char *const floppy_rows[] = {
    "................",
    "................",
    "..kkkkkkkkkkk...",
    "..kuummmMmuuk...",
    "..kuummmMmuuk...",
    "..kuuuuuuuuuk...",
    "..kutttttttuk...",
    "..kutvvvvvtuk...",
    "..kutoooootuk...",
    "..kutyyyyytuk...",
    "..kutrrrrrtuk...",
    "..kutqqqqqtuk...",
    "..kutnnnnntuk...",
    "..kkkkkkkkkkk...",
    "................",
    "................",
};
SPRITE(floppy, 16, 16);

/* 'c' takes the card's own colour. */
static const char *const card_rows[] = {
    "................",
    "................",
    "................",
    "................",
    "..kkkkkkkkkkk...",
    "..kcccccccccck..",
    "..kckkkcccccck..",
    "..kckwkcccccck..",
    "..kckkkcCCCCck..",
    "..kcccccccccck..",
    "..kcCCCCCCCCck..",
    "..kkkkkkkkkkkk..",
    "................",
    "................",
    "................",
    "................",
};
SPRITE(card, 16, 16);

static const char *const blaster_rows[] = {
    "................",
    "................",
    "................",
    "................",
    "..kkkkkkkkkk....",
    ".kmmmmmmmmmmkkk.",
    ".kMMMMMMMMMMooOk",
    ".kmmmmmmmmmmkkk.",
    "..kkkkkMMMkk....",
    "......kMMk......",
    ".....kMMk.......",
    ".....kkkk.......",
    "................",
    "................",
    "................",
    "................",
};
SPRITE(blaster, 16, 16);
