#ifndef MANO_ENGINE_PLATFORM_KEYBOARD_PROBE_H
#define MANO_ENGINE_PLATFORM_KEYBOARD_PROBE_H

/// Caches the on-screen keyboard height because reading it crosses into the
/// activity's Java layer, which is too expensive to repeat every frame. The
/// handle owns that cache and its gate.
typedef struct mano_keyboard_probe mano_keyboard_probe_t;

/// Creates a probe with no reading cached yet.
/// @return The new handle, or NULL when it cannot be allocated.
mano_keyboard_probe_t *mano_keyboard_probe_create(void);

/// Releases `probe`; NULL is a no-op.
void mano_keyboard_probe_destroy(mano_keyboard_probe_t *probe);

/// @return The process-wide probe every caller shares, created on first use;
/// NULL only when it cannot be allocated.
mano_keyboard_probe_t *mano_keyboard_probe_instance(void);

/// Re-reads the height at most once per `50` ms, because each miss costs a walk
/// through the activity's Java layer.
/// @return Height of the on-screen keyboard in window pixels, zero when it is
/// hidden or the platform never reports one.
int mano_keyboard_probe_height(mano_keyboard_probe_t *probe);

#endif // MANO_ENGINE_PLATFORM_KEYBOARD_PROBE_H
