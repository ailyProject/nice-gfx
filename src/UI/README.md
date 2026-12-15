# Native compiled UI runtime (NICE_GFX)

The current resource ABI is `ResourceVersion` in [Compiled.h](Compiled.h).
Generated resources assert this version when compiled against the runtime.

Charts use immutable styling and reference-line descriptors. Line charts
support solid/gradient areas, step traces, finer grids and point markers; bars
support mixed-sign stacking. The editor and exported runtime share these options.
Regenerate complete projects so compiled resources and the runtime match.

This library contains the native runtime and device fonts. NICE GFX Studio uses
the HTML/CSS compiler from `packages/html-ui` in NICE GFX Service for previews
and device resource generation.

## Runtime setup

`UI/View.h` provides the designer-generated UI runtime. Generated `ProjectDesc`
resources mount into `nice_gfx::htmlui::View`; `View.cpp` is compiled independently
from the canonical `src/` tree. Each text-bearing node explicitly references a
`MonoFont` through `Style::font`; `Style::fontSize` is an integer multiplier from
1 through 7 of that font's native character cell. Measurement, wrapping,
alignment and drawing use the selected font's width and height. The runtime
does not reference a default font or maintain a font registry, so unused fonts
can be removed by the linker. Generated headers explicitly include the font
declarations they use. Export resources with the current editor/compiler;
headers with a different resource ABI report a version mismatch.

Arduino sketches using an installed library include `<NICE_GFX.h>` before their
generated headers so Arduino can discover the library. Plain C++ and ESP-IDF
can include module headers directly. Follow the generated project's README for
the library layout and build instructions for each export target.

`View::configureRenderCache()` borrows caller-owned RGB565 storage. Keep that
storage alive and unmodified until a successful cache clear/replacement or
View destruction, after pending refreshes have drained. Cache storage must be
independent of writable display framebuffers, UI tile buffers and mutable asset
storage. A Wire565 cached page cannot also be a driver-writable Native565
framebuffer; overlapping those roles can overwrite the immutable cached pixels.

The generated project status bar uses a registered system panel for its custom
control center. For a full-screen clipped system panel with no independent
overlay or other active visual behavior, the backdrop fades with the panel's clamped
spring progress. Closing completes when the panel first leaves the top of the
screen; it restores the saved field draft and focus and emits the ordinary
`Hidden` event through the same close lifecycle. Reopening before that point
retains the spring's current momentum. Other dialogs and unsupported system
panel geometry retain their original backdrop and spring completion behavior.

A status-bar pull follows the pointer before release. A downward one-pixel
sample with vertical dominance starts the registered modal once; subsequent
samples directly control its normalized 0..1024 pose. An existing panel can be
caught at its current opening/closing pose from its handle or plain background.
While held, the spring pauses, and even zero visible height retains modal input
isolation. Pointer cancellation returns to the endpoint targeted before contact.
Explicit Back, hide or navigation supersedes the held contact.

Release projects the current progress 120ms using the last valid pointer
increment, then settles to the nearest endpoint with that velocity. An increment
must have 0<dt<150ms, remain younger than150ms at release, and the total vertical
travel must reach12px to supply velocity; otherwise only position is used.
Beginning, moving and reversing one drag do not repeat Shown, field suspension
or resource preparation. Normal bar/handle taps and authored controls retain
their ordinary actions.

Text, Label, Button and Checkbox nodes require a font even when their initial
text is empty, so later `setText()` calls have a defined appearance. Other nodes
may use a null font. Font descriptors, bitmap data and Unicode indices must
remain immutable and alive for the mounted resource's lifetime. Mount validates
font dimensions, bitmap presence, complete contiguous ASCII or a strictly
sorted Unicode index containing the fallback `?`, once per distinct font.

The editor's ten authoring components (image button, setting row, list, select,
choice, tabs, popup, loading, value slider and confirmation) compile into existing
native nodes and immutable component links. They do not need browser-side logic or
additional native node kinds. Generated `ui_config::load()` installs these links
before input/focus setup. Direct View setters and physical-key targets accept
public authoring IDs: SettingRow/ValueSlider proxy values, Select/Choice expose
selection indices, Tabs proxies page indices, and linked captions proxy text.
Select/Popup/Confirm expose `setExpanded/expanded`. Unsupported component setters
return false. Select/Choice commit after a cancelable option Click and emit root
Input/Change with `Event::component` and `optionIndex`; ordinary setters remain
silent except Pager page notifications.

The designer emits a single `ui.h`: `ui_config::load(view)` mounts its immutable
resources and routing options. Bind declared actions with `ui_config::bind_action`
and push user-owned data with `view.setText/setValue(ui_config::id("element"), ...)`.
Keep application data and callback implementations in the sketch. See
[GfxTouchDemo](../../examples/seeed/GfxTouchDemo/README.md) for the complete workflow.

## Dynamic and file-backed images

Media nodes, including empty `gfx-media` placeholders, support runtime image
updates through `setImage`, immutable owning `Image` handles, and
`setMediaResource`. Updates participate in the normal tiled renderer and retain
old pixels for in-flight snapshots. `clearImage` blanks content; `resetImage`
restores the authored source. [DynamicImageDemo](../../examples/openjumper/DynamicImageDemo/README.md)
shows copied uploads, buffer ownership and compiled resource switching.

File-backed media uses `ExternalMediaResource` to locate an immutable byte
range in a mounted filesystem. Before loading the project, call
`view.configureExternalMedia(reader, context, maxCacheBytes)`. The synchronous
reader seeks to the supplied absolute offset in the named file, fills the
destination and returns the number of bytes read. Keep the pack and reader
context available for the lifetime of the view. Mount validates descriptors
without opening any files. The first paint reads the selected raw, NGJ1 or
PJPG frame. Draws from multiple tiles share the frame across nodes and redraws.
When the cache budget fills, the least recently used frames are evicted.
Animation frames are released after a full render snapshot passes without using them.
For a tile layout with overlapping images, budgeting for all simultaneously
visible source frames and their small cache entries avoids repeat reads.
JPEG decode output and decoder scratch have separate allocations.
A short read reports `Status::IoError`; after restoring the file, invalidate
the view to repaint. An individual frame larger than the budget reports
`Status::NoMemory`.

On ESP32-P4 and ESP32-S31, a compiled `MediaPjpg` still image uses the JPEG
peripheral for both its RGB565 color plane and its 8-bit alpha plane. The
renderer caches both planes and blends onto the current background. Allow
about three bytes per decoded pixel using dimensions rounded up to 16, plus
decoder scratch memory. The node draws only the logical width and height.
Both planes use lossy JPEG compression.

Media pixels honor the node's `border-radius`, including dynamic replacements,
frame playback and transformed animations. The radius is capped at half the
border box's shorter side, then inset by each border and padding edge to clip
the content corners. An 80 x 80 node with a 40px radius is circular; zero keeps
the rectangular fast path. Export the runtime with the generated UI.

The runtime requires STL containers and sufficient dynamic memory. AVR is not a
compiled-UI target: `View.cpp` excludes its implementation there so Arduino can
still compile the existing display-only library and examples without STL headers.

The compiler supplies all colors and control-part dimensions. The runtime does
not select a theme. Static resource arrays must remain alive and immutable until
the View is destroyed or another project is mounted. Dynamic `setText` input is
copied; the `text()` result is borrowed until the next setter/mount/destruction.
ID-based getters, setters and bounds queries address the active page. Keep data
for other pages in application state and refresh the active page on RouteChange;
an ID absent from the active page makes a setter return false without a mutation.

## Virtual joystick

A `<gfx-joystick>` control produces `Event::joystick`. You can also poll
`view.joystick(id)` on the active page. Its `x` and `y` axes range from
−32767 to 32767, positive right and down. The ordinary event coordinates
remain pointer pixels. `event.value` mirrors the direction mask, with
left = 1, right = 2, up = 4 and down = 8. Four-way mode only restricts
the mask. The analog axes remain continuous.

Use `Input` for motion and stopping. Release and cancellation send a neutral
sample with `active == false`. Only a normal release also sends `Change`.
Each View handles one pointer sequence at a time.

For a host that routes its own touch contacts, include `<UI/Joystick.h>`.
Keep one `nice_gfx::Joystick` per player. Call `move` on pointer down and
subsequent moves from that contact, then `cancel` on release or interruption.

```cpp
nice_gfx::Joystick stick;
nice_gfx::JoystickRect pad{0, 0, 128, 128};
if (stick.move(1, 96, 64, pad, nice_gfx::JoystickMode::FixedEight)) {
  const auto sample = stick.sample();  // x = 32767, directions = StickRight
}
stick.cancel();
```

The two optional arguments to `sample` are the digital and analog deadzones
as fractions of full travel. They default to 0.20 and 0.12. Floating modes
anchor to the initial press and accept a rectangular activation region.
The browser counterpart is `@nice-gfx/html-ui/joystick`.

## Input and navigation

Text fields and the on-screen keyboard are enabled by default. Firmware that
uses only buttons and numeric steppers can set `NICE_GFX_UI_ENABLE_TEXT_INPUT=0`
when compiling its `View.cpp` implementation. In that configuration,
`View::mount()` returns `Status::Unsupported` for a project containing an
`InputField` or a Spinbox with an explicitly editable text descriptor.
An ordinary Spinbox still supports its +/− controls and directional keys.
An SPI-only sketch can also set `NICE_GFX_UI_BACKEND_FRAME_COMPOSITION=0`
in that implementation to use tiled drawing. Wio Field Lab includes these
settings in its [runtime source](../../examples/seeed/WioFieldLab/WioUiRuntime.cpp).

Call all APIs from one UI task. Pointer input is a single pointer sequence; a new
down cancels the previous sequence. Reentrant pointer injection from an event
handler is ignored. Events propagate capture, target, then bubble; listeners for
the current event are snapshotted. Scroll reaches capture and target listeners
but does not bubble. Input, Change, PointerCancel, Scroll, PageChange and LongPress
are non-cancelable notifications. Click and PointerDown/Move/Up are cancelable.
`stopImmediatePropagation()` also stops remaining listeners on the current node.
`preventDefault` on Click suppresses activation
and declarative routing. Coordinated interaction suppresses sequence defaults after a prevented
PointerDown, and prevents the current owned Range update after a prevented Move.
Checkbox/Switch click listeners observe the tentatively
toggled value; a canceled Click rolls it back and emits no Input or Change.
Range Input is continuous and Change occurs on release only if the final value
differs from the value at pointer down. Programmatic value/text setters are silent
(Pager setters emit Scroll/PageChange). ValueSlider's built-in readout and
selection captions still synchronize on silent value updates; other widgets'
declarative event actions are not replayed. Number InputField value setters reject
invalid bounds; non-number fields accept text, not numeric value setters.

Calling `pointerCancel()` from an event callback ends the active sequence,
including during PointerUp, Click, Input, or gesture ownership transfer. Hiding
or disabling the pointer target, its ancestors, the active control (including
a label-associated control in another subtree), or the drag owner has the same
effect. The current event keeps its normal propagation, but no later pointer
defaults, Change notification, or declarative navigation run for that sequence.
A tentative Checkbox/Switch value is rolled back if cancellation happens during
Click; a value already reported by Input is retained. Canceling in an edge-back
BeforeNavigate callback or route guard clears the preview and preserves history.

Scroll and Pager cancel the child pointer sequence when their drag wins. Range
supports horizontal and vertical drag, independent of touch-action's native
scroll restrictions. `InteractionVersion::Coordinated` uses an 8px slop with
direction disambiguation, local controls before ordinary edge navigation,
axis-specific containment and explicit navigation chaining. Ownership stays
locked through release/cancel. Generated projects select coordinated interaction;
raw `mount()` defaults to `InteractionVersion::Legacy`.
Scroll accepts one configured axis with bounded, damped inertia; a new down stops
inertia at its current offset and consumes a click inside the moving viewport.
Pager is horizontal, follows the pointer,
uses a velocity threshold on release, then snaps with a 180 ms ease-out animation.
Call `tick(nowMilliseconds)` regularly for animation and long-press timing. An
interrupted snap stays at its current offset, consumes the next click, and settles
after release. `finish()` drains pixel transfers for the current render snapshot;
it does not advance animation time or automatically drain a pending next frame.

Register route events with `on(0, EventType::BeforeNavigate/RouteChange/
NavigationCancel, ...)`. BeforeNavigate can prevent the transition; other route
notifications are non-cancelable. Route events do not bubble. RouteGuard
is synchronous. Navigation requested from a node event is deferred until the
whole pointer operation ends. Callbacks triggered by a route transition can queue
another transition for a later tick. Push history is limited to 64 entries;
page values and scroll positions are initialized on first visit and retained until
mount or explicit release. Back returns to an existing retained page. Key navigation
retains page focus. `releasePage(path)` reclaims an inactive page outside history,
transitions and in-flight snapshots; revisiting reconstructs compiled defaults.
Edge back is disabled by default; `setEdgeBackEnabled(true)` enables a 24-pixel
left-edge gesture on non-control content. Guards run before a preview is prepared;
the previous/current pages are drawn together during the drag. Release completes
or rolls back over 180 ms with pointer input gated. Canceled drags leave history
unchanged; a successful animation commits history only at its completion.

`GestureBindingDesc` has optional `interaction` and `transition` fields,
which default to Release/null when omitted.
Release triggers after a direction-dominant swipe reaches its threshold. Null
inherits project/page and component departure effects; an explicit descriptor
uses one paired page transition with the complete target pose, overriding page
phases and component entry/departure.
Explicit gesture directions are never reversed for Back/Home. Instant commits
without page or component entry/departure motion and renders the final target pose.
Same-page actions and Back without history do not animate.

Follow requires a matching SlideLeft/Right/Up/Down descriptor (null defaults to
matching 180 ms EaseOut). It prepares the guard and complete target pose when
the gesture wins, renders both pages at the pointer distance on either axis,
and commits Push/Replace/Back/Home history only after the remaining slide settles.
Settle duration is the configured duration times the remaining screen fraction,
rounded up to at least 1 ms; the configured easing applies to that remainder.
Short, reversed, cross-axis or canceled gestures return to the source, emit no
Click, and retain history. `pointerCancel()` and `cancelNavigation()` rebound a
prepared Follow gesture; route guards and BeforeNavigate can reject preparation.
Input is gated during settling; ordinary route groups keep their existing motion.

Layout is compiled for one target width/height. Mount rejects a different display
size. Geometry is page-relative, in physical pixels. Runtime text changes do not
automatically resize nodes. `setBounds/resetBounds` move or resize nodes;
`setStyle/resetStyle` change copied style descriptors. `layoutBounds` returns
geometry before scrolling/animation; `bounds` returns visual geometry.
`layoutChildren(id, LayoutAxis::Vertical/Horizontal, gap, resizeContainer)` explicitly
places visible direct children of a Container/Scroll, preserving child sizes and
moving their subtrees. Pager retains its compiled stride: resize/content-box changes
and direct page geometry changes are rejected. This bounded operation does not
implement general CSS Flex/Grid. Text wraps by Unicode codepoint with the node's font;
there is no shaping, bidi, rich-inline layout or general text selection. InputField
and Spinbox provide bounded cursor editing through the shared automatic keyboard,
with separate draft/committed values, confirmation/cancellation, UTF-8 editing and
fixed-point validation. `InputFieldDesc::keyboardHeight` uses fullscreen editing
when zero; a positive height docks at the bottom, bounded by the screen height
and a 240px minimum. Round screens always use fullscreen editing.
On a portrait rectangle, Back hides an open dock first, retaining its draft.
A tap above the dock hides it and reaches the tapped control.
`InputFieldDesc::keyboardCommitOnBlur` saves the edited field on that touch
before the control receives it, emitting Change without Submit. With
`InputFieldDesc::minBytes` set, text and password fields enforce the minimum
UTF-8 byte count on explicit submit. Input, Change and Submit events expose that
field's current byte count as their numeric value. A blur can save a partial edit.
`InputFieldDesc::keyboardTheme` selects `KeyboardTheme::Light` / `Dark` (default Light).
`setKeyboardTheme(KeyboardTheme)` overrides the field theme across field changes
and hiding; `resetKeyboardTheme()` restores the field theme; `keyboardTheme()`
returns the effective theme. Theme changes preserve draft and committed values.
The taller editing area supports tap and horizontal drag to position the cursor.
Key labels scale with each touch cell at integer bitmap sizes, shrinking longer
labels to leave 6px on each side. The default 16px font becomes 32px on an
800x480 fullscreen keyboard, up to 48px in larger cells; small, round and docked
layouts fit their available space. ASCII labels use compact half-width spacing.
The heading reserves a 48px band for rectangular keyboards at least 360px high,
and round keyboards at least 480px wide, with a 32px default-font title and 8px
above/below. Other grid layouts use a 24px band, 16px title and 4px padding.
Round-screen safe widths use the actual title glyph band; the draft and bottom
row avoid the narrow circular edges. Numeric keyboards below 360px high use
four rows, retaining backspace, confirmation and the field's sign/decimal or
telephone controls. Tall screens center the editing panel and cap the grid
height by its width. The 800x480 layout retains 84px letter keys. Confirmation
uses its Font Awesome icon when the measured text cannot fit with padding.
Long titles first shrink, then end in `...` at a complete UTF-8 boundary;
validation errors use the same padded heading.
Screens below 120px wide or keyboards below 200px high use a picker instead of
compressing multiple key rows. The draft remains visible alongside a selected
character/group or command. Tap an arrow, swipe the selected cell, or use
physical previous/next keys to cycle choices; tap the cell or confirm to activate
it. A swipe locks to its initial dominant axis and cancels tap activation.
Text and symbols use six groups/pages. Hide, reveal, backspace and confirmation
remain reachable choices, and selected backspace retains hold-to-repeat.
Very short strips show the draft and selection side by side without arrows;
physical keys or swipes navigate them. Tiny panels benefit from physical keys:
pixel dimensions alone do not establish a finger-sized physical target. Picker
layouts without a heading display validation errors through the draft border.
Touch Backspace deletes one codepoint immediately. Holding it repeats after
400ms, then every 80ms; after 2 seconds held, the interval becomes 50ms. Each
`tick(now)` deletes at most one codepoint and rebases the next interval, so a
slow frame never causes a catch-up burst. Release does not add a deletion.
Moving outside the original key's touch area, cancellation, hiding, changing
input sessions or rebuilding the key layout stops the hold; moving back does
not restart it. Reaching the beginning of the draft stops repeat work. Theme
changes preserve a hold when geometry stays unchanged. Call `tick(millis())`
regularly to service repeat; `finish()` only drains rendering. Programmatic
`backspaceInput()` and `keyboardKey("backspace")` remain single operations.
`TouchInput` pauses repeats on its first no-contact sample. Contact returning
within the normal 30ms release debounce resumes the same hold and its original
deadline, without another initial deletion. Stable release ends the hold.
Custom touch adapters can use `pausePointerRepeat(true/false)` around report gaps
and `stopPointerRepeat()` for a permanent stop, before the final `pointerUp()`.
The toolbar contains only Hide and, for password / PIN fields, Reveal. Full
QWERTY layouts align Hide's right edge and width with the final first-row
cell (P in letter mode), retaining the same geometry in symbol mode. Reveal
uses the same width, with 4px gaps between controls and the draft; both controls
remain as tall as the draft field. Grouped, numeric, circular and picker layouts
retain their respective control profiles.
Text fields can opt into offline Pinyin with `data-keyboard-pinyin="true"`.
The keyboard starts in English by default. `keyboardKey("pinyin-toggle")` activates
the same 中/英 key as touch. The keyboard displays pending Pinyin and offers
paginated candidates. Space or the confirmation key accepts the first
candidate on the current page. When a phrase is unavailable, selecting a
matched prefix leaves the remaining letters pending. When there is no match,
Space or confirmation inserts the raw spelling. Backspace edits the spelling
first. Pending letters do not change the draft or emit input events until
inserted. Generated firmware shares one flash dictionary and default GB2312
font across all enabled fields.
The descriptor's optional `pinyinOptions` flags are `PinyinDefaultChinese`,
`PinyinChinesePunctuation`, and `PinyinNumericShortcuts`. Chinese punctuation
maps comma, period, question mark and exclamation mark in Chinese mode. A mark
can accept an exact pending candidate and the punctuation in one validated edit.
`keyboardKey("PageUp")` and `keyboardKey("PageDown")` page through candidates.
`keyboardKey("Escape")` and the hardware Back action clear pending spelling
before hiding the keyboard. `keyboardKey("1")` through `keyboardKey("6")`
select the corresponding candidate on the current page when numeric shortcuts
are enabled.
The [standalone Pinyin engine](Pinyin/README.md) supplies composition and
lookup for both the native keyboard and the Studio WebAssembly preview.
Set `NICE_GFX_ENABLE_PINYIN=0` in the firmware compiler flags to omit engine
code and keyboard composition state when no field uses Pinyin. Apply the same
flag to the library and application sources. Standalone builds default to 1
for compatibility with generated `ui.h` files.
`keyboardKey("done")` activates the current confirmation key; `"hide"` and
`"backspace"` activate their current keys. Use `cancelTextInput()`, `clearInput()`,
`deleteInput()` and `moveInputCursor()` for direct draft editing. Regenerate
`ui.h` and update the runtime together. Text and Label nodes remain display-only.
Physical keys support sequential/spatial focus and activation. Focus outlines,
including automatic keyboard key outlines, start hidden and disappear on pointer
down, even on empty content. `inputButton/inputAction` reveal them for physical-key
operation; routing retains the last input mode. Logical focus and Focus/Blur events
remain active in touch mode. Programmatic `focus(id)` changes focus without changing
the input mode. Local media uses
preconverted RGB565 or RGB332 frames; arbitrary HTML img loading, general Grid/Flex reflow, arbitrary CSS properties,
per-part DOM nodes, per-state border/radius overrides, CSS group opacity, and browser
script execution are not implemented. The compiler must reject unsupported
syntax. Text resource input is expected to be valid UTF-8.

Shape fill/stroke colors, stroke width and points belong to immutable ShapeDesc
resources; changing Style does not rewrite those vector attributes. Use a dynamic
container background, icon color or preauthored shape visibility for status colors.
Expanded-panel focus transfer requires InputConfig; generated physical-key/focus
settings install it. Popup/Confirm do not block background input or trap focus.

## Rendering and memory

Each submitted frame copies scalar state and shares immutable dynamic text,
chart samples and style/geometry overrides. Writers copy chart samples only while
a frame still owns the old data; completed snapshots release shared references.
Compiled text stays in the resource storage until replaced. TileCanvas reads the
snapshot while RefreshScheduler protects DMA buffer ownership; next-frame changes
retain their dirty rectangles. The internal FrameContext owns both raster sides'
state, poses and geometry and releases source leases after transfer completion.
Unchanged geometry, ancestor clipping and text line spans are reused across frames
in both ordinary tile and native framebuffer rendering. Geometry or visible-height
changes rebuild the cache; a text-only change lays out that node alone.
A 32-band bitset selects candidate nodes in original paint
order for each tile; text drawing uses spans without temporary strings. Setters,
visibility and component animations invalidate affected old/new subtree rectangles;
routing, page transitions and edge preview still repaint the screen.

Component paint relationships are indexed per page/configuration, independently
of live selection/expansion values. Drawing reads those values from its frame,
including outgoing transition pages. `configureComponents()` rejects replacement
during a raster frame, and every successful replacement invalidates these indexes.

`configureRenderBudget(RenderBudget)` optionally limits raster pixels per tick
and applies a cooperative microsecond deadline to optional cache maintenance.
Defaults preserve full-frame acceleration. Required raster and transfer work may
exceed the configured time budget.

`beginUpdate/endUpdate` nest and postpone new frames until the outer update ends.
An already submitted frame can drain during the batch; setters are immediately
visible to getters and input, so this is a render batch, not a rollback transaction.
Font/gradient resources used by style overrides must remain alive and immutable
until every referring page and in-flight frame releases them.

`memoryStats()` estimates retained state/snapshot/cache/payload/tile/scratch capacity
with shared payloads counted once; it excludes allocator metadata, driver storage
and immutable flash resources. `runtimeStats/resetRuntimeStats` expose cumulative
frame, geometry, text layout, candidate, paint and transfer-pixel work. They
also count reused geometry/text, component index builds, timed ticks
and deferred maintenance. Tick timing is enabled by a profiling clock or a
microsecond budget; its maximum includes required work that exceeds that budget.
See [Graphics_Benchmark](../../examples/10_Performance/Graphics_Benchmark/README.md)
for performance measurements.

## Declarative component animations

Each NodeDesc has an AnimationDesc: effect, easing, trigger, duration/delay in ms,
repeat count (0 = infinite), and distance in pixels. Zero initialization disables
animation. Effects: FadeIn/FadeOut, SlideLeft/Right/Up/Down, Float, Bounce, Shake,
Pulse (opacity breathing), Blink. SlideLeft/Right start on the corresponding side;
SlideUp starts below and SlideDown starts above. Easing: Linear, EaseIn, EaseOut,
EaseInOut, BackOut and BounceOut. One preset per node, without layout reflow;
Optional compiled keyframes and local transforms are described below.

`NodeDesc::exitAnimation` is an optional immutable `AnimationDesc`
pointer. Exit effects are FadeOut and SlideOutLeft/Right/Up/Down; the latter keep
their final displacement. Exit descriptors use Manual and one finite cycle.
They are independent of the existing enter/click/manual preset. Accepted ordinary
navigation plays all initially visible exit animations from the current visual
pose, waits for their final frame/DMA completion, then changes the route. A hidden
exit node does not delay navigation. Guard rejection starts no exit animations.
`cancelNavigation()` cancels an uncommitted leave or Follow slide, restores animation poses,
keeps application mutations and history, and emits NavigationCancel once.

`PageDesc::enterTransition` and `exitTransition` are optional immutable descriptor
pointers: null inherits the project default; explicit None disables that side.
When either the outgoing exit or incoming enter is overridden, page exit completes
before history/RouteChange commit and page entry follows. Component entry runs
with page entry. Without page overrides the existing paired project transition
is preserved, after any component leave. Back/Home reverse slide direction.
An explicit initial-page enter override also runs on mount; an inherited project
transition preserves the existing immediate first-page behavior.
Completed interactive group/edge-back drags retain their gesture motion and do
not replay these authored effects. Mount/reset clears pending navigation.

Leave and entry keep using integer sampling, bounded state snapshots and the tile
renderer. Opacity needs tile scratch, never an extra full-screen framebuffer.
Call tick regularly through all phases; finish drains only the current frame.

Enter animations restart on mount and every successful page navigation; their
clock starts at the first tick after entry. Click animations restart on an allowed
Click and its ancestors, after Click listeners; canceled clicks do not start them.
Manual animations run only through playAnimation. Duration is 1–60000 ms, delay
0–60000 ms, repeat 0–1000, distance 0–1024 px; invalid descriptors fail mount.
Delay applies once before the first cycle. Finite animations retain their last
sample; fade-out ends at opacity zero and slide-out retains its displacement.
Other presets return to their base pose.

~~~cpp
// ID lookup and timing use the same contract as pointer input.
ui.playAnimation(ui_config::id("status"), millis()); // restart configured preset
ui.stopAnimation(ui_config::id("status"));           // restore base pose / opacity
bool active = ui.animationRunning(ui_config::id("status"));
// Call from the application loop, including while animations are running:
ui.tick(millis());
~~~

bounds(), clipping and hit testing include the node's and ancestors' translations.
Opacity multiplies down the ancestry and composites each node once over the tile
in RGB565 (not an offscreen subtree/group opacity). Fully transparent nodes cannot
receive a new hit. Hidden subtrees do not drive busy() or repaint; an already
started hidden animation catches up on the next visible tick. Off-page animation
state does not drive busy(); re-entering resets it. Infinite cycles handle uint32
clock rollover when tick is serviced regularly. All APIs must run on one UI task.

Animation changes invalidate old/new subtree bounds to erase old positions and
overlapping descendants. Rendering uses immutable per-frame snapshots, including opacity.
Fades lazily allocate at most one extra RGB565 tile of scratch memory (2 bytes per
tile pixel); they do not require a full-screen framebuffer. When finite animations
finish and dirty tiles drain, idle tick performs no display writes. finish() only
drains the current frame, never advances animation time. Test actual bus throughput
on hardware; no fixed frame rate is promised.

## Compiled keyframes and local transforms

`NodeDesc::motion` optionally references an immutable `MotionDesc`, with 2–16
normalized `MotionKeyframe` poses. The compiler resolves missing fields, delay
staggering and resource deduplication before export. Device sampling uses Q10
integer progress for x/y, opacity, uniform scale, clockwise integer-degree
rotation and rectangular reveal. Keyframes replace the node's main preset and
retain its `AnimationDesc` timing. A zero-frame descriptor attaches alternate
direction to a preset; a null pointer uses the preset sampler.
`repeat` counts single traversals, so alternate repeat=2 returns to the first
pose. Infinite alternate clocks rebase only whole pairs of traversals.

Rotation and uniform scale use one fixed pivot per node. Optional
`data-animation-pivot-x` and `data-animation-pivot-y` are integer percentages
from -1000 to 1000; omitted axes default to 50 (the center).
The compiler stores them as trailing `MotionDesc::pivotX` / `pivotY` fields;
`NICE_GFX_UI_PIVOT_MOTION_VERSION=1` identifies this capability.
C++ `{frames,count,flags}` initializers use the center defaults, including
Arduino toolchains using C++11; a constexpr constructor supplies optional pivot values.

For Media/Icon, 0/100 percent select the node box edges. For Shape they select
the first/last pixel centers, so a filled polygon endpoint at logical
`50,100` remains fixed with pivot `50,100`. Percentages apply to the full
node, including padding and borders; authored line vertices still use their
existing half-stroke inset. A stroked line endpoint therefore differs from the
box-edge pivot by that inset. Negative values and values above 100 place the
pivot outside the node. Position/opacity/reveal retain their existing meaning;
the pivot only affects rotation/scale and follows the node's animated position.
Rendering, `bounds()`, pointer hits and old/new dirty regions share the pivot.

~~~html
<gfx-polygon id="hand" style="position:absolute;left:100px;top:30px;width:11px;height:71px"
  points="50,100 20,0 80,0" data-view-width="100" data-view-height="100"
  fill="#ffffff" stroke="none" data-animation-pivot-x="50" data-animation-pivot-y="100"
  data-keyframes='[{"at":0,"rotation":0},{"at":100,"rotation":360}]'
  data-animation-duration="60000" data-animation-repeat="infinite"
  data-animation-easing="linear"></gfx-polygon>
~~~

Scale (0.125–4) and rotation (-360–360 degrees) are supported for Media/Icon
leaves, including their background, gradient, padding and border. The tiled
renderer samples their original image/mask directly, with fixed-point inverse
coordinates, nearest-neighbor filtering and the icon's coverage. It allocates
no full-image layer, keeps the same source coordinates across tile boundaries,
and applies node opacity once. Bounds and pointer hits use the same quantized
transform. Containers, text and controls support translation, opacity and
reveal, but cannot scale/rotate. Reveal clips descendants and pointer hits from
the selected edge; it does not change layout or resize content.

`NICE_GFX_UI_SHAPE_MOTION_VERSION=1` identifies scale/rotation support on all Shape
leaves. Authored line/polygon vertices are
transformed around the configured full-node pivot (center by default); circles, ellipses and rounded rectangles
use a bounded 64-segment contour during transforms. The original renderer remains
in use for unchanged poses. Geometry and destination clipping stay independent
of display tile boundaries. A fixed 64-pixel row block composites fill, stroke,
background and border before applying opacity once, with no heap or full-image
buffer. Shape keyframes cannot combine any nonidentity scale/rotation with any
partial reveal; both the compiler and native mount reject that combination.

`show(id)` reveals a node and restarts Enter/Show motion. `hide(id)` runs its
independent exit once from the current pose, then hides it after the final
accepted refresh completes. Without an exit it hides immediately. Repeated
hide is idempotent; show, stop and immediate `setVisible` cancel a pending hide.
`setVisible` retains its existing immediate behavior. Component expansion uses
the animated operations without changing Select's accepted Click/Input/Change
sequence.

`EventType::AnimationEnd` is a bubbling, non-cancelable notification after a
finite main animation or animated hide completes its final refresh. `value=0`
identifies main motion and `value=1` hide. Infinite loops, cancellation, stop,
restart and navigation departure do not emit it. Callback restarts/navigation
are protected from stale completion epochs. `finish()` drains the current
refresh but does not advance animation clocks.

Only animation-bearing nodes own sparse motion slots; live clocks and immutable
snapshot poses are separate. Storage is reserved during page initialization.
After first-use warming, sampling, transforms and ordinary completion delivery
allocate no heap memory. Unchanged integer poses invalidate no pixels.
Preset animations without completion listeners incur no additional end-frame fence.
The [AnimationGallery example](../../examples/07_UI/AnimationGallery/README.md)
demonstrates preset component animations such as fade, slide, and pulse.
