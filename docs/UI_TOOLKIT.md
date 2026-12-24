# UI Toolkit

The game renders its interface with the immediate-mode toolkit in
`engine/include/manotete/engine/ui`. Nothing of the interface is loaded from
documents: every frame a screen recomputes its layout in `dp`, draws its
widgets and handles the input the widgets consume.

## Frame

`engine::ui::context` owns the toolkit state. One frame looks like this:

1. `context::begin_frame(logical, pixels, delta_time)`
   resolves the `dp` scale, fills the `engine::ui::frame` and consumes the input
   queued by `context::handle_event`.
2. The game draws the current screen through the composed widget helpers on
   `frame` declared in `manotete/engine/ui/widgets.h`.
3. `context::end_frame()` runs the popups queued by the screen, hands the frame
   to the platform text input, clears the focus when the click landed elsewhere,
   fills the transition cover and then runs the readouts queued above it.
4. `context::render()` submits the batched geometry to the GPU.

The application draws and presents every frame with vertical sync on; there is no
idle skip, so animations, the caret and the frame-rate overlay advance without a
screen having to report that it is animating.

`engine::ui::frame` composes `pointer_input`, `keyboard_input`, `frame_metrics`,
`focus_state`, `widget_registry` and `deferred_layers`, exposing the mouse in
`dp`, the pressed and released edges, the right and middle buttons, the wheel,
recognized touch gestures, the modifier keys, the key presses of this frame,
the typed text and the input composition through those sub-objects and its
widget helpers. Touch input tracks stable finger ids: one finger becomes
a tap or a pan after an 8 dp threshold, two fingers report a midpoint-anchored
zoom scale, and an unmoving finger becomes a long press after 500 ms. A drag,
pinch or long press suppresses the synthetic click, while a long press also
reports the frame's right-press edge. It also reports `finger_down` while any
finger touches the screen and `finger_released` on the frame one lifts, so a
long-press drag can keep following the pointer after the synthetic click was
suppressed. Its input gates are:

- `frame.focus().interactive()` - controls drawn while it is false still paint
  but take no pointer input, which is how content under a modal or an open
  dropdown is kept quiet.
- `frame.focus().blocked()` - set by the application while a transition covers
  the screen, so nothing reacts during a fade.

`frame.deferred()` collects the draw calls of everything that must paint above
the content drawn so far, such as a dropdown panel, a context menu or a modal. A
popup is queued with `frame.deferred().queue_popup([&] { ... });`; `end_frame`
draws each queued layer in order with input enabled again, so the widgets inside
a popup stay usable while the content below them is blocked. A popup may queue
further popups, which then paint as the next layer, so a panel inside a modal
lands above the modal instead of inside it.

`frame.deferred()` also collects readouts for what must stay visible over the
transition cover, such as the frame counter in the top-right corner, queued with
`queue_readout`; they run after the cover is filled and take no pointer input.

`frame.pointer().popup_wheel_area()` holds the box of an open dropdown panel,
published with `set_popup_wheel_area`. A scroll area leaves the wheel and the
one-finger pan alone while the pointer is inside it, so a dropdown under the
pointer scrolls instead of the list behind it. The same arbitration covers text
areas: while a multi-line field holds the focus and its text overflows, it
publishes its box in `frame.pointer().text_scroll_area()`, and an enclosing
scroll area defers both the wheel and the pan to it, so a focused editor scrolls
its own content instead of the page around it. Each area publishes the box twice:
in place while it is drawn, so a region drawn after it in the same frame yields
immediately, and again as a popup, so a region that drew before it — the page that
holds the field or dropdown — sees the claim on the next frame. A later candidate
overwrites an earlier one within the frame, and `end_frame` clears both before the
popup pass republishes, so a closed dropdown frees the wheel and a blurred text
area frees it too.

A draggable control claims the finger for as long as its drag lives: a scrollbar
thumb or a seek bar sets `frame.focus().set_touch_capture` to its own id while the pointer is
held, and a scroll region that actually moved under a one-finger pan claims it the
same way, so `end_frame` carries that claim into the next frame only while a finger
is still down. A surface that is not the claimant then refuses the pan the same
finger makes, so the control that grabbed the finger never loses it to the page
underneath and one drag never scrolls that page twice. A popup panel leaves the
claim alone, keeping its own pan while the region behind it yields through the
stale `popup_wheel_area`.

## Layout

All sizes are `dp` against a 1280x720 reference. `rect` has `right()`,
`bottom()`, `center_x()`, `center_y()`, `contains()`, `empty()`, `inset()`,
`offset()`, `intersect()`, `take_top()` and `take_left()`; `take_top(height)`
and `take_left(width)` advance the rect past the taken strip and return the
strip, which keeps a vertical or horizontal layout readable.

Text is drawn through `frame.surfaces().draw_text()` and measured with
`frame.surfaces().text().measure()`, `measure_height()`, `elide()` and `layout()`; the last
one returns the visual rows a wrapped run breaks into, including each row's
source start, so a multi-line editor maps its caret onto exactly the rows the
renderer paints. A `text_style` holds
the size, the face (`Body` or `Title`), the tint, the alignment, wrapping, the
ellipsis flag, the line height and the reveal count. `make_text_style(size,
tint, align, line_height, face)` fills the struct for the common case, so a
screen sets only the fields it actually changes. A negative `reveal` shows the
whole run; otherwise it counts code points and scales the tint of every glyph
from its own position, so a typewriter can reveal a line character by character
with the newest character fading in and the layout never reflowing; the
fractional part of `reveal` fades the newest character in part-way. An
`ellipsis` single line that overflows drops trailing code points and ends in
`…` before the text runs under the clip; wrapping runs never get an ellipsis,
they wrap. `engine::ui::button` fills exactly the box it is given and centers
the label in it, so size a label-sized button with the game-side
`button_width()` helper instead of a hardcoded width that clips or offsets the
text.

Every glyph the interface uses must exist in the system font family; the toolkit
picks the body, title and fallback faces from the installed fonts and bakes the
glyphs it needs into distance-field atlas pages once, so any `dp` scale samples
the same field instead of rasterizing again.

## Widgets

`widgets.h` provides the pressable animation, buttons, checkboxes, sliders, text
input and its caret, the multi-line text area, the underline tab strip, dropdown
value and option panel, progress bars, the modal backdrop and the scroll area.
Every widget takes a `widget_id` built with `widget_key(name)`,
`widget_key(name, index)` for a numbered slot inside one owner, or
`widget_key(widget_suffix{.prefix, .suffix})` for a row of a list whose order can
change: that row is keyed by its own text rather than its position, so reordering the
list carries its hover, focus and scroll state along with the entry instead of leaving
it on whichever row now sits at the old index. The suffix halves travel as a POD
because both are borrowed text, and passing them positionally would let a swap hash a
name no widget owns, which quietly detaches a row's state instead of failing. Ids must
stay stable for the whole life of a screen.

`tab_strip(frame, id, row, selected, labels, gap)` measures every label and lays
the tabs out at their own content width, left aligned in `row`; the row only falls
back to equal slices of itself when it cannot hold the measured strip, so a
narrow window shrinks all the tabs together instead of pushing the last one out
of reach. It returns the index whose press completed this frame, or -1. The strip
takes one id for its own state and derives a slot per tab from it, so each label
animates its hover, press and selection apart while the underline that marks the
selection glides in position and width toward the chosen label, seeded on the
strip's first frame so a screen that just opened never flies the bar in.
The strip paints no face and no stroke, so the label carries every state: it
climbs one text ladder through `widget_detail::text_color`, from
`theme::secondary` at rest through `theme::body_text` on hover up to
`theme::body_text_hover` for the selected tab, which makes `selected` the source
of brightness instead of an extra tint, so hovering can only ever climb and
holding a tab sinks it one step back down the same ladder instead of cancelling
its hover. Every step interpolates, and the underline keeps its own constant
tint.

A control completes a press only when the release lands inside its own box, so a
control in a layer below that shares the id cannot consume the popup's click;
popups and dialogs drawn above a screen that already shows the shared footer ids
pass their own ids through `dialog_footer`, so the hidden footer neither
animates nor eats the popup's press.
`pressable` claims the press before it eases the hold, so a hold starts animating
on the frame the pointer went down rather than losing its first frame.

Widgets report interaction through their return value. A button returns true on
the frame it was clicked, a card grid returns its pressed and deleted indices, a text
input returns whether the text changed, whether the player submitted it and
whether it holds the focus. Screens act on those values right after drawing the
widget; hit-testing follows draw order, so draw stacked controls in the order
they should be hit. `frame.hot(box)` is also the frame's one clip test: it reports
hot only where the box overlaps the clip the draw stack currently carries, so a
control scrolled out of its region, or lying outside a popup panel that was drawn
over the screen, neither lights up under the pointer nor eats its click, exactly
as it is not painted there. A widget that must ignore the clip — a scrollbar's own
grab band, which reaches past the region it belongs to — checks `contains` on the
raw pointer instead of calling `hot`.

Hover, press, focus, selection, caret and dropdown reveal are per-widget
animation values that the widgets advance themselves, so a screen only stores
the logical state (open, selected, focused) and never an alpha. A
`widget_state` carries a `select` glide next to hover and press, so a tab label,
a current dropdown option, a checkbox or a game list row eases between its idle
and its selected or checked color set instead of switching on the frame the flag
flips. `widget_detail::text_color` and `widget_detail::face_color` are the two
shared entries that turn those eased shares into colors, both fed one
`state_shares` bundle: a text ladder takes `text_steps` and lets selection own
the top step, so it outranks hover instead of adding to it and a press sinks the
result one step, while a filled control takes `face_steps` and mixes its pressed
step last, so a press still reads on a control that is already hovered or
selected. `widget_detail::with_state` stays the plain three-color blend over
`face_color` for a control with no selected step of its own. The caret breathes
through a one-second blink cycle instead of blinking on and off; typing, pasting,
a click or an active selection restarts it fully visible, and losing the focus
fades it out over a few frames, so a field never reads as if the cursor went
missing. A dropdown separates the two jobs that used to be one call:
`dropdown_panel_pick` runs while the screen is drawn, so the picked index reaches
the screen with its own state still valid, and `dropdown_panel` only paints the
panel from a popup, so a capture-free copy is enough and the panel still lands
above later rows.

A dropdown panel scrolls when its options do not fit: the wheel, a one-finger
pan over the panel and its draggable scrollbar all move it, and a scroll area
below leaves the wheel to the open panel, even when every option fits. The
wheel moves a target offset that the panel eases toward, so a step settles
smoothly; the pan and the scrollbar follow the pointer 1:1. Every generic
`scroll_area` uses the same glide, while its pan and scrollbar stay immediate.
The panel is drawn as a popup and obeys the same input gates as the widgets under
a fade or a modal: while `frame.focus().interactive()` is false or
`frame.focus().blocked()` is true, an open panel takes no wheel, no pan and even
stops swallowing the wheel
from the list behind it, so a screen never scrolls through a panel that is meant to
be quiet.

A scrollbar is grabbed from a band wider than the thumb it paints, because a
fingertip lands beside a 4 dp bar far more often than on it. A scrolling surface
reserves a 10 dp gutter at its right edge, exactly the `scrollbar_width` the bar
sits in, so an option row or a list item is shortened to stop clear of the bar and
a press on the bar can never be swallowed by the content behind it. A mouse grabs
from that 10 dp band over the bar; a finger gets 24 dp, still starting at the bar
but reaching 14 dp outside the surface's right edge, so a thumb held against the
screen edge is found without the band ever cutting back into the rows. A
press on the thumb holds it exactly where it was caught, so a long thumb never
jumps when grabbed near an end; a press in the band beside the thumb pages the
view by one viewport — the track click every desktop scrollbar teaches — instead
of pulling a long thumb's center under the pointer, which throws the view by
half the thumb. The grab then lasts while the pointer is held, by a button or by
a finger, and ends on the frame it comes up, so neither the synthetic click a
drag suppresses nor a long press that outlives its threshold cuts a scroll short.

`scroll_area(frame, id, box, content_height)` and
`scroll_area_end(frame, id, box, view, opacity)` must run in one scope with no
early return between them: the first pushes a clip and counts it, the second pops
that clip only while the count is open and then paints the bar above it. A region
that returned early and skipped its end would otherwise leave the clip pushed and
clip every later region, so the count is reset at the frame's start; a region that
manages its own clip, such as the dropdown panel, never touches it. `scroll_reset`
puts a region back to its top and clears a thumb still held there, safe to call the
instant a window closes; `scroll_reveal` moves a region so a given item, passed as
already drawn this frame, is fully visible, jumping straight to the goal with no
easing. `text_reset` is its text counterpart: it folds the caret and selection to the
start and reuses `scroll_reset` for the offset and any lingering drag, leaving the undo
history for the text area to drop itself when the buffer changes, so one call is safe
for both the single-line field and the multi-line area. A screen that rebinds a widget
to a fresh entry calls the matching reset instead of writing `widget_state`'s caret,
anchor or scroll fields by hand.

A dropdown panel opens downward from its value box, but when the space below
cannot hold even the few rows it wants while the space above can, it flips up and
meets the box from above, so a control near the bottom of the screen still shows
its options instead of running off-screen. A multi-line `text_area` paints the same
kind of vertical bar on the right of its text whenever the lines overflow, grabbable
and draggable like any other bar even before the field holds the focus, and paints
nothing at all when its text fits; the wheel and the one-finger pan still belong to
the focused field alone.

`dropdown_panel(frame, id, value_box, options, reveal, opacity)`
takes the dropdown's own `id`, so the panel keeps its target and eased
offsets between frames, and an `opacity` that fades it with the chrome around
it. Picking uses the eased offset, so a click lands on the row the player sees
while the list is still settling. The hot row is a rounded highlight: its top
corners follow the panel radius on the first visible row and its bottom corners
do on the last, so no square corner shows over the rounded panel. Holding an
option eases its highlight toward the pressed color, so the press reads as part
of the animation rather than an instant swap. The current row glides the same
way: its `selected` tint, `border_strong` stroke and brighter text all
interpolate through the row's `select` value, so the highlight eases across
when the pick moves instead of snapping.

`manotete/engine/ui/surfaces.h` is the engine's one panel primitive:
`panel_surface` paints a flat rounded fill framed by a 1dp border from a single
`panel_look`, `divider_h` draws a horizontal rule and `contain_rect` snaps an
aspect-fit image box to whole dp, so no screen re-derives the same
fill-and-stroke pair by hand.

A button, dropdown or checkbox that becomes usable or unusable blends between
the disabled colors and its own face, stroke and text over about 150 ms instead
of switching, while a fully disabled control still paints exactly the disabled
triple. The `button_style::danger` flag paints destructive actions, such as the
script editor's delete and voice buttons, in the danger tokens — red fill, white
label — and `button_style::primary` lifts a button to the darker emphasis face,
never to a bright or colored fill. `button_style::face_alpha` scales only the
background fill's opacity, leaving the stroke and label solid; it is applied
after the opaque hover/press/state blend, so the face keeps a constant share
across every state while those colors still interpolate between themselves, and
it multiplies with the whole-control `alpha` rather than replacing it.

## Text input

The focused text field reports itself on the frame state with `text_focus_id`,
its box, the caret offset and the caret rectangle; `context::end_frame` turns
that into `SDL_StartTextInput`/`SDL_SetTextInputArea` so the platform input
method opens and follows the caret. A screen never starts or stops text input
itself, and the composition string is drawn at the caret while the input method
is composing.

Typing and pasting both go through `text_insert`: it replaces the selected range
before checking the length limit, so a full field can be retyped after selecting
its contents, and it filters only the incoming characters, never the text the
field already holds. A `text_charset::Digits` field keeps only ASCII digits this
way, which is how the player-limit and UDP-port rows reject letters. Losing the
focus collapses the caret onto the anchor, so a stale selection neither stays
highlighted on an idle field nor comes back when the field is focused again.

`text_area` is the toolkit's one multi-line editor: screens bind it instead of
drawing their own caret, selection or scrolling. It builds its rows with the
text engine and maps the caret, the selection highlight, click and drag
placement, Home and End, up and down and Ctrl+Left/Ctrl+Right through those
same visual rows, so the caret never runs past a wrapped line, the last wrapped
row is reachable and a click lands on painted text instead of blank space.
Ctrl+Home and Ctrl+End jump to the document ends, Ctrl+Z and Ctrl+Y undo and
redo a bounded history that survives a focus change and is dropped when the
screen swaps in different text, and a double click selects a word (a Latin run,
a whole wide character or a run of spaces). While focused and overflowing it
owns the wheel and the one-finger pan over its box, and it reports the same
changed/focused result a text input does, never a submit. With `enabled` false
it still paints the text and the scroll it already had but takes no focus,
click, key or wheel, so a preview or a fading chrome can show the same editor
without editing it.

On a device with an on-screen keyboard the window itself never shrinks: Android
keeps the fullscreen surface and only reports how much of it the input method
covers. `context` therefore polls `engine::platform::on_screen_keyboard_height`,
pans the whole frame up until `text_focus_caret` sits above the keyboard, and
shifts the pointer by the same pan, so the interface a player sees is exactly the
interface that receives the clicks. The pan is animated in and out so the
keyboard never snaps the screen.

## Text

No font files ship with the game; `engine::ui::font_set` searches the system
font directories once at construction and reads each file it picks once, and
every rasterizer — the one on the drawing thread and one per bake worker — opens
its faces on those same bytes, so the expensive font search never runs per
worker. FreeType rasterizes each glyph once at a fixed
48 pixels per em into a signed distance field, which the engine copies into a
2048x2048 page of one single-channel `R8` texture that is uploaded once and then
patched with one `texture_update_r8` per glyph. The field carries six texels of
spread and one texel of padding, and the shader turns it into coverage, so a
glyph keeps its edges at any size and any window scale.

The atlas grows to eight pages of 4 MiB each. When a glyph that a fresh page
could hold still finds no room — the eight pages are full, or creating a page
failed — the failure is remembered, and `text_engine::begin_frame` reopens the
atlas at the start of the next frame, before the frame records any geometry that
refers to the old pages: every page is dropped, the glyph cache is cleared and
the queued code points bake again in the background. A glyph larger than a page
never triggers a rebuild, because it could not fit one.

Baking every glyph takes a second or so, so the loading screen bakes its own text
first and only then appears: `context::begin_splash_text` bakes the two stage
titles and the percentage in both faces, `context::begin_font_prebake` queues
every code point the text tables use plus the ASCII range and the interface
symbols, and the queued glyphs then rasterize on background threads while the
loading screen is up. `context::splash_frame(phase, progress, done)` draws one
panel for both stages with the title chosen by `phase` and the composed
`progress`, and packs what the threads finished within its per-frame budget; the
game draws the queued glyphs on the next screen without waiting for anything.

That startup bake is cached on disk, so a launch that changed nothing does not
pay FreeType again. One fingerprint folds the bake format tag, the game version,
the FreeType version, the bake parameters and the bytes of all three font files,
and it names the file `fontbake-<fingerprint>.bin` under `<pref>/cache/fonts`:
anything that would change baked output names a different file, so an update or a
swapped font retires its entries instead of reading stale ones. A glyph is baked
at a fixed pixels per em and its metrics are stored in em, so one file serves
every UI scale, and because the queued set covers every language's tables,
switching language costs no extra bake. When the set completes, the whole map is
serialized, zlib-compressed and written from a background worker — staged then
renamed, never in place — and the directory keeps this fingerprint's file plus
the two most recently touched others, so a quick rollback still hits while an
update loop cannot pile up a file per version. Every glyph the file holds comes
from the startup set, so glyphs a player types later never grow it. A file that
is empty, oversized, truncated, not this fingerprint's or that claims more glyphs
or a larger texel side than a real bake could produce is removed quietly and the
bake simply runs as though there were no cache, so cache trouble costs time and
never a launch; a platform that gives the engine no preferences directory just
runs without a cache. When every queued glyph came from disk the bake is complete
(`context::font_prebake_cached`), and a launch whose shader cache is complete as
well skips the loading screen entirely.

A glyph outside the queued set never stalls a frame either: the drawing thread
takes its advance from the font metrics alone and queues the image, and
`text_engine::begin_frame` packs the finished glyphs within a small per-frame
budget, so the character appears a frame or two later instead of the frame that
first prints it waiting for FreeType and a texture upload.

Wrapped and single-line layouts are cached per text, style, box width, wrap and
ellipsis flag. The cache holds at most `1024` layouts and evicts the one used
least recently, so a screen that streams changing text cannot grow it without
bound. Every `begin_frame` resolves the scale from the window's pixel size:
`target_ui_scale` returns the 1280x720 ratio raised by `ui_scale_boost` and
clamped to `0.6~3.5`, and the context recomputes the `dp` size as the pixel size
divided by that scale and hands the scale to `text_engine::set_scale`. Nothing
marks the frame dirty, because screens rebuild their draw list every frame, so
the first frame after a resize is already drawn at the new size and the new `dp`
size. Glyphs and distance fields are scale independent, so `set_scale` only
records the float; the layout cache survives the resize.

The `dp` size is the whole window: the pixel size divided by the scale and
rounded, so `frame.metrics().dp_width()` and `frame.metrics().dp_height()` cover
the entire surface and `frame.metrics().viewport()` is the same
`(0, 0, dp_width, dp_height)` rectangle. Neither a
system safe area nor an extra visual margin shrinks the layout, so a screen lays
its controls out across the full window, including behind the status bar and the
display cutout on Android. A mouse position in window pixels and a touch's
normalized position scaled to the pixel size are divided by the scale once, so
pointer input lands in the same dp space the layout measures in.

## Theme

`theme.h` holds the palette and metrics: a near-monochrome cool-neutral dark set
where red means danger or error only and blue fills meters — sliders, progress
bars, the replay timeline — only. Draw hierarchy with the color steps and the
1 dp strokes: every widget and screen paints flat, and the two-stop gradient
survives in the draw list only as a low-level primitive the skin no longer
calls. No shadows, glows or filters exist.
Colors are straight alpha and the toolkit premultiplies them on upload, which
lets a screen fade anything by scaling its tint alpha. `theme.h` also carries the
shared metrics every screen measures with: `body_size`, `small_size`,
`section_size`, `title_size`, the panel, card, input and control radii, `stroke`
and `modal_footer_height` (`40` dp), the fixed height of the Confirm/Cancel row a
dialog footer reserves before the body gets its space. `engine::ui::row_height`
(`36` dp) is the standard control row height.

`engine/include/manotete/engine/ui/draw_list.h` is the escape hatch for shapes the
widgets do not cover: `fill`, `fill_rounded`, `fill_gradient`, `stroke`,
`image` and a rectangular `push_clip`/`pop_clip`. Rounded
rectangles carry their box and corner radii in the vertex stream and the shader
covers them with a rounded-box distance field, so corners and strokes are
anti-aliased at any scale and cost the same as a plain quad.

`crossfade(previous, current, style, t)` paints one image dissolving into the
other as a single draw call. Each side is an `image_face` — a texture, the box it
occupies and its crop ratio — and `t` is the share of `current`, so the two boxes
may differ and every pixel either owns still gets a color. A side with no resolved
texture or an empty box is not blended: the call paints the other image alone, and
so does `t` at either end, where one side already owns every pixel and the other
would only feather its edge. The blend records a plain quad, so a cross-fading
image keeps square corners instead of following a radius; give it the rounded box
once the animation settles.

## Game helpers

`game/include/manotete/game/ui/screen.h` builds the shared page shell on top of the
toolkit: the page padding, the back button and title header, label-sized buttons,
the asset image cache bridge and the char-array text field bridges.

`game/include/manotete/game/ui/form.h` holds the form vocabulary: split rows, section
titles, dropdown fields that queue their panel as a popup, dialog panels and
footers, a scope that blocks input, and an image box that keeps its aspect.

`game/include/manotete/game/ui/fade.h` is the linear opacity approach every
fading view shares: `sync(open)` pins the target, `advance(delta)` walks toward
it, and `alpha`, `visible`, `alive`, `revealed`, `released` and `reset` answer
the questions each fade site used to re-derive inline, so a screen declares only
what is open.

`game/include/manotete/game/ui/list_row.h` paints the one selected-row color
ladder every list (about, lobby, replay, recording and script lists) draws, and
hands back the blend its caller tints the row's own text with.

`game/include/manotete/game/ui/dialog_window.h` wraps the modal frame every
dialog repeats — dimmed backdrop, shared modal input scope, panel clamped to the
frame, titled dialog panel — in a `dialog_window` that owns that scope for
its lifetime, so body and footer drawn while it lives stay cut off from the page
underneath.

`game/include/manotete/game/ui/thumbnail_reveal.h` drives the settle gate plus
fade every VRAM-revealed thumbnail grid repeats (map cards, character cards,
expression sprites, the map editor canvas), holding the reveal black until the
images land.

`game/include/manotete/game/ui/action_group.h` implements the equal-width,
folding button band shared by the recording manager's library actions and the
join screen's server actions, so the fold never drifts between the two.

A fading dialog passes one opacity to every helper it draws with:
`modal_backdrop`, `dialog_panel`, `dialog_footer`, `dropdown_field`,
`dropdown_animated`, `text_input`, `checkbox`, `scroll_area_end` and
`button_style::alpha` all take it, so the panel, labels, controls, option panels
and scrollbar fade as one; a screen never fades the backdrop alone. The dialog
stays blocked, its own footer and dropdowns included, until the fade in settles,
and keeps drawing while it fades out. This fade `alpha` is distinct from
`button_style::face_alpha`: the former dims the whole control, the latter is a
fixed translucency on the fill alone, and the two multiply together.

`game/include/manotete/game/ui/card_surface.h` holds the shared card painting
core every card site uses: the box and face geometry, the face fill with its
corner-clipped image and optional border, the hover, press and selection
overlays, the name bar, the delete cross and the plus mark.
`game/include/manotete/game/ui/cards.h` builds the card grids used by the character,
map and sprite lists on top of it: measuring and drawing a wrapped grid, drag
reordering, the plus card, the delete cross and its confirmation dialogs.

## Verification

`tests/src/test_ui_widgets.cpp` covers the toolkit's layout, wrapping and
hit-testing logic. `tests/src/test_ui_state_colors.cpp` covers the two shared
state-color entries: a text ladder that climbs on hover, lets selection own
its top step and sinks one step on a press, and a face blend that still shows
its press once selected. Screens were ported against reference captures of the
old UI at 1280x720, kept locally in `build/ui-shots/baseline`.
