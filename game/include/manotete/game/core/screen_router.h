#ifndef MANO_GAME_CORE_SCREEN_ROUTER_H
#define MANO_GAME_CORE_SCREEN_ROUTER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/hooks.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/core/text_list_types.h"

/// Owns the active screen, its fade and the menu-only black cover.
typedef struct mano_screen_router mano_screen_router_t;

/// Creates a router calling `hooks` for screen transitions.
mano_screen_router_t *mano_screen_router_create(const mano_game_hooks_t *hooks);

/// Releases the router and its transition asset paths. NULL is a no-op.
void mano_screen_router_destroy(mano_screen_router_t *router);

/// Requests a fade to `target`; the switch commits once the cover is opaque.
void mano_screen_router_set_screen(mano_screen_router_t *router,
                                   mano_screen_t target);

/// Draws the current screen through the configured hook.
void mano_screen_router_dispatch(mano_screen_router_t *router);

/// Advances the fade and runs the side effects of the screen it reveals.
/// @param delta Seconds elapsed since the previous frame.
void mano_screen_router_update_transition(mano_screen_router_t *router,
                                          float delta);

/// Drops the texture cache once the frame is covered, so a texture destroyed
/// under a screen that still draws it never reads as a flash.
void mano_screen_router_release_pending_assets(mano_screen_router_t *router);

void mano_screen_router_set_assets_release_pending(mano_screen_router_t *router,
                                                   bool value);

void mano_screen_router_set_transition_library_hold(
    mano_screen_router_t *router, bool value);

void mano_screen_router_set_cover(mano_screen_router_t *router, float value);

/// Drives the menu cover towards `target` at `speed` opacity units per second.
void mano_screen_router_approach_cover(mano_screen_router_t *router,
                                       float target, float speed, float delta);

mano_screen_t
mano_screen_router_current_screen(const mano_screen_router_t *router);

mano_screen_t
mano_screen_router_pending_screen(const mano_screen_router_t *router);

float mano_screen_router_transition_alpha(const mano_screen_router_t *router);
bool mano_screen_router_transition_pending(const mano_screen_router_t *router);

bool mano_screen_router_assets_release_pending(
    const mano_screen_router_t *router);

bool mano_screen_router_transition_library_hold(
    const mano_screen_router_t *router);

float mano_screen_router_menu_cover(const mano_screen_router_t *router);

/// @return Borrowed list of owned asset paths that must be in VRAM before the
/// fade out proceeds.
mano_text_list_t *
mano_screen_router_transition_assets(mano_screen_router_t *router);

const mano_text_list_t *
mano_screen_router_transition_assets_const(const mano_screen_router_t *router);

void mano_screen_router_clear_transition_assets(mano_screen_router_t *router);

#endif // MANO_GAME_CORE_SCREEN_ROUTER_H
