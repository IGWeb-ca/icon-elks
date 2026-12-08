/*
 * tts-rules.h - English letter-to-sound rules for the ICON's text-to-speech.
 *
 * After "Automatic Translation of English Text to Phonetics by Means of
 * Letter-to-Sound Rules", Elovitz, Johnson, McHugh and Shore, US Naval
 * Research Laboratory report 7948 (1976), a US government work in the
 * public domain. Output phones are CMU/ARPAbet names, as the diphone set
 * uses.
 *
 * Each rule: left context, the letters it matches, right context, phones.
 * The first rule (in order) whose letters match at the current position and
 * whose contexts fit is used. In the contexts:
 *     ' '  a word boundary          #  one or more vowels
 *     ':'  zero or more consonants  ^  one consonant
 *     '.'  a voiced consonant (B D V G J L M N R W Z)
 *     '%'  a suffix: E, ER, ES, ED, ING, ELY
 *     '+'  a front vowel: E I Y     letters stand for themselves
 */
#ifndef TTS_RULES_H
#define TTS_RULES_H

struct tts_rule {
    const char *left, *match, *right, *out;
};

static const struct tts_rule tts_punct[] = {
    {"", " ", "", "pau"},
    {"", "-", "", ""},
    {".", "'S", "", "z"},
    {"#:.E", "'S", "", "z"},
    {"#", "'S", "", "z"},
    {"", "'", "", ""},
    {"", ",", "", "pau"},
    {"", ".", "", "pau"},
    {"", "!", "", "pau"},
    {"", "?", "", "pau"},
    {"", ":", "", "pau"},
    {"", ";", "", "pau"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_a[] = {
    {"", "A", " ", "ax"},
    {" ", "ARE", " ", "aa r"},
    {" ", "AR", "O", "ax r"},
    {"", "AR", "#", "eh r"},
    {"^", "AS", "#", "ey s"},
    {"", "A", "WA", "ax"},
    {"", "AW", "", "ao"},
    {" :", "ANY", "", "eh n iy"},
    {"", "A", "^+#", "ey"},
    {"#:", "ALLY", "", "ax l iy"},
    {" ", "AL", "#", "ax l"},
    {"", "AGAIN", "", "ax g eh n"},
    {"#:", "AG", "E", "ih jh"},
    {"", "A", "^+:#", "ae"},
    {" :", "A", "^+ ", "ey"},
    {"", "A", "^%", "ey"},
    {" ", "ARR", "", "ax r"},
    {"", "ARR", "", "ae r"},
    {" :", "AR", " ", "aa r"},
    {"", "AR", " ", "er"},
    {"", "AR", "", "aa r"},
    {"", "AIR", "", "eh r"},
    {"", "AI", "", "ey"},
    {"", "AY", "", "ey"},
    {"", "AU", "", "ao"},
    {"#:", "AL", " ", "ax l"},
    {"#:", "ALS", " ", "ax l z"},
    {"", "ALK", "", "ao k"},
    {"", "AL", "^", "ao l"},
    {" :", "ABLE", "", "ey b ax l"},
    {"", "ABLE", "", "ax b ax l"},
    {"", "ANG", "+", "ey n jh"},
    {"", "A", "", "ae"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_b[] = {
    {" ", "BE", "^#", "b ih"},
    {"", "BEING", "", "b iy ih ng"},
    {" ", "BOTH", " ", "b ow th"},
    {" ", "BUS", "#", "b ih z"},
    {"", "BUIL", "", "b ih l"},
    {"", "B", "", "b"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_c[] = {
    {" ", "CH", "^", "k"},
    {"^E", "CH", "", "k"},
    {"", "CH", "", "ch"},
    {" S", "CI", "#", "s ay"},
    {"", "CI", "A", "sh"},
    {"", "CI", "O", "sh"},
    {"", "CI", "EN", "sh"},
    {"", "C", "+", "s"},
    {"", "CK", "", "k"},
    {"", "COM", "%", "k ah m"},
    {"", "C", "", "k"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_d[] = {
    {"#:", "DED", " ", "d ih d"},
    {".E", "D", " ", "d"},
    {"#:^E", "D", " ", "t"},
    {" ", "DE", "^#", "d ih"},
    {" ", "DO", " ", "d uw"},
    {" ", "DOES", "", "d ah z"},
    {" ", "DOING", "", "d uw ih ng"},
    {" ", "DOW", "", "d aw"},
    {"", "DU", "A", "jh uw"},
    {"", "D", "", "d"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_e[] = {
    {"#:", "E", " ", ""},
    {"':^", "E", " ", ""},
    {" :", "E", " ", "iy"},
    {"#", "ED", " ", "d"},
    {"#:", "E", "D ", ""},
    {"", "EV", "ER", "eh v"},
    {"", "E", "^%", "iy"},
    {"", "ERI", "#", "iy r iy"},
    {"", "ERI", "", "eh r ih"},
    {"#:", "ER", "#", "er"},
    {"", "ER", "#", "eh r"},
    {"", "ER", "", "er"},
    {" ", "EVEN", "", "iy v eh n"},
    {"#:", "E", "W", ""},
    {"T", "EW", "", "uw"},
    {"S", "EW", "", "uw"},
    {"R", "EW", "", "uw"},
    {"D", "EW", "", "uw"},
    {"L", "EW", "", "uw"},
    {"Z", "EW", "", "uw"},
    {"N", "EW", "", "uw"},
    {"J", "EW", "", "uw"},
    {"TH", "EW", "", "uw"},
    {"CH", "EW", "", "uw"},
    {"SH", "EW", "", "uw"},
    {"", "EW", "", "y uw"},
    {"", "E", "O", "iy"},
    {"#:S", "ES", " ", "ih z"},
    {"#:C", "ES", " ", "ih z"},
    {"#:G", "ES", " ", "ih z"},
    {"#:Z", "ES", " ", "ih z"},
    {"#:X", "ES", " ", "ih z"},
    {"#:J", "ES", " ", "ih z"},
    {"#:CH", "ES", " ", "ih z"},
    {"#:SH", "ES", " ", "ih z"},
    {"#:", "E", "S ", ""},
    {"#:", "ELY", " ", "l iy"},
    {"#:", "EMENT", "", "m eh n t"},
    {"", "EFUL", "", "f uh l"},
    {"", "EE", "", "iy"},
    {"", "EARN", "", "er n"},
    {" ", "EAR", "^", "er"},
    {"", "EAD", "", "eh d"},
    {"#:", "EA", " ", "iy ax"},
    {"", "EA", "SU", "eh"},
    {"", "EA", "", "iy"},
    {"", "EIGH", "", "ey"},
    {"", "EI", "", "iy"},
    {" ", "EYE", "", "ay"},
    {"", "EY", "", "iy"},
    {"", "EU", "", "y uw"},
    {"", "E", "", "eh"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_f[] = {
    {"", "FUL", "", "f uh l"},
    {"", "F", "", "f"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_g[] = {
    {"", "GIV", "", "g ih v"},
    {" ", "G", "I^", "g"},
    {"", "GE", "T", "g eh"},
    {"SU", "GGES", "", "g jh eh s"},
    {"", "GG", "", "g"},
    {" B#", "G", "", "g"},
    {"", "G", "+", "jh"},
    {"", "GREAT", "", "g r ey t"},
    {"#", "GH", "", ""},
    {"", "G", "", "g"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_h[] = {
    {" ", "HAV", "", "hh ae v"},
    {" ", "HERE", "", "hh iy r"},
    {" ", "HOUR", "", "aw er"},
    {"", "HOW", "", "hh aw"},
    {"", "H", "#", "hh"},
    {"", "H", "", ""},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_i[] = {
    {" ", "IN", "", "ih n"},
    {" ", "I", " ", "ay"},
    {"", "IN", "D", "ay n"},
    {"", "IER", "", "iy er"},
    {"#:R", "IED", "", "iy d"},
    {"", "IED", " ", "ay d"},
    {"", "IEN", "", "iy eh n"},
    {"", "IE", "T", "ay eh"},
    {" :", "I", "%", "ay"},
    {"", "I", "%", "iy"},
    {"", "IE", "", "iy"},
    {"", "I", "^+:#", "ih"},
    {"", "IR", "#", "ay r"},
    {"", "IZ", "%", "ay z"},
    {"", "IS", "%", "ay z"},
    {"", "I", "D%", "ay"},
    {"+^", "I", "^+", "ih"},
    {"", "I", "T%", "ay"},
    {"#:^", "I", "^+", "ih"},
    {"", "I", "^+", "ay"},
    {"", "IR", "", "er"},
    {"", "IGH", "", "ay"},
    {"", "ILD", "", "ay l d"},
    {"", "IGN", " ", "ay n"},
    {"", "IGN", "^", "ay n"},
    {"", "IGN", "%", "ay n"},
    {"", "IQUE", "", "iy k"},
    {"", "I", "", "ih"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_j[] = {
    {"", "J", "", "jh"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_k[] = {
    {" ", "K", "N", ""},
    {"", "K", "", "k"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_l[] = {
    {"", "LO", "C#", "l ow"},
    {"L", "L", "", ""},
    {"#:^", "L", "%", "ax l"},
    {"", "LEAD", "", "l iy d"},
    {"", "L", "", "l"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_m[] = {
    {"", "MOV", "", "m uw v"},
    {"", "M", "", "m"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_n[] = {
    {"E", "NG", "+", "n jh"},
    {"", "NG", "R", "ng g"},
    {"", "NG", "#", "ng g"},
    {"", "NGL", "%", "ng g ax l"},
    {"", "NG", "", "ng"},
    {"", "NK", "", "ng k"},
    {" ", "NOW", " ", "n aw"},
    {"", "N", "", "n"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_o[] = {
    {"", "OF", " ", "ax v"},
    {"", "OROUGH", "", "er ow"},
    {"#:", "OR", " ", "er"},
    {"#:", "ORS", " ", "er z"},
    {"", "OR", "", "ao r"},
    {" ", "ONE", "", "w ah n"},
    {"", "OW", "", "ow"},
    {" ", "OVER", "", "ow v er"},
    {"", "OV", "", "ah v"},
    {"", "O", "^%", "ow"},
    {"", "O", "^EN", "ow"},
    {"", "O", "^I#", "ow"},
    {"", "OL", "D", "ow l"},
    {"", "OUGHT", "", "ao t"},
    {"", "OUGH", "", "ah f"},
    {" ", "OU", "", "aw"},
    {"H", "OU", "S#", "aw"},
    {"", "OUS", "", "ax s"},
    {"", "OUR", "", "ao r"},
    {"", "OULD", "", "uh d"},
    {"^", "OU", "^L", "ah"},
    {"", "OUP", "", "uw p"},
    {"", "OU", "", "aw"},
    {"", "OY", "", "oy"},
    {"", "OING", "", "ow ih ng"},
    {"", "OI", "", "oy"},
    {"", "OOR", "", "ao r"},
    {"", "OOK", "", "uh k"},
    {"", "OOD", "", "uh d"},
    {"", "OO", "", "uw"},
    {"", "O", "E", "ow"},
    {"", "O", " ", "ow"},
    {"", "OA", "", "ow"},
    {" ", "ONLY", "", "ow n l iy"},
    {" ", "ONCE", "", "w ah n s"},
    {"", "ON'T", "", "ow n t"},
    {"C", "O", "N", "aa"},
    {"", "O", "NG", "ao"},
    {" :^", "O", "N", "ah"},
    {"I", "ON", "", "ax n"},
    {"#:", "ON", " ", "ax n"},
    {"#^", "ON", "", "ax n"},
    {"", "O", "ST ", "ow"},
    {"", "OF", "^", "ao f"},
    {"", "OTHER", "", "ah dh er"},
    {"", "OSS", " ", "ao s"},
    {"#:^", "OM", "", "ah m"},
    {"", "O", "", "aa"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_p[] = {
    {"", "PH", "", "f"},
    {"", "PEOP", "", "p iy p"},
    {"", "POW", "", "p aw"},
    {"", "PUT", " ", "p uh t"},
    {"", "P", "", "p"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_q[] = {
    {"", "QUAR", "", "k w ao r"},
    {"", "QU", "", "k w"},
    {"", "Q", "", "k"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_r[] = {
    {" ", "RE", "^#", "r iy"},
    {"#:^", "RE", " ", "er"},            /* Canadian/British -re: centre, metre */
    {"#:^", "RES", " ", "er z"},
    {"", "R", "", "r"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_s[] = {
    {"", "SH", "", "sh"},
    {"#", "SION", "", "zh ax n"},
    {"", "SOME", "", "s ah m"},
    {"#", "SUR", "#", "zh er"},
    {"", "SUR", "#", "sh er"},
    {"#", "SU", "#", "zh uw"},
    {"#", "SSU", "#", "sh uw"},
    {"#", "SED", " ", "z d"},
    {"#", "S", "#", "z"},
    {"", "SAID", "", "s eh d"},
    {"^", "SION", "", "sh ax n"},
    {"", "S", "S", ""},
    {".", "S", " ", "z"},
    {"#:.E", "S", " ", "z"},
    {"#:^##", "S", " ", "z"},
    {"#:^#", "S", " ", "s"},
    {"U", "S", " ", "s"},
    {" :#", "S", " ", "z"},
    {" ", "SCH", "", "s k"},
    {"", "S", "C+", ""},
    {"#", "SM", "", "z m"},
    {"#", "SN", "'", "z ax n"},
    {"", "S", "", "s"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_t[] = {
    {" ", "THE", " ", "dh ax"},
    {"", "TO", " ", "t uw"},
    {"", "THAT", " ", "dh ae t"},
    {" ", "THIS", " ", "dh ih s"},
    {" ", "THEY", "", "dh ey"},
    {" ", "THERE", "", "dh eh r"},
    {"", "THER", "", "dh er"},
    {"", "THEIR", "", "dh eh r"},
    {" ", "THAN", " ", "dh ae n"},
    {" ", "THEM", " ", "dh eh m"},
    {"", "THESE", " ", "dh iy z"},
    {" ", "THEN", "", "dh eh n"},
    {"", "THROUGH", "", "th r uw"},
    {"", "THOSE", "", "dh ow z"},
    {"", "THOUGH", " ", "dh ow"},
    {" ", "THUS", "", "dh ah s"},
    {"", "TH", "", "th"},
    {"#:", "TED", " ", "t ih d"},
    {"S", "TI", "#N", "ch"},
    {"", "TI", "O", "sh"},
    {"", "TI", "A", "sh"},
    {"", "TIEN", "", "sh ax n"},
    {"", "TUR", "#", "ch er"},
    {"", "TU", "A", "ch uw"},
    {" ", "TWO", "", "t uw"},
    {"", "T", "", "t"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_u[] = {
    {" ", "UN", "I", "y uw n"},
    {" ", "UN", "", "ah n"},
    {" ", "UPON", "", "ax p ao n"},
    {"T", "UR", "#", "uh r"},
    {"S", "UR", "#", "uh r"},
    {"R", "UR", "#", "uh r"},
    {"D", "UR", "#", "uh r"},
    {"L", "UR", "#", "uh r"},
    {"Z", "UR", "#", "uh r"},
    {"N", "UR", "#", "uh r"},
    {"J", "UR", "#", "uh r"},
    {"TH", "UR", "#", "uh r"},
    {"CH", "UR", "#", "uh r"},
    {"SH", "UR", "#", "uh r"},
    {"", "UR", "#", "y uh r"},
    {"", "UR", "", "er"},
    {"", "U", "^ ", "ah"},
    {"", "U", "^^", "ah"},
    {"", "UY", "", "ay"},
    {" G", "U", "#", ""},
    {"G", "U", "%", ""},
    {"G", "U", "#", "w"},
    {"#N", "U", "", "y uw"},
    {"T", "U", "", "uw"},
    {"S", "U", "", "uw"},
    {"R", "U", "", "uw"},
    {"D", "U", "", "uw"},
    {"L", "U", "", "uw"},
    {"Z", "U", "", "uw"},
    {"N", "U", "", "uw"},
    {"J", "U", "", "uw"},
    {"TH", "U", "", "uw"},
    {"CH", "U", "", "uw"},
    {"SH", "U", "", "uw"},
    {"", "U", "", "y uw"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_v[] = {
    {"", "VIEW", "", "v y uw"},
    {"", "V", "", "v"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_w[] = {
    {" ", "WERE", "", "w er"},
    {"", "WA", "S", "w aa"},
    {"", "WA", "T", "w aa"},
    {"", "WHERE", "", "w eh r"},
    {"", "WHAT", "", "w aa t"},
    {"", "WHOL", "", "hh ow l"},
    {"", "WHO", "", "hh uw"},
    {"", "WH", "", "w"},
    {"", "WAR", "", "w ao r"},
    {"", "WOR", "^", "w er"},
    {"", "WR", "", "r"},
    {"", "W", "", "w"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_x[] = {
    {"", "X", "", "k s"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_y[] = {
    {"", "YOUNG", "", "y ah ng"},
    {" ", "YOU", "", "y uw"},
    {" ", "YES", "", "y eh s"},
    {" ", "Y", "", "y"},
    {"#:^", "Y", " ", "iy"},
    {"#:^", "Y", "I", "iy"},
    {" :", "Y", " ", "ay"},
    {" :", "Y", "#", "ay"},
    {" :", "Y", "^+:#", "ih"},
    {" :", "Y", "^#", "ay"},
    {"", "Y", "", "ih"},
    {0, 0, 0, 0}
};

static const struct tts_rule tts_z[] = {
    {"", "Z", "", "z"},
    {0, 0, 0, 0}
};

static const struct tts_rule *const tts_rules[26] = {
    tts_a, tts_b, tts_c, tts_d, tts_e, tts_f, tts_g, tts_h, tts_i, tts_j, tts_k, tts_l, tts_m,
    tts_n, tts_o, tts_p, tts_q, tts_r, tts_s, tts_t, tts_u, tts_v, tts_w, tts_x, tts_y, tts_z
};

#endif
