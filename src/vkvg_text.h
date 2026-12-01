// Copyright (c) 2018-2026 Jean-Philippe Bruyère <jp_bruyere@hotmail.com>
//
// This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
#ifndef VKVG_TEXT_H
#define VKVG_TEXT_H

#include "vkvg_fonts.h"

// Precompute everything necessary to measure and draw one line of text, usefull to draw the same text multiple times.
typedef struct _vkvg_text_run_t {
    FontSize                font;           /* vkvg font structure pointer */
    vkvg_direction_t        direction;      /* horizontal or vertical */
    vkvg_text_extents_t     extents;        /* store computed text extends */
    const char*             text;           /* utf8 char array of text*/
    unsigned int            glyph_count;    /* Total glyph count */
#ifdef VKVG_USE_HARFBUZZ
    hb_buffer_t*            hbBuf;          /* HarfBuzz buffer of text */
    hb_glyph_position_t*    glyphs;         /* HarfBuzz computed glyph positions array */
#else
    vkvg_glyph_info_t*      glyphs;         /* computed glyph positions array */
#endif
    bool              hasScale;             //was created with a scale in context
    float             scale;
} vkvg_text_run_t;


void text_run_init(VkvgText textRun, VkvgContext ctx, const char* text, int length);
void text_run_term(VkvgText textRun);
void text_run_render(VkvgText tr, VkvgContext ctx); // Draw text run
void text_run_render_on_path(VkvgText tr, VkvgContext ctx, float offsetX, float offsetY);
#endif
