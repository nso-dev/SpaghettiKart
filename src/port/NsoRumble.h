#pragma once
/* NSO: Rumble Pak events. Mario Kart 64 never supported the Rumble Pak.
 * Event profile after "Mario Kart 64: Shindou Edition Restored" (ReCollect64 rumble patch) by YurtleP,
 * https://romhackplaza.org/romhacks/mario-kart-64-shindou-edition-rumble-pak-nintendo-64-romhack
 * (no license stated; used with credit per Jefferson's ruling). It ships only as a BPS ROM patch, so no
 * code is copied: its list of events (start boost, mushrooms, mini-turbo, ramps, hits, Koopa Troopa
 * Beach sand, 4 players) is followed by NSO's own hooks here. The NSO module (embed/spaghettikart/spaghettimod.cpp) defines
 * NsoRumbleEvent and plays the result on the pad; other builds leave the weak reference unresolved,
 * so nothing happens. Durations are game seconds, so a pulse lasts the same at any FPS. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
void NsoRumbleEvent(int32_t playerId, float level, float seconds) __attribute__((weak));
#ifdef __cplusplus
}
#endif

static inline void nso_rumble(int32_t playerId, float level, float seconds) {
    if (NsoRumbleEvent) NsoRumbleEvent(playerId, level, seconds);
}
