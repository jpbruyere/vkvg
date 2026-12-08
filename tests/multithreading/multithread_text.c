/*
 * multiple contexts in separate thread on temp surface for each thread
 * guarded blit on final surface.
 */
#include "test.h"
#include THREAD_INCLUDE

#define THREAD_COUNT 16
const char* const fonts[] = {"mono", "droid", "times", "arial", "times:bold"};
static const char* txt = "The quick brown fox jumps over the lazy dog.";

static int    finishedThreadCount = 0;
static mtx_t* pmutex;


int drawTextThread() {
    VkvgSurface s   = vkvg_surface_create(device, test_width, test_height);
    VkvgContext ctx = vkvg_create(s);
    uint32_t fIdx = (uint32_t)(rndf() * 4);
    VkvgFont font = vkvg_font_create(device, fonts[fIdx]);
    vkvg_set_font(ctx, font);
    for (uint32_t i = 0; i < test_size; i++) {
        uint32_t c = (uint32_t)(rndf() * 20) * 2 + 8;
        vkvg_font_set_size(font, c);
        randomize_color(ctx);
        float    x = rndf() * test_width;
        float    y = rndf() * test_height;
        vkvg_move_to(ctx, x, y);
        vkvg_show_text(ctx, txt);
    }
    vkvg_destroy(ctx);
    vkvg_font_destroy(font);

    mtx_lock(pmutex);

    ctx = vkvg_create(surf);
    vkvg_set_source_surface(ctx, s, 0, 0);
    vkvg_paint(ctx);
    vkvg_destroy(ctx);

    finishedThreadCount++;
    mtx_unlock(pmutex);

    vkvg_surface_destroy(s);
    return 0;
}
void multithread_text() {
    vkvg_surface_clear(surf);
    mtx_t mutex;
    pmutex = &mutex;

    thrd_t threads[THREAD_COUNT];

    finishedThreadCount = 0;
    mtx_init(pmutex, mtx_plain);
    for (uint32_t i = 0; i < THREAD_COUNT; i++)
        thrd_create(&threads[i], drawTextThread, NULL);

    const struct timespec ts = {0, 10};
    while (finishedThreadCount < THREAD_COUNT)
        thrd_sleep(&ts, NULL);

    mtx_lock(pmutex);
    mtx_unlock(pmutex);
    mtx_destroy(pmutex);
    pmutex = NULL;
}

int main(int argc, char* argv[]) {
    //vkvg_log_level = VKVG_LOG_THREAD | VKVG_LOG_FONT;
    PERFORM_TEST(multithread_text, argc, argv);
    return 0;
}
