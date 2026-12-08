/* Ink's own header for its font code (font.c, fontcheck.c). */
#ifndef INK_FONT_H
#define INK_FONT_H

#include "gs.h"

/* Checks a TrueType file before stb_truetype may read it (fontcheck.c).
 * NULL if it's safe, with the number of letters in *glyphs; otherwise a
 * reason to show after the font's name ("Ada.64 is too short to be a
 * font"). */
const char *ink_check_font(const u8 *data, u64 length, u32 *glyphs);

/* Words through an engine (ink.c): mixing a hash, and the key (and the
 * dot it's seen from) for the fill that ink_text does next; 0 after. */
u64  ink_engine_hash(u64 h, u64 v);
void ink_engine_words(u64 key, int ax, int ay);

#endif
