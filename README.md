# Marino Framework

Marino Framework is a small cross-platform UI starter. The project file is `<project>.mfproj`.
Interface files use `.ui`. Both are JSON, and each platform builds that interface
with native controls. HTML tutorials for applications and games are in
`docs/tutorials/`.

## Shared UI

Projects live outside the framework repository, by default in
`~/code/marino_apps/`. Each project directory contains an entry file named after
the directory, such as `~/code/marino_apps/example/example.mfproj`. A project
created from Studio also includes `README.md`, which links here because this
repository is what builds the application. Platform
implementations live under `platform/`. An entry file may list `.ui` files in `includes`. Each interface file lives in
its own directory under `ui/`, and the JavaScript for that interface lives in
the same directory. Images and sounds belong in `assets`.
Included objects are merged in order, including nested
objects such as `ui.controls`. When both files set the same property, the
including file wins. Arrays are replaced rather than concatenated. UI configuration lives under the top-level `ui` object. A parent
lists the controls it contains in `children`, and each of those controls is an
object nested there with its own `id`. The window's `layout.children` is that
list for the controls shown at startup. An entry in that list may instead be
the id of a root control from `ui.controls`, so a panel can live in its own
file and still be placed in the window. Layout type `vertical` stacks controls,
`horizontal` places them side by side in equal-width columns. A child with a
pixel `width` keeps that width, and the other children share the width that
remains. Resizing the window changes only the shared width. Set `spread` to
`false` on that layout to pack every child at its own width from the start.
Optional `align` is `start`, `center`, or `end`. It lines the children up on
the cross axis. A horizontal row defaults to `center`. `end` lines up the far
edges, so a button sits on the bottom of a labeled field. A child that takes a
percentage of that axis still stretches to fill it.
`center`
centers them. A layout may add a `media` array of responsive rules, like CSS
media queries: `{ "minWidth": 720, "type": "horizontal" }`. `minWidth` and
`maxWidth` are inclusive window widths (pixels on web, Linux and Windows; dp on
Android), at least one is required, and when several rules match, the last one
wins. Rules only switch between `vertical` and `horizontal`, and `center`
layouts do not support `media`. `window.width` and `window.height` set the Linux and Windows
window size. Android and web fill the screen or browser window. Set
`window.fullscreen` to `true` for a fullscreen window. `window.orientation` is
optional. `landscape` or `portrait` asks Android to lock that activity, and asks
the browser to lock the screen the same way when the page is allowed to. Linux
and Windows accept the value and keep the size from `width` and `height`. Any
other value is rejected when the application starts. `window.status` defaults to
`true` and shows a status line at the bottom. Set it to `false` to omit that line.
`window.title` sets the
native window title or browser tab title; it is not rendered as an in-app heading.
`application.icon` is an optional image path inside the project, relative to the
entry file. Each platform build converts that file into its own icon and applies
it to the build output: a Windows `.ico` on the executable and window, a web
`favicon.ico`, Linux hicolor PNGs with a `.desktop` file and the window icon,
and Android launcher mipmaps including an adaptive icon. Projects that omit it
keep the platform default. `application.description` is an optional string on
the entry file. Linux shows it as the application name in the desktop shell.
When that field is omitted, Linux uses `application.name`. `application.domain`
is an optional domain name, such as `example.com`. The build reverses its labels
and adds the project name, so `example.com` for a project named `app` is the
application id `com.example.app`. `application.id` is an optional reverse-DNS id used
when `application.domain` is omitted. Linux and Android use that id for the
exported application. Linux installs a desktop file for it into the user
applications directory so the shell can show that name. A build that sets
neither keeps the shared id `org.marino.starter` and does not install a
separate desktop name. `application.version` is an optional non-empty version
string on the entry file and defaults to `"1.0"`. Android uses it as
`versionName`, and Windows uses it for the executable version metadata.
`application.versionCode` is an optional positive integer on the entry file and
defaults to `1`; Android uses it as `versionCode`.

`platforms` is an optional array on the entry file. Each name is `linux`,
`windows`, `android`, or `web`, listed once. A build is refused for a platform
that is not listed. When the field is omitted, every platform is supported.

`ui.splash` is optional. It shows an image centered in the window when the
application opens, then reveals the UI. `splash.image` is a JPEG, PNG, or GIF
path inside the project, relative to the entry file. `splash.duration` is an
optional positive integer in milliseconds and defaults to 2000.
`splash.backgroundColor` is an optional `#RRGGBB` color behind the image. When
it is omitted, the splash uses `window.backgroundColor`.
`resources` is an optional array on the entry file. Each item is a JPEG, PNG,
GIF, or WAV path inside the project. Those files are embedded with the project.
A file that is not listed there, and is not `splash.image`, is left out.
Controls can also use a `media` array with the same width bounds and a
`visible` boolean to show or hide them responsively. The last matching rule
wins; controls are visible when no rule matches.
The window has no default padding around its children; set a control's `margin`
to keep it inset from the window edge. Android keeps that edge clear of the
status bar, navigation bar, and display cutout.
Supported controls are buttons, labels, combo boxes, text fields, checkboxes,
radio groups, sliders, selectable lists, tabs, and scrollable panels. When the window
shows a status line, control values and menu selections update that line.
The status line stays one line. Line breaks are shown as spaces, and text that
does not fit is shortened.
Controls are nested under the parent that contains them. `ui.controls` holds
only root controls, keyed by id: panels that live in their own files, and
panels that are mounted later. A panel file defines its panel in that object
and nests the panel's controls inside the panel's `children`. The `menus`
collection is rendered as the platform's menu affordance.

```json
"children": [
  {
    "id": "settings",
    "type": "group",
    "children": [
      { "id": "name", "type": "textField", "label": "Name", "value": "" }
    ]
  }
]
```

Any control may specify optional `backgroundColor` and `foregroundColor` values in `#RRGGBB` format. `window.backgroundColor` and `window.foregroundColor` color the window, title, menus, and status. An optional `ui.theme` object sets the default `backgroundColor` and `foregroundColor` for controls that do not set their own. A color on a control overrides the theme. When a background is set and no foreground is set, the framework uses black or white text, whichever has higher contrast on that background.
Any control may specify `borderStyle` (`solid`, `dashed`, `dotted`, or `none`), `borderColor` (`#RRGGBB`), and `borderWidth` (a non-negative integer). Setting any border field enables a border with solid style, 1-unit width, and black color by default; `none` disables it.
Each menu has `label` and `items`. A leaf item has `text` and `message`, which is
shown in the status line when the window has one. A leaf may also set `action`
to `{ "file", "function" }`, the same shape as a control action, and that
function runs when the item is chosen. An item may set `items` instead of
`message` to open a submenu. Leaf items that share a `group` are one radio
choice. `dom.setMenuChoice(group, text)` selects a choice without running its
action. `dom.setMenuEnabled(text, enabled)` enables or grays out every ordinary
menu item with that `text`. Radio items are left as they are. An unknown text
does nothing. The control fields are:

| Type | Fields |
| --- | --- |
| `label` | `text` |
| `button` | `text`, `clickedText`, optional `icon` (`add`, `apply`, `assets`, `back`, `delete`, `design`, `down`, `edit`, `embed`, `import`, `open`, `preview`, `save`, `script`, or `up`). An icon replaces the label. `text` stays the accessible name and the tooltip |
| `comboBox`, `radioGroup`, `list` | `label`, `options`, `selectedIndex` |
| `textField` | optional `label`, `value`, optional `placeholder`, optional `password`, optional `autocomplete` (passed to the browser on web), optional `plainKeys`. Omitting `label` draws the field with no caption, and the status line uses the control id. A password field shows `hidden` in the status line, when that line is shown, instead of the typed text. A button beside a password field shows or hides the characters, using an eye icon when the platform can show one. `plainKeys` set to `true` delivers plain keys for that field through `api.onKey` |
| `textArea` | `label`, `value`, optional `highlight` (`javascript`), optional `readOnly`, optional `followEnd`, optional `plainKeys`. `plainKeys` set to `true` delivers plain keys for that area through `api.onKey` |
| `checkbox` | `label`, `checked` |
| `slider` | `label`, `min`, `max`, `value` |
| `scrollPanel` | `label`, `height`, `children` (nested controls) |
| `panel` | `children` (nested controls). A panel is a page. Add a `label` control first to show a heading. Panels may be left out of `window.layout.children` and mounted later |
| `group` | `children` (nested controls), optional `layout` (`type` `vertical` or `horizontal`, optional `spread`, optional `align`, optional `media`; defaults to vertical). `spread` defaults to `true`. `align` is `start`, `center`, or `end` and defaults to `center`. An unlabeled container for arranging controls |
| `tabs` | `children` (one or more pages), `selectedIndex`. Optional `leading` holds controls drawn before the tab strip; those controls are not pages. A page uses its `title` as the tab text when that is set, and otherwise its `label`, `text`, or id. Choosing a tab runs `change`. `dom.getSelectedIndex(id)` reads the selected page. `dom.setSelectedIndex(id, index)` selects a page and does not run `change` |
| `image` | No required fields. `dom.setImage(id, data)` shows a JPEG, PNG, or GIF. `data` is base64, or a `data:` URL, and `""` clears the picture |

Any control may set `center` to `true` to center it horizontally in its parent.
Optional `width` and `height` accept positive integer layout units or percentage
strings greater than 0% and up to 100%, measured against the parent’s available
size. Set `fontSize` to a positive integer for a size in pixels, or to a string
such as `16px` or `12pt`. A point is 1/72 inch and a pixel is 1/96 inch, so
`12pt` and `16px` are the same size. Android draws one pixel as one dp.
Set `maxWidth` to a positive integer in layout units (pixels on web, Linux and
Windows; dp on Android) to cap a control's width; it shrinks further when its
parent is narrower.
Optional `aspectRatio` is a positive number, the control's width divided by its
height. The control becomes the largest rectangle of that ratio that fits in the
window after the other controls use their own height. A group with an aspect
ratio shares that rectangle equally among its children, and those children do
the same, so a grid of buttons scales up and down with the window.
For `scrollPanel`, `height` continues to size the scrollable viewport.
For a list, `height` sizes that same scrolling viewport, so `100%` fills the
height available in its parent. On Android the window scrolls as well, and a
drag that starts on the list scrolls the list when it has more rows.
A list may set `contextMenu` to menu items, using the same item fields as the
window menu. Right-clicking a row, or pressing a row on Android, selects that
row without running `change` and shows the menu. Choosing an item runs its action.
A list may also set a `reorder` action. Dragging a row reports that action with
`event.from` (the row picked up), `event.index` (the row under the pointer), and
`event.place`. `place` is `start` once the pointer has moved a few pixels, then
`before`, `after`, or `into` as it moves, then `drop` on release or `cancel` if
the drag is abandoned. The `start` place uses the action's return value, and
`true` allows the drag. The other places ignore the return value. Undefined is
the same as `false`. `dom.setDropMark(id, index, place)` draws the new location
on that row when `place` is `before`, `after`, or `into`. An index below 0, or
an empty place, clears it. The action decides which drops are allowed, and a
location that is not allowed is left unmarked. A list without `reorder` does not
gain this gesture. On Android, a drag that starts on that list still scrolls it.
`dom.setDragSource(id, index)` moves an in-progress list drag to row `index`.
The source highlight follows that row when the drag is armed, and the drop
reports the new index. The control must be a list that is currently being
dragged, and `index` must be an integer inside the row list.
`dom.setContextMenu(id, items)` replaces the context menu of a list that
already shows one. `items` uses the same fields as a window menu. An empty
array hides the menu. The context script runs before the menu opens, so a
script can replace the items and the menu that appears is the new one. A
submenu needs at least one item and cannot also have an action. A control that
is not a list, or a list with no context menu, throws.
A text area with a `height` uses that same viewport. `100%` fills the height
left in its parent after the controls above it. Set `highlight` to `javascript`
to color keywords, strings, comments, and numbers in a monospace font. Enter
keeps the line's indent and adds a level after `{`, `(`, or `[`. A `}`, `]`,
or `)` typed on a blank line, along with Tab, Shift+Tab, and Backspace, moves
by one indent. The indent is two spaces unless the text already uses tabs or a
wider run of spaces. The first syntax error is underlined and described under
the editor. `dom.setHighlight(id, language)` switches a text area created with
`highlight` set to `javascript`. `language` is `javascript` or `text`. `text`
shows the characters as plain text and does not report a JavaScript syntax
error. Any other language throws. The value stays plain text. `readOnly` set to `true` keeps the text from being edited.
`followEnd` set to `true` scrolls to the end when the value changes.

Controls can define JavaScript handlers by event. Script paths are relative to
the application entry file's directory (the project directory here):

```json
"actions": {
  "click": { "file": "actions.js", "function": "handleClick()" }
}
```

The `function` value is a JavaScript statement. The host runs that statement when the event fires. `mainWindow.back()` calls that method. `mainWindow.back` only reads the method and does not call it. The statement can use the global `dom` object and an `event` argument with `type`, `targetId`, `text`, `value`, and `checked`.
A button click shows `clickedText` in the status line when that line is shown. After the action returns, the button label becomes `clickedText` only when that action did not call `dom.setText` on the button. A button with an `icon` keeps its icon.
Every platform evaluates project JavaScript in one shared global scope.
All embedded `.js` files in the project are loaded automatically in sorted
project-relative path order before `.ui` actions run, so `.mfproj` and `.ui`
files do not need to list them. Directories named `build`, `tests`, or `test`
and files ending in `.test.js` or `.spec.js` are skipped automatically.
Because files are evaluated independently, keep top-level code to definitions
(constructors and functions). Instantiate objects and wire them inside one
`api.onReady(...)` callback. A `scripts` array in a `.ui` or `.mfproj` file is
ignored.

The application entry file decides which native components are built.
`components` is an array of names: `accelerometer`, `ads`, `audio-core`, `crypto`, `file`,
`file-picker`, `graphics`, `graphics-assets`, `graphics-audio`, `graphics-fx`, `graphics-motion`, `graphics-physics2d`, `graphics-physics3d`, `graphics-snapshot`, `graphics-tilemap`, `graphics-ui`, `http`, `oauth`, `sound`, `workspace`,
`workspace-core`, `workspace-editor`, and `workspace-transport`. Each listed name is compiled into that platform's application, and
the host installs the matching object on `api`. A name that is left out is not
linked or copied, and the script does not see that object. `graphics` includes
`graphics-ui`, `graphics-assets`, `graphics-audio`, `graphics-fx`, `graphics-motion`, `graphics-physics2d`, `graphics-physics3d`, `graphics-snapshot`, and `graphics-tilemap`. `sound` and `graphics-audio` include
`audio-core`, the shared mixer and PCM WAV decoder. `workspace` includes `workspace-core`, `workspace-editor`, and `workspace-transport`. `file` does not include `file-picker`. Listing `graphics` keeps the scene graph, both physics solvers, tilemaps, effects, motion, cooked meshes, pools, and snapshots,
builds the graphics control, and builds scene audio on that mixer.
A name may start with `-` to drop a capability another name would include. `["graphics", "-graphics-physics2d", "-graphics-physics3d"]` keeps the scene graph and leaves out both physics solvers. `["graphics", "-graphics-tilemap", "-graphics-fx", "-graphics-motion"]` keeps sprites and leaves out tilemaps, effects, and motion. `["graphics", "-graphics-assets", "-graphics-snapshot"]` keeps sprites and leaves out cooked meshes, materials, pools, and snapshots. `["file"]` reads and writes storage and leaves out pickers and workspace. `["workspace", "-workspace-editor", "-workspace-transport"]` keeps project documents and leaves out the editor and the host bridge.
Listing only `graphics-ui`
builds that control and leaves out world simulation, physics, tilemaps,
particles, mesh renderers, and the mixer. `graphics-ui`, `graphics-assets`, `graphics-audio`, `graphics-fx`, `graphics-motion`, `graphics-physics2d`, `graphics-physics3d`, `graphics-snapshot`, `graphics-tilemap`, `audio-core`, `file-picker`, `workspace-core`, `workspace-editor`, and `workspace-transport` do not add an `api` object. `sound` adds `api.sound`. A build with neither `sound` nor `graphics-audio` does not compile the mixer. `api.encrypt` and
`api.decrypt` are installed with `crypto`. `accelerometer` and `ads` are built
for Android and web. Linux and Windows accept those names and leave
`api.accelerometer` and `api.ads` unset. Included JSON
files cannot list `components`. Omitting the array builds none of these
components. When the entry lists `oauth`, Linux, Windows, and a web page on
localhost finish Google sign-in through a loopback address. Android returns
through the application.

```json
"components": ["http", "sound"]
```

`tools/component_matrix.py` checks the units below against the Linux, Windows, and Android recipes. A child in **Depends on** is compiled on those hosts only when the parent is selected too. The web build still copies a child module when the parent is left out.

| Component | Depends on | Units |
| --- | --- | --- |
| `accelerometer` |  | linux: none; windows: none; android: `AccelerometerApi.kt`; web: `accelerometer-api.js` |
| `ads` |  | linux: none; windows: none; android: `AdsApi.kt`; web: `ads-api.js` |
| `audio-core` |  | linux: `sound_mixer.c`; windows: `AudioEngine.cs`, `SoundMixer.cs`, `SoundOutput.cs`; android: `AudioCore.kt`; web: `sound-mixer.js` |
| `crypto` |  | linux: `crypto_client.c`; windows: `CryptoApi.cs`; android: `CryptoApi.kt`; web: `crypto-api.js` |
| `file` |  | linux: `file_client.c`; windows: `FileApi.cs`; android: `FileApi.kt`; web: `file-api.js`, `file-hooks.js` |
| `file-picker` | file | linux: guarded in `file_client.c` (`MARINO_CAP_FILE_PICKER`); windows: `FilePicker.cs`; android: `FilePicker.kt`; web: `file-picker.js` |
| `graphics` |  | linux: `graphics_api.c`, `graphics_scene.c`, `graphics_schema.c`, `graphics_view.c`, `graphics_world.c`; windows: `GraphicsApi.cs`, `GraphicsCanvas.cs`, `GraphicsDevice.cs`, `GraphicsMotion.cs`, `GraphicsPrimitives.cs`, `GraphicsProjection.cs`, `GraphicsReplication.cs`, `GraphicsSchema.cs`, `GraphicsText.cs`, `GraphicsWorld.cs`, `PlayRealmApi.cs`; android: `GraphicsApi.kt`, `GraphicsExtras.kt`, `GraphicsHud.kt`, `GraphicsMotion.kt`, `GraphicsParticles.kt`, `GraphicsPhysicsHooks.kt`, `GraphicsPhysicsTypes.kt`, `GraphicsProjection.kt`, `GraphicsSchema.kt`, `GraphicsSimHooks.kt`, `GraphicsWorld.kt`, `PlayRealmApi.kt`; web: `graphics-api.js`, `world-late.js`, `world-model.js`, `world-sim.js` |
| `graphics-assets` | graphics | linux: guarded in `graphics_mesh_assets.inc` (`MARINO_CAP_GRAPHICS_ASSETS`); windows: `GraphicsMaterials.cs`, `GraphicsMeshAssets.cs`; android: `GraphicsAssets.kt`; web: `graphics-assets.js` |
| `graphics-audio` |  | linux: scene audio in `graphics_world.c`; windows: `GraphicsAudio.cs`; android: scene audio in `GraphicsWorld.kt`; web: `graphics-audio.js` |
| `graphics-fx` | graphics | linux: guarded in `graphics_pp8.inc` (`MARINO_CAP_GRAPHICS_FX`); windows: `GraphicsParticles.cs`, `GraphicsRibbons.cs`; android: `GraphicsFx.kt`; web: `graphics-fx.js` |
| `graphics-motion` | graphics | linux: guarded in `graphics_motion.inc` (`MARINO_CAP_GRAPHICS_MOTION`); windows: guarded in `GraphicsMotion.cs` (`MARINO_CAP_GRAPHICS_MOTION`); android: `GraphicsMotionUnit.kt`; web: `graphics-motion.js` |
| `graphics-physics2d` | graphics | linux: guarded in `graphics_world.c` (`MARINO_CAP_GRAPHICS_PHYSICS2D`); windows: `GraphicsDynamics2d.cs`, `GraphicsPhysics2d.cs`; android: `GraphicsPhysics2d.kt`; web: `graphics-physics2d.js` |
| `graphics-physics3d` | graphics | linux: guarded in `graphics_world.c` (`MARINO_CAP_GRAPHICS_PHYSICS3D`); windows: `GraphicsPhysics3d.cs`; android: `GraphicsPhysics3d.kt`; web: `graphics-physics3d.js` |
| `graphics-snapshot` | graphics | linux: guarded in `graphics_snapshot.inc` (`MARINO_CAP_GRAPHICS_SNAPSHOT`); windows: `GraphicsPool.cs`, `GraphicsSnapshot.cs`; android: `GraphicsSnapshot.kt`; web: `graphics-snapshot.js` |
| `graphics-tilemap` | graphics | linux: guarded in `graphics_pp8.inc` (`MARINO_CAP_GRAPHICS_TILEMAP`); windows: `GraphicsNavigation.cs`, `GraphicsTilemap.cs`; android: `GraphicsTilemap.kt`; web: `graphics-tilemap.js` |
| `graphics-ui` |  | linux: `graphics_ui_host.c`; windows: `GraphicsUiHost.cs`; android: `GraphicsUi.kt`; web: `graphics-ui.js` |
| `http` |  | linux: `http_client.c`; windows: `HttpClientApi.cs`; android: `HttpClientApi.kt`; web: `http-client.js` |
| `oauth` |  | linux: `oauth_client.c`; windows: `OauthApi.cs`; android: `OauthApi.kt`; web: `oauth-browser.js` |
| `sound` |  | linux: `sound_player.c`; windows: `SoundApi.cs`; android: `SoundApi.kt`; web: `sound-api.js` |
| `workspace` |  | linux: `workspace_client.c`; windows: `WorkspaceApi.cs`; android: `WorkspaceApi.kt`; web: `workspace-api.js`, `workspace-hooks.js` |
| `workspace-core` | workspace | linux: guarded in `workspace_client.c` (`MARINO_CAP_WORKSPACE_CORE`); windows: `WorkspaceCore.cs`; android: `WorkspaceCore.kt`; web: `workspace-core.js` |
| `workspace-editor` | workspace | linux: guarded in `workspace_client.c` (`MARINO_CAP_WORKSPACE_EDITOR`); windows: `WorkspaceEditor.cs`; android: `WorkspaceEditor.kt`; web: `workspace-editor.js` |
| `workspace-transport` | workspace | linux: guarded in `workspace_client.c` (`MARINO_CAP_WORKSPACE_TRANSPORT`); windows: `WorkspaceTransport.cs`; android: `WorkspaceTransport.kt`; web: `workspace-transport.js` |
| `net` |  | linux: `net_client.c`; windows: `NetApi.cs`; android: `NetApi.kt`; web: `net-api.js` |

When the entry lists `graphics`, the host adds a `graphics` control and
`api.graphics`. Place the control with the same `width`, `height`, and
`aspectRatio` as any other control. From `api.onReady`, call
`api.graphics.view(id)` with that control's id. The call returns a stage that
keeps the scene. `stage.sprite`, `stage.mesh`, `stage.camera`, `stage.set`,
`stage.remove`, `stage.onFrame`, and `stage.onPointer` update the scene, and
the host draws it. `onFrame` receives `{ time, width, height }` in seconds and
layout pixels. `onPointer` receives `{ type, x, y, pointerId }` in the
surface's layout pixels. `type` is `down`, `move`, or `up`. Flat drawing uses
the top-left corner as the origin and points y down. A sprite's `x` and `y`
are its anchor, which defaults to the center, and rotation is degrees
clockwise. Solid drawing is right-handed with y up. Mesh positions and the
camera are world units, and rotations are degrees. Available mesh shapes are
described below. Colors are `#RRGGBB` or `#RRGGBBAA`. The control's `backgroundColor`
clears the surface, or `#101418` when that color is omitted. Layout pixels and
the framebuffer's physical pixels can differ. If the GPU cannot be created,
the control stays blank and `api.graphics` throws. A sprite is a colored
rectangle, or a circle when `circle` is true. `image` is an optional path,
relative to the project, of a JPEG, PNG, or GIF file listed in `resources`.
The image fills the sprite rectangle and is multiplied by the sprite color.
Omitting `image` keeps the flat color. An image may name a sprite with
`path#spriteName`. The draw uses that sprite's UV window. A missing name throws
`Sprite '<name>' was not found in '<path>'.` The other material is one lit mesh.
A graphics control is one world. It can be the only control in the window, or
one panel among the others. Each control has its own scene, clock, and pause.
A graphics control can name a starting picture with `scene`. The path is
relative to the project. The first `api.graphics.view(id)` reads that file
before it returns. A `.scene` file is JSON. `objects` lists the placed parts.
Each part has an `id` and either a `component` path relative to the scene file
or a `components` array. `children` lists parts in that part's frame. `parent`
names an id that is already in the scene. Fields on the scene part replace the
same fields from the component. `camera` is optional and uses the same fields
as `stage.camera`. An empty scene is legal, and a missing camera leaves the
default camera.

A `.component` file is either one drawable or a prefab. A drawable sets `kind`
to `sprite` or `mesh`, plus the fields those calls accept. A prefab sets
`components` to an array and may set `children`. A component object sets
`type` to `sprite`, `mesh`, `camera`, or `script`. A sprite or a mesh uses the
fields of those calls. A camera uses `targetX`, `targetY`, `targetZ`, and
`fov`, and its position is the node's world position. The first camera
component is the view when the scene has no camera and the script has not
called `stage.camera`. A script names lifecycle actions with the same
`{ "function": "..." }` shape as a button. The names are `awake`, `start`,
`update`, `lateUpdate`, and `onDestroy`. The function body receives `event`.
`event.type` is that name, `event.targetId` is the node, `event.view` is the
graphics control, and `event.time` and `event.dt` are seconds. The other event
fields match a control action and are empty. At least one lifecycle action is
required. Awake runs before `view` returns, parents before children. Start runs
on the first frame the node is active, then update, then lateUpdate.
`onDestroy` runs children first. A node created during update starts on the
following frame. One bad script reports `JavaScript action failed (<id>):`
and the message. A timer uses `timer <id>` in that place. The others still run.

`stage.instantiate(description)` adds a part from a component path or an inline
`components` array and returns its id. `id` may be omitted. `stage.remove(id)`
removes that node and its children. `stage.node(id)` returns the local transform, `parent`, `children`,
`components`, `enabled`, `active`, `tag`, `layer`, and the world pose as
`worldX`, `worldY`, `worldZ`, `worldRotation`, `worldRotationX`,
`worldRotationY`, `worldRotationZ`, `worldScaleX`, `worldScaleY`, and
`worldScaleZ`. `stage.get(id)` still returns the drawn sprite or mesh.
`stage.set` accepts `parent`, `scaleX`, `scaleY`, and `scaleZ` as well as the
drawn fields. A parent change keeps the local numbers. `stage.set(id, { parent, keepWorld: true })`
writes a new local pose that keeps the previous world pose. `keepWorld` without
`parent` throws `keepWorld requires parent.` A node cannot parent itself or
one of its descendants.

A scene object and any component may set `enabled` to false. It defaults to
true. A disabled node does not draw, and neither do its children. It skips
`start`, `update`, and `lateUpdate`. Awake still runs when the node is created,
and `onDestroy` still runs on remove. Start runs once, on the first frame the
node is active. `stage.set(id, { enabled: false })` toggles the node.
`stage.setComponentEnabled(id, index, enabled)` toggles the component at that
place in `stage.node(id).components`. A disabled sprite or mesh is left out of
the draw list, a disabled script skips its lifecycle, and a disabled camera is
skipped. `active` is true when the node and every ancestor are enabled. An
inactive node can still be read by id.

A scene object may set `tag` to a string. It defaults to `""`. It may set
`layer` to an integer from 0 through 31. It defaults to 0. `stage.set` changes
either one, and `stage.node` returns both. A layer outside that range throws
`layer must be an integer from 0 through 31.` The project file may set
`application.layers` to an array of up to 32 names. A missing name is `Layer0`
through `Layer31`. The runtime stores the layer number.

`stage.addComponent(id, component)` appends a component and returns its
index. A script added this way runs `awake` before the call returns, and
`start` on the next frame. `stage.removeComponent(id, index)` runs `onDestroy`
for a script at that index and drops the component. The node stays.
`stage.components(id, type)` returns copies of the components of that type.
Each copy has `index`, its place in `stage.node(id).components`. An unknown
type throws `Unknown component type` and the quoted type. `stage.get` still
returns the first sprite or mesh. One sprite or mesh draws as `id`. Several
draw as `id#0`, `id#1`, and so on, counting only sprites and meshes.

A sprite may set `sortingLayer` and `order`. Both are integers and default to
0. Meshes draw first. Sprites draw after them: a lower `sortingLayer` draws
first, then a lower `order`, then scene order. The project file may set
`application.sortingLayers` to an array of `{ "id", "name" }`. The runtime
stores `id`. Studio shows `name`.

A script may set `fields` to an object. Each value is a finite number, a
string, a boolean, or an array of those. `event.fields` on a script call is a
copy. Changing the copy leaves the component as it was. `stage.field(id, index, name)`
returns the live value. `stage.setField(id, index, name, value)` replaces it
and does not write the scene file. A missing name throws `script has no field`
and the quoted name.

A script may set `onEnable`, `onDisable`, and `fixedUpdate`. `onEnable` runs
after `awake` when the node is active, and again when the node or the script
becomes active. `onDisable` runs when either becomes inactive, and before
`onDestroy` when an active script is removed. `order` is a number, default 0.
A lower `order` on the same node runs first. The same `order` keeps component
order. `fixedUpdate` is recorded here and stepped by the fixed timestep. The
default step is 0.02 seconds. `stage.setFixedStep(seconds)` sets it. The value
must be greater than 0 and at most 0.1. Anything else throws
`fixed step must be greater than 0 and at most 0.1.` Each frame adds the scaled,
capped `dt` to an accumulator. Each slice runs `fixedUpdate` with `event.dt`
equal to the step times the time scale, and `event.time` at the end of that
slice. At most 4 slices run in one frame. Leftover time stays. Pause and a time
scale of 0 add nothing. `stage.alpha()` returns the leftover divided by that
slice. A long frame can leave it at 1 or more. The slices run after `start` and
before `update`.

A child is drawn in its parent's frame. Sprite parents rotate that offset
clockwise, with y down. A mesh anywhere above the parent rotates it
right-handed, with y up, applying z, then y, then x. Rotations add. Scales
multiply the child's size and offset, and each scale must be greater than 0.
`stage.setPause(paused)` freezes that control. While it is paused its scripts
and `onFrame` do not run, and the paused gap is not added to the next `dt`.
`stage.setTimeScale(scale)` multiplies `dt`. The scale is a finite number of 0
or more. A scale of 0 still calls the scripts with `dt` 0. `stage.time()`
returns the scaled seconds. One frame contributes at most 0.1 seconds.

`stage.find(id)` returns that id, or `""` when the node is missing.
`stage.findTag(tag)` and `stage.findLayer(layer)` return new arrays of ids in
scene order. They include inactive nodes. `stage.broadcast(name, extra)` queues
that call on every active script that has the action. `name` is `update`,
`lateUpdate`, `fixedUpdate`, or `on` plus an ASCII letter and then letters or
digits, such as `onHit`. `event.type` is that name. `extra` may set `text`,
`value`, `checked`, `from`, `index`, and `place`. Another key throws
`broadcast field '<key>' is not an event field.` An unknown name throws
`Unknown broadcast '<name>'.` The calls count toward the 10000 call budget.
Past the budget while queuing throws `Too many script calls.` and does not add
that call. `update`, `lateUpdate`, and `fixedUpdate` still wait until the
script has started. A custom `on` name runs on an enabled script of an active
node even when start has not run. A disabled script is skipped. Order is scene
order, then script `order`, then component index.

`stage.after(seconds, source)` and `stage.every(seconds, source)` return an
integer id starting at 1. `source` is the function body string. `seconds` is a
finite number greater than 0. `stage.cancel(id)` drops that timer. An unknown
id does nothing. The timer runs after lateUpdate and before `onFrame`.
`event.type` is `after` or `every`, `event.dt` is the scaled capped frame
`dt`, and `event.targetId` is `""`. Pause and a time scale of 0 do not advance
timers. `every` schedules the next fire from the scheduled time. One frame
fires a timer at most 4 times. `stage.load` cancels timers.

`stage.load(path)` runs `onDestroy` for every node that is not `persist`,
cancels timers, then places that scene the way `view` does. The graphics
control's `scene` property stays as it was written. `stage.loadAdditive(path)`
adds that scene's objects. An id that already exists throws
`A graphics object with id '<id>' already exists.` A scene object may set
`persist` to true. It survives `stage.load` and does not survive `stage.remove`.
`stage.unload(path)` removes the nodes that entered with that load, children
first, then their `onDestroy`. A persistent node from the base scene stays. A
load that throws removes only the nodes it added. `stage.node` includes
`scene`. An empty path throws `load requires a scene path.`,
`loadAdditive requires a scene path.`, or `unload requires a scene path.`
The Linux player keeps that world for the life of the view. `addComponent`,
`removeComponent`, `components`, `field`, `setField`, `find`, `findTag`,
`findLayer`, `broadcast`, `after`, `every`, `cancel`, `load`, `loadAdditive`,
`unload`, `setPause`, `setTimeScale`, `setFixedStep`, `alpha`, and `time`
run on it. `setComponentEnabled` applies to every component index.
`stage.set(id, { enabled: false })` hides that node and its children.
`stage.set` with `keepWorld` keeps the world pose. On the Linux player,
`audio`, `mix`, `tile`,
`setTile`, `emit`, `timeline`, `path`, `navPath`, `navBlock`, `navClear`,
`capture`, `apply`, `stats`, `pool`, `acquire`, `release`, `move3d`,
`raycast3d`, `replicate`, `remote`, and `interest` throw
`The Linux stage keeps one drawable per id.`. `stage.safeArea` returns
`{ left: 0, top: 0, right: 0, bottom: 0 }` on Linux.

`stage.get(id)` returns the placed part, including `kind`, world position,
size, rotation, `circle`, `color`, and `image`. Pointer behavior stays in the
script. A component type the host does not know throws `Unknown component type`
and the quoted type.

Studio play on the web build runs the open scene in a same-origin sandbox
iframe. Native Studio builds start a second script context with the same `api`
surface through `api.playRealm`: JavaScriptCore on Linux, Jint on Windows, and
Rhino on Android. The realm's `api` has graphics, sound, input, and file
storage, plus accelerometer and http when the project lists them. It
has no `workspace`. Stop drops that realm and reloads the editor world from
the document. An unsaved edit made before play stays in the document. A player build outside
Studio still reports a script error on the status line. In Studio the console
row is `<id>: <message>` and the hierarchy selects that node when it exists.

Beside a source file, `<file>.import.json` names the importer. `source` is a
path relative to that file. The importers are `texture`, `atlas`, `audio`,
`font`, and `mesh`. The build writes `imported/` and `imported/index.json`.
Authors do not edit `imported/`. A missing source throws
`Import source '<path>' was not found.`

A texture import may set `filter` to `linear` or `nearest` (default `linear`),
`wrap` to `clamp` or `repeat` (default `clamp`), `pixelsPerUnit` (default 1),
and `sprites`. Each sprite is `{ name, x, y, width, height, pivotX, pivotY }`
in pixels from the top left. The pivot defaults to 0.5, 0.5. An image with no
import file stays linear and clamp.

An atlas import sets `textures` to an array of texture imports or images,
relative to the import file. `maxSize` is an integer power of two from 256 to
4096 and defaults to 2048. `padding` is an integer from 0 through 8 and
defaults to 1. The cooker packs the pictures onto one PNG. A picture that does
not fit throws `Atlas '<path>' does not fit in <size>.` A sprite image of
`atlas.png#hero` uses that table.

An audio import cooks a PCM WAV into 16-bit frames. `api.sound.play` of a
`.wav` still uses the one voice and still interrupts it. Workspace text reads
and writes stay at 8 MB. Binary reads, writes, and imports allow 64 MB. A
larger text file throws `File is larger than 8 MB.` A larger binary file throws
`File is larger than 64 MB.`

A font import cooks a `.ttf` or `.otf` into a PNG and JSON with `size`,
`lineHeight`, and `glyphs`. `size` is a positive integer in pixels and defaults
to 32. `characters` is a string and defaults to the printable ASCII from space
through `~`. Each glyph records `u0`, `v0`, `u1`, `v1`, `width`, `height`,
`advance`, `offsetX`, and `offsetY`. A missing glyph is omitted. A glyph with
no ink, such as space, stays in the JSON with UV `0, 0, 0, 0`. `size` must be
a positive integer. `characters` must be a string. The source must be a TTF or
OTF, or the cooker throws `Font '<path>' must be a TTF or OTF.` A source that
cannot be read throws `Font '<path>' could not be read.`

A mesh import cooks a static glTF 2.0 file and its external `.bin`. The cooker
reads `POSITION`, `NORMAL`, and `TEXCOORD_0`. Skins, animations, morphs, and
extensions throw `Mesh import supports static glTF meshes.` The cooked file is
little-endian `MMSH` version 1: vertex count, index count, flags, then
`float32` positions, normals when flag bit 0 is set, then `u, v`, then
`uint16` indices. A mesh over 65535 vertices throws
`Mesh '<path>' exceeds 65535 vertices.` Axes are stored as authored. A sibling
JSON records `{ min, max }` bounds and the albedo path when the first material
has a base-color texture. A bad magic or version throws
`Mesh '<path>' is not a Marino mesh.`

Windows renders cooked static mesh geometry, using supplied normals or generated
face normals. A `mesh` path may name the source, such as `assets/shape.gltf`,
or the cooked file, `imported/assets/shape.gltf.mesh`. The node transform,
dimensions, color, camera mask, and depth testing apply. Windows does not yet
render skinning or imported mesh colliders.

`api.input.down(code)`, `pressed(code)`, and `released(code)` read the keys and
mouse buttons for this frame. `pressed` is true on the frame the control went
down. `released` is true on the frame it went up. The names are the ones
`api.onKey` already delivers, plus `Space`, `Enter`, `Tab`, `Shift`, `Control`,
and `Alt`. Mouse buttons are `MouseLeft`, `MouseRight`, `MouseMiddle`,
`MouseBack`, and `MouseForward`. `api.input.pointer(index)` returns
`{ x, y, down }` in graphics-control pixels. Index 0 is the mouse or the first
touch. `api.input.wheel()` returns the frame's wheel delta in pixels, with y
positive away from the user. `api.onKey` and `stage.onPointer` keep working. A
text field with focus still swallows plain keys before the snapshot sees them,
unless `dom.setPlainKeys` or `dom.setViKeys` is on.

The project file may set `input` to an `.input.json` path. That file lists
`maps`. Each map has `name` and `actions`. An action has `name`, `kind`
(`button` or `axis2`), and `bindings`. A button binding has `code`. An axis
binding has `negativeX`, `positiveX`, `negativeY`, and `positiveY`.
`api.input.action(name)` returns `{ value }` for a button and `{ x, y }` for an
axis. Two button bindings take the max. Two axis bindings add and then clamp
to -1 through 1. `pressed(name)` and `released(name)` follow the button's
edges. `api.input.map(name)` enables that map and disables the others. The
first map starts enabled. A missing action throws `Unknown action '<name>'.`
A binding may set `global` to true to read the key while a text field has
focus.

A sprite may set `frame` to a named rectangle from its texture or atlas. Empty
keeps that image's own window, including `path#name`. `stage.set(id, { frame: "run-2" })`
changes it. An unknown frame throws `Sprite '<name>' was not found in '<path>'.`
`space` is `screen` or `world` and defaults to `screen`. A screen sprite ignores
the camera. A world sprite is a camera-facing quad at the node's world
`x, y, z`, using `rotationZ` and `width` and `height` as world size. Y is up,
the same axis as meshes. `flipX` and `flipY` swap the UV window and leave the
scale alone. `slice` is `{ left, right, top, bottom }` in texture pixels. When
it is set, the sprite draws nine quads with the same node id and `part` 0
through 8. Corner borders stay constant in pixels on a screen sprite and in
world units on a world sprite, and they shrink when they would leave no center.
`tile` repeats the UV across the rectangle. `tile` and `slice` together throw
`sprite does not support tile and slice together.` A slice without a texture
size throws `sprite slice needs a texture size.` The web draw list records the
frame UV, the flip, the nine parts, tile repeat, and the world pose. Linux,
Windows, and Android players render these sprite features.

A sprite may set `lit` to true. A lit world sprite multiplies its color by up
to four point or spot lights, using the sprite's world position and that
light's attenuation. A point light on the sprite with intensity 1 leaves the
tint unchanged. At distance `range` the tint is half. Directional lights add
color times intensity and do not count toward the four. Screen sprites ignore
`lit`. Omitted `lit` stays unlit. Linux, Windows, and Android tint lit world
sprites with the same four-light rule as the web draw list.

A camera may set `projection` to `perspective` or `orthographic`. It defaults
to `perspective`. Orthographic `size` is the vertical half-extent in world
units and defaults to 5. The width follows the control's aspect.

`api.input.gamepad()` returns `{ connected, name }`. With no device, that is
`{ connected: false, name: "" }`. Button codes are `PadA`, `PadB`, `PadX`,
`PadY`, `PadLeft`, `PadRight`, `PadUp`, `PadDown`, `PadStart`, `PadBack`,
`PadLeftShoulder`, and `PadRightShoulder`. Axis codes are `PadLeftX`,
`PadLeftY`, `PadRightX`, `PadRightY`, `PadLeftTrigger`, and `PadRightTrigger`.
Sticks run from -1 to 1 with Y positive up. Triggers run from 0 to 1. A stick
reading inside 0.15 is 0. Action bindings may use these codes. Web uses the
Gamepad API, Windows uses XInput, Linux reads `/dev/input/js*` when that
character device can be opened, and Android uses joystick motion and key
events.

A `stick` component draws a disc and a knob. `action` names an axis2 action.
`radius` defaults to 64. `space` defaults to `screen`. `base` defaults to
`#ffffff` and `knob` to `#222222`. Dragging inside the disc sets that action
from -1 to 1, with Y positive up. Releasing clears the drive. A `touchButton`
holds a button action while the pointer is down inside its disc. `radius`
defaults to 48. The pointer id a control tracks does not reach
`stage.onPointer`. Other pointer ids do. A captured stick supplies the action.
While the stick is idle, the action map supplies it. A name that is absent
from the map still returns the stick value, or `{ x: 0, y: 0 }` for an axis
and `{ value: 0 }` for a button when nothing is driving it. A world-space
stick draws and does not hit-test.

An axis binding may set `sensor` to `accelerometer` and `axis` to `x`, `y`, or
`z`. The reading is divided by 9.81 and clamped to -1 through 1. `x` and `z`
add to the action's x. `y` adds to the action's y. `available: false`, or a
host with no accelerometer, contributes 0. Any other sensor throws
`a sensor binding must be accelerometer.` Any other axis throws
`a sensor axis must be x, y, or z.`

A `.clip.json` file has `length` and `tracks`. A track has `path` and `keys`.
`path` is a pose field or `componentIndex.field`, such as `0.frame` or
`1.fields.speed`. Keys are sorted by `time`. Numbers lerp. Booleans and strings
hold the left key until the next key's time. Colors lerp per channel. `length`
must be greater than 0. A key outside 0 through `length` throws
`a clip key is outside 0 through the length.` Sampling runs after `update` and
before `lateUpdate`. A frame contributes at most 0.1 seconds before that sample.

A track path `bone:<name>.rotationX`, `rotationY`, `rotationZ`, `x`, `y`, or
`z` writes that bone's local pose. Scale uses `scaleX`, `scaleY`, and
`scaleZ`. The name is a node id. The skin palette runs after that sample on all
four hosts. Windows, Linux, and Android sample bone pose tracks.

An `animator` component lists `clips`, `states`, `default`, `transitions`, and
`parameters`. A state has `name`, `clip`, `speed`, and `loop` (default true).
`speed` may be negative. A transition has `from`, `to`, `parameter`, `op`, and
`duration`. `op` is `true`, `false`, `greater`, or `less`. One state plays at a
time, and `duration` is stored on the transition. `stage.setParameter(id, index, name, value)`
writes a number or a boolean. `stage.setTrigger(id, index, name)` sets a
trigger. The animator clears that trigger after a transition fires.
`stage.animator(id)` returns `{ state, time }` for the first animator.

A clip may include `events`. Each event has `time` and `function`. The function
runs once when playback crosses that time, with `event.type` `clip`,
`event.targetId` the node, and `event.value` the event time. A loop fires an
event at time 0 on the frame that wraps. A negative speed fires when playback
crosses that time backward. Events count toward the script call budget.

An animator state may set `blend` instead of `clip`. `blend` names a number
parameter and clips with `at` thresholds. Thresholds are sorted and unique.
Number writes lerp between the surrounding clips. Strings and booleans stay
with the clip on the left. A state that sets both throws
`a state cannot set clip and blend together.`
Windows supports these blends and bone tracks before IK. The highest threshold
at or below the parameter selects the clip used for timing and events. Only
paths present in the left clip are written when blending between clips.

`api.sound.play` still uses one legacy voice and still interrupts it.
`api.sound.stop()` stops that voice. Component `audio` voices are separate.
When `sound` and scene audio are both built, they share one mixer.
`playOnAwake` starts the clip after awake when the node is active.
`stage.audio(id, "play" | "stop")` starts or stops that node. `volume` and
`spatial` are 0 through 1. `pitch` is greater than 0. `group` is `master`,
`music`, or `sfx`. `stage.mix(group, volume)` sets one of those groups.
Heard volume is the voice, its group, and master. The legacy voice uses
master only. An unknown group throws `Unknown mix group '<name>'.`
`spatial` of 1 at distance 10 with `reference` 5 has gain 0.5. The listener
is the first active `listener` component, or the camera when none exists.
Windows, Linux, and Android mix up to 32 component voices with a separate
legacy voice. Windows component clips can use the built-in sound names or
embedded 8-bit/16-bit mono/stereo PCM WAV files; referenced scene clips are
embedded automatically. Legacy WAV playback falls back to Windows `PlaySound`
for other formats, outside the mixer and its master gain.

A `body2d` is `static`, `kinematic`, or `dynamic`. It needs a `box2d` or a
`circle2d`, or load throws `body2d '<id>' requires a box2d or circle2d.`
Dynamic bodies use gravity `{ x: 0, y: 980 }` unless the world sets another
value. `material2d` friction defaults to 0.2 and bounce to 0.
`stage.raycast2d` and `stage.overlap2d` read the current pose and do not
create contacts. `character2d` moves with `stage.move2d`. Overlap messages
are `onCollisionEnter`, `onCollisionExit`, `onTriggerEnter`, and
`onTriggerExit`. A trigger does not resolve. These solvers run in the web
world and Windows. Windows also supports the queries, character movement against
static and kinematic bodies, 2D materials, and layer matrices. Windows, Linux,
and Android report solid contacts observed during a fast sweep, even when the
solver has already separated the shapes. All four hosts step the 2D solver and
expose `stage.setGravity({ x, y })`, `stage.setPhysicsMatrix(rows)`,
`stage.setVelocity(id, vx, vy)`, `stage.bodyState(id)`, `stage.raycast2d`,
`stage.overlap2d`, and `stage.move2d`. They configure or inspect the 2D simulation. A matrix has 32 strings of 32 characters; a layer pair
collides only when both corresponding characters are `1`.

`body3d` uses the same `static`, `kinematic`, and `dynamic` motions. It needs
a `box3d`, `sphere3d`, `capsule3d`, `mesh3d`, or `terrain`, or that body is
skipped. Gravity for those bodies is `{ x: 0, y: -9.81, z: 0 }`.
`stage.setGravity` stays the 2D vector. A node with both `body2d` and
`body3d` throws `Node '<id>' has both body2d and body3d.` `material3d`
friction and bounce match `material2d`. `mesh3d` references a cooked mesh and
requires a static body. A dynamic `mesh3d` throws
`mesh3d requires a static body.` `stage.raycast3d(origin, direction)` returns
the closest hit `{ id, x, y, z, nx, ny, nz, distance }` or null.
`character3d` defaults are radius 0.4, height 2, step 0.4, slope 50, and
`gravity` false. `stage.move3d` slides the capsule and returns `{ grounded }`.
`gravity` true adds the 3D gravity each fixed step. The capsule does not
rotate the node and pushes no dynamic body. Windows supports 3D box, sphere,
and vertical capsule bodies, collision and trigger events, character gravity,
`move3d`, and primitive `raycast3d`, plus `mesh3d` and terrain static
colliders. Linux and Android support 3D bodies, sphere and box contacts,
capsule movement bounds, static `mesh3d` and terrain colliders, character
gravity, `move3d`, `raycast3d`, `setVelocity3d(id, vx, vy, vz)`, and
`bodyState3d(id)`. All four expose those stage methods. Primitive colliders
are axis-aligned and the dynamic simulation is discrete and does not rotate
bodies. Characters can step onto low collider bounds, but slope limits and
precise curved-surface character collision are not yet implemented. Linux and
Android do not yet raise 3D collision or trigger events.

An `ik2` component names `upper`, `lower`, and `end` node ids, and a `target`
id or `{ x, y, z }`. After animation, the solver writes local positions so
`end` reaches an in-reach target. Outside reach the arm points at the target
and stays straight. The bend prefers the current elbow direction.
Linux and Android match Web: the solver uses each bone's local position for
its length and hint, and an id target subtracts the `upper` world position
from the target node world position. Solved elbow and end offsets are written
to local positions. Windows solves in world space with rotated and
nonuniformly scaled parents. A point target is an offset in world axes from
`upper`; an id refers to the target node's world position. The nodes must form
`upper` -> `lower` -> `end`.
The solver changes positions, not bone rotations, and skips missing or
zero-length chains.

A `canvas` lays out child sprites from `rect` anchors. Equal anchors use
`width` and `height`. Differing anchors inset by `left`, `right`, `top`, and
`bottom`. Overlay and camera canvases point y down. A world canvas points y
up and ignores `safe`. `canvas.safe` insets overlay and camera canvases by
`stage.safeArea()`. Desktop hosts return zeros. A `button` `click` runs on
pointer down. The front widget wins. `blocks` defaults to true and consumes
that pointer.

Windows, Linux, and Android support canvas and rect layout for sprite draws,
including nested canvases, viewport resizing, component inspection, and
snapshots. Button, slider, and toggle pointer actions are supported; nonblocking
widgets also track drag and release while forwarding pointer events. Widgets
without an enabled sprite draw default visuals; a button displays its label when
its `font` names a cooked font. An enabled sprite suppresses default widget
visuals so authored appearances remain unchanged. World canvases render
sprites, text, and default widgets as transformed planes using the active camera
on Windows; Linux and Android place them at the laid-out screen coordinates.
Pointer input intersects the same plane, and child rectangles inherit their
parents' 3D rotation, scale, and depth within the canvas on Windows.
World-canvas visuals depth-test against meshes without writing depth; widget
hits use the same rendered primitive or imported triangles for mesh occlusion.
Material alpha cutouts also affect widget occlusion. Captured slider drags
continue through occlusion. Camera-mode layout does not select a camera.
On Android, system bar and cutout insets feed `stage.safeArea()` so a `canvas`
with `safe` true moves inside the bars.

A `text` component draws glyphs from a cooked font. `font` is that file's
path. An empty path draws nothing. `size` is in pixels. Omitted `size` uses
the font's cooked size. `align` is `left`, `center`, or `right`. `space` is
`screen` or `world`. Omitted `anchorX` and `anchorY` follow the align.
`stage.set(id, { text })` writes the string. A value that is not a string
throws `text must be a string.` The web, Windows, Linux, and Android draw lists
record one sprite per glyph. Windows applies cooked glyph offsets, positions
world text lines downward, inherits node scale and rotation, and aligns screen
text inside its canvas rect. Linux and Android place each glyph at the
`layoutText` position from the node pose and draw the cooked font image.
For a font imported from `assets/ui.ttf`, Windows accepts `assets/ui.ttf`,
`imported/assets/ui.ttf.json`, or `imported/assets/ui.ttf.png` as `font`.
Linux and Android load the cooked font JSON and PNG from embedded resources
when a text or button component names it.

A camera component adds `near`, `far`, `rect`, `clear`, `mask`, and `depth`.
`near` must be greater than 0 and less than `far`. Cameras draw in increasing
`depth`. A camera skips a node whose layer bit is off in `mask`. When a
camera component exists, `stage.camera` updates that first camera. An
orthographic `size` of 5 at aspect 2 is 20 units wide.
Windows supports `near`, `far`, and layer `mask` for its active camera, including
scene cameras, world sprites, meshes, world-canvas rendering, and widget input.
Screen-space visuals remain visible regardless of the mask. Windows does not yet
support camera stacks, camera viewports, or per-camera clearing; `stage.camera`
updates the first active camera component when present, or a fallback camera
when none is active.

2D parent rotations are clockwise, and `keepWorld` supports all angles.
Scenes using the former parent transform may produce different positions.

`shape` is `box`, `sphere`, `plane`, `quad`, `capsule`, or `cylinder`.
Anything else throws
`shape must be box, sphere, plane, quad, capsule, or cylinder.`
`plane` faces +Y. A `mesh` path draws a cooked mesh and ignores `shape`.
Scale still applies. A `.material.json` file sets `shader` to `lit` or
`unlit`, plus `color`, `albedo`, and `cutoff`. An unknown shader throws
`shader must be lit or unlit.` A mesh with no material keeps the lit
color-only look.
On Windows, material color multiplies the mesh color and albedo texture;
`lit` uses the existing fixed directional light and `unlit` skips lighting.
Textures use their imported filter and wrap settings. A positive `cutoff`
discards fragments below that alpha, including for world-canvas input.

A `lod` component lists `levels` of `{ mesh, distance }`, sorted by increasing
distance. The draw uses the first level whose distance is greater than the
camera distance. The last level draws past the last distance. The web draw
list records that mesh, and all four players draw that chosen mesh.

A `skin` component names a cooked mesh, a material, and `bones` as node ids.
The cooker writes bone names, inverse bind matrices, and four joint weights
that sum to 1. More than 64 bones throws `Skin '<path>' exceeds 64 bones.`
A glTF morph or an extension still throws
`Mesh import supports static glTF meshes.` All four hosts compute the palette
from bone node world poses times inverse bind matrices, apply it to the cooked
mesh vertices after clip sampling, and draw the deformed mesh. A missing bone
skips its weight.

A `light` is `directional`, `point`, or `spot`. Intensity defaults to 1,
range to 10, and spot `angle` to 30. A scene with no light keeps
`normalize(0.4, 0.8, 0.5)`. Point attenuation at `distance == range` is 0.5.
Extra lights past 4 are dropped and one log says `Light limit is 4.`
`light.shadow` asks for one 1024 depth pass before the color pass.
`application.quality.shadows` defaults to true. False skips that pass. A
non-boolean throws. All four pass planners record the depth and color passes.
Lit world sprites are tinted on the CPU on all four hosts. Mesh shaders keep
the historical light `normalize(0.4, 0.8, 0.5)`.

Scene `fog` is `{ color, mode, start, end }` or `mode` `exp` with `density`.
Linear fog at the midpoint of `start` and `end` is 0.5. Omitted fog leaves
meshes unchanged. Scene `sky` is `#RRGGBB` or six face paths. The graphics
control background remains the fallback when `sky` is omitted. Web, Linux,
Windows, and Android mix mesh colors toward fog by camera distance and clear
with the sky color when one is set. The color pass plan marks `samples: true`
after a depth pass; the GL players do not yet sample a shadow map.

Consecutive sprites that share an image, filter, wrap, and shader batch.
A sliced sprite stays in its own run. Batching does not change draw order.
A `parallax` component adds the camera delta times `(1 - factor)` after
animation. Factor 1 stays with the world. The first frame adds nothing.
Parallax runs in the web world and Windows.

A material `blend` of `alpha` draws after opaque meshes, farther ones first,
with depth write off and depth test on. `cutoff` stays in the opaque pass.
The web draw list records that order. Windows sorts transparent meshes by
camera distance and interleaves them with world-space planes using their
centers, while preserving the existing sprite order. Intersecting geometry
and conflicting plane orders can require a different sort; screen-space
sprites keep their existing priority over meshes. Transparent
mesh texels with zero alpha pass world-canvas pointer input through; nonzero
alpha blocks it. Linux and Android draw each mesh in node order.
Opaque unskinned meshes that share a mesh and a material
group into one instanced call on all four players. A different mesh, material,
or an alpha blend starts another group. Alpha blend stays its own draw,
farther first. Ten identical boxes are one call on every player.

A `.tileset.json` file lists frames and which ids are solid. A `tilemap`
stores `cell`, `columns`, `rows`, and row-major `data`. Empty cells are 0.
Each filled cell draws a sprite at `column * cell`, `row * cell`.
`stage.tile` and `stage.setTile` read and write a cell. A coordinate outside
the map throws `Tile coordinate is outside the map.` A `tilemap` with
`collision` true adds static boxes for solid tile ids. Those boxes are merged
along a row. Windows also supports atlas frames, JSON-array `dataFile` assets,
tile editing, and merged tile collisions for dynamic bodies and characters.
Its tile cells and collision boxes are axis-aligned and are submitted one cell
at a time; tilemap rotation and scaling are not applied.

A `particles` component emits sprites in the fixed step. `max` is an integer
from 1 through 1024. `stage.emit(id, count)` spawns that many immediately.
Past `max`, the oldest dies. A particle with speed 0 stays on the node.
`spread` fans the spawn angle across the cone in a fixed pattern. A `trail`
records the node's world position each frame, up to `length` points, and
drops a point older than `time`. A `line` needs at least two local points.
Fewer throws `line needs at least two points.` Both draw as `ribbon` records
that store the points. Windows renders them as camera-facing world-space
ribbons with depth testing and mitered joins. Their widths are in world units;
repeated points and segments aimed directly at the camera are not drawn.

A `.timeline.json` document lists tracks with a `time`. A `timeline`
component plays `source` when `playOnAwake` is true. Crossing a track time
enters that animator state, plays a sound, or loads a scene. A missing
handler logs `Timeline track '<kind>' is unavailable.`
`stage.timeline(id, "play" | "pause" | "stop")` controls the clock. `stop`
sets the clock to 0. Web, Windows, Linux, and Android step timelines and
support animator, sound, and scene-load tracks. Sound tracks require the
`sound` capability and use the existing single voice; WAV files must be listed
in the project's `resources`.

`distance2d` holds two bodies between `min` and `max`. `hinge2d` pins
`anchorX` and `anchorY` on the first body. `lower` and `upper` are optional
degree limits. A missing other node throws
`Joint '<id>' is missing '<other>'.` Joints, tile boxes, particles, trails,
lines, timelines, parallax, and follow step in the web world. Linux, Windows,
and Android also step particles, trails, lines, timelines, parallax, and
follow. Windows, Linux, and Android interpolate particle size and color toward
`sizeEnd` and `colorEnd`. Web, Linux, and Android draw camera-facing ribbon
records with depth testing. Tile boxes still step only on web and Windows.
Linux, Windows, and Android store every type and field in
`graphics-components.json`. A type a host does not step yet keeps its fields.
A type outside that schema throws `Unknown component type` and the quoted type.

`stage.path` runs A* on a tilemap. Cardinal steps cost 1. A diagonal costs
1.414 when both adjacent cardinals are open. Solid tiles block. The result
includes the start and the goal, or null. The search stops after
`columns * rows` expansions. Grid pathfinding runs in the web world, Windows,
Linux, and Android. Linux and Android worlds also load cooked `.nav` documents
from resources on first use.

A mesh import may set `nav` to `{ walkable, cell, height, radius, slope, step }`.
`walkable` true writes `imported/<path>.nav` as polygons of indices,
neighbors, and a center. `stage.navPath` returns a polyline of those centers.
A point farther than `2 * cell` from the nearest polygon center returns null.
Windows loads cooked `.nav` files from embedded resources on first use and
supports `stage.navPath`, `stage.navBlock`, and `stage.navClear`. Obstacles
block centers inside the given radius until cleared; a missing navmesh returns
null for a path and makes block/clear no-ops. Windows, Linux, Android, and web return the
center path without funnel smoothing because the cooked format does not store
polygon boundaries.

`stage.capture()` returns JSON for living nodes: pose and component fields.
Mesh buffers, particle state, trail samples, and timer ids are omitted. `stage.apply(json)`
writes those onto matching ids. An unknown id is skipped. A bad script field
throws and changes nothing. The game stores the string with `api.file`.
On Windows, Linux, and Android, capture and apply support the component types
implemented by that player, with local poses and indexed components. Apply
accepts a JSON string or an object and validates the whole snapshot before
committing. Current physics velocities, particles, trail samples, timeline
clocks, and animation playback are not saved by native capture and remain live
when omitted from an applied snapshot.
Edited tile data is saved even when it came from a `dataFile`.
Cross-platform snapshots require matching component indices and supported
fields; Windows accepts web's default camera and mesh settings but rejects
unsupported nondefault settings rather than discarding them.

`stage.stats()` returns `frameMs`, `scriptMs`, `fixedSteps`, `nodes`,
`drawCalls`, and `batches` for the previous frame. `batches` is the grouped
sprite count. Studio play writes `frame <ms> ms  batches <n>` on the scene
toolbar once a second.

`api.log(message)` writes one line. Newlines become spaces. In Studio play
the line is a console row. A player writes it to the platform log. Studio
setting `pauseOnError` defaults to false. When it is true, a thrown update
pauses play.

An `.mfproj` may set `player` to `{ scene, width, height, quality }`.
`quality` is `{ shadows, msaa, grade }`. `width` and `height` are positive
integers. A graphics control with its own `scene` uses that path. When the
control scene is empty, `player.scene` is the startup scene. Studio's Player
page edits these fields. The web helper chooses that path. Native controls
read the control's `scene` property.

`player.scenes` is an array of scene paths. When it is present, the build
embeds those scenes and the assets they reach, and `player.scene` must be in
the list. When it is absent, every `.scene` is embedded. In a player,
`stage.load` of a path outside the list throws
`Scene '<path>' is not in the build.` Studio play can load any scene in the
project. An empty path still throws `load requires a scene path.`

`quality.msaa` is 1, 2, or 4. Anything else throws `msaa must be 1, 2, or 4.`
The default is 1. WebGL2, OpenGL, D3D11, and GLES request that count. If the
device refuses, the renderer uses 1 and logs `MSAA <n> is unavailable.`

`quality.grade` true enables a color matrix. `player.grade` is
`{ contrast, brightness, saturate }`. Contrast and saturate are positive.
Brightness is -1 through 1. Contrast 1, brightness 0, and saturate 1 leave a
color unchanged. Brightness 1 pushes a mid-gray channel to 1. When grade is
on, all four players draw the scene to an offscreen frame and run a full-screen
color pass with that matrix before present.

A `follow` component moves its node toward `target` after lateUpdate.
`smooth` defaults to 0.15 seconds. `deadX`, `deadY`, and `deadZ` default to
0. A missing target leaves the node where it is. After 0.15 seconds of 0.05
second frames, a 10 unit jump moves the camera between 4 and 8 units.

`stage.pool(path, count)` builds inactive copies of a prefab. `count` is an
integer from 1 through 200. `stage.acquire` turns one on at a root position
and runs `onEnable`. `stage.release` turns it off and runs `onDisable`. A
later acquire returns that same id. Past `count * 2` copies, acquire throws
`Pool '<id>' is exhausted.` `stage.load` clears pools.

When the project lists `net`, the host exposes `api.net`. `host(port)` listens
and `join(url)` connects. The URL is `ws://host:port`. `send(jsonString)`
writes one JSON text frame. A non-string throws
`Net message must be a string.` A message over 64 KB throws
`Net message exceeds 64 KB.` `onMessage` receives the string. `onClose` runs
when the socket closes. The size check is in place on web, Linux, Windows,
and Android. This build does not open a live socket.

`stage.replicate(path)` marks a prefab. `acquire` or `instantiate` on the host
sends `{ kind: "spawn", id, path, x, y, z }`. Each fixed step the host sends
`{ kind: "state", nodes }` for replicated nodes whose pose or fields changed.
Peers apply that state and do not simulate physics on a replicated dynamic
body. `stage.release` or `remove` on the host sends `{ kind: "remove", id }`.
`stage.remote(id, name, value)` sends `{ kind: "call", id, name, value }`.
`value` is a number, string, boolean, or null. The host accepts a call from
the owner of that node. Other callers are dropped. The host may call any
replicated node. `stage.interest(id, radius)` sets a sphere. Peers whose owned
node is outside it do not receive state for that id. Spawn and remove still go
to every peer. Radius 0 means everyone. All four hosts validate these calls.
This build has no native peer transport, so native hosts record the replicated
paths and interest spheres, and `stage.remote` returns false for an unknown
id.

A heightmap import reads a PNG. `size` is the world width, `height` is the
world height of a white pixel, and `columns` is an integer from 2 through
256. The cooker writes a mesh and a `.mesh3d` sidecar for a static collider.
Heights use linear filtering. A `terrain` component references that cooked
mesh and is a static body. Painting heights in Studio is separate.

Opening a texture import shows a Grid button. A 64 by 64 image sliced into
32 by 32 cells writes four sprites in one history action. A tile stroke
writes each painted index in one history action. Erase writes 0. Several
selected nodes move by the same world delta in one history action.

A prefab instance may list `removed` child ids. The web loader skips those
children, as do the native scene loaders. Apply copies an overridden field
onto the prefab and clears it on the instance.

Scenes, sprites, meshes, cameras, and scripts are the game surface.

Scripts also have global `dom` and `api` objects. `dom` is access to UI
elements: `getText`/`setText`, `getValue`/`setValue`, `getChecked`/`setChecked`,
`getSecure`/`setSecure` (for password masking), and `setStatus`. `setStatus`
updates the status line when `window.status` is not `false`, and does nothing
when that line is omitted. `dom.addPanel(id)`
mounts a `panel` control that is not currently shown, and `dom.removePanel(id)`
removes that panel and its children. `dom.setOptions(id, options, selectedIndex)`
replaces the options of a list or combo box. `options` is an array of non-empty
strings and may be empty. `selectedIndex` is optional; it defaults to `0`, or to
no selection when the list is empty. `dom.getSelectedIndex(id)` returns the
selected list, combo box, or tabs index, or `-1` when nothing is selected.
`dom.setSelectedIndex(id, index)` selects a page of a tabs control. `index` is
zero-based and must be in range. The call does not run `change`. A control that
is not tabs throws.
`dom.focused()` returns the id of the rendered control that contains the
keyboard focus, or `""` when focus is in the window chrome or nowhere.
`dom.getSelection(id)` returns the selected text of a text field or text area, or `""` when that selection is empty. `dom.setSelection(id, start, end)` selects that half-open range and scrolls the start into view. `start` and `end` are JavaScript string indexes. `dom.selectionRange(id)` returns the caret and the anchor as `"start end"` in those same indexes. A control that is not a text field or text area throws. `dom.editorPage(id)` returns how many lines of that control are visible, and at least 1. The same controls throw. `dom.setViKeys(enabled)` turns delivery of plain editor keys on or off. `enabled` must be a boolean. It starts off. `dom.setPlainKeys(id, enabled)` does the same for one text field or text area. `enabled` must be a boolean. It starts off unless that control set `plainKeys` to `true`.
`dom.setVisible(id, visible)` changes whether a rendered control is shown.
To change several controls together without exposing intermediate visibility
states, call `dom.suspendLayout()`, make the `setVisible` calls, and always call
`dom.resumeLayout()` in a `finally` block. Suspensions nest; visibility changes
are applied when the outermost suspension is resumed.
`dom.setBackground(id, color)` and `dom.setForeground(id, color)` change a rendered control's colors. `color` is `#RRGGBB`, or `""` to restore the color applied when the control was drawn. Any other value throws. `dom.setImage(id, data)` sets the picture on an `image` control. `data` is base64 or a `data:` URL of a JPEG, PNG, or GIF, and `""` clears it. Any other value throws `image must be a JPEG, PNG, or GIF file.` A control that is not an image throws. `dom.setIcon(id, name)` changes the icon of a button or a group. `name` is a button icon name. An empty name clears a group's icon.
`api` is the host object for native code. `api.platform()` returns `linux`, `windows`,
`android`, or `web`. `api.onKey(handler)` receives keyboard events as `{ type: "key", key }` after the window is up. `key` is `0`–`9` (the number pad uses the same names), `ArrowLeft`, `ArrowRight`, `ArrowUp`, `ArrowDown`, `Backspace`, `Delete`, `Escape`, or `a`–`z`. A Ctrl combination uses that same name with a `ctrl+` prefix, or `ctrl+shift+` when Shift is also held, for example `ctrl+s`. Ctrl and Alt combinations are delivered even while a text field, text area, or combo box has focus. An Alt combination uses an `alt+` prefix, or `alt+shift+` when Shift is also held, for example `alt+ArrowLeft`. Other keys are not delivered while one of those controls has focus, unless a script has called `dom.setViKeys(true)`, or `dom.setPlainKeys(id, true)` for the focused text field or text area. Then a plain key with no Ctrl, Alt, or Super is delivered too, as the typed character (`j`, `J`, `$`) or as `Enter` or `Tab`. The editor still receives that key when every handler returns false. Super is ignored, and so is Alt together with Ctrl. The host consumes a key only when a handler returns `true`. A mouse back button is delivered as `MouseBack` and a mouse forward button as `MouseForward`, including while a text field has focus. When the entry lists `sound`, `api.sound.play(name)` plays a short synthesized sound. The names are `tap`, `place`, `conflict`, `clear`, `solved`, `new`, and `denied`. A name that ends in `.wav` plays that embedded WAV from `resources` instead. An unknown name throws. A missing clip throws the embedded-resource error. If the device cannot play audio, the call stays silent. `api.sound.stop()` stops that legacy voice and leaves an `audio` component voice running.
`api.clipboard.write(text)` and `api.clipboard.read()` are built in on every host, not a component. Both return a thenable. `write` requires a string, and an empty string is allowed. `read` resolves to the clipboard text, or `""` when it is empty. A host that cannot use the clipboard rejects with `clipboard.write is unavailable.` or `clipboard.read is unavailable.`
`api.setInterval(handler, milliseconds)` and `api.clearInterval(id)` are built in. The native script engines do not provide a timer of their own, so a repeating action calls these instead of `setInterval` on the global object. `milliseconds` is an integer of 100 or more. Ids start at 1. `clearInterval` ignores an unknown id, and clearing the same id twice does nothing. A handler that throws is reported as `JavaScript action failed:` followed by the message.
When the entry lists `accelerometer`, Android and web install
`api.accelerometer`. `api.accelerometer.reading()` returns a new object
`{ x, y, z, available }`. The numbers are meters per second squared and include
gravity. `x` is positive toward the right edge of the screen, `y` is positive
toward the top of the screen, and `z` is positive out of the screen toward the
user. `available` is false until a real sample arrives, and it stays false when
the device has no sensor or the browser does not deliver motion. A script checks
for the object before it calls `reading`, so Linux and Windows never touch it.
When the entry lists `ads`, Android and web install `api.ads`. `api.ads.banner()`
anchors one banner to the bottom of the window. `api.ads.banner("top")` anchors
it to the top. When that window is wider than it is tall, the top banner moves
to the left side as a tall, narrow column, and it returns to the top when the window is taller again.
The position is `"top"` or `"bottom"`. Call it from `api.onReady`,
after checking `api.platform()`, so Linux and Windows never touch the object.
The entry's `ads` object supplies the units. `ads.android.appId` and
`ads.android.banner` are the AdMob app id and banner unit. `ads.web.unit`,
`ads.web.width`, and `ads.web.height` are the Google Publisher Tag slot.
A second call throws. Replace the sample ids before publishing. Personalized
ads in the EEA, the UK, and Switzerland still need a consent prompt.
When the entry lists `http`, `api.http` sends requests with `get`, `post`, `put`,
`patch`, `delete`, `head`, `options`, and `request(method, url, options)`. Each
call returns a thenable. The options object is optional and accepts `headers`,
`body`, and `timeout` (milliseconds, default 30000). A resolved response is
`{ ok, status, statusText, headers, body, url }`. HTTP error statuses resolve;
transport and validation failures reject with a string. Only absolute `http`
and `https` URLs are accepted. When the entry lists `file`, `api.file` provides sandboxed storage without user dialogs: `read(path)`,
`write(path, content)`, `delete(path)`, `exists(path)`, and `list(path)`, also available on `api.file.storage`.
Storage is scoped to application data on native platforms and to the Origin
Private File System (OPFS) with localStorage fallback on the web. Listing `file` does not include file pickers.
When the entry also lists `file-picker`, `api.file.open(options)` resolves to
`{ ok, canceled, name, content, path, handle }`, and `api.file.save(options)`
and `api.file.saveAs(options)` resolve to `{ ok, canceled, name, path, handle }`.
On the web, the picker uses the File System Access API with progressive fallback
to file upload and download elements. Without `file-picker`, those three methods reject with `File pickers are not in this build.`
When the entry lists `workspace`, `api.workspace` reads and writes projects. `workspace-core` is the document methods, `workspace-editor` is import, build, run, stop, and preview, and `workspace-transport` is the host bridge those editor commands use. A missing unit rejects with `Workspace documents are not in this build.`, `Workspace editor is not in this build.`, or `Workspace transport is not in this build.` Every call returns
a thenable. `projects()` resolves to sorted absolute project-directory paths.
On desktop and web, projects can be opened from any directory; the entry file
is named after its directory, for example
`<project-path>/<directory-name>.mfproj`. `list(project,
path)` resolves to objects `{ name, directory, size }`; `size` is `0` for a
directory, and names that start with a dot are skipped. `list(project, path, hidden)`
takes an optional boolean. `true` includes names that start with a dot. `.` and
`..` are always skipped. Omitting `hidden` keeps the dot names hidden. A value
that is not a boolean rejects with `list hidden must be a boolean.` `read(project, path)`
resolves to UTF-8 text. `write(project, path, text)` creates parent directories
and resolves to `{ ok, path }`. `readBytes(project, path)` and
`writeBytes(project, path, data)` use base64. `remove(project, path)` deletes a
file or an empty directory and rejects a directory that still has entries.
`mkdir(project, path)` creates that directory and any missing parent
directories and resolves to `{ ok, path }`. It rejects an empty path, a path
that leaves the project, and a path where a file or directory already exists.
`rename(project, from, to)` moves a file or directory inside the project and
resolves to `{ ok, path }`. It rejects a missing source, an existing
destination, or a destination inside the source.
`create(name)` creates a project under `MARINO_APPS`. `importFile(project,
directory)` copies one picked PNG, JPEG, GIF, WAV, JS, JSON, MFPROJ, or UI file
into that directory and rejects an existing file. `build(project, platform)`
and `run(project, platform)` take a project directory path and build for
`linux`, `windows`, `android`, or `web`, resolving to
`{ ok, project, platform, output }`. The `MARINO_FRAMEWORK_HOME` environment
variable locates the framework scripts; the build directory remains inside the
project. A missing framework, unknown platform, or build already in progress
rejects. `run` launches only after a successful build. `stop(project, platform)`
ends the detached launch. `build` and `run` accept an optional output callback.
Paths stay inside the selected project, and files larger than 8 MB are
rejected. The default project directory is `~/code/marino_apps`; set
`MARINO_APPS` to override it. Android stores projects in the app's private
storage. When the entry lists `crypto`, `api.crypto`
(also aliased as `api.encrypt` and `api.decrypt`) provides standard AES-256-GCM
encryption with PBKDF2-HMAC-SHA256 key derivation across all platforms.
`api.messageBox(title, message)` shows a native message box with an OK button.
On the web this is a modal popup. One argument is the message, titled "Message".
`api.quit()` closes the application window. Linux and Windows follow the window
close button, including writing the saved window geometry. Android finishes the
activity. On the web it asks the browser to close the page.
The event includes
`type`, `targetId`, `text`, `value`, and `checked`. Supported events are
`click` on buttons, `change` on combo boxes, checkboxes, radio groups, and
lists, and `input` on text fields, text areas, and sliders.
Choosing a list row that is already selected runs `change` again.
Text fields also support the `enter` event when the user presses Enter.
`api.onReady(handler)` runs `handler` once the window's startup controls are on
screen. A call made after that runs `handler` immediately.

## Platforms

- **Linux / Wayland:** GTK 4 with JSON-GLib. GTK uses Wayland automatically in a
  Wayland session (and can also run under X11).
- **Windows:** .NET 8 Windows Forms.
- **Android:** Kotlin, Android SDK, and Gradle; controls use native Android UI.
- **Web:** HTML, CSS, and JavaScript. The build writes the project files into
  the web output as an obfuscated payload, which the page decodes in memory.

## Run

A project may live anywhere. Its directory basename must match its entry file:
`<project-path>/<basename>.mfproj`. By default, Studio lists projects under
`~/code/marino_apps`; set `MARINO_APPS` to change that list. The marino script
finds the framework using `MARINO_FRAMEWORK_HOME`, or uses its own location.

```sh
./bin/marino build "$HOME/code/marino_apps/<project>" linux
./bin/marino build "$HOME/code/marino_apps/<project>" windows
./bin/marino build "$HOME/code/marino_apps/<project>" android
./bin/marino build "$HOME/code/marino_apps/<project>" web
```

The project argument defaults to the current directory, and the platform
defaults to the current host (`linux` on Linux/macOS, `windows` on Windows).
Project paths may contain spaces.
Converting `application.icon` requires Pillow for the Python used by the build.
On Windows, use `bin\marino.bat build` the same way, for example
`bin\marino.bat build "%USERPROFILE%\code\marino_apps\<project>" windows`.
Each build is written to `<project-path>/build/<platform>/`, inside its project,
so projects stay separate. A web build writes that directory and returns.
`./bin/marino build "$HOME/code/marino_apps/<project>" web --no-serve`
and `bin\marino.bat build "%USERPROFILE%\code\marino_apps\<project>" web --no-serve`
do the same; the extra argument is accepted so older commands keep working.
Add `--release` to build the release configuration for any platform.
Linux release writes `<project-path>/build/linux-release`. Windows release
writes `<project-path>/build/windows/bin/Marino.Windows/release`. Android
release writes the release APK and app bundle under
`<project-path>/build/android`. Web release writes the same directory as the
default web build. `./bin/marino run <project-path> <platform> --release`
launches that build.
`./bin/marino run <project-path> <platform>` launches the existing build.
`./bin/marino run <project-path> <platform> --detach` and
`bin\marino.bat run <project-path> <platform> --detach`
start it and return. Detach stops the previous launch of that project and
platform. The web launch serves `http://127.0.0.1:8080/` unless `PORT` is set,
and tries to open that address in a browser. Set `PORT` to use another port.
`./bin/marino run <project-path> <platform> --stop` and
`bin\marino.bat run <project-path> <platform> --stop`
end that detached launch and return. Web stops the server. Android force-stops
the app. If nothing is running, the script says so and returns.
Serve an existing web build again with `./bin/marino run <project-path> web` or
`node platform/web/server.js "$HOME/code/marino_apps/<project>/build/web"`.
Run `./bin/marino clean` or `bin\marino.bat clean` to remove generated build
directories under `MARINO_APPS` and the framework repository.

### Linux (Wayland)

Install GTK 4, JSON-GLib, JavaScriptCoreGTK, and libsoup development packages
(for example, `libgtk-4-dev`, `libjson-glib-dev`,
`libjavascriptcoregtk-4.1-dev`, and `libsoup-3.0-dev` on Debian/Ubuntu), then:

```sh
./bin/marino build "$HOME/code/marino_apps/<project>" linux
"$HOME/code/marino_apps/<project>/build/linux/<project>"
```

### Windows

Install the .NET 8 SDK, then run `bin\marino.bat build <project-path> windows`. The
executable is named after the project under `<project-path>/build/windows/`.

### Android

Install the Android SDK, a compatible JDK, and Gradle, then run
`./bin/marino build <project-path> android`. Install the resulting APK from
`<project-path>/build/android/` on a device or emulator.
`./bin/marino build <project-path> android --release` writes the release APK
and app bundle. Signing is read from `<project-path>/android-signing.properties`
(`storeFile`, `storePassword`, `keyAlias`, and `keyPassword`). Do not commit
that file. The environment variables `MARINO_ANDROID_KEYSTORE`,
`MARINO_ANDROID_KEYSTORE_PASSWORD`, `MARINO_ANDROID_KEY_ALIAS`, and
`MARINO_ANDROID_KEY_PASSWORD` override it. When neither is set, the artifacts
are unsigned. The signed app bundle is the package to upload to Play.
`./bin/marino run <project-path> android --release` installs the signed release APK.

### Web

Install Node.js 18 or newer, then run `./bin/marino build <project-path> web` and
`./bin/marino run <project-path> web`. The page loads the payload in
`<project-path>/build/web`.
Run serves that directory and tries to open it in a browser.
