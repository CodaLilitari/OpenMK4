/* The glow that explosions and projectiles throw on the scene: a colour, and the place it comes from.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "game.h"

static constexpr uint32_t NEUTRAL = 0x8000, BRIGHTEST = 0xFE00;      /* 256 to a step of an ordinary 8-bit colour */

struct glow {
    struct { uint16_t is, unused; } red, green, blue;
    struct vector position;
};
#define the_glow GLOBAL(struct glow, 0x00AB2D04u)

static uint16_t brighter(uint16_t now, uint32_t by) {
    uint32_t sum = now + by;
    return (uint16_t)(sum > BRIGHTEST ? BRIGHTEST : sum);
}

/* Adds a colour given as RRGGBB, that many times. It then comes from nowhere in particular. */
void glow_add_times(uint32_t colour, uint32_t times) {
    struct glow *glow = &the_glow;
    glow->red.is = brighter(glow->red.is, times * (uint32_t)((int32_t)colour >> 16));
    glow->green.is = brighter(glow->green.is, times * (colour >> 8 & 0xFF));
    glow->blue.is = brighter(glow->blue.is, times * (colour & 0xFF));
    glow->position = vector{0, 0, 0};
}

void glow_add(uint32_t colour) { glow_add_times(colour, 256); }
PORT(00404cc0) { glow_add(c->argument[0]); }
PORT(00404d50) { glow_add_times(c->argument[0], R0); }

/* The glow comes from an object. */
void glow_from(ref object) {
    if (object) the_glow.position = VIEW(struct object, object)->position;
}
PORT(00404df0) { glow_from(c->argument[0]); }

void glow_reset(void) {
    struct glow *glow = &the_glow;
    glow->position = vector{0, 0, 0};
    glow->red.is = glow->green.is = glow->blue.is = NEUTRAL;
}
PORT(00404e20) { glow_reset(); }

/* ---- the lights: objects that are not drawn ----------------------------------------------------------------- */

static void light_show(ref light, uint32_t kind, fixed brightness, struct vector position) {
    struct object *o = OBJECT(light);
    o->brightness = brightness;
    o->kind = kind;
    o->position = position;
    AR0 = light;
    object_show(drawn_fe1c, light);
}

/* The scene's two, from both sides, and the one for effects. Those that are there stay as they are. */
void lights_init(void) {
    R0 = light_1;
    if (!light_1) {
        light_1 = object_create();
        OBJECT(light_1)->flags |= 8;
        light_show(light_1, 17, 0.9_f, vector{-0.31_f, -2.0_f, -0.32_f});
    }
    R0 = light_2;
    if (!light_2) {
        light_2 = object_create();
        OBJECT(light_2)->flags |= 8;
        light_show(light_2, 18, 0.9_f, vector{0.31_f, -2.0_f, -0.32_f});
    }
    R0 = effect_light;
    if (!effect_light) {
        effect_light = object_create();
        OBJECT(effect_light)->flags |= 8;
        light_show(effect_light, 19, 0.95_f, vector{-24.0_f, -48.0_f, 0.0_f});
    }
}
PORT(00464340) { lights_init(); }

/* Object AR0 is lit by the effects' light, which stands close behind the camera. */
void lit_from_camera(void) {
    OBJECT(effect_light)->position = vector{0.0_f, 0.0_f, -9.5_f};
    R0 = (-9.5_f).bits;
    OBJECT(AR0)->light = effect_light;
}
PORT(00403c20) { lit_from_camera(); }
void lamp_on(void) { AR0 = effect_light; R0 = OBJECT(AR0)->flags |= 8; }
PORT(00429ee0) { lamp_on(); }

/* ---- shades -------------------------------------------------------------------------------------------- */

/* The part drawn next is as bright as its motion says: 256 is all of the light there is. The PC version works that out and then draws by
 * the other number, so nothing ever fades in it: no smoke, no fire and no beam of light. */
void part_shade(ref motion) {
    int32_t shade = (int32_t)(GLOBAL(uint32_t, 0x00AB2D2Cu) * MOTION(motion)->shade) >> 8;
    shade = shade < 0 ? 0 : shade > 256 ? 256 : shade;
    GLOBAL(int32_t, 0x00AB2D1Cu) = shade;
    GLOBAL(uint32_t, 0x00AB2D20u) = extras.arcade ? (uint32_t)shade : all_light;
}
PORT(004b94c0) { part_shade(AR1); }
