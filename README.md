# Marino Framework

Marino Framework is a small cross-platform UI starter. The project file is `<project>.mfproj`.
Interface files use `.ui`. Both are JSON, and each platform builds that interface
with native controls.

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
including file wins. Arrays are replaced rather than concatenated, except
`scripts`, which is concatenated. UI configuration lives under the top-level `ui` object. A parent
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
GIF, or WAV path inside the project. Those files are embedded with the scripts.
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
Every platform evaluates action scripts in one shared JavaScript global.
JavaScript that no action names goes in the optional top-level `scripts` array.
Those files are evaluated in that same global before action scripts, and they
do not need to define a handler. A script can define an object whose methods
later files call. Each path is relative to the `.mfproj` or `.ui` file that lists it.
Included files may list `scripts` as well. Those lists are joined in include
order, the including file's scripts follow, and a repeated path is evaluated
once.

```json
"scripts": ["mainWindow.js"]
```

The application entry file decides which native components are built.
`components` is an array of names: `accelerometer`, `ads`, `crypto`, `file`,
`graphics`, `http`, `oauth`, `sound`, and `workspace`. Each listed name is compiled into that platform's application, and
the host installs the matching object on `api`. A name that is left out is not
linked or copied, and the script does not see that object. `api.encrypt` and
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
camera are world units, and rotations are degrees. The only mesh shape is
`box`. Colors are `#RRGGBB` or `#RRGGBBAA`. The control's `backgroundColor`
clears the surface, or `#101418` when that color is omitted. Layout pixels and
the framebuffer's physical pixels can differ. If the GPU cannot be created,
the control stays blank and `api.graphics` throws. A sprite is a colored
rectangle, or a circle when `circle` is true. `image` is an optional path,
relative to the project, of a JPEG, PNG, or GIF file listed in `resources`.
The image fills the sprite rectangle and is multiplied by the sprite color.
Omitting `image` keeps the flat color. The other material is one lit mesh.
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
on the next frame, then update, then lateUpdate. `onDestroy` runs children
first. A node created during update starts on the following frame. One bad
script reports `JavaScript action failed:` and the others still run.

`stage.instantiate(description)` adds a part from a component path or an inline
`components` array and returns its id. `id` may be omitted. `stage.remove(id)`
removes that node and its children. `stage.node(id)` returns the local
transform, `parent`, `children`, `components`, and the world pose as
`worldX`, `worldY`, `worldZ`, `worldRotation`, `worldRotationX`,
`worldRotationY`, `worldRotationZ`, `worldScaleX`, `worldScaleY`, and
`worldScaleZ`. `stage.get(id)` still returns the drawn sprite or mesh.
`stage.set` accepts `parent`, `scaleX`, `scaleY`, and `scaleZ` as well as the
drawn fields. A parent change keeps the local numbers. A node cannot parent
itself or one of its descendants.

A child is drawn in its parent's frame. Sprite parents rotate that offset
clockwise, with y down. A mesh anywhere above the parent rotates it
right-handed, with y up, applying z, then y, then x. Rotations add. Scales
multiply the child's size and offset, and each scale must be greater than 0.
`stage.setPause(paused)` freezes that control. While it is paused its scripts
and `onFrame` do not run, and the paused gap is not added to the next `dt`.
`stage.setTimeScale(scale)` multiplies `dt`. The scale is a finite number of 0
or more. A scale of 0 still calls the scripts with `dt` 0. `stage.time()`
returns the scaled seconds. One frame contributes at most 0.1 seconds.

`stage.get(id)` returns the placed part, including `kind`, world position,
size, rotation, `circle`, `color`, and `image`. Pointer behavior stays in the
script. A component type the host does not know throws `Unknown component type`
and the quoted type.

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
`android`, or `web`. `api.onKey(handler)` receives keyboard events as `{ type: "key", key }` after the window is up. `key` is `0`–`9` (the number pad uses the same names), `ArrowLeft`, `ArrowRight`, `ArrowUp`, `ArrowDown`, `Backspace`, `Delete`, `Escape`, or `a`–`z`. A Ctrl combination uses that same name with a `ctrl+` prefix, or `ctrl+shift+` when Shift is also held, for example `ctrl+s`. Ctrl and Alt combinations are delivered even while a text field, text area, or combo box has focus. An Alt combination uses an `alt+` prefix, or `alt+shift+` when Shift is also held, for example `alt+ArrowLeft`. Other keys are not delivered while one of those controls has focus, unless a script has called `dom.setViKeys(true)`, or `dom.setPlainKeys(id, true)` for the focused text field or text area. Then a plain key with no Ctrl, Alt, or Super is delivered too, as the typed character (`j`, `J`, `$`) or as `Enter` or `Tab`. The editor still receives that key when every handler returns false. Super is ignored, and so is Alt together with Ctrl. The host consumes a key only when a handler returns `true`. A mouse back button is delivered as `MouseBack` and a mouse forward button as `MouseForward`, including while a text field has focus. When the entry lists `sound`, `api.sound.play(name)` plays a short synthesized sound. The names are `tap`, `place`, `conflict`, `clear`, `solved`, `new`, and `denied`. A name that ends in `.wav` plays that embedded WAV from `resources` instead. An unknown name throws. A missing clip throws the embedded-resource error. If the device cannot play audio, the call stays silent.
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
and `https` URLs are accepted. When the entry lists `file`, `api.file` provides cross-platform file access.
Interactive methods show native file pickers: `api.file.open(options)` resolves to
`{ ok, canceled, name, content, path, handle }`, while `api.file.save(options)`
and `api.file.saveAs(options)` resolve to `{ ok, canceled, name, path, handle }`.
On the web, `api.file` uses the File System Access API with progressive fallback
to file upload and download elements. `api.file.storage` (also aliased on
`api.file`) provides sandboxed storage without user dialogs: `read(path)`,
`write(path, content)`, `delete(path)`, `exists(path)`, and `list(path)`.
Storage is scoped to application data on native platforms and to the Origin
Private File System (OPFS) with localStorage fallback on the web. When the entry
lists `workspace`, `api.workspace` reads and writes projects. Every call returns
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
