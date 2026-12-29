#ifndef MANO_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H
#define MANO_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H

/// The band `mano_script_editor_host_draw_voice_actions` occupies, gaps
/// included. The panel needs its scroll height before it draws, so the file
/// laying these rows out reports it instead of the panel guessing.
float mano_script_edit_voice_actions_height(void);

#endif // MANO_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H
