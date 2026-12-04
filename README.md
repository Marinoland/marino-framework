# Allwhither

Allwhither is a small cross-platform UI starter: shared `.json` files use JSON to
describe an application and each platform builds its UI with native controls.

## Shared UI

Each project lives under `apps/` and uses
`apps/<project>/<project>.json` as its entry point. Platform implementations
live under `platform/`. The `example` project
includes `ui.json`. Included objects are merged in order, including nested
objects such as `ui.controls`. When both files set the same property, the
including file wins. Arrays are replaced rather than concatenated, except
`scripts`, which is concatenated. UI configuration lives under the top-level `ui` object. A parent
lists the controls it contains in `children`, and each of those controls is an
object nested there with its own `id`. The window's `layout.children` is that
list for the controls shown at startup. An entry in that list may instead be
the id of a root control from `ui.controls`, so a panel can live in its own
file and still be placed in the window. Layout type `vertical` stacks controls,
`horizontal` places them side by side in equal-width columns. Set `spread` to
`false` on that layout to pack the children at their own width from the start.
`center`
centers them. A layout may add a `media` array of responsive rules, like CSS
media queries: `{ "minWidth": 720, "type": "horizontal" }`. `minWidth` and
`maxWidth` are inclusive window widths (pixels on web, Linux and Windows; dp on
Android), at least one is required, and when several rules match, the last one
wins. Rules only switch between `vertical` and `horizontal`, and `center`
layouts do not support `media`. The `example` project switches to two columns
at 720 wide. `window.width` and `window.height` set the Linux and Windows
window size. Android and web fill the screen or browser window. Set
`window.fullscreen` to `true` for a fullscreen window. `window.status` defaults to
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
and adds the project name, so Key Viper's `marinoland.com` is the application id
`com.marinoland.keyviper`. `application.id` is an optional reverse-DNS id used
when `application.domain` is omitted. Linux and Android use that id for the
exported application. Linux installs a desktop file for it into the user
applications directory so the shell can show that name. A build that sets
neither keeps the shared id `org.allwhither.starter` and does not install a
separate desktop name.
`ui.splash` is optional. It shows an image centered in the window when the
application opens, then reveals the UI. `splash.image` is a JPEG, PNG, or GIF
path inside the project, relative to the entry file. `splash.duration` is an
optional positive integer in milliseconds and defaults to 2000.
`splash.backgroundColor` is an optional `#RRGGBB` color behind the image. When
it is omitted, the splash uses `window.backgroundColor`.
Controls can also use a `media` array with the same width bounds and a
`visible` boolean to show or hide them responsively. The last matching rule
wins; controls are visible when no rule matches.
The window has no default padding around its children; set a control's `margin`
to keep it inset from the window edge. Android keeps that edge clear of the
status bar, navigation bar, and display cutout.
Supported controls are buttons, labels, combo boxes, text fields, checkboxes,
radio groups, sliders, selectable lists, and scrollable panels. When the window
shows a status line, control values and menu selections update that line.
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
Each menu has `label` and `items`; each item has `text` and `message`, which is
shown in the status line when the window has one. The control fields are:

| Type | Fields |
| --- | --- |
| `label` | `text` |
| `button` | `text`, `clickedText` |
| `comboBox`, `radioGroup`, `list` | `label`, `options`, `selectedIndex` |
| `textField` | `label`, `value`, optional `placeholder`, optional `password`, optional `autocomplete` (passed to the browser on web). A password field shows `hidden` in the status line, when that line is shown, instead of the typed text. A button beside a password field shows or hides the characters, using an eye icon when the platform can show one |
| `textArea` | `label`, `value` |
| `checkbox` | `label`, `checked` |
| `slider` | `label`, `min`, `max`, `value` |
| `scrollPanel` | `label`, `height`, `children` (nested controls) |
| `panel` | `children` (nested controls). A panel is a page. Add a `label` control first to show a heading. Panels may be left out of `window.layout.children` and mounted later |
| `group` | `children` (nested controls), optional `layout` (`type` `vertical` or `horizontal`, optional `spread`, optional `media`; defaults to vertical). `spread` defaults to `true`. An unlabeled container for arranging controls |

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
later files call. Each path is relative to the `.json` file that lists it.
Included files may list `scripts` as well. Those lists are joined in include
order, the including file's scripts follow, and a repeated path is evaluated
once.

```json
"scripts": ["mainWindow.js"]
```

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
selected list or combo box index, or `-1` when nothing is selected.
`dom.setVisible(id, visible)` changes whether a rendered control is shown.
`dom.setBackground(id, color)` and `dom.setForeground(id, color)` change a rendered control's colors. `color` is `#RRGGBB`, or `""` to restore the color applied when the control was drawn. Any other value throws.
`api` is the host object for native code. `api.platform()` returns `linux`, `windows`,
`android`, or `web`. `api.onKey(handler)` receives keyboard events as `{ type: "key", key }` after the window is up. `key` is `0`–`9` (the number pad uses the same names), `ArrowLeft`, `ArrowRight`, `ArrowUp`, `ArrowDown`, `Backspace`, `Delete`, `Escape`, or `a`–`z`. Keys are not delivered while a text field, text area, or combo box has focus, and Ctrl, Alt, and Super are ignored. The host consumes a key only when a handler returns `true`. `api.sound.play(name)` plays a short synthesized sound. The names are `tap`, `place`, `conflict`, `clear`, `solved`, `new`, and `denied`. An unknown name throws. If the device cannot play audio, the call stays silent.
`api.http` sends requests with `get`, `post`, `put`,
`patch`, `delete`, `head`, `options`, and `request(method, url, options)`. Each
call returns a thenable. The options object is optional and accepts `headers`,
`body`, and `timeout` (milliseconds, default 30000). A resolved response is
`{ ok, status, statusText, headers, body, url }`. HTTP error statuses resolve;
transport and validation failures reject with a string. Only absolute `http`
and `https` URLs are accepted. `api.file` provides cross-platform file access.
Interactive methods show native file pickers: `api.file.open(options)` resolves to
`{ ok, canceled, name, content, path, handle }`, while `api.file.save(options)`
and `api.file.saveAs(options)` resolve to `{ ok, canceled, name, path, handle }`.
On the web, `api.file` uses the File System Access API with progressive fallback
to file upload and download elements. `api.file.storage` (also aliased on
`api.file`) provides sandboxed storage without user dialogs: `read(path)`,
`write(path, content)`, `delete(path)`, `exists(path)`, and `list(path)`.
Storage is scoped to application data on native platforms and to the Origin
Private File System (OPFS) with localStorage fallback on the web. `api.crypto`
(also aliased as `api.encrypt` and `api.decrypt`) provides standard AES-256-GCM
encryption with PBKDF2-HMAC-SHA256 key derivation across all platforms.
`api.messageBox(title, message)` shows a native message box with an OK button.
On the web this is a modal popup. One argument is the message, titled "Message".
The event includes
`type`, `targetId`, `text`, `value`, and `checked`. Supported events are
`click` on buttons, `change` on combo boxes, checkboxes, radio groups, and
lists, and `input` on text fields, text areas, and sliders.
Text fields also support the `enter` event when the user presses Enter.
`api.onReady(handler)` runs `handler` once the window's startup controls are on
screen. A call made after that runs `handler` immediately.

## Projects

- **Linux / Wayland:** GTK 4 with JSON-GLib. GTK uses Wayland automatically in a
  Wayland session (and can also run under X11).
- **Windows:** .NET 8 Windows Forms.
- **Android:** Kotlin, Android SDK, and Gradle; controls use native Android UI.
- **Web:** HTML, CSS, and JavaScript. The build writes the project files into
  the web output as an obfuscated payload, which the page decodes in memory.

`apps/example/` contains the interactive controls demo.
`apps/helloworld/` contains a fullscreen, centered Hello World app.
`apps/sudoku/` contains Sudoku. Choose Easy, Medium, or Hard, then New game.
The grid is buttons: plain digits are given, parentheses are entered,
brackets mark the selected cell, and an asterisk marks a conflict. Colors mark
the selection, its row, column, and box, matching digits, and conflicts.
Digit keys, arrows, Backspace, and Delete play the grid, and sounds mark each
move.
`apps/keyviper/` contains Key Viper, a password manager. It stores an encrypted
vault in the user's own Google Drive. Connect Google Drive opens the system
browser, signs in with OAuth 2.0 authorization code and PKCE, and requests only
the `drive.file` scope. Linux, Windows, and a page on localhost return through
a loopback address. Android returns through the app. Choose existing vault opens Google's file picker and then the password screen for that file. Create new vault makes a visible My Drive folder named
`Password Manager` and, once a master password is set, the encrypted file
`passwords.keyviper`. Google never receives the password or the encryption keys. The
user does not create a Cloud project or paste a client id. A cold start with a
saved vault downloads that file and opens its password screen. When no vault is selected, the Drive panel stays up so an existing file can be chosen. Google
Drive on the password screen returns to the Drive panel and stays there. Sign
out clears the tokens and leaves the folder and file in Drive. Before a Drive
vault is replaced, Key Viper copies the previous file to `passwords.keyviper.bak` in
that same folder. Restore Backup puts that copy back and keeps the replaced
bytes as the new `.bak`, so a bad restore can be undone. If the Drive copy
changed after the vault was opened, the upload is refused and the Drive file
is left unchanged. The vault opens only with the correct password. A wrong
password or a damaged file shows a message box. A new vault password, and a
replacement password for a vault that is already open, must be at least 14
characters and include a letter, a number, and a special character. Key Viper
shows a message box listing each rule the password failed. After it opens,
that panel is removed and the entries panel lists the saved records. Lock
Vault returns to that password screen and clears the open password and records
from memory. Change password, beside Lock Vault, opens a panel where the new
password is entered twice and then saved into the same file. Adding, editing,
or deleting an entry saves the vault automatically. `drive.file` can see files
this application created. Renaming or moving `passwords.keyviper` still syncs through
the saved file id. A file deleted in Drive is not recreated until a new vault
is saved, and a folder made by hand with the same name is not reused.

## Run

A project is a directory under `apps/` whose entry file is
`apps/<project>/<project>.json`. Choose the platform and project from the
repository root. Nothing under `platform/` needs to change.

```sh
./build.sh linux example
./build.sh windows helloworld
./build.sh android example
./build.sh web helloworld
```

Omit either argument to be prompted. The prompt lists the projects it finds.
Converting `application.icon` requires Pillow for the Python used by the build.
On Windows, use `build.bat` the same way, for example
`build.bat windows helloworld`.
Each build is written to `build/<project>/<platform>/`, so projects stay
separate. The web option serves the built directory at `http://127.0.0.1:8080/`.
Set `PORT` to use another port. Serve an existing web build again with
`node platform/web/server.js build/<project>/web`. Run `./clean.sh` or
`clean.bat` to remove generated build directories.

### Linux (Wayland)

Install GTK 4, JSON-GLib, JavaScriptCoreGTK, and libsoup development packages
(for example, `libgtk-4-dev`, `libjson-glib-dev`,
`libjavascriptcoregtk-4.1-dev`, and `libsoup-3.0-dev` on Debian/Ubuntu), then:

```sh
./build.sh linux example
./build/example/linux/example
```

### Windows

Install the .NET 8 SDK, then run `build.bat windows example`. The executable
is named after the project under `build/example/windows/`.

### Android

Install the Android SDK, a compatible JDK, and Gradle, then run
`./build.sh android example`. Install the resulting APK from
`build/example/android/` on a device or emulator.

### Web

Install Node.js 18 or newer, then run `./build.sh web example`. The page loads
the payload in `build/example/web/` and does not take a project argument.
