/* TrueType fonts from the disc (95instal\Fonts\*.ttf), drawn the way the original's GDI calls do on an 8-bit
 * screen: CreateFont(-size) makes the em `size` pixels tall, and text is one solid palette colour, no smoothing.
 * Reads head, hhea, OS/2, maxp, cmap (formats 0, 4, 6), hmtx, loca, glyf (simple and composite glyphs). */
#ifndef CF3_TTF_H
#define CF3_TTF_H
#include <stdint.h>
#include "aseq.h"   /* Clip */

typedef struct Font Font;

void ttf_set_dir(const char *fonts_dir);
/* Loads by file stem ("Jackie__") or face name; cached; NULL if missing. */
Font *ttf_get(const char *file_stem);
/* a font from the system's Fonts folder (%WINDIR%\Fonts, or /mnt/c/Windows/Fonts under WSL), e.g. "arial" */
Font *ttf_get_system(const char *file_stem);
int ttf_ascent(Font *f, int px);
int ttf_descent(Font *f, int px);
int ttf_line_height(Font *f, int px);       /* ascent + descent + line gap */
int ttf_text_width(Font *f, int px, const char *text, int n);
/* draws n bytes of text (n < 0: to the end) with the baseline at y */
void ttf_draw(Font *f, int px, uint8_t *fb, int pitch, const Clip *clip, int x, int y, const char *text, int n, uint8_t color);

/* bitmap (NFNT) fonts from Font.dll in the same folder, by resource id (300..304); NULL if missing */
typedef struct Nfnt Nfnt;
Nfnt *nfnt_get(int id);
int nfnt_ascent(const Nfnt *f);
int nfnt_descent(const Nfnt *f);
int nfnt_text_width(const Nfnt *f, const char *text, int n);
/* baseline at y */
void nfnt_draw(const Nfnt *f, uint8_t *fb, int pitch, const Clip *clip, int x, int y, const char *text, int n, uint8_t color);

#endif
