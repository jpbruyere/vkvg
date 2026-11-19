// Copyright (c) 2018-2026 Jean-Philippe Bruyère <jp_bruyere@hotmail.com>
//
// This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
#ifndef VKVG_FONTS_H
#define VKVG_FONTS_H

#include "vkvg_font_cache.h"

DIAGNOSTIC_DISABLE_UNUSED

CTOR_ARRAY(VkvgFont)
ARRAY_DEL_ELT(VkvgFont)

DIAGNOSTIC_RESTORE_UNUSED

typedef struct _vkvg_font_t {
    vkvg_status_t   status;
    atomic_int      references; // reference count

    FontFace        face;
    VkvgDevice      dev;        // to access font cache when required
#ifdef VKVG_USE_FREETYPE
    FT_F26Dot6      ptSize;     /* Font size in Point as fixed float 26.6 */
    //font_var_t*     coords;     // font variation coordinates
#else
    float           charSize; /* Font size in pixel */
    float           scale;    /* scale factor for the given size */
    int             ascent;   /* unscalled stb font metrics */
    int             descent;
    int             lineGap;
#endif
    FontSize          curSize;
    bool              hasScale;
    float             scale;
} vkvg_font_t;


glyph_ref get_cached_glyph (VkvgDevice dev, FontSize font, uint32_t gIndex);
glyph_ref _put_glyph_in_cache(VkvgDevice dev, FontSize font, uint32_t gindex);
void _flush_chars_to_tex(FontSize f);

bool try_get_or_create_font_size (VkvgContext ctx, VkvgFont font);
void _font_size_destroy (FontSize font);
#endif
