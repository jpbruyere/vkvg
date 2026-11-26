// Copyright (c) 2018-2026 Jean-Philippe Bruyère <jp_bruyere@hotmail.com>
//
// This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
#include "vkvg_fonts.h"

static float defaultFontSizePT = 12.f;

void* vkvg_font_get_face(VkvgFont font) {
#ifdef VKVG_USE_FREETYPE
    return font->face->face;
#else
    return &font->face->stbInfo;
#endif
}

VkvgFont _create_font (VkvgDevice dev, FontFace face, float pointSize, font_var_t* coords) {
    VkvgFont font = (VkvgFont)calloc(1, sizeof(vkvg_font_t));
    if (!font) {
        LOGE("Create font failed, no memory\n");
        return (VkvgFont)&_vkvg_status_no_memory;
    }

    font->face = face;
    font->dev = dev;
    font->ptSize = (uint32_t)(pointSize * 64.f);

    vkvg_device_reference(font->dev);

    LOG(VKVG_LOG_FONT, "Font Create: %s\n", get_face_family_name(font->face));

    atomic_init(&font->references, 1);
    return font;
}

VkvgFont vkvg_font_create_from_file (VkvgDevice dev, const char* fontFilePath, int faceIndex) {
    FontFace face = NULL;
    if (!try_create_font_face_from_path(dev, fontFilePath, faceIndex, &face) || !face) {
        return NULL;
    }
    return _create_font(dev, face, defaultFontSizePT, NULL);
}
VkvgFont vkvg_font_create (VkvgDevice dev, const char* query) {
    VkvgFont font = NULL;
    FontFace face = NULL;
    font_var_t* coords = NULL;
    unsigned int numAxis = 0;
    if (try_get_or_create_font_face_from_query(dev, query, &face, &coords)) {
        /*if (try_get_font_size(face, pt26_6, coords, &font)) {
            vkvg_font_reference(font);
            return font;
        }*/
    }
    if (!face)
        return NULL;

    return _create_font(dev, face, defaultFontSizePT, coords);
}
VkvgFont vkvg_font_reference(VkvgFont font) {
    if (!vkvg_font_status(font))
        atomic_fetch_add_explicit(&font->references, 1, memory_order_relaxed);
    return font;
}
uint32_t vkvg_font_get_reference_count(VkvgFont font) {
    if (vkvg_font_status(font))
        return 0;
    return atomic_load_explicit(&font->references, memory_order_relaxed);
}
vkvg_status_t vkvg_font_status(VkvgFont font) { return !font ? VKVG_STATUS_NULL_POINTER : font->status; }
void vkvg_font_destroy(VkvgFont font) {
    if (vkvg_font_status(font))
        return;
    if (atomic_fetch_sub_explicit(&font->references, 1, memory_order_acq_rel) != 1)
        return;
    LOG(VKVG_LOG_FONT, "Font destroy: %s\n", get_face_family_name(font->face));

    vkvg_device_destroy(font->dev);
    free(font);
    font = NULL;
}
void vkvg_font_set_size (VkvgFont font, float pointSize) {
    if (vkvg_font_status(font))
        return;
    font->ptSize = (uint32_t)(pointSize * 64.f);
    LOG(VKVG_LOG_FONT, "Set Font size: %f -> %s\n", pointSize, get_face_family_name(font->face));
    //TODO:curSize handling
    font->curSize = NULL;
    font->scale = 1.0f;
    font->hasScale = false;
}
float vkvg_font_get_size (VkvgFont font) {
    if (vkvg_font_status(font))
        return defaultFontSizePT;
    return (float)font->ptSize / 64.f;
}