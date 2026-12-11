/* voxtext.h: VoxBox's reading, English words to phonemes (voxbox.h), as
 * British English says them: no R unless a vowel follows (far, but
 * far away), "bath" with the long A, "hot" rounded (Paul's choice).
 *
 * A word is looked up first in a word list, if one's been given
 * (vox_use_words: 15,000 British pronunciations), with common endings
 * worked out. Without it, a short list of words English spells too oddly for rules
 * (the, one, people, colour...; small words like "the" and "is" are
 * there too, unstressed, as they're said), then rules for the rest, in the way of
 * the US Naval Research Laboratory's (Elovitz and others, 1976, a US
 * government report), written again here for British English. A rule
 * is a piece of spelling with what may come before and after it:
 *
 *     left [middle] right = phonemes
 *
 * and the first that fits, for the letter at hand, says the middle.
 * In left and right: ' ' the word's edge, '#' one or more vowels, ':'
 * any consonants (or none), '^' one consonant, '.' one voiced
 * consonant, '+' E, I or Y, '%' an ending (E, ED, ER, ES, ELY, ING),
 * and letters themselves.
 *
 * Phonemes in square brackets are taken as written, for a word the
 * rules get wrong: "Hello [K OW1 D] person".
 *
 * Everything is in this header, as voxbox.h is. The includer gives what
 * voxbox.h needs. */
#ifndef VOXTEXT_H
#define VOXTEXT_H

/* Not every includer uses every function here. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

/* Words the rules can't spell out, with their stress (1 after the
 * stressed vowel). */
static const struct { const char *word, *say; } vox_words_list[] = {
    { "a", "AX" }, { "an", "AX N" }, { "and", "AE N D" }, { "are", "AA" }, { "as", "AE Z" },
    { "be", "B IY" }, { "because", "B IH K OH1 Z" }, { "been", "B IY1 N" }, { "both", "B OW1 TH" },
    { "busy", "B IH1 Z IY" }, { "by", "B AY1" }, { "can", "K AE N" }, { "can't", "K AA1 N T" },
    { "code", "K OW1 D" }, { "colour", "K AH1 L AX" }, { "come", "K AH1 M" }, { "computer", "K AX M P Y UW1 T AX" },
    { "could", "K UH D" }, { "do", "D UW1" }, { "does", "D AH1 Z" }, { "done", "D AH1 N" },
    { "door", "D AO1" }, { "eight", "EY1 T" }, { "eye", "AY1" }, { "five", "F AY1 V" },
    { "floor", "F L AO1" }, { "for", "F AO" }, { "four", "F AO1" }, { "friend", "F R EH1 N D" },
    { "from", "F R OH M" }, { "give", "G IH1 V" }, { "gone", "G OH1 N" }, { "good", "G UH1 D" },
    { "goodbye", "G UH D B AY1" }, { "great", "G R EY1 T" }, { "have", "HH AE V" }, { "he", "HH IY" },
    { "hello", "HH AX L OW1" }, { "here", "HH IA1" }, { "hi", "HH AY1" }, { "home", "HH OW1 M" },
    { "hour", "AW1 AX" }, { "i", "AY1" }, { "i'm", "AY M" }, { "is", "IH Z" }, { "it", "IH T" },
    { "key", "K IY1" }, { "know", "N OW1" }, { "live", "L IH1 V" }, { "love", "L AH1 V" },
    { "many", "M EH1 N IY" }, { "me", "M IY" }, { "money", "M AH1 N IY" }, { "move", "M UW1 V" },
    { "my", "M AY" }, { "nine", "N AY1 N" }, { "no", "N OW1" }, { "none", "N AH1 N" },
    { "of", "OH V" }, { "oh", "OW1" }, { "once", "W AH1 N S" }, { "one", "W AH1 N" },
    { "only", "OW1 N L IY" }, { "other", "AH1 DH AX" }, { "our", "AW1 AX" }, { "people", "P IY1 P AX L" },
    { "person", "P ER1 S AX N" }, { "please", "P L IY1 Z" }, { "put", "P UH1 T" }, { "said", "S EH1 D" },
    { "says", "S EH1 Z" }, { "see", "S IY1" }, { "seven", "S EH1 V AX N" }, { "she", "SH IY" },
    { "six", "S IH1 K S" }, { "so", "S OW" }, { "some", "S AH1 M" }, { "sure", "SH AO1" },
    { "ten", "T EH1 N" }, { "the", "DH AX" }, { "their", "DH EA1" }, { "there", "DH EA1" },
    { "they", "DH EY1" }, { "three", "TH R IY1" }, { "to", "T UW" }, { "today", "T AX D EY1" },
    { "two", "T UW1" }, { "very", "V EH1 R IY" }, { "was", "W OH Z" }, { "water", "W AO1 T AX" },
    { "we", "W IY" }, { "were", "W ER" }, { "what", "W OH1 T" }, { "where", "W EA1" },
    { "who", "HH UW1" }, { "whole", "HH OW1 L" }, { "why", "W AY1" }, { "woman", "W UH1 M AX N" },
    { "women", "W IH1 M IH N" }, { "word", "W ER1 D" }, { "work", "W ER1 K" }, { "world", "W ER1 L D" },
    { "would", "W UH D" }, { "yes", "Y EH1 S" }, { "you", "Y UW" }, { "your", "Y AO" },
    { "zero", "Z IA1 R OW" }, { "little", "L IH1 T AX L" }, { "data", "D EY1 T AX" },
    { "inside", "IH N S AY1 D" }, { "nothing", "N AH1 TH IH NG" }, { "something", "S AH1 M TH IH NG" },
    { "again", "AX G EH1 N" }, { "any", "EH1 N IY" }, { "after", "AA1 F T AX" }, { "ask", "AA1 S K" },
    { "half", "HH AA1 F" }, { "laugh", "L AA1 F" }, { "this", "DH IH1 S" }, { "that", "DH AE1 T" },
    { "with", "W IH DH" }, { "fast", "F AA1 S T" }, { "last", "L AA1 S T" }, { "past", "P AA1 S T" },
    { "class", "K L AA1 S" }, { "glass", "G L AA1 S" }, { "grass", "G R AA1 S" }, { "path", "P AA1 TH" },
    { "bath", "B AA1 TH" }, { "dance", "D AA1 N S" }, { "answer", "AA1 N S AX" }, { "example", "IH G Z AA1 M P AX L" },
    { "tomato", "T AX M AA1 T OW" }, { "garage", "G AE1 R AA ZH" }, { "schedule", "SH EH1 D Y UW L" },
    { "new", "N Y UW1" }, { "in", "IH N" }, { "am", "AE M" }, { "but", "B AH T" },
    { "at", "AE T" }, { "or", "AO" }, { "on", "OH N" }, { "if", "IH F" }, { "has", "HH AE Z" }, { "britain", "B R IH1 T AX N" }, { "weather", "W EH1 DH AX" },
    { "tea", "T IY1" }, { "start", "S T AA1 T" }, { "tune", "T Y UW1 N" }, { "music", "M Y UW1 Z IH K" },
};

/* The rules, for each letter. A rule's parts are left, middle, right and
 * what it says. */
struct vox_rule { const char *left, *mid, *right, *say; };

static const struct vox_rule vox_rules[] = {
    /* A */
    { "",   "A",     " ",    "AX" },
    { " ",  "ARE",   " ",    "AA R" },
    { " ",  "AR",    "O",    "AX R" },
    { "",   "AR",    "#",    "EH R" },
    { "^",  "AS",    "#",    "EY S" },
    { "",   "A",     "WA",   "AX" },
    { "",   "AW",    "",     "AO" },
    { " :", "ANY",   "",     "EH N IY" },
    { "",   "A",     "^+#",  "EY" },
    { "#:", "ALLY",  "",     "AX L IY" },
    { " ",  "AL",    "#",    "AX L" },
    { "",   "AGAIN", "",     "AX G EH N" },
    { "#:", "AG",    "E",    "IH JH" },
    { "",   "A",     "^+:#", "AE" },
    { " :", "A",     "^+ ",  "EY" },
    { "",   "A",     "^%",   "EY" },
    { " ",  "ARR",   "",     "AX R" },
    { "",   "ARR",   "",     "AE R" },
    { " :", "AR",    " ",    "AA R" },
    { "",   "AR",    " ",    "AX R" },
    { "",   "AR",    "",     "AA R" },
    { "",   "AIR",   "",     "EA R" },
    { "",   "AI",    "",     "EY" },
    { "",   "AY",    "",     "EY" },
    { "",   "AU",    "",     "AO" },
    { "#:", "AL",    " ",    "AX L" },
    { "#:", "ALS",   " ",    "AX L Z" },
    { "",   "ALK",   "",     "AO K" },
    { "",   "AL",    "^",    "AO L" },
    { " :", "ABLE",  "",     "EY B AX L" },
    { "",   "ABLE",  "",     "AX B AX L" },
    { "",   "ANG",   "+",    "EY N JH" },
    { "",   "A",     "SS",   "AA" },
    { "",   "A",     "ST",   "AA" },
    { "",   "A",     "SK",   "AA" },
    { "",   "A",     "SP",   "AA" },
    { "",   "A",     "TH ",  "AA" },
    { "",   "A",     "FT",   "AA" },
    { "W",  "A",     "",     "OH" },
    { "",   "A",     "",     "AE" },
    /* B */
    { " ",  "BE",    "^#",   "B IH" },
    { "",   "BEING", "",     "B IY IH NG" },
    { " ",  "BOTH",  " ",    "B OW TH" },
    { " ",  "BUS",   "#",    "B IH Z" },
    { "",   "BUIL",  "",     "B IH L" },
    { "",   "BB",    "",     "B" },
    { "M",  "B",     " ",    "" },
    { "",   "B",     "",     "B" },
    /* C */
    { " ",  "CH",    "^",    "K" },
    { "^E", "CH",    "",     "K" },
    { "",   "CH",    "",     "CH" },
    { " S", "CI",    "#",    "S AY" },
    { "",   "CI",    "A",    "SH" },
    { "",   "CI",    "O",    "SH" },
    { "",   "CI",    "EN",   "SH" },
    { "",   "C",     "+",    "S" },
    { "",   "CK",    "",     "K" },
    { "",   "COM",   "%",    "K AH M" },
    { "",   "CC",    "+",    "K S" },
    { "",   "CC",    "",     "K" },
    { "",   "C",     "",     "K" },
    /* D */
    { "#:", "DED",   " ",    "D IH D" },
    { ".E", "D",     " ",    "D" },
    { "#:^E", "D",   " ",    "T" },
    { " ",  "DE",    "^#",   "D IH" },
    { " ",  "DO",    " ",    "D UW" },
    { " ",  "DOES",  "",     "D AH Z" },
    { " ",  "DOING", "",     "D UW IH NG" },
    { " ",  "DOW",   "",     "D AW" },
    { "",   "DU",    "A",    "JH UW" },
    { "",   "DD",    "",     "D" },
    { "",   "D",     "",     "D" },
    /* E */
    { "#:", "E",     " ",    "" },
    { "' :^", "E",   " ",    "" },
    { " :", "E",     " ",    "IY" },
    { "#",  "ED",    " ",    "D" },
    { "#:", "E",     "D ",   "" },
    { "",   "EV",    "ER",   "EH V" },
    { "",   "E",     "^%",   "IY" },
    { "",   "ERI",   "#",    "IA R IY" },
    { "",   "ERI",   "",     "EH R IH" },
    { "#:", "ER",    "#",    "AX R" },
    { "",   "ER",    "#",    "EH R" },
    { "#:", "ER",    "",     "AX R" },
    { "",   "ER",    "",     "ER R" },
    { " ",  "EVEN",  "",     "IY V EH N" },
    { "#:", "EW",    "",     "Y UW" },
    { "@",  "EW",    "",     "UW" },
    { "",   "EW",    "",     "Y UW" },
    { "",   "E",     "O",    "IY" },
    { "#:&", "ES",   " ",    "IH Z" },
    { "#:", "E",     "S ",   "" },
    { "#:", "ELY",   " ",    "L IY" },
    { "#:", "EMENT", "",     "M AX N T" },
    { "",   "EFUL",  "",     "F UH L" },
    { "",   "EE",    "",     "IY" },
    { "",   "EARN",  "",     "ER R N" },
    { " ",  "EAR",   "^",    "ER R" },
    { "",   "EAD",   "",     "EH D" },
    { "",   "EA",    "TH",   "EH" },
    { "#:", "EA",    " ",    "IY AX" },
    { "",   "EA",    "SU",   "EH" },
    { "",   "EAR",   "",     "IA R" },
    { "",   "EA",    "",     "IY" },
    { "",   "EIGH",  "",     "EY" },
    { "",   "EI",    "",     "IY" },
    { " ",  "EYE",   "",     "AY" },
    { "",   "EY",    "",     "IY" },
    { "",   "EU",    "",     "Y UW" },
    { "",   "E",     "",     "EH" },
    /* F */
    { "",   "FUL",   "",     "F UH L" },
    { "",   "FF",    "",     "F" },
    { "",   "F",     "",     "F" },
    /* G */
    { "",   "GIV",   "",     "G IH V" },
    { " ",  "G",     "I^",   "G" },
    { "",   "GE",    "T",    "G EH" },
    { "SU", "GGES",  "",     "G JH EH S" },
    { "",   "GG",    "",     "G" },
    { " B#", "G",    "",     "G" },
    { "",   "G",     "+",    "JH" },
    { "",   "GREAT", "",     "G R EY T" },
    { "#",  "GH",    "",     "" },
    { "",   "G",     "",     "G" },
    /* H */
    { " ",  "HAV",   "",     "HH AE V" },
    { " ",  "HERE",  "",     "HH IA R" },
    { " ",  "HOUR",  "",     "AW AX R" },
    { "",   "HOW",   "",     "HH AW" },
    { "",   "H",     "#",    "HH" },
    { "",   "H",     "",     "" },
    /* I */
    { " ",  "IN",    "",     "IH N" },
    { " ",  "I",     " ",    "AY" },
    { "",   "IN",    "D",    "AY N" },
    { "",   "IER",   "",     "IY AX R" },
    { "#:R", "IED",  "",     "IY D" },
    { "",   "IED",   " ",    "AY D" },
    { "",   "IEN",   "",     "IY EH N" },
    { "",   "IE",    "T",    "AY EH" },
    { " :", "I",     "%",    "AY" },
    { "",   "I",     "%",    "IY" },
    { "",   "IE",    "",     "IY" },
    { "",   "I",     "^+:#", "IH" },
    { "",   "IR",    "#",    "AY R" },
    { "",   "IZ",    "%",    "AY Z" },
    { "",   "IS",    "%",    "AY Z" },
    { "",   "I",     "D%",   "AY" },
    { "+^", "I",     "^+",   "IH" },
    { "",   "I",     "T%",   "AY" },
    { "#:^", "I",    "^+",   "IH" },
    { "",   "I",     "^+",   "AY" },
    { "",   "IR",    "",     "ER R" },
    { "",   "IGH",   "",     "AY" },
    { "",   "ILD",   "",     "AY L D" },
    { "",   "IGN",   " ",    "AY N" },
    { "",   "IGN",   "^",    "AY N" },
    { "",   "IGN",   "%",    "AY N" },
    { "",   "IQUE",  "",     "IY K" },
    { "",   "I",     "",     "IH" },
    /* J */
    { "",   "J",     "",     "JH" },
    /* K */
    { " ",  "K",     "N",    "" },
    { "",   "K",     "",     "K" },
    /* L */
    { "",   "LO",    "C#",   "L OW" },
    { "L",  "L",     "",     "" },
    { "#:^", "L",    "%",    "AX L" },
    { "",   "LEAD",  "",     "L IY D" },
    { "",   "L",     "",     "L" },
    /* M */
    { "",   "MOV",   "",     "M UW V" },
    { "",   "MM",    "",     "M" },
    { "",   "M",     "",     "M" },
    /* N */
    { "E",  "NG",    "+",    "N JH" },
    { "",   "NG",    "R",    "NG G" },
    { "",   "NG",    "#",    "NG G" },
    { "",   "NGL",   "%",    "NG G AX L" },
    { "",   "NG",    "",     "NG" },
    { "",   "NK",    "",     "NG K" },
    { " ",  "NOW",   " ",    "N AW" },
    { "",   "NN",    "",     "N" },
    { "",   "N",     "",     "N" },
    /* O */
    { "",   "OF",    " ",    "AX V" },
    { "",   "OROUGH", "",    "AH R AX" },
    { "#:", "OR",    " ",    "AX R" },
    { "#:", "ORS",   " ",    "AX R Z" },
    { "",   "OR",    "",     "AO R" },
    { " ",  "ONE",   "",     "W AH N" },
    { "",   "OW",    "N",    "OW" },
    { "",   "OW",    "",     "OW" },
    { " ",  "OVER",  "",     "OW V AX R" },
    { "",   "OV",    "",     "AH V" },
    { "",   "O",     "^%",   "OW" },
    { "",   "O",     "^EN",  "OW" },
    { "",   "O",     "^I#",  "OW" },
    { "",   "OL",    "D",    "OW L" },
    { "",   "OUGHT", "",     "AO T" },
    { "",   "OUGH",  "",     "AH F" },
    { " ",  "OU",    "",     "AW" },
    { "H",  "OU",    "S#",   "AW" },
    { "",   "OUS",   "",     "AX S" },
    { "",   "OUR",   "",     "AO R" },
    { "",   "OULD",  "",     "UH D" },
    { "^",  "OU",    "^L",   "AH" },
    { "",   "OUP",   "",     "UW P" },
    { "",   "OU",    "",     "AW" },
    { "",   "OY",    "",     "OY" },
    { "",   "OING",  "",     "OW IH NG" },
    { "",   "OI",    "",     "OY" },
    { "",   "OOR",   "",     "AO R" },
    { "",   "OOK",   "",     "UH K" },
    { "",   "OOD",   "",     "UH D" },
    { "",   "OO",    "",     "UW" },
    { "",   "O",     "E",    "OW" },
    { "",   "O",     " ",    "OW" },
    { "",   "OA",    "",     "OW" },
    { " ",  "ONLY",  "",     "OW N L IY" },
    { " ",  "ONCE",  "",     "W AH N S" },
    { "",   "ON'T",  "",     "OW N T" },
    { "C",  "O",     "N",    "OH" },
    { "",   "O",     "NG",   "OH" },
    { " :^", "O",    "N",    "AH" },
    { "I",  "ON",    "",     "AX N" },
    { "#:", "ON",    " ",    "AX N" },
    { "#^", "ON",    "",     "AX N" },
    { "",   "O",     "ST ",  "OW" },
    { "",   "OF",    "^",    "AO F" },
    { "",   "OTHER", "",     "AH DH AX R" },
    { "",   "OSS",   " ",    "OH S" },
    { "#:^", "OM",   "",     "AH M" },
    { "",   "O",     "",     "OH" },
    /* P */
    { "",   "PH",    "",     "F" },
    { "",   "PEOP",  "",     "P IY P" },
    { "",   "POW",   "",     "P AW" },
    { "",   "PUT",   " ",    "P UH T" },
    { "",   "PP",    "",     "P" },
    { "",   "P",     "",     "P" },
    /* Q */
    { "",   "QUAR",  "",     "K W AO R" },
    { "",   "QU",    "",     "K W" },
    { "",   "Q",     "",     "K" },
    /* R */
    { " ",  "RE",    "^#",   "R IY" },
    { "",   "RR",    "",     "R" },
    { "",   "R",     "",     "R" },
    /* S */
    { "",   "SH",    "",     "SH" },
    { "#",  "SION",  "",     "ZH AX N" },
    { "",   "SOME",  "",     "S AH M" },
    { "#",  "SUR",   "#",    "ZH AX R" },
    { "",   "SUR",   "#",    "SH AX R" },
    { "#",  "SU",    "#",    "ZH UW" },
    { "#",  "SSU",   "#",    "SH UW" },
    { "#",  "SED",   " ",    "Z D" },
    { "#",  "S",     "#",    "Z" },
    { "",   "SAID",  "",     "S EH D" },
    { "^",  "SION",  "",     "SH AX N" },
    { "",   "S",     "S",    "" },
    { ".",  "S",     " ",    "Z" },
    { "#:.E", "S",   " ",    "Z" },
    { "#:^##", "S",  " ",    "Z" },
    { "#:^#", "S",   " ",    "S" },
    { "U",  "S",     " ",    "S" },
    { " :#", "S",    " ",    "Z" },
    { " ",  "SCH",   "",     "S K" },
    { "",   "S",     "C+",   "" },
    { "#",  "SM",    "",     "Z M" },
    { "#",  "SN",    "'",    "Z AX N" },
    { "",   "S",     "",     "S" },
    /* T */
    { " ",  "THE",   " ",    "DH AX" },
    { "",   "TO",    " ",    "T UW" },
    { "",   "THAT",  " ",    "DH AE T" },
    { " ",  "THIS",  " ",    "DH IH S" },
    { " ",  "THEY",  "",     "DH EY" },
    { " ",  "THERE", "",     "DH EA R" },
    { "",   "THER",  "",     "DH AX R" },
    { "",   "THEIR", "",     "DH EA R" },
    { " ",  "THAN",  " ",    "DH AE N" },
    { " ",  "THEM",  " ",    "DH EH M" },
    { "",   "THESE", " ",    "DH IY Z" },
    { " ",  "THEN",  "",     "DH EH N" },
    { "",   "THROUGH", "",   "TH R UW" },
    { "",   "THOSE", "",     "DH OW Z" },
    { "",   "THOUGH", " ",   "DH OW" },
    { " ",  "THUS",  "",     "DH AH S" },
    { "",   "TH",    "",     "TH" },
    { "#:", "TED",   " ",    "T IH D" },
    { "S",  "TI",    "#N",   "CH" },
    { "",   "TI",    "O",    "SH" },
    { "",   "TI",    "A",    "SH" },
    { "",   "TIEN",  "",     "SH AX N" },
    { "",   "TUR",   "#",    "CH AX R" },
    { "",   "TU",    "A",    "CH UW" },
    { " ",  "TWO",   "",     "T UW" },
    { "",   "TT",    "",     "T" },
    { "",   "T",     "",     "T" },
    /* U */
    { " ",  "UN",    "I",    "Y UW N" },
    { " ",  "UN",    "",     "AH N" },
    { " ",  "UPON",  "",     "AX P OH N" },
    { "@",  "UR",    "#",    "UA R" },
    { "",   "UR",    "#",    "Y UA R" },
    { "",   "UR",    "",     "ER R" },
    { "",   "U",     "^ ",   "AH" },
    { "",   "U",     "^^",   "AH" },
    { "",   "UY",    "",     "AY" },
    { " G", "U",     "#",    "" },
    { "G",  "U",     "%",    "" },
    { "G",  "U",     "#",    "W" },
    { "#N", "U",     "",     "Y UW" },
    { "@",  "U",     "",     "UW" },
    { "",   "U",     "",     "Y UW" },
    /* V */
    { "",   "VIEW",  "",     "V Y UW" },
    { "",   "V",     "",     "V" },
    /* W */
    { " ",  "WERE",  "",     "W ER R" },
    { "",   "WA",    "S",    "W OH" },
    { "",   "WA",    "T",    "W OH" },
    { "",   "WHERE", "",     "W EA R" },
    { "",   "WHAT",  "",     "W OH T" },
    { "",   "WHOL",  "",     "HH OW L" },
    { "",   "WHO",   "",     "HH UW" },
    { "",   "WH",    "",     "W" },
    { "",   "WAR",   "",     "W AO R" },
    { "",   "WOR",   "^",    "W ER R" },
    { "",   "WR",    "",     "R" },
    { "",   "W",     "",     "W" },
    /* X */
    { " ",  "X",     "",     "Z" },
    { "",   "X",     "",     "K S" },
    /* Y */
    { "",   "YOUNG", "",     "Y AH NG" },
    { " ",  "YOU",   "",     "Y UW" },
    { " ",  "YES",   "",     "Y EH S" },
    { " ",  "Y",     "",     "Y" },
    { "#:^", "Y",    " ",    "IY" },
    { "#:^", "Y",    "I",    "IY" },
    { " :", "Y",     " ",    "AY" },
    { " :", "Y",     "#",    "AY" },
    { " :", "Y",     "^+:#", "IH" },
    { " :", "Y",     "^#",   "AY" },
    { "",   "Y",     "",     "IH" },
    /* Z */
    { "",   "ZZ",    "",     "Z" },
    { "",   "Z",     "",     "Z" },
};
#define VOX_RULES ((int)(sizeof(vox_rules) / sizeof(vox_rules[0])))

/* ---- Matching a rule ---- */

static bool vox_vowel_letter(char c) { return c == 'A' || c == 'E' || c == 'I' || c == 'O' || c == 'U'; }
static bool vox_letter(char c) { return c >= 'A' && c <= 'Z'; }
static bool vox_consonant(char c) { return vox_letter(c) && !vox_vowel_letter(c); }
static bool vox_voiced(char c) { return c && strchr("BDVGJLMNRWZ", c); }
static bool vox_front(char c) { return c == 'E' || c == 'I' || c == 'Y'; }

/* The word, with a space each side: w[0] and w[len + 1] are ' '. */
static bool vox_fits_right(const char *pat, const char *w, int at)
{
    for (; *pat; pat++) {
        char c = w[at];
        switch (*pat) {
        case '#':
            if (!vox_vowel_letter(c)) return false;
            while (vox_vowel_letter(w[at])) at++;
            break;
        case ':':
            while (vox_consonant(w[at])) at++;
            break;
        case '^': if (!vox_consonant(c)) return false; at++; break;
        case '.': if (!vox_voiced(c)) return false; at++; break;
        case '+': if (!vox_front(c)) return false; at++; break;
        case '%': {
            static const char *const ends[] = { "ELY", "ING", "ER", "ES", "ED", "E" };
            bool any = false;
            for (int i = 0; i < 6 && !any; i++) {
                int n = (int)strlen(ends[i]);
                if (!memcmp(w + at, ends[i], (usize)n) && !vox_letter(w[at + n])) {
                    at += n;
                    any = true;
                }
            }
            if (!any) return false;
            break;
        }
        case ' ': if (vox_letter(c) || c == '\'') return false; break;
        default:  if (c != *pat) return false; at++; break;
        }
    }
    return true;
}

static bool vox_fits_left(const char *pat, const char *w, int at)
{
    for (int i = (int)strlen(pat) - 1; i >= 0; i--) {
        char c = at >= 0 ? w[at] : ' ';
        switch (pat[i]) {
        case '#':
            if (!vox_vowel_letter(c)) return false;
            while (at >= 0 && vox_vowel_letter(w[at])) at--;
            break;
        case ':':
            while (at >= 0 && vox_consonant(w[at])) at--;
            break;
        case '^': if (!vox_consonant(c)) return false; at--; break;
        case '.': if (!vox_voiced(c)) return false; at--; break;
        case '+': if (!vox_front(c)) return false; at--; break;
        case ' ': if (vox_letter(c)) return false; break;
        default:  if (c != pat[i]) return false; at--; break;
        }
    }
    return true;
}

/* ---- Words to phonemes ---- */

struct vox_out { char *at; usize room, len; };

static void vox_put(struct vox_out *o, const char *s)
{
    usize n = strlen(s);
    if (!n)
        return;
    if (o->len + n + 2 > o->room)
        return;
    if (o->len)
        o->at[o->len++] = ' ';
    memcpy(o->at + o->len, s, n);
    o->len += n;
    o->at[o->len] = 0;
}

/* A word (capitals, with spaces round it in w) by the rules, its first
 * vowel stressed. */
static void vox_spell(struct vox_out *o, const char *w, int len)
{
    usize start = o->len;
    for (int at = 1; at <= len; ) {
        const struct vox_rule *fit = NULL;
        for (int r = 0; r < VOX_RULES && !fit; r++) {
            const struct vox_rule *ru = &vox_rules[r];
            if (ru->mid[0] != w[at])
                continue;
            int n = (int)strlen(ru->mid);
            if (memcmp(w + at, ru->mid, (usize)n))
                continue;
            if (vox_fits_left(ru->left, w, at - 1) && vox_fits_right(ru->right, w, at + n))
                fit = ru;
        }
        if (!fit) {                 /* not a letter rules know: skipped */
            at++;
            continue;
        }
        vox_put(o, fit->say);
        at += (int)strlen(fit->mid);
    }
    /* Stress the first vowel. */
    for (usize i = start; i + 1 < o->len + 1; ) {
        usize j = i;
        while (j < o->len && o->at[j] != ' ')
            j++;
        int p = vox_find(o->at + i, (int)(j - i));
        if (vox_is_vowel(p) && strcmp(vox_phonemes[p].code, "AX")) {
            if (o->len + 2 < o->room) {
                memmove(o->at + j + 1, o->at + j, o->len - j + 1);
                o->at[j] = '1';
                o->len++;
            }
            break;
        }
        i = j + 1;
    }
}

static const char *const vox_numbers[] = {
    "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
    "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen",
};
static const char *const vox_tens[] = { "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety" };

static void vox_word(struct vox_out *o, const char *word);

/* Chips and computers known by a number, said in pairs as people say
 * them: 6502 is "sixty-five oh two", not "six thousand five hundred and
 * two" (Paul, 11 Dec 2026). Four digits each; add others here. */
static const char *const vox_chip_numbers[] = { "6502", "6510", "6522", "6809", "8080", "8086", "8088" };

/* A number, 0 to 999,999, said in words, as the British say it ("one
 * hundred and five"); longer ones a digit at a time. */
static void vox_number(struct vox_out *o, const char *digits, int n)
{
    if (n == 4)
        for (usize i = 0; i < sizeof(vox_chip_numbers) / sizeof(*vox_chip_numbers); i++)
            if (!memcmp(digits, vox_chip_numbers[i], 4)) {
                vox_number(o, digits, 2);
                if (digits[2] == '0') {             /* "oh two" */
                    vox_word(o, "oh");
                    vox_word(o, vox_numbers[digits[3] - '0']);
                } else {
                    vox_number(o, digits + 2, 2);
                }
                return;
            }
    if (n > 6) {
        for (int i = 0; i < n; i++)
            vox_word(o, vox_numbers[digits[i] - '0']);
        return;
    }
    long v = 0;
    for (int i = 0; i < n; i++)
        v = v * 10 + (digits[i] - '0');
    if (v >= 1000) {
        char head[8];
        int k = 0;
        long t = v / 1000;
        char tmp[8];
        int m = 0;
        do { tmp[m++] = (char)('0' + t % 10); t /= 10; } while (t);
        while (m) head[k++] = tmp[--m];
        vox_number(o, head, k);
        vox_word(o, "thousand");
        v %= 1000;
        if (!v)
            return;
        if (v < 100)
            vox_word(o, "and");
    }
    if (v >= 100) {
        vox_word(o, vox_numbers[v / 100]);
        vox_word(o, "hundred");
        v %= 100;
        if (!v)
            return;
        vox_word(o, "and");
    }
    if (v < 20)
        vox_word(o, vox_numbers[v]);
    else {
        vox_word(o, vox_tens[v / 10]);
        if (v % 10)
            vox_word(o, vox_numbers[v % 10]);
    }
}

/* ---- The word list ----
 *
 * English spelling can't be read by rules alone ("window" but "wind
 * up", "read" and "read"), so VoxBox looks a word up first: a list of
 * words and their phonemes, one a line, "word<tab>phonemes", sorted by
 * the word's bytes (tools/voxbox/words.py makes it from Britfone, a
 * British English dictionary under the MIT licence). With no list, the
 * short list above and the rules still read everything. */
static const char *vox_list;
static usize vox_list_size;

/* The list to use from now on: kept by the caller, never changed. */
static void vox_use_words(const char *list, usize size)
{
    vox_list = list;
    vox_list_size = size;
}

/* A word (lower case) in the list: its phonemes into say, or false. */
static bool vox_listed(const char *word, usize n, char *say, usize room)
{
    usize lo = 0, hi = vox_list_size;
    while (lo < hi) {
        usize start = lo + (hi - lo) / 2;
        while (start > lo && vox_list[start - 1] != '\n')
            start--;
        usize end = start, len = 0;
        while (end < vox_list_size && vox_list[end] != '\n')
            end++;
        while (start + len < end && vox_list[start + len] != '\t')
            len++;
        int c = memcmp(word, vox_list + start, n < len ? n : len);
        if (!c)
            c = n < len ? -1 : n > len;
        if (!c) {
            usize from = start + len + 1, bytes = end > from ? end - from : 0;
            if (bytes + 1 > room)
                return false;
            memcpy(say, vox_list + from, bytes);
            say[bytes] = 0;
            return true;
        }
        if (c < 0)
            hi = start;
        else
            lo = end + 1;
    }
    return false;
}

/* The last phoneme of some phonemes, without its stress. */
static int vox_last_sound(const char *say)
{
    usize n = strlen(say), from = n;
    while (from > 0 && say[from - 1] != ' ')
        from--;
    usize len = n - from;
    while (len > 0 && say[from + len - 1] >= '0' && say[from + len - 1] <= '2')
        len--;
    return vox_find(say + from, (int)len);
}

/* A word in the short list above (`weak`: only its small unstressed
 * words, which come before everything) or the word list. */
static bool vox_known(const char *word, usize n, bool weak, char *say, usize room)
{
    for (usize i = 0; i < sizeof(vox_words_list) / sizeof(vox_words_list[0]); i++) {
        const char *w = vox_words_list[i].word, *ph = vox_words_list[i].say;
        if (strlen(w) == n && !memcmp(w, word, n) && (!weak || !strchr(ph, '1')) && strlen(ph) < room) {
            strcpy(say, ph);
            return true;
        }
    }
    return false;
}

static bool vox_find_word(const char *word, usize n, char *say, usize room)
{
    return vox_known(word, n, true, say, room) || vox_listed(word, n, say, room) ||
           vox_known(word, n, false, say, room);
}

/* A word not found whole, as a known word with an ending: -s, -es and
 * -ies, -ed, -ing and -ly, each said as English says it after that
 * word's last sound ("cats" with S, "dogs" with Z, "boxes" with IZ). */
static bool vox_with_ending(const char *word, usize n, char *say, usize room)
{
    static const struct { const char *end, *back; char kind; } endings[] = {
        { "ies", "y", 's' }, { "es", "", 's' }, { "es", "e", 's' }, { "'s", "", 's' }, { "s", "", 's' },
        { "ied", "y", 'd' }, { "ed", "", 'd' }, { "ed", "e", 'd' },
        { "ing", "", 'g' }, { "ing", "e", 'g' }, { "ly", "", 'l' },
    };
    char base[64];
    for (usize i = 0; i < sizeof(endings) / sizeof(endings[0]); i++) {
        usize en = strlen(endings[i].end), bn = strlen(endings[i].back);
        if (n <= en + 1 || n - en + bn >= sizeof(base) || memcmp(word + n - en, endings[i].end, en))
            continue;
        memcpy(base, word, n - en);
        memcpy(base + n - en, endings[i].back, bn);
        usize len = n - en + bn;
        bool found = vox_listed(base, len, say, room - 8) || vox_known(base, len, false, say, room - 8);
        /* A doubled letter before -ed and -ing: "stopped", "running". */
        if (!found && !bn && len > 2 && base[len - 1] == base[len - 2] && endings[i].kind != 's' &&
            endings[i].kind != 'l')
            found = vox_listed(base, len - 1, say, room - 8) || vox_known(base, len - 1, false, say, room - 8);
        if (!found)
            continue;
        int last = vox_last_sound(say);
        const char *code = last >= 0 ? vox_phonemes[last].code : "";
        bool voiced = last >= 0 && vox_phonemes[last].voiced;
        const char *add = " L IY";
        if (endings[i].kind == 's')
            add = strchr("SZ", code[0]) || !strcmp(code, "CH") || !strcmp(code, "JH") ? " IH Z" : voiced ? " Z" : " S";
        else if (endings[i].kind == 'd')
            add = !strcmp(code, "T") || !strcmp(code, "D") ? " IH D" : voiced ? " D" : " T";
        else if (endings[i].kind == 'g')
            add = " IH NG";
        strcat(say, add);
        return true;
    }
    return false;
}

/* The letters' names, as the British say them (zed), for initials:
 * "GPU", "OS", "kb". */
static const char *const vox_letters[26] = {
    "EY1", "B IY1", "S IY1", "D IY1", "IY1", "EH1 F", "JH IY1", "EY1 CH", "AY1", "JH EY1", "K EY1", "EH1 L", "EH1 M",
    "EH1 N", "OW1", "P IY1", "K Y UW1", "AA1", "EH1 S", "T IY1", "Y UW1", "V IY1", "D AH1 B AX L Y UW", "EH1 K S",
    "W AY1", "Z EH1 D",
};

/* One word, lower case or not: looked up, or a known word with an
 * ending, or read by the rules. A word spelt with an R at its end gets
 * one, for the next word's vowel to keep ("far away"). A word nothing
 * knows, in capitals or with no vowel, is spelt out. */
static void vox_word(struct vox_out *o, const char *word)
{
    char low[64], w[66], say[256];
    int n = 0;
    for (; word[n] && n < 63; n++)
        low[n] = (char)(word[n] >= 'A' && word[n] <= 'Z' ? word[n] + 32 : word[n]);
    low[n] = 0;
    if (vox_find_word(low, (usize)n, say, sizeof(say)) || vox_with_ending(low, (usize)n, say, sizeof(say))) {
        bool r = (n >= 1 && low[n - 1] == 'r') || (n >= 2 && low[n - 2] == 'r' && low[n - 1] == 'e');
        vox_put(o, say);
        if (r && vox_is_vowel(vox_last_sound(say)))
            vox_put(o, "R");
        return;
    }
    /* A hum: h's, if any, then only m's and n's ("mmm", "hmm", "Hmmmm"),
     * not in the list. Said, not spelt: H's breath, then the M or N held.
     * The same sound again runs on with no gap, so it's held by saying it
     * again: four for each letter, ten at least (about 0.7 s, Paul: "much
     * longer"), thirty at most (about 2 s). */
    int hs = 0;
    while (hs < n && low[hs] == 'h')
        hs++;
    bool hum = n >= 2 && hs < n;
    for (int i = hs; i < n; i++)
        hum = hum && (low[i] == 'm' || low[i] == 'n');
    if (hum) {
        if (hs)
            vox_put(o, "HH");
        int held = (n - hs) * 4;
        held = held < 10 ? 10 : (held > 30 ? 30 : held);
        for (int k = 0; k < held; k++)
            vox_put(o, low[hs + k * (n - hs) / held] == 'm' ? "M" : "N");
        return;
    }
    /* Not a known word: initials if it's in capitals, or has no vowel to
     * say ("GPU", "kb"), spelt out a letter at a time. */
    bool capitals = n >= 2, vowels = false, letters = true;
    for (int i = 0; i < n; i++) {
        capitals = capitals && word[i] >= 'A' && word[i] <= 'Z';
        vowels = vowels || strchr("aeiouy", low[i]);
        letters = letters && low[i] >= 'a' && low[i] <= 'z';
    }
    if (letters && (capitals || !vowels)) {
        for (int i = 0; i < n; i++)
            vox_put(o, vox_letters[low[i] - 'a']);
        return;
    }
    w[0] = ' ';
    for (int i = 0; i < n; i++)
        w[i + 1] = (char)(low[i] >= 'a' && low[i] <= 'z' ? low[i] - 32 : low[i]);
    w[n + 1] = ' ';
    w[n + 2] = 0;
    vox_spell(o, w, n);
}

/* British R: kept only where a vowel comes next (in the next word too:
 * "far away"), otherwise the vowel before it says it ("car", "her"). */
static void vox_drop_rs(char *ph)
{
    char out[8192];
    usize len = 0;
    const char *at = ph;
    while (*at) {
        while (*at == ' ') at++;
        if (!*at) break;
        const char *end = at;
        while (*end && *end != ' ') end++;
        bool keep = true;
        if (end - at == 1 && *at == 'R') {
            const char *nx = end;
            while (*nx == ' ') nx++;
            const char *ne = nx;
            while (*ne && *ne != ' ' && *ne != '1' && *ne != '0') ne++;
            keep = vox_is_vowel(vox_find(nx, (int)(ne - nx)));
        }
        if (keep && len + (usize)(end - at) + 2 < sizeof(out)) {
            if (len) out[len++] = ' ';
            memcpy(out + len, at, (usize)(end - at));
            len += (usize)(end - at);
        }
        at = end;
    }
    out[len] = 0;
    memcpy(ph, out, len + 1);
}

/* Text to phonemes, into out: words read by the list and the rules,
 * numbers said, a comma a short pause and a full stop a longer one,
 * [phonemes] as written. `question` is set if it ends with a "?". */
static void vox_words(const char *text, char *out, usize room, bool *question)
{
    struct vox_out o = { out, room, 0 };
    out[0] = 0;
    *question = false;
    const char *at = text;
    while (*at) {
        char c = *at;
        if (c == '[') {
            const char *end = strchr(at, ']');
            if (!end) end = at + strlen(at);
            char buf[512];
            usize n = (usize)(end - at - 1) < sizeof(buf) - 1 ? (usize)(end - at - 1) : sizeof(buf) - 1;
            memcpy(buf, at + 1, n);
            buf[n] = 0;
            vox_put(&o, buf);
            at = *end ? end + 1 : end;
        } else if ((c | 32) >= 'a' && (c | 32) <= 'z') {
            char word[64];
            int n = 0;
            while ((((*at | 32) >= 'a' && (*at | 32) <= 'z') || *at == '\'') && n < 63)
                word[n++] = *at++;
            word[n] = 0;
            vox_word(&o, word);
        } else if (c >= '0' && c <= '9') {
            char digits[32];
            int n = 0;
            while (*at >= '0' && *at <= '9') {
                if (n < 31) digits[n++] = *at;
                at++;
            }
            vox_number(&o, digits, n);
        } else {
            if (c == ',' || c == ';' || c == ':')
                vox_put(&o, "_");
            else if (c == '.' || c == '!' || c == '?') {
                vox_put(&o, "_ _");
                *question = c == '?';
            }
            at++;
        }
    }
    vox_drop_rs(out);
}

/* How many vowel sounds (syllables) each word of the text has, as
 * vox_sing reads it: each takes a note. Words are split at spaces, a
 * [phonemes] spelling kept whole. Up to `room` counts; returns how many
 * words. A word that won't read has none. */
static int vox_syllables(const char *text, int *counts, int room)
{
    static char ph[1024];
    static struct vox_line said;
    char word[256];
    int n = 0;
    const char *at = text;
    while (*at && n < room) {
        while (*at == ' ') at++;
        if (!*at) break;
        usize len = 0;
        bool inside = false;
        while (at[len] && (inside || at[len] != ' ')) {
            if (at[len] == '[') inside = true;
            else if (at[len] == ']') inside = false;
            len++;
        }
        snprintf(word, sizeof(word), "%.*s", (int)(len < sizeof(word) ? len : sizeof(word) - 1), at);
        at += len;
        bool question;
        vox_words(word, ph, sizeof(ph), &question);
        said.count = 0;
        int c = 0;
        if (vox_read_phonemes(&said, ph))
            for (int i = 0; i < said.count; i++)
                if (vox_is_vowel(said.s[i].phoneme))
                    c++;
        counts[n++] = c;
    }
    return n;
}

/* ---- Singing ---- */

/* A sung note: when (ms from the line's start), how long, and its pitch
 * (a MIDI note). */
struct vox_note { float at, ms, pitch; };

/* Words sung to notes: each vowel sound takes the next note, starting on
 * it and held until the next syllable's consonants must start; those
 * consonants come just before their note, as a singer's do, and the
 * last syllable's at the end of its note. Notes left over hold the last
 * vowel on, at their pitches (a slur); vowels left over share the last
 * note. Silence fills the gaps. The line starts `line->lead` ms before
 * the first note. False if the words won't read. */
static bool vox_sing(struct vox_line *line, const char *words, const struct vox_note *notes, int n,
                     const struct vox_voice *v)
{
    static char ph[8192];
    bool question;
    vox_words(words, ph, sizeof(ph), &question);
    static struct vox_line said;
    said.count = 0;
    if (!vox_read_phonemes(&said, ph) || n <= 0)
        return false;
    struct vox_voice plain = *v;
    plain.robot = 1;
    vox_plan(&said, &plain);            /* each consonant's own length */

    /* The syllables: the consonants before each vowel (split evenly
     * between two vowels), the vowel, and after the last one its coda. */
    struct { int first, vowel, end; float onset, breath; } syl[VOX_MOST];
    int count = 0;
    for (int i = 0; i < said.count; ) {
        int first = i;
        while (i < said.count && !vox_is_vowel(said.s[i].phoneme))
            i++;
        if (i >= said.count)
            break;
        syl[count].first = first;
        syl[count].vowel = i++;
        count++;
    }
    if (!count)
        return true;
    for (int k = 0; k < count; k++) {
        /* Consonants between two vowels: the first half stay, the rest go on. */
        int next = k + 1 < count ? syl[k + 1].first : said.count;
        int gap_end = k + 1 < count ? syl[k + 1].vowel : said.count;
        int stay = k + 1 < count ? (gap_end - syl[k].vowel - 1) / 2 : gap_end - syl[k].vowel - 1;
        (void)next;
        syl[k].end = syl[k].vowel + 1 + stay;
        if (k + 1 < count)
            syl[k + 1].first = syl[k].end;
    }
    /* Each syllable's consonants before its vowel; and after a P, T or K
     * the breath (vox_breath_ms), which comes out of the vowel's time, so
     * the syllable starts that much earlier and the voice is on the note.
     * The sound before the vowel may end the syllable before ("light,
     * awake"). */
    float speed = v->speed > 0.1f ? v->speed : 0.1f;
    for (int k = 0; k < count; k++) {
        syl[k].onset = 0;
        for (int j = syl[k].first; j < syl[k].vowel; j++)
            if (vox_phonemes[said.s[j].phoneme].kind != VX_PAUSE)
                syl[k].onset += said.s[j].ms;
        int before = syl[k].vowel - 1;
        while (before >= 0 && vox_phonemes[said.s[before].phoneme].kind == VX_PAUSE)
            before--;
        syl[k].breath = before < 0 ? 0 :
                        vox_breath_ms(said.s[before].phoneme, said.s[syl[k].vowel].phoneme) / speed;
    }

    line->count = 0;
    line->question = false;
    line->sung = true;
    line->lead = syl[0].onset + syl[0].breath;
    float t = notes[0].at - line->lead;     /* the line's clock, in the song's time */
    for (int k = 0; k < count; k++) {
        int note = k < n ? k : n - 1;
        const struct vox_note *nt = &notes[note];
        bool last = k == count - 1;
        /* Its consonants, ending on the note less its breath (shortened if
         * there's no room). */
        float breath = syl[k].breath;
        float start = nt->at - syl[k].onset - breath;
        float squeeze = 1;
        if (start < t) {
            squeeze = syl[k].onset > 0 ? (nt->at - breath - t) / syl[k].onset : 1;
            if (squeeze < 0.35f) squeeze = 0.35f;
            start = t;
        } else if (start > t + 1 && line->count < VOX_MOST) {
            /* A gap before it: the last syllable's stop isn't let go into
             * this vowel, so no breath (when it has no consonants of its own). */
            if (syl[k].onset == 0) {
                start += breath;
                breath = 0;
            }
            line->s[line->count++] = (struct vox_sound){ 0, 0, (u16)(start - t), nt->pitch, 0, 0, 1 };
        }
        t = start;
        for (int j = syl[k].first; j < syl[k].vowel && line->count < VOX_MOST - 2; j++) {
            if (vox_phonemes[said.s[j].phoneme].kind == VX_PAUSE)
                continue;
            struct vox_sound sd = said.s[j];
            sd.ms = (u16)(sd.ms * squeeze);
            sd.pitch = nt->pitch;
            line->s[line->count++] = sd;
            t += sd.ms;
        }
        /* Its coda's length, and where the next syllable must start. */
        float coda = 0;
        for (int j = syl[k].vowel + 1; j < syl[k].end; j++)
            if (vox_phonemes[said.s[j].phoneme].kind != VX_PAUSE)
                coda += said.s[j].ms;
        int notes_here = last && note < n - 1 ? n - note : 1;
        for (int h = 0; h < notes_here && line->count < VOX_MOST - 2; h++) {
            const struct vox_note *hn = &notes[note + h];
            float until = hn->at + hn->ms;
            if (h == notes_here - 1) {
                until -= coda;
                if (!last && k + 1 < n && notes[k + 1].at - syl[k + 1].onset - syl[k + 1].breath - coda < until)
                    until = notes[k + 1].at - syl[k + 1].onset - syl[k + 1].breath - coda;
            }
            float ms = until - t;
            if (ms < 40) ms = 40;
            struct vox_sound sd = said.s[syl[k].vowel];
            sd.ms = (u16)ms;
            sd.pitch = hn->pitch;
            line->s[line->count++] = sd;
            t += ms;
        }
        for (int j = syl[k].vowel + 1; j < syl[k].end && line->count < VOX_MOST - 2; j++) {
            if (vox_phonemes[said.s[j].phoneme].kind == VX_PAUSE)
                continue;
            struct vox_sound sd = said.s[j];
            sd.pitch = nt->pitch;
            line->s[line->count++] = sd;
            t += sd.ms;
        }
    }
    return true;
}

#pragma GCC diagnostic pop

#endif
