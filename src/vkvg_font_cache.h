// Copyright (c) 2018-2026 Jean-Philippe Bruyère <jp_bruyere@hotmail.com>
//
// This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
#ifndef VKVG_FONT_CACHE_H
#define VKVG_FONT_CACHE_H

// disable warning on iostream functions on windows
#define _CRT_SECURE_NO_WARNINGS

#include "vkvg_internal.h"
#include "vkh_buffer.h"
#include "rwlock.h"

#ifdef VKVG_USE_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SIZES_H
#include FT_MULTIPLE_MASTERS_H
#if defined(VKVG_LCD_FONT_FILTER) && defined(FT_CONFIG_OPTION_SUBPIXEL_RENDERING)
#include <freetype/ftlcdfil.h>
#endif
#define FT_CHECK_RESULT(f)                                                                                             \
    {                                                                                                                  \
        FT_Error res = (f);                                                                                            \
        if (res != 0) {                                                                                                \
            fprintf(stderr, "Fatal : FreeType error is %x in %s at line %d\n", res, __FILE__, __LINE__);               \
            assert(res == 0);                                                                                          \
        }                                                                                                              \
    }
#else
#include "stb_truetype.h"
#endif

#ifdef VKVG_USE_HARFBUZZ
#include <harfbuzz/hb.h>
#if VKVG_USE_FREETYPE
#include <harfbuzz/hb-ft.h>
#endif
#else
#endif

#ifdef VKVG_USE_FONTCONFIG
#include <fontconfig/fontconfig.h>
#endif

#define FONT_PAGE_SIZE          1024
#define FONT_CACHE_INIT_LAYERS  2
#define FONT_FILE_NAME_MAX_SIZE 1024
#define FONT_NAME_MAX_SIZE      128



typedef struct _cache_line_t       *CacheLine;
typedef struct _vkvg_font_buffer_t *FontBuffer;
typedef struct _vkvg_font_face_t   *FontFace;
typedef struct _vkvg_font_size_t   *FontSize;

typedef struct _font_var_t {
    uint32_t    tag;
#ifdef VKVG_USE_HARFBUZZ
    float       value;
#else
    signed long value;
#endif
} font_var_t;

// texture coordinates of one character in font cache array texture.
typedef struct _glyph_ref {
    CacheLine   line;       /* glyph bitmap ref, if null, glyph is not in cache */
    vec2i16     bmpDiff;    /* Difference in pixel between char bitmap top left corner and char glyph*/
    vec4        bounds;     /* normalized float bounds of character bitmap in font cache texture. */
#ifdef VKVG_USE_FREETYPE
    FT_Vector   advance;    /* horizontal or vertical advance */
#else
    vec2 advance;
#endif
} glyph_ref;

// Current location in font cache texture array for new character addition. Each font holds such structure to locate
// where to upload new chars.
typedef struct _cache_line_t {
    uint8_t  pageIdx;  /* Current page number in font cache */
    int      penY;     /* Current Y in cache for next char addition */
    int      height;   /* Height of current line pointed by this structure in pixel */
    FontSize fontSize; /* True after font destroy, may be reused for another font */
} cache_line_t;

DIAGNOSTIC_DISABLE_UNUSED

CTOR_ARRAY(CacheLine)
ARRAY_DEL_ELT(CacheLine)
CTOR_ARRAY(uint64_t)
CTOR_ARRAY(FontSize)
ARRAY_DEL_ELT(FontSize)

typedef struct _cache_page_t {
    array_CacheLine lines;
    float           penY;
    atomic_uint_fast64_t lastUse;
} cache_page_t;

CTOR_ARRAY(cache_page_t)

/* Font identification structure */
typedef struct _vkvg_font_face_t{
    VkvgDevice      dev;        // to access font cache when required
    FontBuffer      fontBuffer;
    array_uint64_t  queryHashes;
    int             faceIndex;
#ifdef VKVG_USE_FREETYPE
    FT_Face         face;     /* FreeType face*/
    signed long*    coords;   /* Active coordinates for variable fonts */
    #ifdef VKVG_USE_HARFBUZZ
    hb_face_t*      hb_face;
    #endif
    unsigned int    numAxis;  /* face axis count */
#else
    stbtt_fontinfo  stbInfo; /* stb_truetype structure */
    int             ascent;  /* unscalled stb font metrics */
    int             descent;
    int             lineGap;
#endif
    array_FontSize  sizes;   /* loaded font size array */
} vkvg_font_face_t;

CTOR_ARRAY(FontFace)
ARRAY_DEL_ELT(FontFace)

typedef struct _vkvg_font_buffer_t {
    uint64_t    fontPathHash;
    size_t      bufferSize;
    unsigned char*  buffer;
#if defined(VKVG_USE_FREETYPE) && defined(VKVG_USE_HARFBUZZ)
    hb_blob_t*      hb_blob;
#endif
    array_FontFace  faces;
} vkvg_font_buffer_t;

CTOR_ARRAY(FontBuffer)
ARRAY_DEL_ELT(FontBuffer)

DIAGNOSTIC_RESTORE_UNUSED

typedef struct _vkvg_font_size_t {
    FontFace        face;
    uint32_t        pxSize;     // self computed pix size from pt with surface dpy used for size matching.
#ifdef VKVG_USE_FREETYPE
    FT_Size         ftSize;   /* FT size rec */
    //font_var_t*     coords;   /* Variable fonts axes coordinates */
    #ifdef VKVG_USE_HARFBUZZ
    hb_font_t*      hb_font;    /* HarfBuzz font instance*/
    #endif
#else
    float           scale;    /* scale factor for the given size */
    int             ascent;   /* scalled stb font metrics */
    int             descent;
    int             lineGap;
#endif
    glyph_ref*      charLookup; /* Lookup table of characteres in cache, if not found, upload is queued*/
    array_CacheLine lines;      /* texture reference where to add new glyph bmp's in cache */
    int             penX;       /* Current X in cache for next char addition */
    float           height;     /* Height in pixel */
} vkvg_font_size_t;

// Font cache global structure, entry point for all font related operations.
typedef struct _font_cache_t {
#ifdef VKVG_USE_FREETYPE
    FT_Library library; /* FreeType library*/
#else
#endif
#ifdef VKVG_USE_FONTCONFIG
    FcConfig*       config;       /* Font config, used to find font files by font names*/
    //FcPattern*      fcPattern;  /* patter used for all Font config queries */
    FcObjectSet*    fcReqElts;    /* Font config requested metadata elements */
#endif

    int             stagingX;     /* x pen in host buffer */
    uint8_t*        hostBuff;     /* host memory where bitmaps are first loaded */

    VkCommandBuffer cmd;          /* vulkan command buffer for font textures upload */
    vkh_buffer_t    buff;         /* stagin buffer */
    VkhImage        texture;      /* 2d array texture used by contexts to draw characteres */

    VkDescriptorPool descriptorPool;
    VkDescriptorSet  dsFont;      /* fonts glyphs texture atlas descriptor set */

    VkFormat        texFormat;    /* Format of the fonts texture array */
    uint32_t        maxPages;     /* Max array layer count for texture cache*/
    uint8_t         texPixelSize; /* Size in byte of a single pixel in a font texture */
    VkFence         uploadFence;  /* Signaled when upload is finished */
    rwlock_t*       rwlock;       /* font cache global rw lock, used only if device is in thread aware mode
                                     (see: vkvg_device_set_thread_aware) */
    FontSize        activeSize;   /* if not null, that size uniquely holds write lock */

    array_FontBuffer     fontBuffers;
    array_cache_page_t   texPages;
    atomic_uint_fast64_t tick;    /* page age tick */
} font_cache_t;

vkvg_inline const char* get_face_family_name (FontFace face) {
#ifdef VKVG_USE_FREETYPE
    return face->face->family_name;
#else
    int length = 0;
    const char *name_ptr = stbtt_GetFontNameString(&face->stbInfo, &length, 1, 0, 0, 1);
    return name_ptr;
#endif
}
void _fonts_cache_create(VkvgDevice dev, const char *fontDirs, uint32_t maxCachePages);
void _font_cache_destroy(VkvgDevice dev);
bool _font_cache_load_font_file_in_memory(vkvg_font_face_t* fontId);
void _font_cache_show_text(VkvgContext ctx, const char* text);
void _font_cache_text_extents(VkvgContext ctx, const char* text, int length, vkvg_text_extents_t* extents);
void _font_cache_font_extents(VkvgContext ctx, vkvg_font_extents_t* extents);
void _font_cache_update_context_descset(VkvgContext ctx);

static inline void _font_cache_touch_page(font_cache_t *cache, cache_page_t *page) {
    uint64_t now = atomic_fetch_add_explicit(&cache->tick, 1, memory_order_relaxed) + 1;
    atomic_store_explicit(&page->lastUse, now, memory_order_relaxed);
}

glyph_ref get_cached_glyph (VkvgDevice dev, FontSize font, uint32_t gIndex);
glyph_ref _put_glyph_in_cache(VkvgDevice dev, FontSize font, uint32_t gindex);
void _flush_chars_to_tex(FontSize f);

bool try_create_font_face_from_path (VkvgDevice dev, const char *fontFile, int faceIndex, FontFace *const face);
bool try_get_or_create_font_face_from_query (VkvgDevice dev, const char* queryString, FontFace *const face,
                                            font_var_t** pCoords);
bool try_get_or_create_font_size (VkvgContext ctx, VkvgFont font);
void _font_size_destroy (FontSize font);
#endif
