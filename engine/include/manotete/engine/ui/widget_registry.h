#ifndef MANO_ENGINE_UI_WIDGET_REGISTRY_H
#define MANO_ENGINE_UI_WIDGET_REGISTRY_H

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Per-widget animation and editing state kept between frames. The handle is
/// opaque and owned by the frame.
typedef struct mano_widget_registry mano_widget_registry_t;

/// @return An empty registry, or NULL when it cannot be allocated.
mano_widget_registry_t *mano_widget_registry_create(void);

/// Releases `registry` and every widget state it still holds; NULL is a no-op.
void mano_widget_registry_destroy(mano_widget_registry_t *registry);

/// Looks up the state of widget `id`, creating a zeroed entry on first use.
/// @param registry Registry to look in.
/// @param id Stable widget id.
/// @return The state of `id`, never NULL: when the registry cannot grow, a
/// shared zeroed scratch state is handed back instead.
mano_widget_state_t *
mano_widget_registry_state(mano_widget_registry_t *registry,
                           mano_widget_id_t id);

/// Releases the blocks every state owns and empties the registry, keeping its
/// table for the next screen.
void mano_widget_registry_clear(mano_widget_registry_t *registry);

#endif // MANO_ENGINE_UI_WIDGET_REGISTRY_H
