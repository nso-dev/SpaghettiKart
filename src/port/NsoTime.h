#pragma once
/* NSO: the game runs at the FPS setting (real frames, no interpolation). Code that counts frames
 * (menu timers, fades, intro, animations) steps by game time instead: gGameTimeScale is the share of
 * a 30 Hz frame this frame is (30 / FPS; 1 at 30 FPS, where nothing changes).
 * NSO_TADD: an integer timer; the fractional rest is kept per variable, so a ++ timer still takes
 *           every value (0, 0, 1, 1, 2... at 60 FPS) and == checks keep working.
 * NSO_TADDF: a float timer or animation, scaled directly. */
#include <libultraship.h>

#ifdef __cplusplus
extern "C" {
#endif
extern f32 gGameTimeScale;
s32 nso_time_step(const void* key, s32 step);
#ifdef __cplusplus
}
#endif

#define NSO_TADD(lv, k) ((lv) += (__typeof__(lv)) nso_time_step(&(lv), (s32) (k)))
#define NSO_TADDF(lv, k) ((lv) += (k) * gGameTimeScale)
/* NSO_TICK: a ++ timer that also says whether it moved this frame, for == / % checks that must fire
 * once per value (at 60 FPS a value lasts two frames). */
#define NSO_TICK(lv) (nso_time_step(&(lv), 1) ? ((lv)++, 1) : 0)
