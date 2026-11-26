// Copyright (c) 2018-2026 Jean-Philippe Bruyère <jp_bruyere@hotmail.com>
//
// This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
#include "vkvg_text.h"
#include "vkvg_context_internal.h"
#include "vkvg_device_internal.h"
#include "vkvg_surface_internal.h"

#include "vkh.h"

#include <stdlib.h>
#include <locale.h>
#include <string.h>
#include <wchar.h>
#include <time.h>

#ifdef VKVG_USE_HARFBUZZ
// Get harfBuzz buffer for provided text.
hb_buffer_t* _get_hb_buffer(VkvgText textRun, const char* text, int length) {
    FontSize font = textRun->font;
    hb_buffer_t* buf = hb_buffer_create();
    hb_buffer_add_utf8 (buf, text, length, 0, length);
    hb_buffer_guess_segment_properties (buf);

    if (textRun->direction == VKVG_VERTICAL)
        hb_buffer_set_direction(buf, HB_DIRECTION_TTB);

    hb_shape(font->hb_font, buf, NULL, 0);

    if (hb_buffer_get_content_type(buf) != HB_BUFFER_CONTENT_TYPE_GLYPHS) {
        LOGW("HarfBuzz shaping failed: Buffer was not converted to glyphs.\n");
    }
    return buf;
}
#endif
// compute text extends for provided string.
void _font_cache_text_extents(VkvgContext ctx, const char* text, int length, vkvg_text_extents_t* extents) {
    if (text == NULL) {
        memset(extents, 0, sizeof(vkvg_text_extents_t));
        return;
    }

    vkvg_text_run_t tr = {0};
    text_run_init(&tr, ctx, text, length);

    if (ctx->status)
        return;

    *extents = tr.extents;

    text_run_term(&tr);
}
// text is expected as utf8 encoded
void _font_cache_show_text(VkvgContext ctx, const char* text) {
    vkvg_text_run_t tr = {0};
    text_run_init(&tr, ctx, text, -1);

    if (ctx->status)
        return;

    text_run_render(&tr, ctx);
    text_run_term(&tr);
    //_show_texture(ctx); return;
}
vkvg_font_extents_t _get_text_font_extents(VkvgText tr) {
    vkvg_font_extents_t extents = {0};
#ifdef VKVG_USE_FREETYPE
    FT_Size_Metrics* metrics = &tr->font->ftSize->metrics;
    extents.ascent  = (float)metrics->ascender / 64.f;
    extents.descent = -(float)metrics->descender / 64.f;
    extents.height  = (float)metrics->height / 64.f;
    if (tr->direction == VKVG_HORIZONTAL)
        extents.max_x_advance = (float)metrics->max_advance/ 64.f;
    else
        extents.max_y_advance = (float)metrics->max_advance / 64.f;
#else
    extents.ascent  = font->ascent;
    extents.descent = font->descent;
    extents.height = font->ascent - font->descent + font->lineGap;
    extents.max_x_advance = 0; // TODO
    extents.max_y_advance = 0;
#endif
    return extents;
}
// if length is < 0, text must be null terminated, else it contains glyph count
void text_run_init(VkvgText textRun, VkvgContext ctx, const char* text, int length) {
    VkvgFont font = ctx->currentFont;
    try_get_or_create_font_size(ctx, font);

    textRun->font = font->curSize;
    textRun->hasScale = font->hasScale;
    textRun->scale = font->scale;
    textRun->direction = ctx->textDirection;

    //_font_lock_size(textRun->font);

#if defined(VKVG_USE_HARFBUZZ)
    textRun->hbBuf  = _get_hb_buffer(textRun, text, length);
    textRun->glyphs = hb_buffer_get_glyph_positions(textRun->hbBuf, &textRun->glyph_count);
#else

    size_t wsize;
    if (length < 0)
        wsize = mbstowcs(NULL, text, 0);
    else
        wsize = (size_t)length;
    wchar_t* tmp         = (wchar_t*)malloc((wsize + 1) * sizeof(wchar_t));
    textRun->glyph_count = mbstowcs(tmp, text, wsize);
    textRun->glyphs      = (vkvg_glyph_info_t*)malloc(textRun->glyph_count * sizeof(vkvg_glyph_info_t));
    for (unsigned int i = 0; i < textRun->glyph_count; i++) {
#ifdef VKVG_USE_FREETYPE
        uint32_t gIndex = FT_Get_Char_Index(textRun->font->face->face, tmp[i]);
#else
        uint32_t gIndex = stbtt_FindGlyphIndex(&textRun->font->face->stbInfo, tmp[i]);
#endif
        glyph_ref cr = get_cached_glyph(textRun->font->dev, textRun->font, gIndex);
        textRun->glyphs[i].codepoint = gIndex;
        textRun->glyphs[i].x_advance = cr.advance.x;
        textRun->glyphs[i].y_advance = cr.advance.y;
        textRun->glyphs[i].x_offset  = 0;
        textRun->glyphs[i].y_offset  = 0;
        /*textRun->glyphs[i].x_offset	 = cr->bmpDiff.x;
        textRun->glyphs[i].y_offset	 = cr->bmpDiff.y;*/
    }
    free(tmp);
#endif

    float string_width_in_pixels = 0;
    for (uint32_t i = 0; i < textRun->glyph_count; ++i)
        string_width_in_pixels += (float)(textRun->glyphs[i].x_advance >> 6);
#ifdef VKVG_USE_FREETYPE
    FT_Size_Metrics* metrics = &textRun->font->ftSize->metrics;
    textRun->extents.height  = (float)metrics->height / 64.f;
#else
    textRun->extents.height = textRun->font->ascent - textRun->font->descent + textRun->font->lineGap;
#endif
    textRun->extents.x_advance = string_width_in_pixels;
    if (textRun->glyph_count > 0) {
        textRun->extents.y_advance = (float)textRun->glyphs[textRun->glyph_count - 1].y_advance / 64.f;
        textRun->extents.x_bearing = -(float)textRun->glyphs[0].x_offset / 64.f;
        textRun->extents.y_bearing = -(float)textRun->glyphs[0].y_offset / 64.f;
    }

    textRun->extents.width = textRun->extents.x_advance;
}
void text_run_term(VkvgText textRun) {
#ifdef VKVG_USE_HARFBUZZ
    hb_buffer_destroy(textRun->hbBuf);
#else
    if (textRun->glyph_count > 0)
        free(textRun->glyphs);
#endif
    //vkvg_font_destroy(textRun->font);
}

#define IS_NOT_NULL(f) fabs(f) > 0.0001f

void text_run_render(VkvgText tr, VkvgContext ctx) {
    LOG (VKVG_LOG_FONT, "render text\n");
    unsigned int glyph_count;
#ifdef VKVG_USE_HARFBUZZ
    hb_glyph_info_t* glyph_info = hb_buffer_get_glyph_infos(tr->hbBuf, &glyph_count);
#else
    vkvg_glyph_info_t* glyph_info = tr->glyphs;
    glyph_count                   = tr->glyph_count;
#endif
    FontSize f = tr->font;
    Vertex v   = {{0}, ctx->curColor, {0, 0, -1}};
    vec2   pen = {0, 0};

    if (!_current_path_is_empty(ctx))
        pen = _get_current_position(ctx);

    vkvg_matrix_t savedMat = ctx->pushConsts.mat;
    if (tr->hasScale) {
        LOG (VKVG_LOG_FONT, "render text with scale\n");
        _emit_draw_cmd_undrawn_vertices(ctx);
        float sx, sy;
        vkvg_matrix_get_scale(&ctx->pushConsts.mat, &sx, &sy);
        if (IS_NOT_NULL(sx)) {
            ctx->pushConsts.mat.xx /= sx;
            ctx->pushConsts.mat.xy /= sx;
        }
        if (IS_NOT_NULL(sy)) {
            ctx->pushConsts.mat.yx /= sy;
            ctx->pushConsts.mat.yy /= sy;
        }
        _set_mat_inv_and_dirty_state(ctx);
        _ensure_renderpass_is_started(ctx);
        vkvg_matrix_transform_point(&savedMat, &pen.x, &pen.y);
    }

    VkvgDevice dev = tr->font->face->dev;
    if (dev->threadAware)
        rwlock_rdlock(dev->fontCache->rwlock);

    for (uint32_t i = 0; i < glyph_count; ++i) {
        glyph_ref cr = get_cached_glyph(dev, f, glyph_info[i].codepoint);

        if (vkvg_unlikely (!cr.line))
            break;

        vec2  p0       = {pen.x + cr.bmpDiff.x + (tr->glyphs[i].x_offset >> 6),
                          pen.y - cr.bmpDiff.y + (tr->glyphs[i].y_offset >> 6)};
        v.pos          = p0;

        VKVG_IBO_INDEX_TYPE firstIdx = (VKVG_IBO_INDEX_TYPE)(ctx->vertCount - ctx->curVertOffset);

        CacheLine l = cr.line;
        float uvY = (float)l->penY;

        _font_cache_touch_page(dev->fontCache, &dev->fontCache->texPages.elements[l->pageIdx]);

        v.uv.x = cr.bounds.x;
        v.uv.y = uvY; // + cr.bounds.y
        v.uv.z = l->pageIdx;
        _add_vertex(ctx, v);

        v.pos.y += cr.bounds.height;
        v.uv.y += cr.bounds.height;
        _add_vertex(ctx, v);

        v.pos.x += cr.bounds.width;
        v.pos.y = p0.y;
        v.uv.x += cr.bounds.width;
        v.uv.y = uvY; // + cr.bounds.y;
        _add_vertex(ctx, v);

        v.pos.y += cr.bounds.height;
        v.uv.y += cr.bounds.height;
        _add_vertex(ctx, v);

        _add_tri_indices_for_rect(ctx, firstIdx);

        pen.x += (tr->glyphs[i].x_advance >> 6);
        pen.y -= (tr->glyphs[i].y_advance >> 6);
    }

    _finish_path(ctx);
    _add_point(ctx, pen.x, pen.y);
    _flush_chars_to_tex(tr->font);

    if (dev->threadAware) {
        //if active size, holds write lock
        if (dev->fontCache->activeSize == f) {
            dev->fontCache->activeSize = NULL;
            rwlock_wrunlock(dev->fontCache->rwlock);
        } else {
            rwlock_rdunlock(dev->fontCache->rwlock);
        }
    }

    /*if (ctx->fontCacheImg != ctx->dev->fontCache->texture) {
        vkvg_flush(ctx);
        _font_cache_update_context_descset(ctx);
    }*/
    if (tr->hasScale) {
        _emit_draw_cmd_undrawn_vertices(ctx);
        ctx->pushConsts.mat = savedMat;
        _set_mat_inv_and_dirty_state(ctx);
    }
}
static inline vec2 _rotate_around_point (vec2 p0, vec2 p1, float alpha) {
    float dx = p1.x - p0.x;
    float dy = p1.y - p0.y;
    return (vec2) {
        p0.x + dx * cos(alpha) - dy * sin(alpha),
        p0.y + dx * sin(alpha) + dy * cos(alpha)
    };
}
void text_run_render_on_path(VkvgText tr, VkvgContext ctx, float offsetX, float offsetY) {
    LOG (VKVG_LOG_FONT, "render text on path\n");

    _finish_path(ctx);
    if (!ctx->pathPtr) //no path
        return;

    unsigned int glyph_count;
#ifdef VKVG_USE_HARFBUZZ
    hb_glyph_info_t* glyph_info = hb_buffer_get_glyph_infos(tr->hbBuf, &glyph_count);
#else
    vkvg_glyph_info_t* glyph_info = tr->glyphs;
    glyph_count                   = tr->glyph_count;
#endif

    vkvg_matrix_t savedMat = ctx->pushConsts.mat;

    float sx = 1, sy = 1;
    if (tr->hasScale) {
        LOG (VKVG_LOG_FONT, "render text on path with scale\n");
        _emit_draw_cmd_undrawn_vertices(ctx);
        vkvg_matrix_get_scale(&ctx->pushConsts.mat, &sx, &sy);
        if (IS_NOT_NULL(sx)) {
            ctx->pushConsts.mat.xx /= sx;
            ctx->pushConsts.mat.xy /= sx;
        }
        if (IS_NOT_NULL(sy)) {
            ctx->pushConsts.mat.yx /= sy;
            ctx->pushConsts.mat.yy /= sy;
        }
        _set_mat_inv_and_dirty_state(ctx);
    }
    _ensure_renderpass_is_started(ctx);

    VkvgDevice dev = tr->font->face->dev;
    if (dev->threadAware)
        rwlock_rdlock(dev->fontCache->rwlock);

    FontSize f = tr->font;
    Vertex v   = {{0}, ctx->curColor, {0, 0, -1}};

    uint32_t ptrPath    = 0;
    uint32_t firstPtIdx = 0;
    uint32_t pathPointCount = ctx->pathes[ptrPath] & PATH_ELT_MASK;
    uint32_t ptrPt = 0;
    vec2 vSeg = {0};
    float segLen = 0;
    float accLen = 0;
    float txtAdvance = offsetX;


    vec2 p0 = ctx->points[ptrPt];
    p0.x *= sx;
    p0.y *= sy;
    //vkvg_matrix_transform_point(&savedMat, &p0.x, &p0.y);
    vec2 curPt = p0;
    vec2 nextPt = {0};
    vec2 pen = p0;

    for (uint32_t i = 0; i < glyph_count; ++i) {
        glyph_ref cr = get_cached_glyph(dev, f, glyph_info[i].codepoint);

        float glyphAdv =  (float)(tr->glyphs[i].x_advance >> 6);
        float halfGlyphW = glyphAdv * 0.5f;

        if (txtAdvance + halfGlyphW >= accLen + segLen) {
            while (ptrPath < ctx->pathPtr) {
                if (ptrPt < pathPointCount - 1) {
                    nextPt = ctx->points[ptrPt + 1];
                    nextPt.x *= sx;
                    nextPt.y *= sy;
                    vSeg = vec2_sub(nextPt, curPt);
                    segLen = vec2_length(vSeg);
                    if (txtAdvance + glyphAdv * 0.5f < accLen + segLen) {
                        break;
                    }
                    accLen += segLen;
                    ptrPt++;
                    curPt = nextPt;
                    firstPtIdx += pathPointCount;
                } else {
                    if (_path_has_curves(ctx, ptrPath)) {
                        // skip segments lengths used in stroke
                        ptrPath++;
                        uint32_t totPts = 0;
                        while (totPts < pathPointCount)
                            totPts += (ctx->pathes[ptrPath++] & PATH_ELT_MASK);
                    } else
                        ptrPath++;

                    pathPointCount = ctx->pathes[ptrPath] & PATH_ELT_MASK;
                    ptrPt = firstPtIdx;
                }
            }
        }

        float curOffset = txtAdvance - accLen + halfGlyphW;
        vec2 vP = vec2_sub(curPt, p0);
        vec2 vGlyphCenter = vec2_add(vP, vec2_mult_s(vSeg, (curOffset / segLen)));

        pen = vec2_add(p0, vGlyphCenter);

        vec2 pt = {pen.x - halfGlyphW + cr.bmpDiff.x + (tr->glyphs[i].x_offset >> 6),
                   pen.y - cr.bmpDiff.y + (tr->glyphs[i].y_offset >> 6) + offsetY * sy};


        float alpha = atan2(vSeg.y, vSeg.x);

        vec2 vpos = pt;
        v.pos = _rotate_around_point(pen, vpos, alpha);

        VKVG_IBO_INDEX_TYPE firstIdx = (VKVG_IBO_INDEX_TYPE)(ctx->vertCount - ctx->curVertOffset);

        CacheLine l = cr.line;
        float uvY = (float)l->penY;

        v.uv.x = cr.bounds.x;
        v.uv.y = uvY; // + cr.bounds.y
        v.uv.z = l->pageIdx;
        _add_vertex(ctx, v);

        vpos.y += cr.bounds.height;
        v.pos = _rotate_around_point(pen, vpos, alpha);
        v.uv.y += cr.bounds.height;
        _add_vertex(ctx, v);

        vpos.x += cr.bounds.width;
        vpos.y = pt.y;
        v.pos = _rotate_around_point(pen, vpos, alpha);
        v.uv.x += cr.bounds.width;
        v.uv.y = uvY; // + cr.bounds.y;
        _add_vertex(ctx, v);

        vpos.y += cr.bounds.height;
        v.pos = _rotate_around_point(pen, vpos, alpha);
        v.uv.y += cr.bounds.height;
        _add_vertex(ctx, v);

        _add_tri_indices_for_rect(ctx, firstIdx);

        txtAdvance += glyphAdv;
    }


    _finish_path(ctx);
    _add_point(ctx, pen.x, pen.y);
    _flush_chars_to_tex(tr->font);

    if (dev->threadAware) {
        //if active size, holds write lock
        if (dev->fontCache->activeSize == f) {
            dev->fontCache->activeSize = NULL;
            rwlock_wrunlock(dev->fontCache->rwlock);
        } else {
            rwlock_rdunlock(dev->fontCache->rwlock);
        }
    }

    /*if (ctx->fontCacheImg != ctx->dev->fontCache->texture) {
        vkvg_flush(ctx);
        _font_cache_update_context_descset(ctx);
    }*/
    if (tr->hasScale) {
        _emit_draw_cmd_undrawn_vertices(ctx);
        ctx->pushConsts.mat = savedMat;
        _set_mat_inv_and_dirty_state(ctx);
    }
}

VkvgText vkvg_text_create(VkvgContext ctx, const char* text) {
    if (vkvg_status(ctx) || vkvg_font_status(ctx->currentFont))
        return NULL;
    VkvgText tr = (vkvg_text_run_t*)calloc(1, sizeof(vkvg_text_run_t));
    if (!tr) {
        LOGE("vkvg_text_create error, no memory\n");
        return NULL;
    }
    text_run_init(tr, ctx, text, -1);
    return tr;
}
VkvgText vkvg_text_create_with_length(VkvgContext ctx, const char* text, uint32_t length) {
    if (vkvg_status(ctx) || vkvg_font_status(ctx->currentFont))
        return NULL;
    VkvgText tr = (vkvg_text_run_t*)calloc(1, sizeof(vkvg_text_run_t));
    if (!tr) {
        LOGE("vkvg_text_create error, no memory\n");
        return NULL;
    }
    text_run_init(tr, ctx, text, length);
    return tr;
}
uint32_t vkvg_text_get_glyph_count(VkvgText textRun) {
    return textRun ? textRun->glyph_count : 0;
}
vkvg_glyph_info_t vkvg_text_get_glyph_position(VkvgText textRun, uint32_t index) {
    if (!textRun || index >= textRun->glyph_count) {
        return (vkvg_glyph_info_t){0};
    }
#if VKVG_USE_HARFBUZZ
    vkvg_glyph_info_t* tmp = (vkvg_glyph_info_t*)&textRun->glyphs[index];
    return *tmp;
#else
    return textRun->glyphs[index];
#endif
}
void vkvg_text_destroy(VkvgText textRun) {
    if (!textRun)
        return;
    text_run_term(textRun);
    free(textRun);
}
void vkvg_text_render(VkvgContext ctx, VkvgText textRun) {
    if (vkvg_status(ctx) || !textRun) {
        LOGW ("render text failed\n");
        return;
    }
    text_run_render(textRun, ctx);
}
void vkvg_text_render_on_path(VkvgContext ctx, VkvgText textRun, float offsetX, float offsetY, bool preservePath) {
    if (vkvg_status(ctx) || !textRun) {
        LOGW ("render text on path failed\n");
        return;
    }
    text_run_render_on_path(textRun, ctx, offsetX, offsetY);
    if (!preservePath)
        _clear_path(ctx);
}
void vkvg_text_get_extents(VkvgText textRun, vkvg_text_extents_t* extents) {
    *extents = textRun->extents;
}

