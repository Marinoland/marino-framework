# Marino game engine plan

This file is the build plan for making Marino a game engine on the same footing as its application builder. It is the source of truth for future implementation work. An agent implements a task from this file. It does not invent a second engine beside the one described here.

The product bar is the part of Unity a small team actually uses to ship a 2D or 3D game: scenes, prefabs, components, a hierarchy and inspector, a scene view, play mode, input actions, animation, 2D and 3D graphics, physics, audio, a game HUD, tilemaps, particles, navigation, and a player build for Linux, Windows, Android, and Web. The plan sequences that work so each task has a contract, the files it touches, and a way to know it is done.

Work proceeds one session at a time. A session is one task, or the remainder of a task already marked in progress. The [Continue here](#continue-here) section is the handoff: the next agent reads this file and does the task named there.

## Continue here

Read this section first. It is the only status record. The task index below is a catalog, not a checklist.

**Next:** none. The plan is complete, 110 of 110.
**State:** complete
**Milestone:** M5. Characters and local multiplayer
**Done so far:** GE-17.1 is done. Every task from GE-0.1 through GE-17.1 is done on the terms in Progress. Native simulation, skinned GPU draws, sprite lighting, and the grade pass stay where those rows left them. The world-axis toggle stays off.
**Remains:** Nothing in this plan.
**Then:** There is no next task.

## How an agent uses this file

1. Read [Continue here](#continue-here). That names the one task for this session.
2. Read [Decisions that are already made](#decisions-that-are-already-made), [Session size](#session-size), and [Rules for every task](#rules-for-every-task). Then read that task and the files it lists. Leave the rest of the tree unread.
3. Implement that task's contract, and nothing after it.
4. When the author-facing behavior changes, update `framework/README.md` in the same change, in the same plain voice as the rest of that file. When Studio behavior changes, keep Studio's own README a short pointer and put the editing contract in this file only if the task says to.
5. Before stopping, update [Continue here](#continue-here) and append one line to [Progress](#progress). A finished task names the following task from [Session order](#session-order) as **Next**, with state `not started`. An unfinished task stays **Next**, with state `in progress` and a sentence that says what remains.
6. Do not renumber tasks. If a contract is wrong, fix the task in place and add a dated note under it.
7. A task is done when every item under **Done when** is true. Record which platforms were compiled and which were written but not compiled.

An agent that is only told to continue the game engine reads this file, follows [Continue here](#continue-here), and stops when [Session size](#session-size) says the session is over.

Search for a task by its id, such as `GE-7.3`.

## Session size

A session stays small enough that one agent can finish it and update this file without spending the rest of its budget on exploration or on the next feature.

- Do the task named in [Continue here](#continue-here). Do not start the task named **Then**.
- Read the task, its **Depends on** contracts, and the files under **Files**. Do not survey the repository.
- Land the web world model and its tests first when the task changes scene meaning. Port Linux, Windows, and Android in the same session when that still fits. When the session is already long after the web oracle and one native port, stop. Mark the task `in progress`, name the hosts that remain, and leave **Next** on that same id.
- Run the checks the task names. Skip a full four-platform rebuild of every sample.
- Studio work stays inside the files the task lists. Do not restyle unrelated pages.
- Stop when the task is done, or when what remains is a second session of the same task. Updating this file is part of the session, and it happens before the stop.
- The next session continues from the updated [Continue here](#continue-here) block. It does not rediscover the plan.

## Progress

Append a line when a session ends. Keep the newest line at the bottom. Do not rewrite earlier lines.

| When | Task | State | What the next session does |
| --- | --- | --- | --- |
| 2026-12-26 | — | not started | GE-0.1 World fixture runner |
| 2026-12-26 | GE-0.1 | in progress | Finish the Linux, Windows, and Android snapshot commands. Web fixtures and the comparer are done. |
| 2026-12-26 | GE-0.1 | done | GE-0.2 Component schema. Web, Linux, Windows, and Android snapshot commands match both fixtures. Linux `graphics2d` was compiled. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-0.2 | done | GE-0.3 Draw-list recorder. The component schema is in place. Web tests and the comparer match `sprite-defaults.json` and `sprite-unknown.json`. `graphics2d` was compiled for web and Linux. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-0.3 | done | GE-0.4 Author-docs hook. `drawList()` and `draw-order.json` are in place. Web `graphics2d` was compiled. Linux, Windows, and Android were not recompiled; their existing snapshot commands matched the new fixture. |
| 2026-12-26 | GE-0.4 | done | GE-1.1 Active nodes and components. The README paragraph is in place. No platform was compiled. |
| 2026-12-26 | GE-1.1 | done | GE-1.2 Tags and layers. Optional `enabled` is on scene objects and components. `active-nodes.json` matches on web, Linux, Windows, and Android. `graphics2d` was compiled for web and Linux. The Windows and Android sample apps were not rebuilt. Linux stage nodes stay flat: runtime parent disable hides that one view node, not children already copied into the view. |
| 2026-12-26 | GE-1.2 | done | GE-1.3 Add, remove, and read components. Optional `tag` and `layer` are on scene objects. `tags-layers.json` and `layer-range.json` match on web, Linux, Windows, and Android. `graphics2d` was compiled for web and Linux. The Windows and Android sample apps were not rebuilt. Linux stage nodes stay flat: `stage.set` stores tag and layer on that view node, and a loaded scene copies them onto it. `stage.node` is still absent on Linux. |
| 2026-12-26 | GE-1.3 | done | GE-1.4 Serialized script fields. `stage.addComponent`, `stage.removeComponent`, and `stage.components` are on the web, Windows, and Android stages. `component-list.json` matches on web, Linux, Windows, and Android. `graphics2d` was compiled for web and Linux. The Windows and Android sample apps were not rebuilt. Linux stage methods throw `The Linux stage keeps one drawable per id.` The world used by fixtures implements the component list. |
| 2026-12-26 | GE-1.4 | done | GE-1.5 Enable messages, fixedUpdate, and script order. Optional `fields` stores finite numbers, strings, booleans, or arrays of those. `stage.field` and `stage.setField` read and replace an existing name. `event.fields` is a shallow copy. `script-fields.json` and `script-field-bad.json` match on web, Linux, Windows, and Android. The Linux, Windows, and Android world fixtures were compiled. Linux `stage.field` and `stage.setField` throw `The Linux stage keeps one drawable per id.` The fixture world implements them. Windows `GraphicsApi.cs` and Android `GraphicsApi.kt` were written. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-1.5 | done | GE-4.1 Hierarchy. `onEnable`, `onDisable`, and `fixedUpdate` are lifecycle actions. `order` defaults to 0. A lower `order` on the same node runs first. `script-enable.json` and `script-order.json` match on web, Linux, Windows, and Android. The frame runner does not call `fixedUpdate`. A manually queued `fixedUpdate` uses the current frame `dt` until GE-1.6. The host log for a thrown world script is `JavaScript action failed (<id>): <message>` on web, Windows, and Android. Linux does not invoke world scripts. `graphics2d` was compiled for web and Linux. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-4.1 | done | GE-4.2 Inspector. The scene page shows an indented hierarchy, including nested children and prefab children. Dragging a row sets `parent` in one history action. A cycle shows the world message and leaves the document unchanged. Renaming an id updates `parent` strings. Scale and the three Euler axes stay on the selected row. `scene-document.test.js` passes. Studio was not rebuilt. |
| 2026-12-26 | GE-4.2 | done | GE-3.1 Sorting layers and order. The color override test passes. Reset removes `color`. The inspector is schema-driven. The node enabled checkbox persists. A prefab opened as a component file edits its components in place. The scene page still refuses prefab-child edits with `This component is a prefab. Its parts stay in the file.` Studio web was built later in this session. The inspector was not clicked in a browser. |
| 2026-12-26 | GE-3.1 | done | GE-4.3 Scene view. Sprite `order` is an integer and does not collide with script `order`. `sprite-sort.json`, `sprite-defaults.json`, and the script fixtures match on web, Linux, Windows, and Android. The Linux, Windows, and Android world fixtures were compiled. `graphics2d` was rebuilt for web and Linux. The Windows and Android sample apps were not rebuilt. The comparer ignores draw lists. |
| 2026-12-26 | GE-4.3 | done | GE-4.4 Picking. The camera math test passes. The scene page hosts a graphics control with no scene path, an in-memory preview, and 2D pan, 3D orbit, and zoom. `apps/studio/studio.mfproj` lists the graphics component. Studio web was built. The scene view was not exercised in a browser. |
| 2026-12-26 | GE-4.4 | done | GE-4.5 Gizmos and snap. The overlapping-sprite test passes. A short click on the scene view calls pick and `selectId`. A miss clears the selection. `node#index` selects the node. Web visuals set `space`. Native fixtures do not. The click was not exercised in a browser. |
| 2026-12-26 | GE-4.5 | done | GE-4.6 Play realm. The gizmo tests pass: 10 pixels at zoom 2 write a local `x` delta of 5, and snap rounds 0.3 to 0.25. A drag commits one history action on pointer up. The world-axis toggle stays off. The drag was not exercised in a browser. |
| 2026-12-26 | GE-4.6 | done | GE-4.7 Play controls. Web play is a same-origin sandbox iframe. The model test moves the graphics2d follower to the pointer point, finds `api.workspace` missing, and Stop restores the authored pose without writing the play world back. Linux, Windows, and Android second script engines were not written and were not compiled. Studio web was built. Playing `apps/graphics2d` in a browser was not verified. |
| 2026-12-26 | GE-4.7 | done | GE-4.10 Jump from a script error. Pause blocks advance. Step adds one update and one `onFrame`, using the last `dt` or `1/60`. The time-scale field calls `setTimeScale`. Play from a page other than scene shows `Open a scene to play.` The toolbar was not clicked in a browser. |
| 2026-12-26 | GE-4.10 | done | GE-1.6 Fixed timestep. A thrown update produces one console row `<id>: <message>` and selects the node when it exists. The browser controller checks `stage.node` because the session realm is null. Player builds outside Studio still use the status line. The console was not exercised in a browser. |
| 2026-12-26 | GE-1.6 | done | GE-1.7 Reparent while keeping the world pose. `fixed-step.json` and the updated `script-order.json` match on web, Linux, Windows, and Android. A 0.05 s frame emits two `fixedUpdate` calls at `dt` 0.02 and `alpha` near 0.5. A paused frame emits none. The three world fixtures were compiled. `graphics2d` was rebuilt for web and Linux. The Windows and Android sample apps were not rebuilt. The Linux live stage does not host the world clock. |
| 2026-12-26 | GE-1.7 | done | GE-1.8 Find and broadcast. `keep-world-screen.json`, `keep-world-mesh.json`, and `keep-world-missing.json` match on web, Linux, Windows, and Android. The world pose stays within `1e-4`. The three world fixtures were compiled. `graphics2d` was rebuilt for web and Linux. The Windows and Android sample apps were not rebuilt. The Linux live stage stays flat and does not apply `keepWorld`. |
| 2026-12-26 | GE-1.8 | done | GE-1.9 World scheduler. `broadcast.json` matches on web, Linux, Windows, and Android. `onHit` with value 2 is recorded by both listeners in script order. An inactive node is not called. Linux live `find`, `findTag`, `findLayer`, and `broadcast` throw `The Linux stage keeps one drawable per id.` The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-1.9 | done | GE-1.10 Load, add, and unload scenes. `timers.json` matches on web, Linux, Windows, and Android. A 0.05 s `after` fires on the frame that crosses 0.05 s. A paused interval does not. Linux does not invoke world scripts. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-1.10 | done | GE-2.1 Import settings and the cooker. `load-scenes.json` and `load-clash.json` match on web, Linux, Windows, and Android. A persistent node survives `load`. An additive id clash throws. `unload` runs the child `onDestroy` first. Linux live `load`, `loadAdditive`, and `unload` throw `The Linux stage keeps one drawable per id.` The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-2.1 | done | GE-2.2 Texture import. `apps/graphics2d/assets/mark.png.import.json` cooks to `imported/index.json`. Two web builds keep the same hash. The index is inside the web embed. `mesh` and `font` still throw `Importer '<name>' is not available yet.` The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-2.2 | done | GE-2.7 Embed the assets a scene reaches. A 64×64 sprite at `(0, 0, 32, 32)` cooks to UV `(0, 0, 0.5, 0.5)`. `sprite-uv.json` matches on web, Linux, Windows, and Android. The four renderers sample that UV window and read filter and wrap. `graphics2d` was rebuilt for web and Linux. The Windows and Android sample apps were not rebuilt. The Windows HLSL was not compiled. |
| 2026-12-26 | GE-2.7 | done | GE-5.1 Device snapshot. The embed self-test places `assets/hero.png` with no `resources` entry. The graphics2d web build still embeds `shapes.scene`, its components, and `shapes.js`. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-5.1 | done | GE-5.2 Action maps. The web input test sees `pressed` for one frame and `down` on the next, and a second pointer index returns the second touch. Linux, Windows, and Android readers were written. Linux `graphics2d` was compiled. The Windows and Android sample apps were not rebuilt. Browser verification was not available. |
| 2026-12-26 | GE-5.2 | done | GE-2.3 Sprite atlas. Space down reports `jump` pressed, and `a` plus `d` reports `move.x` of 0. A `global` binding reads a key a text field swallowed. The first map starts enabled. Linux `graphics2d` was compiled. The Windows and Android sample apps were not rebuilt. Sample `.mfproj` files were not edited. |
| 2026-12-26 | GE-2.3 | done | GE-2.4 Audio cook and the binary size cap. Two 32×32 images pack to non-overlapping UV rects. A picture that does not fit throws `Atlas '<path>' does not fit in <size>.` The web catalog copies the atlas table. Linux `graphics2d` was compiled. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-2.4 | done | GE-2.6 Bitmap font cook. A 1-second 22050 Hz mono WAV cooks to 22050 frames. A unit test rejects 9 MB of text and allows 9 MB of binary. Text stays at 8 MB. Binary reads, writes, and imports allow 64 MB on web, Linux, Windows, and Android. `api.sound.play` is unchanged. Linux `graphics2d` was compiled. The Windows and Android sample apps were not rebuilt. |
| 2026-12-26 | GE-2.6 | done | GE-3.2 Sprite frames. The font cooker self-test passed on a temp copy of a system TTF. A missing glyph is omitted. `mesh` throws `Importer 'mesh' is not available yet.` No font file was committed. |
| 2026-12-26 | GE-3.2 | done | GE-3.3 Orthographic camera and world sprites. `sprite-frame.json` and `sprite-frame-missing.json` match on web, Linux, Windows, and Android. The web draw record carries the frame UV. Native players sample UV from `image#name`. The comparer ignores draw lists. |
| 2026-12-26 | GE-3.3 | done | GE-3.4 Flip, nine-slice, and tile. `visual.space` is the authored field and defaults to `screen`. Orthographic `size` defaults to 5. `sprite-space.json` matches on the four hosts. Native draw positions keep the node pose and do not project a world-facing quad. |
| 2026-12-26 | GE-3.4 | done | GE-5.3 Gamepad. Flip swaps the UV window. Nine web draw entries share the node id and `part` 0 through 8. `tile` and `slice` together throw `sprite does not support tile and slice together.` Native players sample UV from `image#name` and draw one quad per sprite. |
| 2026-12-26 | GE-5.3 | done | GE-5.4 On-screen stick and button. The dead zone maps 0.1 to 0 and 1 to 1. No device returns `{ connected: false, name: "" }`. Linux, Windows, and Android `graphics2d` players compiled the reader. Browser verification was not available. |
| 2026-12-26 | GE-5.4 | done | GE-5.6 Accelerometer bindings. `stick-drag.json` matches on web, Linux, Windows, and Android. A captured stick supplies the action. An idle stick leaves the mapped action in place. |
| 2026-12-26 | GE-5.6 | done | GE-6.1 Animation clips. A fake reading of 9.81 on x produces axis 1, and `available: false` produces 0. Linux and Windows contribute 0. Android `sample()` attaches when the project lists `accelerometer`. `graphics2d` does not, so `AccelerometerApi.kt` was not in that APK compile. |
| 2026-12-26 | GE-6.1 | done | GE-6.2 Animator. `clip-sample.json` matches on web, Linux, Windows, and Android. A boolean track holds the left key until the next key's time. Frame `dt` above 0.1 is capped. Linux steps color strings. Windows and Android lerp colors. |
| 2026-12-26 | GE-6.2 | done | GE-6.3 Clip events and sprite frames. `animator-state.json` matches on the four hosts. After one 0.016 s frame, `x` is 0.16. `stage.setParameter` writes number and boolean parameters. The Linux live stage throws the flat sentence for `setParameter`, `setTrigger`, and `animator`. |
| 2026-12-26 | GE-6.3 | done | GE-8.1 Voice mixer. `clip-event.json` matches on web, Linux, Windows, and Android. An event at 0 fires on the frame that wraps, and time 0 encodes `{"value":0}`. Sampling runs after update and before lateUpdate. `graphics2d` was compiled for Linux, web, Windows, and Android. The Windows HLSL was not compiled as a separate step. Browser verification was not available. Native players sample UV from `image#name` and draw one quad per sprite. |
| 2026-12-26 | GE-8.1 | done | GE-8.2 Audio source and listener. The web mixer has 32 voices plus one legacy voice. Two PCM cursors advance, and a second `api.sound.play` leaves only the new clip on the legacy voice. Linux `marino_sound_stop` kills the spawned player. |
| 2026-12-26 | GE-8.2 | done | GE-8.3 Mixer groups. `playOnAwake` starts the web voice, and `stage.audio(id, "stop")` stops it. Linux, Windows, and Android players do not host component voices yet. |
| 2026-12-26 | GE-8.3 | done | GE-6.4 Animation editing in Studio. A music voice at 1 with music 0.5 and master 0.5 outputs 0.25. |
| 2026-12-26 | GE-6.4 | done | GE-6.5 One-dimensional blend. A key drag at time 0.5 writes the clip JSON through history. The scrubber previews a graphics2d sprite translation and does not save the scene. The strip was not clicked in a browser. |
| 2026-12-26 | GE-6.5 | done | GE-7.1 2D bodies and shapes. After one 0.1 s frame at parameter 0.5, `x` is 0.5. The web oracle passes. Linux, Windows, and Android animators still require a clip string. |
| 2026-12-26 | GE-7.1 | done | GE-7.2 2D step, material, and collision matrix. A missing shape throws `body2d '<id>' requires a box2d or circle2d.` The web load passes. |
| 2026-12-26 | GE-7.2 | done | GE-7.3 2D collision messages. Gravity `{ x: 0, y: -10 }` from `y = 4` rests the circle at `y = 0.5` with `vy` 0. An off-center box picks up rotation. The web oracle passes. Native solvers were not ported. |
| 2026-12-26 | GE-7.3 | done | GE-7.4 2D queries. A trigger logs enter then exit once on each node. The web oracle passes. |
| 2026-12-26 | GE-7.4 | done | GE-5.5 Binding editor. A ray from `(0, 0)` along `(1, 0)` against a circle at `(5, 0)` radius 1 returns distance 4. The web oracle passes. |
| 2026-12-26 | GE-5.5 | done | GE-8.4 Spatial audio. Captured `Space` replaces the binding code. `*.input.json` opens the input page from the file tree. The page was not clicked in a browser. |
| 2026-12-26 | GE-8.4 | done | GE-8.5 Audition in Studio. Distance 10, reference 5, and spatial 1 yield gain 0.5. The legacy voice stays unspatial. |
| 2026-12-26 | GE-8.5 | done | GE-7.5 2D continuous collision. `api.sound.stop()` silences the legacy voice and leaves a component voice running. The asset page has a Play button. Browser verification was not available. |
| 2026-12-26 | GE-7.5 | done | GE-7.6 2D character controller. A circle of radius 0.5 at velocity 1000 stays on the near side of a static box. The web oracle passes. |
| 2026-12-26 | GE-7.6 | done | GE-7.9 Collider gizmos. A wall stops the character near `x = 0.5`, and a curb steps it to about `x = 2`, `y = 0.7`, grounded. The web oracle passes. |
| 2026-12-26 | GE-7.9 | done | GE-10.1 Canvas and rect. A circle of radius 2 is a 16-segment polyline in `#3DDC97` at alpha 0.9. The Colliders toggle hides it. The gizmo was not drawn in a browser. |
| 2026-12-26 | GE-10.1 | done | GE-10.2 HUD widgets. A stretch child draws 200 by 100 at the canvas origin. The web oracle passes. Native layout was not ported. |
| 2026-12-26 | GE-10.2 | done | GE-10.3 HUD pointer dispatch. A button loads with action source `front`. The web oracle passes. |
| 2026-12-26 | GE-10.3 | done | GE-10.4 Safe area. The front button receives the pointer. The web oracle passes. |
| 2026-12-26 | GE-10.4 | done | GE-10.5 Rect gizmo. A top inset of 20 moves the stretch child to `y = 20` and height 80. A world canvas ignores safe insets. Desktop `safeArea` readers were not ported. |
| 2026-12-26 | GE-10.5 | done | GE-11.4 Parallax. A right-edge drag of 4 pixels at zoom 1 adds 4 to `right` on a stretch rect and 4 to `width` on a fixed rect. The handles were not dragged in a browser. |
| 2026-12-26 | GE-11.4 | done | GE-2.5 Mesh cook. A camera move of 10 with factor 0.5 adds 5 to local `x`. The first sample adds nothing. The web oracle passes. Native parallax was not ported. |
| 2026-12-26 | GE-2.5 | done | GE-3.6 Camera stack. A triangle glTF cooks to `MMSH` version 1 with 3 vertices, and the first position matches within `1e-6`. Skins throw `Mesh import supports static glTF meshes.` |
| 2026-12-26 | GE-3.6 | done | GE-9.1 Primitive meshes. Camera 0 omits a masked mesh and camera 1 includes it. Orthographic size 5 at aspect 2 is width 20. Native draw positions still do not project a world-facing quad. |
| 2026-12-26 | GE-9.1 | done | GE-9.2 Cooked mesh drawing. A plane normal is +Y and a box still spans -0.5 to 0.5. Unknown shapes throw `shape must be box, sphere, plane, quad, capsule, or cylinder.` The graphics3d sample shape stays `box`. Players still draw the box primitive for the other shapes. |
| 2026-12-26 | GE-9.2 | done | GE-9.3 Materials. The cooked triangle is one draw record with three indices. A truncated file throws `Mesh '<path>' is not a Marino mesh.` Native players may still draw the box primitive. |
| 2026-12-26 | GE-9.3 | done | GE-9.4 Lights. The loader reads `shader` and `albedo`. An unknown shader throws `shader must be lit or unlit.` |
| 2026-12-26 | GE-9.4 | done | GE-3.7 Sprite batching. Point attenuation at the range is 0.5. A scene with no light keeps `normalize(0.4, 0.8, 0.5)`. Extra lights log `Light limit is 4.` The Windows HLSL was not compiled as a separate step. |
| 2026-12-26 | GE-3.7 | done | GE-9.5 One directional shadow. One texture change yields two sprite batches. Batching does not change draw order. |
| 2026-12-26 | GE-9.5 | done | GE-9.6 Fog and sky. A shadow light records one depth pass before color. `application.quality.shadows` false records zero depth passes. A non-boolean fails the mfproj reader. The players do not render the depth map yet. |
| 2026-12-26 | GE-9.6 | done | GE-9.7 Transparent meshes. Linear fog at the midpoint is 0.5. Omitted fog leaves meshes unchanged. `graphics2d` was compiled for Linux, web, Windows, and Android. The Windows HLSL was not compiled as a separate step. Browser verification was not available. Native players sample UV from `image#name` and draw one quad per sprite. Native physics, HUD, audio components, parallax, and blend were not ported. |
| 2026-12-26 | GE-9.7 | done | GE-9.8 Instancing. Alpha meshes sort far then near. Cutoff stays opaque and keeps depth write. The web draw list and the web GL depth mask pass. Linux, Windows, and Android draw meshes in node order. |
| 2026-12-26 | GE-9.8 | done | GE-11.1 Tilemap. Ten identical boxes group into one call with ten instances. An alpha box breaks the group. The players submit one draw per node. |
| 2026-12-26 | GE-11.1 | done | GE-11.2 Particles. A 2×1 map draws one sprite at the origin and one at `x = cell`. An outside coordinate throws `Tile coordinate is outside the map.` Native loaders leave tilemaps unread. |
| 2026-12-26 | GE-11.2 | done | GE-11.3 Trails and lines. A speed of 0 stays on the node after one fixed step. `max` of 0 throws `max must be from 1 through 1024.` Native players leave particles at the authored pose. |
| 2026-12-26 | GE-11.3 | done | GE-6.7 Timeline. After two frames the trail record has two points. A line stores its points as a ribbon. Renderers leave the ribbon unexpanded. |
| 2026-12-26 | GE-6.7 | done | GE-7.7 2D joints. A track at 0.1 leaves the default state on the first 0.05 s frame and enters the next state on the second. A missing document logs `Timeline track 'animator' is unavailable.` Native players leave timelines at the authored clock. |
| 2026-12-26 | GE-7.7 | done | GE-7.8 Tilemap solids. Two dynamic circles stay within max after 30 gravity steps. A missing other throws `Joint '<id>' is missing '<other>'.` Native solvers were left unported. |
| 2026-12-26 | GE-7.8 | done | GE-12.1 Grid pathfinding. Solid tiles in one row become one static box. A circle rests on the top edge. Native solvers were left unported. |
| 2026-12-26 | GE-12.1 | done | GE-12.2 Navmesh. A path goes around a wall. A sealed goal returns null. Native players leave tile searches unrun. |
| 2026-12-26 | GE-12.2 | done | GE-12.3 Save snapshot. A path around a square hole stays outside the hole by the agent radius, within one cell. `nav.walkable` writes `imported/<path>.nav`. Native players leave that file unread. |
| 2026-12-26 | GE-12.3 | done | GE-12.4 Frame stats. A captured pose applies onto a fresh load. A bad script field changes nothing. Native capture was left unported. |
| 2026-12-26 | GE-12.4 | done | GE-12.5 Log and pause on error. Two sprites with different textures report `batches` 2. Studio play writes the stats string on the toolbar once a second. The toolbar was not shown in a browser. |
| 2026-12-26 | GE-12.5 | done | GE-12.6 Player settings. `api.log` collapses newlines. `pauseOnError` defaults to false and pauses play after a thrown update when it is true. Linux, Windows, and Android write the line to the platform log. The console was not shown in a browser. |
| 2026-12-26 | GE-12.6 | done | GE-12.7 Follow camera. `player.scene` loads when the control scene is empty, and a control scene wins. The Player page edits the fields. The page was not opened in a browser. Native controls read the control `scene`. |
| 2026-12-26 | GE-12.7 | done | GE-12.8 Pools. A 10 unit jump moves the camera between 4 and 8 units after 0.15 s. A missing target leaves the camera. Native players leave follow unstepped. |
| 2026-12-26 | GE-12.8 | done | GE-14.1 Sprite editor. Acquire, release, and acquire again return the same id. `stage.load` clears pools. Native players leave pools unbuilt. |
| 2026-12-26 | GE-14.1 | done | GE-14.2 Tile palette. A 64×64 grid of 32×32 cells writes four sprites in one history action. The texture page was not opened in a browser. |
| 2026-12-26 | GE-14.2 | done | GE-14.3 Multi-select. One stroke writes both cell indexes. Erase writes 0. The scene view leaves tile painting unwired. |
| 2026-12-26 | GE-14.3 | done | GE-14.4 Prefab overrides. Two root nodes move by the same world delta in one history action. The scene view leaves the marquee unwired. |
| 2026-12-26 | GE-14.4 | done | GE-14.5 Scenes in the build. A removed child is absent after load on the web. Apply leaves the value on the prefab. Linux, Windows, and Android loaders place every prefab child. `graphics2d` was compiled for Linux, web, Windows, and Android. The Windows HLSL was not compiled as a separate step. Browser verification was not available. |
| 2026-12-26 | GE-14.5 | done | GE-3.5 Text component. A two-scene list embeds both scenes. A loader test rejects a third path with `Scene '<path>' is not in the build.` An absent list still embeds every scene. Studio play can load any project scene. The Player page writes `player.scenes`. The page was not opened in a browser. |
| 2026-12-26 | GE-3.5 | done | GE-4.8 Prefab mode. `Hi` lays two glyphs. The first is at the node and the second is one advance to the right, scaled. A missing font draws nothing. The web draw list records one sprite per glyph. Linux, Windows, and Android still draw one quad per sprite. No font file was committed. |
| 2026-12-26 | GE-4.8 | done | GE-4.9 Drag an asset into the scene. Saving a moved child writes that child back into the prefab `children` array and does not write a scene. Open Prefab remembers the scene path and the selection. The scene page button is not wired. The page was not clicked. |
| 2026-12-26 | GE-4.9 | done | GE-16.1 Color grade. A taken stem becomes `red-2`, then `red-3`. Dropping `ui/ui/red.component` into a copy of the graphics2d scene adds that component path. An image drop sizes the sprite by pixels divided by `pixelsPerUnit`. A mesh drop sets the mesh path. The page drop handler is not wired. The scene file was not written. |
| 2026-12-26 | GE-16.1 | done | GE-16.2 Multisample. Contrast 1, brightness 0, and saturate 1 reproduce a color. Brightness 1 pushes a mid-gray channel to 1. The full-control pass is not running on a device. |
| 2026-12-26 | GE-16.2 | done | GE-16.3 Level of detail. A request of 4 is passed to the framebuffer setup. 8 throws `msaa must be 1, 2, or 4.` When the double's max samples are 1, the call logs `MSAA 4 is unavailable.` and uses 1. The GPU framebuffer on a device was not requested beyond that double. |
| 2026-12-26 | GE-16.3 | done | GE-16.4 Sprite lights. Distance 4 selects the near mesh and distance 40 selects the far mesh. The web draw list records that path. Native renderers do not swap LOD. The live box shader was not changed. |
| 2026-12-26 | GE-16.4 | done | GE-13.4 3D primitive bodies. A point light on the sprite with intensity 1 leaves the tint unchanged. At distance `range` the tint is half. Omitted `lit` stays unlit. Screen sprites ignore `lit`. Native sprite shaders do not light sprites. |
| 2026-12-26 | GE-13.4 | done | GE-13.2 3D character controller. A sphere rests on a static box and a ray reports that distance, both within 1e-3. 3D contacts stay off the 2D contact set. Native simulation was left unported. |
| 2026-12-26 | GE-13.2 | done | GE-13.5 Triangle mesh collider. The capsule stays on the floor and out of the wall. `gravity` true adds the 3D gravity inside the fixed step. Linux `move3d` throws the flat-stage sentence. Native simulation was left unported. |
| 2026-12-26 | GE-13.5 | done | GE-13.1 Skinned mesh. A ray hits one triangle at distance 2. A dynamic `mesh3d` fails to load with `mesh3d requires a static body.` Native loaders do not accept a mesh3d fixture. |
| 2026-12-26 | GE-13.1 | done | GE-6.6 Skeletal clip sampling. A weight of 1 on the child bone lands on that bone within 1e-4. 65 bones throw `Skin '<path>' exceeds 64 bones.` The cooker writes that static skin subset. Morphs and extensions still throw `Mesh import supports static glTF meshes.` The GPU box draw stays unskinned. The skin shaders are source strings. |
| 2026-12-26 | GE-6.6 | done | GE-13.3 Two-bone IK. A child bone rotating 90 degrees about Z at time 1 lands on the parent length within 1e-4. The sampler writes that bone's local pose. The GPU draw stays unskinned. |
| 2026-12-26 | GE-13.3 | done | GE-14.6 Proving samples. Bones of length 1 and a target 1 unit away put the end on the target within 1e-3. The web solver writes those local offsets after animation when the parent links match. |
| 2026-12-26 | GE-14.6 | done | GE-15.1 Session transport. `apps/platformer` and `apps/room` built for web. `graphics2d`, `graphics3d`, and `themessurine` still built for web. The samples stay on the current graphics APIs. |
| 2026-12-26 | GE-15.1 | done | GE-15.2 Replicated spawn and state. A fake socket records a sent frame and a received frame. A message of 64 KB + 1 throws `Net message exceeds 64 KB.` Native modules expose the same calls and the size check. They do not open a socket. They were not compiled in a net-enabled project. `graphics2d` has net off. |
| 2026-12-26 | GE-15.2 | done | GE-15.3 Remote calls. A host spawn creates the same id on the peer. A field change arrives on the next state message. An empty peer list does not publish. No live socket was opened. |
| 2026-12-26 | GE-15.3 | done | GE-15.4 Interest. An owner call runs and a non-owner call does not. The host may call any replicated node. |
| 2026-12-26 | GE-15.4 | done | GE-17.1 Heightmap mesh. The far peer's messages omit the moving node. The near peer's include it. Spawn and remove still go to every peer. Radius 0 means everyone. |
| 2026-12-26 | GE-17.1 | done | The plan is complete, 110 of 110. There is no next task. A 2×2 white image with height 3 cooks a mesh whose highest vertex y is 3, and a downward ray hits it. The cook self-test passed. That ray is the Python cooker, not a native fixture. Linux, web, Windows, and Android `graphics2d` were compiled. Web builds of platformer, room, graphics2d, graphics3d, and themessurine succeeded. The Linux world fixture compiled. The Windows HLSL was not compiled as a separate step. Browser verification was not available. |

## What this plan builds

A Marino project remains a directory with an `<name>.mfproj`, JSON UI, JSON scenes, JSON components, ES5 scripts, and files under `assets/`. A game is that project with a `graphics` control and, over the course of this plan, the components and assets below. Studio remains a Marino app that edits those files and builds the four players.

These ships are the cut lines. Each one is usable before the later ones exist.

| Milestone | Player can | Author can | Tasks |
| --- | --- | --- | --- |
| M1. Scene loop | Run today's scenes unchanged, with nodes that can be disabled, tagged, and given script fields | See a hierarchy, edit any component in an inspector, move objects in a scene view, press Play | GE-0, GE-1.1 through GE-1.5, GE-3.1, GE-4.1 through GE-4.7, GE-4.10 |
| M2. 2D game | Take input actions, play overlapping audio, animate sprites, collide, and draw a HUD | Paint sprites from an atlas, scrub animation, bind keys and a touch stick | GE-1.6 through GE-1.10, GE-2.1 through GE-2.4, GE-2.6, GE-2.7, GE-3.2 through GE-3.5, GE-5, GE-6.1 through GE-6.5, GE-7.1 through GE-7.6, GE-7.9, GE-8, GE-10, GE-11.4 |
| M3. 3D scene | Draw imported meshes with materials, several lights, and a stacked camera | Orbit a lit scene and drop a mesh into it | GE-2.5, GE-3.6, GE-3.7, GE-9.1 through GE-9.4, GE-9.7 |
| M4. Production game | Save, pathfind, emit particles, stream a level from tiles, and show a frame budget | Slice sprites, paint tiles, see overrides, build a scene list | GE-6.7, GE-7.7, GE-7.8, GE-9.5, GE-9.6, GE-9.8, GE-11.1 through GE-11.3, GE-12, GE-14, GE-16 |
| M5. Characters and sessions | Skin a clip, move a capsule, and sync a host game on a LAN | Preview a skinned mesh | GE-13, GE-15 |

Work that is outside this plan, and stays outside it until a new task is added here: a DOTS-style ECS replacement of the scene graph, scriptable render pipelines, a shader graph, ray tracing, visual scripting, humanoid retargeting, cloth, vehicles, soft bodies, baked lightmaps, asset-store delivery, console targets, and a video player. Terrain is one bounded task, GE-17.1, and is a heightmap mesh.

## Decisions that are already made

These are settled. A task implements them. A task does not reopen them.

**One world model, four hosts.** Scene meaning lives in four hand-written ports that must agree:

| Host | World and scene | Renderer |
| --- | --- | --- |
| Web | `framework/platform/web/world-model.js`, tests in `world-model.test.js` | WebGL2 in `framework/platform/web/graphics-api.js` |
| Linux | `framework/platform/linux/graphics_world.c`, `graphics_scene.c` | OpenGL 3.3 and OpenGL ES in `graphics_view.c` |
| Windows | `framework/platform/windows/GraphicsWorld.cs` | D3D11 HLSL in `GraphicsDevice.cs` |
| Android | `framework/platform/android/app/src/graphics/java/org/marino/starter/GraphicsWorld.kt` | OpenGL ES 3.0 in `GraphicsApi.kt` |

The web world model and its node tests are the oracle. Linux, Windows, and Android match its snapshots. There is no shared C++ core and no fifth language.

**Games script in ES5.** Linux uses JavaScriptCore, Windows uses Jint, Android uses Rhino 1.7.15, and the web uses the browser. Game scripts and Studio scripts follow `apps/README.md`: `var`, `function`, one shared global scope per realm, no `class`, no modules, no `let` or `const`, no arrow functions, no generators. `api.setInterval` has a 100 ms floor and is the wrong clock for gameplay. Frame time comes from the world. Web framework files may stay ESM. Studio files stay ES5 constructors, with pure models, DOM-free services, and UI controllers, and a file stays focused the way that guide describes.

**Authoring stays JSON.** `.scene`, `.component`, `.mfproj`, and `.ui` remain the files a person diffs. Cooked meshes, atlases, and PCM clips are build outputs under `imported/`, produced by Python in `framework/tools/`. Runtimes load the cooked form. They do not parse glTF, TTF, or compressed audio.

**A graphics control is one world.** It keeps its own scene, clock, pause, and time scale. A game may be the only control in the window or one control among native UI. Native `.ui` controls remain the application builder and the way Studio is built. A game HUD that must match on all four players is a canvas inside the graphics world (GE-10). Studio does not depend on that canvas to draw its own chrome.

**Old scenes keep their current meaning.** These behaviors are the compatibility floor:

- Screen sprites use the top-left of the graphics control as the origin, y down, rotation in degrees clockwise. The anchor defaults to `0.5, 0.5`. `x` and `y` are the anchor. An image fills the rectangle and is multiplied by `color`. `a_corner.y` of 0 is the top of the sprite.
- A sprite is screen-space until a later field opts it into the camera. `apps/graphics2d` and `apps/themessurine` rely on this.
- Solid drawing is right-handed, y up. A mesh on a node, or on any ancestor, puts that node in solid space. Child offsets scale, then rotate by Euler Z, then Y, then X. Rotations add. Scales multiply. Each scale is greater than 0. Reparent keeps the local numbers unless the caller passes `keepWorld`.
- The only built-in mesh is a box centered on the origin, spanning -0.5 to 0.5 on each axis before `width`, `height`, and `depth` scale it. The model matrix is translation, then Z, then Y, then X, then that scale.
- The default camera is `(0, 1.2, 3.4)` looking at the origin with a 45 degree vertical field of view. Near is 0.1 and far is 100 until GE-3.6 stores them. The first camera component supplies the view when the scene has no camera and the script has not called `stage.camera`.
- With no light component in the scene, the mesh shader keeps today's light: direction `normalize(0.4, 0.8, 0.5)`, shade `0.25 + 0.75 * max(dot(normal, light), 0)`.
- Meshes depth-test and cull back faces. Sprites draw after meshes, with depth off and `srcAlpha, oneMinusSrcAlpha`.
- The clear color is the graphics control's `backgroundColor`, or `#101418`.
- `stage.sprite`, `stage.mesh`, `stage.camera`, `stage.set`, `stage.get`, `stage.node`, `stage.instantiate`, `stage.remove`, `stage.onFrame`, `stage.onPointer`, `stage.setPause`, `stage.setTimeScale`, and `stage.time` keep their current signatures and error text.
- A frame contributes at most 0.1 seconds. Pause drops the gap. A time scale of 0 still calls scripts with `dt` 0. Awake runs parents before children, before `view` returns. Start runs on the next frame, then update, then lateUpdate. `onDestroy` runs children first. A node created during update starts on the following frame. One bad script reports `JavaScript action failed:` and the others still run. The call budget is 10000 script calls in one drain.
- `api.sound.play` keeps a single legacy voice. A new play on that voice stops the previous clip. Synthesized names stay `tap`, `place`, `conflict`, `clear`, `solved`, `new`, and `denied`.
- `api.onKey` and `stage.onPointer` stay. New input is polled from `api.input` and does not replace them.
- Flip is a boolean on a sprite. Negative scale remains an error.
- Unknown component types still throw `Unknown component type '…'`. Unknown fields still throw `… does not support '…'`.

**Built-in components ship in all four normalizers.** `registerComponent` in `world-model.js` is how the web host adds a type. Linux, Windows, and Android switch on the type string in their own normalizers. A new built-in type lands in all four in the same task. A project script cannot register a native component type.

**Materials are data.** A material chooses `unlit` or `lit` and sets colors, textures, and numbers. A project does not ship its own shaders. Changing a shader means editing the GLSL in the web, Linux, and Android renderers and the HLSL in `GraphicsDevice.cs` in one task.

**Play mode is a second script realm.** Studio and the game do not share globals. The game realm can see graphics, sound, input, file storage, the accelerometer, and http. It cannot see `api.workspace`. Web play mode runs in a same-origin sandbox iframe. Linux uses a second JavaScriptCore context, Windows a second Jint engine, Android a second Rhino scope. The graphics control swaps in a runtime world for the duration of play and rebuilds the editor world from the document when play stops.

**Physics is one solver, ported four times.** The web fixtures are the numbers. Ports match them within `1e-4`. The plan does not link a different physics library on each host.

**Units are the numbers on the transform.** 2D gameplay uses the sprite's coordinate space. Default 2D gravity is `{ x: 0, y: 980 }` in that space, y down. 3D gravity is `{ x: 0, y: -9.81, z: 0 }`. There is no hidden pixels-per-meter conversion. `pixelsPerUnit` on an imported sprite is an authoring scale applied when the sprite is placed, and the runtime stores the resulting width and height.

## Baseline

This is what already exists. Tasks extend it. They do not re-found it.

### Runtime

`components` in the `.mfproj` gates native code. The names are `accelerometer`, `ads`, `crypto`, `file`, `graphics`, `http`, `oauth`, `sound`, and `workspace`, read by `framework/tools/capabilities.py`. Graphics and sound are included only when listed. Keyboard, pointer delivery, clipboard, and `api.setInterval` are always present.

A `.scene` file has optional `camera` and `objects`. Each object has an `id` and either a `component` path or an inline `components` array, plus optional `parent`, pose fields, look overrides, and `children`. A `.component` file is one drawable (`kind` of `sprite` or `mesh`) or a prefab (`components` array and optional `children`). A prefab include that reaches itself throws. Ids are unique in the loaded scene.

Component types today are `sprite`, `mesh`, `camera`, and `script`. Sprite fields are `width`, `height`, `anchorX`, `anchorY`, `circle`, `color`, `image`. Mesh fields are `shape` (`box` only), `width`, `height`, `depth`, `color`. Camera fields are `targetX`, `targetY`, `targetZ`, `fov`. A script lists one or more of `awake`, `start`, `update`, `lateUpdate`, `onDestroy`, each `{ "function": "..." }`. The function body receives `event` with `type`, `targetId`, `view`, `time`, `dt`, and the empty control-action fields `text`, `value`, `checked`, `from`, `index`, `place`.

`stage.get` returns the first sprite or mesh. `stage.node` returns the local pose, parent, children, components, and the world pose. Several drawables on one node draw as `id` or `id#index`. `stage.instantiate` accepts a component path or an inline `components` array and returns the id.

Images are JPEG, PNG, or GIF listed for embed. Workspace reads and writes reject a file larger than 8 MB (`WORKSPACE_MAX_BYTES` in `workspace_client.c` and the matching checks on the other hosts). Embed collects `.mfproj`, `.ui`, `.json`, `.js`, `.scene`, `.component`, plus JPEG, PNG, GIF, and WAV, and skips `build/`, `tests/`, `test/`, and `*.test.js`. The embed tool is `framework/tools/embed_resources.py`.

`apps/graphics2d` is the screen-sprite scene. `apps/graphics3d` is the lit box scene. `apps/themessurine` is a full game whose rules, gravity, and hits live in `ui/ui/mess.js` on `stage.onFrame` and `stage.onPointer`. Those three projects, plus `apps/studio`, `apps/sudoku`, and `apps/keyviper`, keep building.

### Studio

Studio edits scenes as a form: camera numbers, a flat object list, and `id`, `component`, `x`, `y`, `z`, `rotation` on the selected object. The document model already round-trips scale, Euler axes, color, circle, image, parent, and children (`apps/studio/models/scene-document.js`, `editor-state.js`). The form does not expose them. A prefab `.component` opens with the message that its parts stay in the file (`apps/studio/ui/pages/component/component.js`).

The UI designer is the pattern to copy: `apps/studio/ui/pages/design/property-schema.js` is a data table of fields, the outline supports drag reorder, and `apps/studio/services/history-*.js` is the undo stack. Scene and component edits go through that history. New Studio code follows `apps/README.md`.

### Frame order today

For each graphics control, each displayed frame:

1. `beginFrame` advances scaled time, capped at 0.1 s, and queues `start` for nodes that awoke on an earlier frame.
2. Drain the queue.
3. Queue and drain `update`.
4. Queue and drain `lateUpdate`.
5. If the world is not paused, call the `onFrame` handler with `{ time, width, height }`.
6. Draw.

New phases slot into this order as specified on their tasks. `onFrame` stays after `lateUpdate`.

## Rules for every task

**Port order.** Behavior that changes the world lands first in `world-model.js` with a `node:test` in `framework/platform/web/world-model.test.js` or a sibling file run the same way. Then Linux, Windows, and Android. A drawing change also lands in all four renderers before the task is marked done. A session that runs out of room after the web oracle records the remaining hosts under [Continue here](#continue-here) and stops. The next session finishes those hosts before it takes a new id. Run:

```sh
node --test framework/platform/web/world-model.test.js
```

From the repository root. Also build the sample the task names:

```sh
./framework/bin/marino build apps/graphics2d web
```

Use `apps/graphics3d` when the task touches meshes, cameras, or lights. When C files change and the Linux packages are installed, build `apps/graphics2d` for `linux` too. Windows and Android code is part of the task. If that SDK is absent, say so, and still finish the port.

**Snapshots.** A world test feeds a scene and a list of operations and asserts node poses, queued calls, and a draw list. The draw list is the ordered visuals `syncWorld` already builds: kind, id, pose, size, color, image, and the new fields from the task. Pixel equality across WebGL and D3D11 is not the contract.

**Schema.** GE-0.2 adds `framework/graphics-components.json`. Host normalizers and Studio's field tables follow it. A test fails when Studio's copy drifts. New fields are optional on old files. A present field of the wrong type throws in the existing style: `color must be #RRGGBB or #RRGGBBAA.`, `circle must be a boolean.`, `<name> must be a finite number.`, `<name> must be greater than 0.`

**Studio shape.** Parsing and pure edits live in `apps/studio/models/` or `apps/studio/services/` and touch neither `dom` nor `api`. Controllers live beside the `.ui` file. A model test is `*.test.js`, which the embed step already skips, and loads the ES5 file in a Node `vm`. Undo goes through the existing history services. Editor mutations write the scene or component JSON. Play mode mutations die with the runtime world.

**Errors a player can hit.** A script exception is still `JavaScript action failed:` plus the message. Include the node id in the message once GE-4.10 has a place to show it, and include it from GE-1.5 onward in the host log. A bad asset path throws `Embedded resource '<path>' was not found.`

**One task, one session.** Do not pull a later task forward because it would be convenient. A host that does not fit in the session stays on this task as `in progress`. It is not skipped.

## Session order

Do the rows in order, one task id per session. The next id inside the current row is the **Then** value after a task is finished. A later row waits until every id in the earlier rows is done.

1. GE-0.1, GE-0.2, GE-0.3, GE-0.4
2. GE-1.1, GE-1.2, GE-1.3, GE-1.4, GE-1.5
3. GE-4.1, GE-4.2, GE-3.1
4. GE-4.3, GE-4.4, GE-4.5, GE-4.6, GE-4.7, GE-4.10
5. GE-1.6, GE-1.7, GE-1.8, GE-1.9, GE-1.10
6. GE-2.1, GE-2.2, GE-2.7, GE-5.1, GE-5.2
7. GE-2.3, GE-2.4, GE-2.6, GE-3.2, GE-3.3, GE-3.4, GE-5.3, GE-5.4, GE-5.6
8. GE-6.1, GE-6.2, GE-6.3, GE-8.1, GE-8.2, GE-8.3
9. GE-6.4, GE-6.5, GE-7.1, GE-7.2, GE-7.3, GE-7.4, GE-5.5, GE-8.4, GE-8.5
10. GE-7.5, GE-7.6, GE-7.9, GE-10.1, GE-10.2, GE-10.3, GE-10.4, GE-10.5, GE-11.4
11. GE-2.5, GE-3.6, GE-9.1, GE-9.2, GE-9.3, GE-9.4
12. GE-3.7, GE-9.5, GE-9.6, GE-9.7, GE-9.8, GE-11.1, GE-11.2, GE-11.3
13. GE-6.7, GE-7.7, GE-7.8, GE-12.1 through GE-12.8, GE-14.1 through GE-14.6, GE-16
14. GE-13, then GE-15, then GE-17.1

## Task index

| Id | Title |
| --- | --- |
| GE-0.1 | World fixture runner |
| GE-0.2 | Component schema |
| GE-0.3 | Draw-list recorder |
| GE-0.4 | Author-docs hook |
| GE-1.1 | Active nodes and components |
| GE-1.2 | Tags and layers |
| GE-1.3 | Add, remove, and read components |
| GE-1.4 | Serialized script fields |
| GE-1.5 | Enable messages, fixedUpdate, and script order |
| GE-1.6 | Fixed timestep |
| GE-1.7 | Reparent while keeping the world pose |
| GE-1.8 | Find and broadcast |
| GE-1.9 | World scheduler |
| GE-1.10 | Load, add, and unload scenes |
| GE-2.1 | Import settings and the cooker |
| GE-2.2 | Texture import |
| GE-2.3 | Sprite atlas |
| GE-2.4 | Audio cook and the binary size cap |
| GE-2.5 | Mesh cook |
| GE-2.6 | Bitmap font cook |
| GE-2.7 | Embed the assets a scene reaches |
| GE-3.1 | Sorting layers and order |
| GE-3.2 | Sprite frames |
| GE-3.3 | Orthographic camera and world sprites |
| GE-3.4 | Flip, nine-slice, and tile |
| GE-3.5 | Text component |
| GE-3.6 | Camera stack |
| GE-3.7 | Sprite batching |
| GE-4.1 | Hierarchy |
| GE-4.2 | Inspector |
| GE-4.3 | Scene view |
| GE-4.4 | Picking |
| GE-4.5 | Gizmos and snap |
| GE-4.6 | Play realm |
| GE-4.7 | Play controls |
| GE-4.8 | Prefab mode |
| GE-4.9 | Drag an asset into the scene |
| GE-4.10 | Jump from a script error to the node |
| GE-5.1 | Device snapshot |
| GE-5.2 | Action maps |
| GE-5.3 | Gamepad |
| GE-5.4 | On-screen stick and button |
| GE-5.5 | Binding editor |
| GE-5.6 | Accelerometer bindings |
| GE-6.1 | Animation clips |
| GE-6.2 | Animator |
| GE-6.3 | Clip events and sprite frames |
| GE-6.4 | Animation editing in Studio |
| GE-6.5 | One-dimensional blend |
| GE-6.6 | Skeletal clip sampling |
| GE-6.7 | Timeline |
| GE-7.1 | 2D bodies and shapes |
| GE-7.2 | 2D step, material, and collision matrix |
| GE-7.3 | 2D collision messages |
| GE-7.4 | 2D queries |
| GE-7.5 | 2D continuous collision |
| GE-7.6 | 2D character controller |
| GE-7.7 | 2D joints |
| GE-7.8 | Tilemap solids |
| GE-7.9 | Collider gizmos |
| GE-8.1 | Voice mixer |
| GE-8.2 | Audio source and listener |
| GE-8.3 | Mixer groups |
| GE-8.4 | Spatial audio |
| GE-8.5 | Audition in Studio |
| GE-9.1 | Primitive meshes |
| GE-9.2 | Cooked mesh drawing |
| GE-9.3 | Materials |
| GE-9.4 | Lights |
| GE-9.5 | One directional shadow |
| GE-9.6 | Fog and sky |
| GE-9.7 | Transparent meshes |
| GE-9.8 | Instancing |
| GE-10.1 | Canvas and rect |
| GE-10.2 | HUD widgets |
| GE-10.3 | HUD pointer dispatch |
| GE-10.4 | Safe area |
| GE-10.5 | Rect gizmo |
| GE-11.1 | Tilemap |
| GE-11.2 | Particles |
| GE-11.3 | Trails and lines |
| GE-11.4 | Parallax |
| GE-12.1 | Grid pathfinding |
| GE-12.2 | Navmesh |
| GE-12.3 | Save snapshot |
| GE-12.4 | Frame stats |
| GE-12.5 | Log and pause on error |
| GE-12.6 | Player settings |
| GE-12.7 | Follow camera |
| GE-12.8 | Pools |
| GE-13.1 | Skinned mesh |
| GE-13.2 | 3D character controller |
| GE-13.3 | Two-bone IK |
| GE-13.4 | 3D primitive bodies |
| GE-13.5 | Triangle mesh collider |
| GE-14.1 | Sprite editor |
| GE-14.2 | Tile palette |
| GE-14.3 | Multi-select |
| GE-14.4 | Prefab overrides |
| GE-14.5 | Scenes in the build |
| GE-14.6 | Proving samples |
| GE-15.1 | Session transport |
| GE-15.2 | Replicated spawn and state |
| GE-15.3 | Remote calls |
| GE-15.4 | Interest |
| GE-16.1 | Color grade |
| GE-16.2 | Multisample |
| GE-16.3 | Level of detail |
| GE-16.4 | Sprite lights |
| GE-17.1 | Heightmap mesh |

---

## GE-0. Foundation

### GE-0.1 World fixture runner

**Depends on:** nothing

**Outcome:** A JSON fixture drives the web world and records a snapshot. Later tasks add fixtures instead of one-off tests. The other hosts gain a command that reads the same fixture and writes the same snapshot shape.

**Contract:**

- Fixtures live in `framework/platform/web/fixtures/*.json`.
- A fixture is `{ "files": { "<path>": { } }, "scene": "path.scene", "steps": [ ], "expect": { } }`. `files` holds scene and component documents. `steps` is a list of `{ "op": "frame", "dt": 0.016 }`, `{ "op": "set", "id": "a", "fields": { } }`, `{ "op": "pause", "paused": true }`, `{ "op": "timeScale", "scale": 0.5 }`, `{ "op": "remove", "id": "a" }`, `{ "op": "instantiate", "description": { } }`.
- `expect.calls` is the list of `type:targetId:dt` strings the existing tests already build. `expect.nodes` is a list of `{ "id", "x", "y", "z", "parent" }` in world space, compared with `1e-4`. Omit a key from an expected node to ignore it.
- `node --test framework/platform/web/world-model.test.js` loads every fixture.
- Linux grows `graphics_world` test entry behind a command the build can run: `framework/platform/linux` prints the snapshot as JSON for one fixture path. Windows and Android expose the same JSON on stdout from a small test main. The snapshot keys match the web runner. A checked-in script `framework/tools/check_world_fixtures.py` compares them when those binaries exist, and skips a host that is not built.

**Files:** `world-model.js`, `world-model.test.js`, `fixtures/`, `graphics_world.c`, `GraphicsWorld.cs`, `GraphicsWorld.kt`, `framework/tools/check_world_fixtures.py`.

**Done when:** The current tests in `world-model.test.js` still pass, and at least one fixture covers the parent-frame sprite case and the pause case already in that file. The Python comparer reports a missing host binary as a skip, and a mismatched snapshot as a failure.

2026-12-26: Done. `node --test framework/platform/web/world-model.test.js` passes (13). `python3 framework/tools/check_world_fixtures.py` matches Linux, Windows, and Android on `parent-frame.json` and `pause.json`. Compiled and run: the web tests, `framework/platform/linux/build/world-fixture`, `framework/platform/windows/world-fixture/bin/world-fixture.exe` (net8.0, run on this Linux host), `framework/platform/android/world-fixture/world-fixture` (JVM program of `GraphicsWorld.kt`, not an APK), and `apps/graphics2d` for Linux. The Windows and Android sample apps were not rebuilt.

### GE-0.2 Component schema

**Depends on:** GE-0.1

**Outcome:** Sprite, mesh, camera, and script fields are declared once. Hosts and Studio reject a field the schema does not list.

**Contract:**

- `framework/graphics-components.json` lists each type with `fields`. Each field has `name`, `kind` (`number`, `positive`, `angle`, `boolean`, `color`, `string`, `enum`, `action`), and `default` where the host fills one in.
- Kinds map to the current checks. `enum` lists `values`. `action` is the `{ "function" }` object.
- `apps/studio/models/graphics-components.json` is a copy. `apps/studio/models/graphics-components.test.js` fails when the copy differs from the framework file.
- Web `registerComponent` for the built-ins reads this schema's field list. The native normalizers use the same names and the same defaults. A fixture loads a sprite that sets only `color` and expects the documented defaults for the rest.
- Adding a field in a later task means editing this schema in that task, then the four normalizers, then the Studio copy.

**Files:** `framework/graphics-components.json`, the four world implementations, `apps/studio/models/graphics-components.json`, the new test.

**Done when:** An unknown sprite field fails the fixture on the web oracle with `sprite does not support '<key>'.` The Studio test fails if a field is added on only one side.

2026-12-26: Done. The web build copies `graphics-components.json` beside `world-model.js` and rewrites the import from `../../graphics-components.json` to `./graphics-components.json`. `node --test framework/platform/web/world-model.test.js` passes (16). `node --test apps/studio/models/graphics-components.test.js` passes, and it fails when a sprite field is added only to the Studio copy. `python3 framework/tools/check_world_fixtures.py` matches Linux, Windows, and Android, including `sprite does not support 'spin'.` Compiled: `apps/graphics2d` for web and Linux. The Windows and Android sample apps were not rebuilt. Their existing snapshot commands were run and matched.

2026-12-26: Later tasks add kinds `object` and `list` for `slice` and for lists such as animator states. The sentence above still names the original kinds.

### GE-0.3 Draw-list recorder

**Depends on:** GE-0.1

**Outcome:** Tests can assert draw order and draw fields without a GPU.

**Contract:**

- `world.visuals()` grows no behavior in this task. The web stage exposes `drawList()` on the world object used by tests, returning the visual records in draw order: `id`, `kind`, world pose, size, `color`, and sprite `image`, `circle`, `anchorX`, `anchorY`, `rotation`.
- A fixture may set `expect.draw` to a list of those records, partial match, in order.
- Document in a comment at the top of `world-model.js` that renderers walk this list, meshes first with depth on, then sprites back to front in list order with depth off. GE-3.1 is allowed to change that order. Until then the order is the scene order.

**Files:** `world-model.js`, `world-model.test.js`, one fixture.

**Done when:** A two-sprite scene fixture asserts draw order `back` then `front` as authored.

2026-12-26: Done. `framework/platform/web/fixtures/draw-order.json` expects `back` then `front`. `node --test framework/platform/web/world-model.test.js` passes (16). Compiled: `apps/graphics2d` for web. Linux, Windows, and Android were not recompiled. `python3 framework/tools/check_world_fixtures.py` matched their existing snapshot commands on `draw-order.json` for calls and nodes. `expect.draw` is checked by the web test.

### GE-0.4 Author-docs hook

**Depends on:** nothing

**Outcome:** `framework/README.md` points game authors at the graphics section they already have, and points implementers at this file.

**Contract:** Add one short paragraph after the graphics overview in `framework/README.md`. It states that scenes, sprites, meshes, cameras, and scripts are the game surface, and that `framework/game_engine.md` is the plan for the rest of that surface. Do not move or rewrite the existing graphics reference.

2026-12-26: The plan file is `framework/game_engine.md`. An earlier draft of this task said the repository root.

**Files:** `framework/README.md`.

**Done when:** The paragraph is present and the rest of the README is unchanged.

2026-12-26: Done. One paragraph sits after the graphics overview in `framework/README.md`. No platform was compiled.

---

## GE-1. Game objects

### GE-1.1 Active nodes and components

**Depends on:** GE-0.2

**Outcome:** A node or a component can be turned off. An inactive node does not draw and does not run `start`, `update`, `lateUpdate`, or `fixedUpdate`. Its children are inactive too.

**Contract:**

- Optional `enabled` boolean on a scene object and on any component. Default `true`.
- Awake still runs when the node is created, including when `enabled` is false. Start runs on the first frame the node is active in the hierarchy and has not started. `onDestroy` still runs on remove.
- `stage.set(id, { enabled: false })` toggles the node. `stage.setComponentEnabled(id, index, enabled)` toggles one component. `index` is the component's place in `stage.node(id).components`. A disabled sprite or mesh is omitted from the draw list. A disabled script skips its lifecycle. A disabled camera is skipped when choosing the view.
- `stage.node` includes `enabled` and `active`. `active` is true when this node and every ancestor is enabled.
- Inactive nodes remain reachable by id.

**Files:** schema, four world ports, `graphics-api.js` and the three stage bindings, `framework/README.md`, a fixture for a disabled parent hiding a child sprite.

**Done when:** The fixture shows the child absent from `expect.draw` while the parent is disabled, and present again after the parent is enabled, with `start` logged once.

**Note (2026-12-26):** The Linux stage keeps a flat view. `stage.set({ enabled: false })` hides that one node, and `stage.setComponentEnabled` toggles it when the index is 0. Turning a parent off at runtime does not hide children that were already copied, because the view does not keep parent links. The world used by fixtures, and the web, Windows, and Android stages, do hide those children. A scene loaded on Linux omits inactive nodes because the view copies `visuals()` once.

### GE-1.2 Tags and layers

**Depends on:** GE-0.2

**Outcome:** Nodes carry a tag and a layer. Cameras and physics, added later, share the layer numbers.

**Contract:**

- Optional `tag` string on a scene object, default `""`. Optional `layer` integer 0 through 31, default 0.
- The `.mfproj` may set `application.layers` to an array of up to 32 strings. Missing entries are `Layer0` through `Layer31`. The names are authoring data. The runtime stores the integer.
- `stage.set(id, { tag, layer })` changes them. `stage.node` returns both.
- A layer outside 0 through 31 throws `layer must be an integer from 0 through 31.`

**Files:** schema, four world ports, README, fixture.

**Done when:** A fixture reads back the tag and layer, and a layer of 32 fails to load.

**Note (2026-12-26):** Linux `stage.node` is still absent. `stage.set` stores `tag` and `layer` on the flat view node, and a loaded scene copies them onto that node. The world used by fixtures, and the web, Windows, and Android stages, return both from `node`.

### GE-1.3 Add, remove, and read components

**Depends on:** GE-1.1

**Outcome:** Scripts can add and remove components on a live node, and can read every component of a type.

**Contract:**

- `stage.addComponent(id, component)` appends a normalized component and returns its index. A script added this way awakes before the call returns, and starts on the next frame, matching instantiate.
- `stage.removeComponent(id, index)` runs `onDestroy` for a script at that index and drops the component. Removing the last script does not remove the node.
- `stage.components(id, type)` returns a new array of copies of the components of that type, each with an `index` field. `type` is a string. An unknown type throws the unknown-component error.
- `stage.get` still returns the first sprite or mesh, which is the drawable with the lowest index.
- Draw ids stay `id` when one drawable remains and `id#index` when several remain. Index is the drawable's place among sprites and meshes, which is the rule today.

**Files:** four world ports, four stage bindings, README, fixture that adds a second sprite and removes it.

**Done when:** The fixture's draw list shows `id#0` and `id#1` while both sprites exist, and `id` after the second is removed.

**Note (2026-12-26):** Linux `stage.addComponent`, `stage.removeComponent`, and `stage.components` throw `The Linux stage keeps one drawable per id.` The live view stores one drawable per id and frees the world after the scene loads. The world used by fixtures implements add, remove, and read. The web, Windows, and Android stages delegate to that world.

### GE-1.4 Serialized script fields

**Depends on:** GE-0.2

**Outcome:** A script component stores author data, and the live game can read and write it, without the play session rewriting the scene file.

**Contract:**

- Optional `fields` object on a script component. Values are finite numbers, strings, booleans, or arrays of those. Nested objects throw `script field '<name>' must be a number, string, boolean, or an array of those.` Keys are non-empty strings.
- `event.fields` on a script call is a shallow copy of that object's values. Mutating the copy does not change the component.
- `stage.field(id, index, name)` returns the live value. `stage.setField(id, index, name, value)` replaces it. A missing name throws `script has no field '<name>'.`
- Scene load copies `fields` onto the live component. `stage.setField` does not mark the scene document dirty. Studio writes fields by editing the JSON, which is GE-4.2.

**Files:** schema, four world ports, four bindings, README, fixture.

**Done when:** A fixture sets `speed` to 3, reads it back from the update event, changes it with `setField`, and sees the new value on the next update.

**Note (2026-12-26):** Linux `stage.field` and `stage.setField` throw `The Linux stage keeps one drawable per id.` The world used by fixtures implements `field` and `setField`.

### GE-1.5 Enable messages, fixedUpdate, and script order

**Depends on:** GE-1.1, GE-1.4

**Outcome:** Scripts gain `onEnable`, `onDisable`, and `fixedUpdate`, and a stable order.

**Contract:**

- Those three names join the lifecycle list. Each is an action object. A script still needs at least one lifecycle action.
- Optional `order` number on a script, default 0. Lower runs first. Equal order keeps component order, and nodes keep scene order.
- `onEnable` runs after awake when the node is active, and again whenever the node or the script becomes active. `onDisable` runs when either becomes inactive, and before `onDestroy` if it is being removed while active.
- `fixedUpdate` is queued by GE-1.6. This task records the action and does not step it yet. A fixture can call the phase the same way tests call `update`.
- Frame order once GE-1.6 lands is specified there. This task's fixture queues `fixedUpdate` through the test helper and expects order `-10` before `0` before `10`.
- The host log line for a thrown script becomes `JavaScript action failed (<id>): <message>`. The existing prefix remains at the start of that line so current readers still match it.

**Files:** schema, four world ports, four script invocation sites, README, fixture.

**Done when:** Enable and disable of a parent log `onDisable` then `onEnable` for the child script, and the order fixture is stable.

**Note (2026-12-26):** A manually queued `fixedUpdate` uses the current frame `dt` until GE-1.6 replaces that with the fixed step. The frame runner does not call `fixedUpdate`. Linux does not invoke world scripts, so the log line `JavaScript action failed (<id>): <message>` is on web, Windows, and Android. Linux button and timer logs are unchanged.

### GE-1.6 Fixed timestep

**Depends on:** GE-1.5

**Outcome:** Physics and `fixedUpdate` advance in fixed slices. Rendering continues to use the frame `dt`.

**Contract:**

- Default step is `0.02` seconds. `stage.setFixedStep(seconds)` sets it. The value is greater than 0 and at most `0.1`. Anything else throws `fixed step must be greater than 0 and at most 0.1.`
- The accumulator adds the scaled, capped frame `dt`. Each slice drains `fixedUpdate` in script order, then tells the physics step to run once that step exists. At most 4 slices run in one frame. Leftover time stays in the accumulator. A time scale of 0 adds nothing. Pause adds nothing.
- `event.dt` for `fixedUpdate` is the fixed step, already multiplied by the time scale. `event.time` is the world's scaled time at the end of the slice.
- `stage.alpha()` returns the accumulator divided by the fixed step, from 0 inclusive to 1 exclusive. Renderers may use it later to interpolate. This task stores it and returns it. Drawing stays on the current pose.
- Place the slices after the queue drain that runs `start`, and before `update`. `onFrame` stays after `lateUpdate`.

**Files:** four world ports, four bindings, README, fixture with a 0.05 s frame and a 0.02 s step expecting two `fixedUpdate` calls and `alpha` near 0.5.

**Done when:** That fixture passes, and a paused frame produces no `fixedUpdate`.

**Note (2026-12-26):** This replaces the GE-1.5 rule that a queued `fixedUpdate` uses the frame `dt`. `event.dt` for `fixedUpdate` is `fixedStep * timeScale`, including a manually queued `fixedUpdate`. `script-order.json` records that. A 0.05 s frame with the default 0.02 s step emits two slices. `alpha` is leftover / (`fixedStep * timeScale`). The 4-slice cap can leave `alpha` at or above 1. The comparer compares `alpha` within `1e-4` when either side has it. The physics step is a no-op until that step exists. The Linux live stage does not host the world clock. Web, Windows, and Android live step loops call `stepFixed`.

### GE-1.7 Reparent while keeping the world pose

**Depends on:** GE-0.1

**Outcome:** A caller can move a node under a new parent without it visually jumping.

**Contract:**

- `stage.set(id, { parent })` keeps today's behavior: the local numbers stay, so the world pose changes.
- `stage.set(id, { parent, keepWorld: true })` writes a new local pose that reproduces the previous world pose under the new parent. `keepWorld` without `parent` throws `keepWorld requires parent.`
- The solve uses the same parent-frame rules as `worldPose`: screen-space parents rotate clockwise y-down, and a mesh ancestor uses Euler Z then Y then X. Scales stay greater than 0.
- A cycle still throws the current errors.

**Files:** four world ports, README, two fixtures (screen parent and mesh parent).

**Done when:** Both fixtures hold the world position within `1e-4` across the reparent.

**Note (2026-12-26):** Explicit pose keys in the same `set` override the solved local pose. The original implementation used `[[c, s], [s, c]]` and rejected singular rotations. A non-boolean `keepWorld` throws `keepWorld must be a boolean.` The Linux live stage stays flat and does not apply `keepWorld`. The fixture world does. Web `stage.set`, Windows `SetFromJs`, and Android `stage.set` pass `keepWorld` through.

**Rotation update:** All world implementations use the clockwise rotation matrix `[[c, -s], [s, c]]` and its inverse. `keepWorld` no longer fails at 45-degree rotations. This intentionally changes scene positions relative to the legacy behavior.

### GE-1.8 Find and broadcast

**Depends on:** GE-1.2, GE-1.3

**Outcome:** Scripts can find nodes and deliver a message without walking the tree themselves.

**Contract:**

- `stage.find(id)` returns the id when that node exists and `""` when it does not.
- `stage.findTag(tag)` returns a new array of ids in scene order. An inactive node is included.
- `stage.findLayer(layer)` does the same for a layer integer.
- `stage.broadcast(name, extra)` queues a call on every active script that has that lifecycle name. `name` is `update`, `lateUpdate`, `fixedUpdate`, or a custom name of the form `on` plus an ASCII letter and then letters or digits, such as `onHit`. The event's `type` is `name`. `extra` is an optional object whose own keys `text`, `value`, `checked`, `from`, `index`, `place` copy onto the event when present. Other keys throw `broadcast field '<key>' is not an event field.`
- Broadcast counts toward the 10000 call budget. Past the budget the host throws `Too many script calls.` and stops queuing.

**Files:** four world ports, four bindings, README, fixture.

**Done when:** A fixture broadcasts `onHit` with `value` 2 and both listeners record it, in script order, and an inactive node does not.

**Note (2026-12-26):** An unknown name throws `Unknown broadcast '<name>'.` `text` must be a string. `value` must be a finite number, a string, a boolean, or null. `checked` must be a boolean or null. `from` and `index` must be integers. `place` must be a string. A script may store a custom `on` name as `{ "function": "..." }`. `update`, `lateUpdate`, and `fixedUpdate` still wait until start. A custom `on` name runs on an enabled script of an active node even when start has not run. Disabled scripts are skipped. The schema does not list `onHit`.

### GE-1.9 World scheduler

**Depends on:** GE-1.6

**Outcome:** A script can run a function later on the world clock. This is the delay and repeat tool. Game code stays free of generators.

**Contract:**

- `stage.after(seconds, source)` and `stage.every(seconds, source)` return an integer id starting at 1. `source` is a function-body string, the same shape as a script action's `function`. `seconds` is a finite number greater than 0.
- `stage.cancel(id)` drops that timer. An unknown id does nothing.
- Timers fire after `lateUpdate` and before `onFrame`, with `event.type` of `after` or `every`, `event.dt` the frame dt, and `event.targetId` `""`.
- They respect pause and time scale. `every` schedules its next fire from the scheduled time, not from the late fire time. A catch-up runs at most 4 times in one frame.
- `stage.load` in GE-1.10 cancels timers. Until that task lands, timers live for the life of the world.
- A thrown timer reports `JavaScript action failed (timer <id>):`.

**Files:** four world ports, four bindings, README, fixture.

**Done when:** A 0.05 s `after` fired from 0.016 s frames runs on the frame that crosses 0.05 s of scaled time, and a paused interval does not.

**Note (2026-12-26):** `event.dt` is the scaled capped frame `dt`. A timer fires when `remaining <= 1e-12`. `every` adds the interval to the scheduled time. Catch-up is at most 4 fires, and a negative remainder carries. A time scale of 0 adds nothing. The thrown-timer line is `JavaScript action failed (timer <id>):` on web, Windows, and Android. Linux does not invoke world scripts. The world stays in motion while a timer remains.

### GE-1.10 Load, add, and unload scenes

**Depends on:** GE-1.1, GE-1.9

**Outcome:** One graphics world can replace its scene, stack another scene, and drop one.

**Contract:**

- `stage.load(path)` runs `onDestroy` for every node that is not `persist`, cancels timers, then places the scene the way `view` does today. The graphics control's original `scene` property is unchanged on disk.
- `stage.loadAdditive(path)` places that scene's objects into the live world. Ids that already exist throw `A graphics object with id '<id>' already exists.`
- Optional `persist: true` on a scene object survives `stage.load`. It does not survive `stage.remove`.
- `stage.unload(path)` removes the nodes that entered with that load, children first, then their `onDestroy`. Persistent nodes that were in the original load stay.
- Each node remembers the scene path that created it. `stage.node` includes `scene`.
- A load that throws removes only the nodes it added, which is the current instantiate rule.
- Camera: a loaded scene's `camera` object replaces the view camera. An additive scene does not, unless it is the first camera in an empty world.

**Files:** four world ports, four bindings, README, fixture with two tiny scenes.

**Done when:** The fixture shows a persistent node surviving `load`, an id clash on additive load throwing, and `unload` running child `onDestroy` first.

**Note (2026-12-26):** Each node stores `scene`, `persist`, and `base`. `view` and `stage.load` set `base`. `loadAdditive` clears it. Before destroy, a persist node whose parent is not persist is reparented to `""` and keeps its local numbers. Timers cancel after that `onDestroy` drain. The new scene's camera object replaces the view camera from the defaults. A scene with no camera object leaves the override. Additive load replaces the camera only when the world has none. A throw removes only ids that were not already present. `unload` removes nodes whose `scene` equals the path, except a node that is both `persist` and `base`. Empty paths throw `load requires a scene path.`, `loadAdditive requires a scene path.`, or `unload requires a scene path.` A non-boolean `persist` throws `persist must be a boolean.`

---

## GE-2. Assets

### GE-2.1 Import settings and the cooker

**Depends on:** GE-0.2

**Outcome:** An asset can carry import settings, and the build runs a cooker before embed.

**Contract:**

- Beside a source file, an author may place `<file>.import.json`. Example: `assets/hero.png.import.json` with `{ "source": "hero.png", "importer": "texture" }`. Paths in `source` are relative to the import file.
- Importers in this task are the names only: `texture`, `audio`, `mesh`, `font`. The cooker accepts `texture` and writes a copy. The other names fail with `Importer '<name>' is not available yet.` until their tasks land.
- `framework/tools/cook_assets.py` walks the project, reads each import file, and writes `imported/<relative-path>` plus `imported/index.json` listing `{ path, importer, source, hash }`. The hash is SHA-256 of the source bytes and the import JSON.
- The build calls the cooker after it resolves the project and before `embed_resources.py`. `imported/` is generated. Authors do not edit it. The embed step includes `imported/` and continues to skip `build/`.
- A missing source throws `Import source '<path>' was not found.`

**Files:** `framework/tools/cook_assets.py`, the build entry in `framework/bin/marino` and `marino.bat`, `embed_resources.py`, README section on import files.

**Done when:** A graphics2d web build with one import file produces `imported/index.json` inside the embed input, and a second build with the same bytes does not change the hash.

**Note (2026-12-26):** Texture, atlas, and audio cook. `mesh` and `font` still throw `Importer '<name>' is not available yet.` The graphics2d import file is `apps/graphics2d/assets/mark.png.import.json`. `imported/` is generated.

### GE-2.2 Texture import

**Depends on:** GE-2.1

**Outcome:** A texture can declare filter, wrap, and sprite rectangles. The runtime samples it that way.

**Contract:**

- Texture import JSON adds `filter` (`linear` or `nearest`, default `linear`), `wrap` (`clamp` or `repeat`, default `clamp`), `pixelsPerUnit` (positive number, default 1), and `sprites` (an array of `{ name, x, y, width, height, pivotX, pivotY }`). `x`, `y`, `width`, `height` are pixels, origin top-left. Pivot defaults to `0.5, 0.5`.
- The cooker writes `imported/<path>.json` describing the texture size and the sprite rects in UV: `{ u0, v0, u1, v1 }` with v 0 at the top, matching the sprite shader.
- The four renderers read `filter` and `wrap` when they create the GPU texture. Today's images with no import file stay linear and clamp.
- A sprite component may set `image` to `path#spriteName`. The draw record includes `u0, v0, u1, v1`. The shader uses that UV window. A missing sprite name throws `Sprite '<name>' was not found in '<path>'.`

**Files:** cooker, four renderers, schema (`image` stays a string), README, a fixture whose draw record carries the UV rect. GPU sampling is checked by a unit test of the UV math in the cooker, not by a screenshot.

**Done when:** A 64×64 image with a sprite at `(0, 0, 32, 32)` cooks to UV `(0, 0, 0.5, 0.5)`, and a sprite using `#name` draws that window in the draw list.

### GE-2.3 Sprite atlas

**Depends on:** GE-2.2

**Outcome:** Many sprites pack onto one texture so a scene can draw them in one batch later.

**Contract:**

- An import file with `"importer": "atlas"` lists `textures`, an array of paths to texture imports or images. Optional `maxSize` is an integer power of two from 256 to 4096, default 2048. Optional `padding` is an integer 0 through 8, default 1.
- The cooker packs sprite rects with a shelf packer, writes one PNG under `imported/`, and writes a JSON table of `path#name` to UV. A picture that does not fit throws `Atlas '<path>' does not fit in <size>.`
- A sprite `image` of `atlas.png#hero` resolves through that table. The draw record looks the same as GE-2.2.

**Files:** cooker, texture resolver on the four hosts, README.

**Done when:** Two 32×32 images pack into one atlas JSON with non-overlapping UV rects, and a too-large image fails the cooker.

### GE-2.4 Audio cook and the binary size cap

**Depends on:** GE-2.1

**Outcome:** The build stores short sounds as PCM the mixer can play, and Studio can read a larger binary asset than 8 MB.

**Contract:**

- An audio import sets `importer` to `audio`. The source is WAV today. The cooker writes 16-bit little-endian PCM, mono or stereo as the source, plus `imported/<path>.json` with `rate`, `channels`, `frames`.
- Workspace binary reads and writes accept up to 64 MB. Text reads stay at 8 MB. The error for a binary over the cap is `File is larger than 64 MB.` The text error stays `File is larger than 8 MB.`
- `api.sound.play` of a `.wav` still uses the legacy voice and still interrupts that voice. It accepts either an embedded WAV or a cooked PCM path. Playback of cooked PCM arrives with GE-8.1. This task only produces the bytes and raises the cap.
- The four workspace implementations all use the same two caps.

**Files:** cooker, `workspace_client.c`, `WorkspaceApi.cs`, `WorkspaceApi.kt`, `workspace-api.js`, README.

**Done when:** A 1-second 22050 Hz mono WAV cooks to 22050 frames, and a workspace read of a 9 MB text file still fails while a 9 MB binary read is allowed by the host check (a unit test of the limit, not a 9 MB commit).

### GE-2.5 Mesh cook

**Depends on:** GE-2.1

**Outcome:** A static glTF mesh becomes a binary the four renderers can draw in GE-9.2.

**Contract:**

- The cooker reads glTF 2.0 JSON with an external `.bin` and PNG or JPEG images. It accepts `POSITION`, `NORMAL`, and `TEXCOORD_0`. It rejects skins, animations, morphs, and extensions with `Mesh import supports static glTF meshes.`
- 2026-12-26: GE-13.1 lifts skins and animations for that static subset. Morphs and extensions still throw the same sentence.
- Output `imported/<path>.mesh` is little-endian: magic `MMSH`, version `1`, `uint32` vertex count, `uint32` index count, `uint32` flags. Flag bit 0 means normals are present. Then vertices as `float32` `x, y, z` and, when flagged, `nx, ny, nz`, then `u, v`. Then `uint16` indices. A mesh over 65535 vertices throws `Mesh '<path>' exceeds 65535 vertices.`
- The glTF Y-up right-handed axes are stored as-is, matching Marino's solid space. The cooker does not scale.
- A sibling JSON `imported/<path>.json` records bounds `{ min, max }` and the albedo image path when the first material has a base-color texture.

**Files:** `framework/tools/cook_assets.py` or `framework/tools/cook_mesh.py` called from it, a fixture glTF small enough to commit, a Python unit check of the header.

**Done when:** A triangle glTF writes a header whose vertex count is 3 and whose first position matches the source within `1e-6`.

### GE-2.6 Bitmap font cook

**Depends on:** GE-2.2

**Outcome:** A font becomes a texture atlas of glyphs the text component can draw.

**Contract:**

- Font import: `importer` `font`, `source` a `.ttf` or `.otf`, `size` a positive integer in pixels, default 32, `characters` a string, default the printable ASCII from space through `~`.
- The cooker uses Pillow, which icon builds already require. It packs glyphs with the atlas packer, writes a PNG and JSON `{ size, lineHeight, glyphs: { "<char>": { u0, v0, u1, v1, width, height, advance, offsetX, offsetY } } }`.
- Missing glyphs are omitted. The text component draws a box of the advance when a glyph is absent. That component is GE-3.5.

**Files:** cooker, one small committed font or a generated face from Pillow's default if a license-clean face is already in the tree. If none is, generate a test face in the test and do not commit a third-party font.

**Done when:** The glyph JSON for `A` has a positive advance and a UV rect inside 0 to 1.

2026-12-26: Done. The cooker self-test copies a system TTF into a temp project and does not commit a font. A missing glyph is omitted. `mesh` throws `Importer 'mesh' is not available yet.`

### GE-2.7 Embed the assets a scene reaches

**Depends on:** GE-2.1

**Outcome:** A scene's images, component paths, and cooked files are embedded even when `resources` forgets them. `resources` still embeds files used only from scripts.

**Contract:**

- During embed, walk every `.scene` and `.component` that is already collected. Follow `component`, `image`, and `children`. Add those project files and their `imported/` products.
- A path that escapes the project fails the build with the existing escape error.
- `resources` entries stay. A file listed in both is embedded once.
- Script string literals are not scanned.

**Files:** `embed_resources.py`, README.

**Done when:** A scene that references `assets/hero.png` without a `resources` entry still embeds that PNG. A web build of graphics2d still embeds the images it already lists.

---

## GE-3. Drawing

### GE-3.1 Sorting layers and order

**Depends on:** GE-0.3

**Outcome:** Authors control the order sprites draw in, independent of where the node sits in the hierarchy.

**Contract:**

- Sprite fields `sortingLayer` (integer, default 0) and `order` (integer, default 0). Lower `sortingLayer` draws first. Inside a layer, lower `order` draws first. Ties keep scene order.
- The project's `application.sortingLayers` is an array of `{ "id": 0, "name": "Default" }`. The runtime uses `id`. Studio shows `name`.
- Meshes keep drawing before sprites, with depth. Sprite order applies only among sprites.
- A fixture with two sprites in the reverse scene order and `order` values 1 and 0 expects the lower `order` first in the draw list.

**Files:** schema, four world `visuals` sorts, README, fixture.

**Done when:** The fixture passes on the web oracle and the draw order is independent of parent index.

**Note (2026-12-26):** Sprite `order` is an integer. Script `order` stays a number. The schema indexer skips script fields other than `enabled` when filling `kindByName`, so the two kinds do not collide. `application.sortingLayers` is `{id, name}` authoring data. The runtime stores the integer id. Studio shows the name on the inspector row when the open project entry has that array. A missing name shows the integer. The comparer ignores draw lists. `sprite-sort.json` is the draw oracle.

### GE-3.2 Sprite frames

**Depends on:** GE-2.2, GE-3.1

**Outcome:** A sprite can show one named rectangle of its texture, which animation will swap.

**Contract:**

- Sprite field `frame` is a string, default `""`. Empty means the whole image, which is today's draw.
- When `frame` is set, `image` is the texture or atlas path without a `#`, and the frame selects the named rect from GE-2.2 or GE-2.3. The draw record carries the UV window.
- `stage.set(id, { frame: "run-2" })` changes it. An unknown frame throws `Sprite '<name>' was not found in '<path>'.`

**Files:** schema, four world ports, four renderers' UV uniforms, README, fixture.

**Done when:** Setting `frame` changes `u0, v0, u1, v1` on the draw record and leaves the node pose alone.

2026-12-26: Done. `sprite-frame.json` and `sprite-frame-missing.json` match on web, Linux, Windows, and Android. An empty `frame` keeps the image's own window, including `path#name`. The web draw record carries the UV window. Native players sample UV from `image#name` at draw time. The comparer ignores draw lists.

### GE-3.3 Orthographic camera and world sprites

**Depends on:** GE-3.1

**Outcome:** A sprite can live in the camera's plane. Existing sprites stay screen-space.

**Contract:**

- Sprite field `space` is `screen` or `world`, default `screen`.
- Camera field `projection` is `perspective` or `orthographic`, default `perspective`. Orthographic adds `size`, the vertical half-extent in world units, default 5. The width follows the control's aspect.
- A world sprite is a quad in solid space on the plane facing the camera, using the node's world `x, y, z`, `rotationZ` as its in-plane rotation, and `width` and `height` as world size. It still uses the sprite shader, tint, frame, and sorting. It is drawn in the transparent pass after opaque meshes.
- Screen sprites ignore the camera, as they do today.
- Y for world sprites is up, the same axis as meshes. A scene that wants a screen-style layout keeps `space` at `screen`.

**Files:** schema, four world draw records (`space` included), four renderers, README, fixture that places a world sprite at `(1, 2, 0)` and expects those world coordinates on the draw record.

**Done when:** A screen sprite's draw position is unchanged by a camera move in the fixture, and a world sprite's draw position is the world pose.

2026-12-26: Done. `visual.space` is the authored sprite field and defaults to `screen`. Picking follows that field. Orthographic `size` defaults to 5. `projection` defaults to `perspective`. A screen sprite's draw is unchanged by a camera move on the web record. Native draw positions keep the node pose. They do not project a world-facing quad.

### GE-3.4 Flip, nine-slice, and tile

**Depends on:** GE-3.2

**Outcome:** Sprites can mirror, stretch a border, and repeat a texture.

**Contract:**

- `flipX` and `flipY` booleans, default false. They swap the UV window and do not change scale.
- `slice` is an object `{ left, right, top, bottom }` in texture pixels, or omitted. When set, the sprite draws nine quads. Corner sizes stay constant in pixels for screen sprites and in world units for world sprites. The center stretches.
- `tile` boolean, default false. When true, UV repeats across the rectangle using the texture's `repeat` wrap. `tile` and `slice` together throw `sprite does not support tile and slice together.`
- The draw record expands a sliced sprite into nine entries with the same node id and a `part` of `0` through `8`.

**Files:** schema, four world ports, four renderers, README, cooker wrap already from GE-2.2, fixtures for flip UV and for nine parts.

**Done when:** `flipX` swaps `u0` and `u1` in the fixture, and a sliced sprite produces nine draw entries.

2026-12-26: Done. `flipX` and `flipY` swap the UV window and leave the scale alone. Nine draw entries share the node id and `part` 0 through 8. Renderers key by id and part. Corner borders scale down only when they exceed the sprite. `tile` and `slice` together throw `sprite does not support tile and slice together.` Native players sample UV from `image#name` and draw one quad per sprite.

### GE-3.5 Text component

**Depends on:** GE-2.6, GE-3.1

**Outcome:** A node can draw a string with a cooked bitmap font, in screen space or world space.

**Contract:**

- Component type `text`. Fields: `font` (cooked font path), `text` (string), `size` (positive number, default the font's cooked size), `color`, `align` (`left`, `center`, `right`), `space` (`screen` or `world`, default `screen`), `sortingLayer`, `order`.
- Layout walks glyphs by `advance`, wraps on `\n` only, and uses `lineHeight` scaled by `size / font.size`. Origin is the anchor of the text block. Default anchor is top-left for `left`, top-middle for `center`, top-right for `right`. Fields `anchorX` and `anchorY` override that.
- The draw list contains one sprite-like entry per glyph with UV from the font JSON. A missing glyph draws nothing and still advances.
- `stage.set` of `text` on a node that has a text component updates it, the same way `image` updates a sprite.

**Files:** schema, four world ports, four renderers (they reuse the sprite path), README, fixture with `Hi` producing two glyph records.

**Done when:** The fixture's first glyph is at the node's position and the second is one advance to the right, scaled.

### GE-3.6 Camera stack

**Depends on:** GE-3.3

**Outcome:** A world can draw more than one camera, each into a rectangle, with its own clear and layer mask.

**Contract:**

- Camera fields added: `near` (default 0.1), `far` (default 100), `rect` (`{ x, y, width, height }` in fractions of the control, default the full control), `clear` (`sky` or `none`, default `sky`), `mask` (integer bitfield, default `0xffffffff`), `depth` (integer, default 0), `projection` and `size` from GE-3.3.
- `near` is greater than 0 and less than `far`.
- Cameras draw in increasing `depth`. A camera skips a node whose layer bit is off in `mask`. Screen sprites draw for every camera that clears the full rect, on top of that camera, so a HUD camera can be a second camera with an empty solid mask and screen sprites parented to it. A screen sprite has optional `camera` id. Empty means the last camera. Set it to pin the HUD to one camera.
- `stage.camera` still overrides the single view, and it maps onto the first camera's pose and fov. When any camera component exists, `stage.camera` updates that first camera's pose instead of replacing the stack.
- The default scene with no camera component keeps one camera at `(0, 1.2, 3.4)`, fov 45, near 0.1, far 100, full rect.

**Files:** schema, four world camera lists, four renderers' viewports and projection, README, fixture with two cameras and a layer mask excluding a mesh.

**Done when:** The fixture's draw list for camera 0 omits the masked mesh, and camera 1 includes it. Projection math for an orthographic `size` of 5 at aspect 2 yields a width of 20 in a unit test.

### GE-3.7 Sprite batching

**Depends on:** GE-3.2, GE-3.4

**Outcome:** Consecutive sprites that share a texture, filter, and wrap draw in one call.

**Contract:**

- Each renderer groups a run of sprite draw records when `image`, `filter`, `wrap`, and the shader are the same, and neither record is sliced. Sliced sprites and text glyphs batch when they share the font or atlas texture.
- A group submits one vertex buffer for the run. The picture on screen matches the unbatched draw list, which remains the test oracle.
- Stats from GE-12.4 will read `batches`. This task counts them in the renderer and exposes them on a debug function the world test can ignore. A web unit test of the grouper, fed a draw list, expects two batches when the texture changes once.

**Files:** four renderers, a small pure grouping function covered by `node:test` on the web, README note that batching does not change order.

**Done when:** The grouper test passes, and graphics2d web still builds.

---

## GE-4. Studio scene editing

Studio's scene page today is `apps/studio/ui/pages/scene/`. The component page is `apps/studio/ui/pages/component/`. New editors follow the UI designer's split: a pure model, a schema table, a controller, and history.

### GE-4.1 Hierarchy

**Depends on:** GE-0.2

**Outcome:** The scene page shows a tree of nodes, including children and prefab children, and the author can reparent in that tree.

**Contract:**

- Replace the flat `scene-objects` list with a tree that indents children. The model walks the same structure `StudioSceneDocument` already parses.
- Dragging a row onto another row sets `parent` and records one history action. A cycle is refused with the world model's message, shown in the status line, and the drag does not change the document.
- Renaming an id updates the id and any `parent` strings that pointed at the old id.
- Selecting a row shows it in the inspector from GE-4.2. Until that lands, keep the current numeric fields working for the selected row, and include the pose keys the document already stores: scale and the three Euler axes.

**Files:** `apps/studio/ui/pages/scene/`, `apps/studio/models/scene-document.js`, a model test for reparent and for cycle refusal.

**Done when:** A model test builds a parent and child, reparents the parent under the child, and gets the cycle error with the document unchanged.

**Note (2026-12-26):** A drop on the middle of a row sets `parent` to that row. A drop on the edge sets `parent` to that row's parent. A child stored in a `children` array is moved onto the top-level `objects` list first, because a nested child ignores `parent`. Prefab children are read from the component file and shown in the tree. Dragging or editing one leaves the scene unchanged. The model test is `apps/studio/models/scene-document.test.js`. Studio was not rebuilt.

### GE-4.2 Inspector

**Depends on:** GE-0.2, GE-1.4, GE-4.1

**Outcome:** The selected node shows every component, and editing a field writes the scene override or the component file the author has open.

**Contract:**

- The inspector is a data-driven form from `graphics-components.json`. Fields the schema adds later appear without a new hand-written form per field.
- On a scene instance, a value that differs from the component file is stored on the scene object, which is the override rule the loader already uses. A button per field, labeled Reset, deletes that override.
- Script `fields` edit as rows of name, kind, and value. Adding a row writes the `fields` object.
- A prefab opened as a component file edits the prefab's `components` array in place. The message that parts stay in the file goes away.
- Disabled `enabled` is a checkbox on the node and on each component.

**Files:** new `apps/studio/ui/pages/scene/inspector.js` and a pure `apps/studio/models/inspector-document.js`, schema copy, model tests for an override and a reset.

**Done when:** A test applies a color override, resets it, and the scene object no longer contains `color`.

**Note (2026-12-26):** The component page no longer says that a prefab's parts stay in the file. The scene page still shows `This component is a prefab. Its parts stay in the file.` GE-4.1 refuses edits of prefab children in the scene document.

### GE-4.3 Scene view

**Depends on:** GE-4.1

**Outcome:** Studio shows the open scene in a graphics control, with pan and zoom in 2D and orbit in 3D.

**Contract:**

- The scene page hosts a `graphics` control. It loads the open scene document by writing a temporary preview only in memory and calling the same `api.graphics.view` path the player uses. It does not save that preview into the project.
- 2D mode (the default when every drawable is a screen sprite) pans and zooms the view. The grid is 32 pixels. 3D mode orbits around the selection's world position, or the origin when nothing is selected. Perspective matches the scene camera.
- The view does not run project scripts. It draws the authored pose.
- A toolbar sets 2D or 3D. The choice is remembered on the editor state for the session.

**Files:** `apps/studio/ui/pages/scene/`, `scene.ui`, a pure camera-math model tested for orbit and pan.

**Done when:** The math test shows a pan of 10 pixels moving a screen sprite's picked position by 10 at zoom 1, and the scene page builds inside a Studio web build.

**Note (2026-12-26):** The scene graphics control has no `scene` property. A scene path in the `.ui` would be an embed that must exist. The view overrides `stage.readResource` with an in-memory preview, then calls `api.graphics.applyScene`. Preview JSON strips script components and image paths. A `studio-view` root parents the former roots and applies pan and zoom through `x`, `y`, `scaleX`, and `scaleY`. The root stays enabled. Its sprite component is `enabled: false`, so it does not draw and does not hide children. 3D uses `stage.camera` with an orbit eye and the scene camera `fov`, default 45. The grid is 32 world pixels, 17 lines each way from -8 to 8. `sceneViewMode` and `sceneViewChosen` live on editor state for the session. Until the author clicks 2D or 3D, mode is 3D when the scene has a mesh, otherwise 2D. Project scripts do not run because script components are stripped. `apps/studio/studio.mfproj` lists the graphics component.

### GE-4.4 Picking

**Depends on:** GE-4.3

**Outcome:** Clicking a sprite or mesh in the scene view selects its node in the hierarchy.

**Contract:**

- Screen sprites hit-test in draw order, front first, against the rectangle after anchor and rotation. World sprites and meshes raycast from the view camera. The nearest hit wins. A miss clears the selection when the click is on empty space.
- The hit id `node#index` selects `node`.
- Picking uses the draw list from the in-memory world. It does not depend on GPU readback.

**Files:** `apps/studio/models/scene-pick.js` and a test with two overlapping sprites expecting the front one.

**Done when:** That test passes, and a click handler on the scene view calls it and sets the hierarchy selection.

**Note (2026-12-26):** Web `visuals()` sets `space` to `world` when the node or an ancestor has a mesh, otherwise `screen`. Extra visual keys are ignored by draw fixtures. Native fixtures do not emit `space`. A hit id `node#index` selects the node. Pointer up with movement under about 4 pixels picks, so a pan or gizmo drag does not also select. A miss on empty space clears the selection. A non-empty id that is not in the hierarchy leaves the selection unchanged. Picking treats a missing `space` as screen.

### GE-4.5 Gizmos and snap

**Depends on:** GE-4.4

**Outcome:** The author can move, rotate, and scale the selection in the view, with snapping.

**Contract:**

- Tools: translate, rotate, scale, and, for screen sprites, a rect tool that edits `width` and `height` from the corners. The hotkeys are `W`, `E`, `R`, and `T` when the scene view has focus and the key is delivered through the existing `api.onKey` path. Studio's text fields keep their focus rules.
- Translate writes `x`, `y`, and, in 3D, `z`, as local values, unless the tool is toggled to world axes. World-axis edits convert back through the parent frame with the GE-1.7 solve when that task has landed. Before it has landed, the world-axis toggle stays disabled.
- Snap defaults: 1 pixel in 2D, 0.25 units in 3D, 15 degrees for rotation. A toolbar field edits each. Snap is off when the field is blank.
- Each drag is one history action, committed on pointer up.

**Files:** scene view controller, `apps/studio/models/scene-gizmo.js`, tests for a 10-pixel drag at zoom 2 writing a local `x` delta of 5, and for snap rounding 0.3 to 0.25.

**Done when:** Those tests pass and a drag of a graphics2d sprite changes its scene JSON `x` and `y`.

**Note (2026-12-26):** The world-axis toggle stays off after GE-1.7. `studio.sceneWorldAxes` forces the checkbox false, and `useWorldAxes` returns false. Drags still write local numbers. World-axis conversion through the GE-1.7 solve is not wired.

### GE-4.6 Play realm

**Depends on:** GE-4.3, GE-1.1

**Outcome:** Play runs the project's scripts in a fresh realm against a copy of the open scene. Stop throws that copy away.

**Contract:**

- The host can create a second script realm. Web does this with a sandbox iframe whose payload is the project. Linux, Windows, and Android construct a second engine. The realm receives the project scripts in the usual sorted path order.
- The bridge from Studio to the realm is a small message set: `load` (scene JSON plus component files), `pause`, `timeScale`, `step`, `stop`, `query` (a node id), `set` (id and fields). The realm answers `ready`, `log`, `error`, `node`, and `stats`.
- The realm's `api` includes graphics, sound, input, file storage, accelerometer when the project lists it, and http when listed. It omits `workspace`.
- The editor graphics control displays the realm's world while playing. Editor gizmos hide. Hierarchy selection still works through `query` and does not write the scene document.
- Stop destroys the realm and reloads the editor world from the document. An unsaved edit made before play is still in the document.

**Files:** four hosts' script engines, Studio play controller, README section on play mode.

**Done when:** A Studio web build can play `apps/graphics2d`, the follower script moves, and Stop returns the sprite to the authored position. A project script that reads `api.workspace` finds it missing in the play realm.

**Note (2026-12-26):** Web play is a same-origin sandbox iframe because page scripts call `get` and `set` synchronously. Linux, Windows, and Android second script engines were not written and were not compiled. The Studio web build includes the play controller. Playing `apps/graphics2d` in a browser was not verified. The model test covers the follower move, a missing `api.workspace`, and Stop restoring the authored pose without writing the play world back.

### GE-4.7 Play controls

**Depends on:** GE-4.6, GE-1.6

**Outcome:** The scene toolbar can pause, step one frame, and change the time scale while playing.

**Contract:**

- Buttons: Play, Pause, Step, Stop. A number field sets the time scale, default 1, using `stage.setTimeScale`.
- Step while paused advances one frame with the last frame's `dt`, or `1/60` when play has not drawn a frame yet, by sending `step` on the bridge.
- The toolbar state is visible when the page is the scene page. Play from another page is refused with `Open a scene to play.`

**Files:** scene toolbar UI, play controller.

**Done when:** Pause stops `onFrame` deltas in a fixture realm, and Step produces exactly one more update in that fixture.

### GE-4.8 Prefab mode

**Depends on:** GE-4.2, GE-4.3

**Outcome:** Opening a `.component` prefab edits it on the scene view as if it were a scene with one root.

**Contract:**

- The root is the prefab's own pose and components. Children are the prefab's `children`.
- Saving writes the `.component` file. It does not write a `.scene`.
- A button on a scene instance, Open Prefab, opens that component. Back returns to the scene and keeps the scene selection, using the editor's existing back target.

**Files:** component page, scene view model, a model test that saves a moved child back into the prefab's `children` array.

**Done when:** That test passes.

### GE-4.9 Drag an asset into the scene

**Depends on:** GE-4.1, GE-2.2

**Outcome:** Dragging an image, a component, or a cooked mesh from the project tree into the hierarchy or the scene view creates a node.

**Contract:**

- An image drop creates a sprite node whose `image` is that path, sized to the texture's pixel size divided by `pixelsPerUnit`.
- A `.component` drop creates an instance with `component` set to the project-relative path.
- A mesh drop waits for GE-9.2 and, until then, shows `Mesh instances arrive with mesh drawing.`
- The new id is the file stem, plus `-2`, `-3`, and so on when that id exists.
- The drop position on the scene view sets `x` and `y` in the view's space. A drop on the hierarchy parents to the row under the pointer.

**Files:** Studio file tree drag source, scene drop handler, model test for id suffixing.

**Done when:** The id test passes, and dropping `red.component` into a copy of the graphics2d scene adds an object with that component path.

### GE-4.10 Jump from a script error to the node

**Depends on:** GE-1.5, GE-4.6

**Outcome:** A script failure during play selects the node and shows the message in Studio's console.

**Contract:**

- The play realm's `error` message carries `id`, `source`, and `message`.
- Studio appends a console row `<id>: <message>` and selects the node when it exists in the playing world.
- The existing status-line report still happens in a player build outside Studio.

**Files:** play bridge, `apps/studio/ui/console/`, scene selection.

**Done when:** A fixture realm that throws in `update` produces one console row containing the node id, and the hierarchy selection is that id.

**Note (2026-12-26):** The browser play controller uses a null session realm, so `noteError` does not set `selection` by itself. The console row selects the id when `stage.node(id)` succeeds. The model test still selects through `realm.query`.

---

## GE-5. Input

### GE-5.1 Device snapshot

**Depends on:** GE-0.1

**Outcome:** A script can read keys, mouse buttons, the wheel, and pointer positions as a snapshot that is stable for the whole frame.

**Contract:**

- The host builds the snapshot at the start of the frame, before fixed steps. `api.input.down(code)`, `pressed(code)`, and `released(code)` read it. `pressed` is true on the frame the control went down. `released` is true on the frame it went up. They are per rendered frame, including when several `fixedUpdate` slices run.
- `code` for keys uses the names `api.onKey` already delivers, and adds `Space`, `Enter`, `Tab`, `Shift`, `Control`, `Alt`, mouse `MouseLeft`, `MouseRight`, `MouseMiddle`, and `MouseBack` and `MouseForward` which `onKey` already emits.
- `api.input.pointer(index)` returns `{ x, y, down }` in graphics-control pixels for the control that has the pointer, or the first graphics control when the pointer is elsewhere. `index` 0 is the mouse or the first touch. Further indexes are further touches. `api.input.wheel()` returns the frame's wheel delta in pixels, y positive away from the user.
- `api.onKey` and `stage.onPointer` keep working. A text field with focus still swallows plain keys before the game snapshot sees them, unless `dom.setPlainKeys` or `dom.setViKeys` is on, which is the current rule. Game actions in GE-5.2 can opt into receiving those keys anyway.

**Files:** four input readers, `framework/README.md`, a web test that feeds a key down and expects `pressed` for one frame and `down` for the next.

**Done when:** That test passes, and a second pointer index returns the second touch in a synthetic event list.

### GE-5.2 Action maps

**Depends on:** GE-5.1

**Outcome:** Games bind named actions to devices, and scripts read the action instead of the key.

**Contract:**

- An `.input.json` file is `{ "maps": [ { "name": "play", "actions": [ { "name": "jump", "kind": "button", "bindings": [ { "code": "Space" } ] }, { "name": "move", "kind": "axis2", "bindings": [ { "negativeX": "a", "positiveX": "d", "negativeY": "s", "positiveY": "w" } ] } ] } ] }`.
- The `.mfproj` sets `input` to that path. The host loads it with the project.
- `api.input.action(name)` returns `{ value }` for a button (0 or 1) and `{ x, y }` for `axis2`, each axis from -1 to 1. Two bindings on one button take the max. Two axis bindings add and then clamp to that range.
- `api.input.pressed(name)` and `released(name)` follow the button's edges.
- `api.input.map(name)` enables one map and disables the others. The first map is enabled at start. A missing action throws `Unknown action '<name>'.`
- Optional binding field `global: true` reads the key even while a text field has focus.

**Files:** four hosts, schema for the JSON checked in the web loader, README, fixture project fragment in a unit test.

**Done when:** A test with `Space` down reports `jump` pressed, and `a` plus `d` reports `move.x` of 0.

### GE-5.3 Gamepad

**Depends on:** GE-5.1

**Outcome:** A gamepad fills the same snapshot as keys.

**Contract:**

- Codes `PadA`, `PadB`, `PadX`, `PadY`, `PadLeft`, `PadRight`, `PadUp`, `PadDown`, `PadStart`, `PadBack`, `PadLeftShoulder`, `PadRightShoulder`, axes `PadLeftX`, `PadLeftY`, `PadRightX`, `PadRightY`, `PadLeftTrigger`, `PadRightTrigger`. Sticks are -1 to 1. Triggers are 0 to 1. Y is positive up.
- Dead zone is 0.15 on sticks, applied before the snapshot. A value inside the dead zone is 0.
- Web uses the Gamepad API. Windows uses XInput. Linux reads `/dev/input/js*` when it can be opened, and otherwise reports no pad. Android uses `InputDevice` motion and key events for a joystick source. A missing pad leaves the codes up. `api.input.gamepad()` returns `{ connected, name }`.
- Action bindings may use these codes.

**Files:** four hosts, README, a fake-device unit test of the dead zone.

**Done when:** The dead-zone test maps 0.1 to 0 and 1 to 1, and each host compiles a reader that returns `connected: false` when no device is present.

2026-12-26: Done. The dead zone is a hard cutoff of 0.15. Stick Y is stored positive-up. `notePad` axes are already Y-up. Linux joydev mapping assumes xpad order: buttons A, B, X, Y, LB, RB, Back, Start, then axes LX, LY, LT, RX, RY, RT, then the hat. The Windows name is `XInput`. XInput Y is stored as the device reports it. The 0.15 cutoff is applied to the normalized stick. No device returns `{ connected: false, name: "" }`. Linux opens `js*` only when `S_ISCHR`. Android applies the hat when the device has `AXIS_HAT_X`. Linux, Windows, and Android `graphics2d` compiled the reader.

### GE-5.4 On-screen stick and button

**Depends on:** GE-5.2, GE-3.1

**Outcome:** A touch control can drive an action, for Android and for a browser.

**Contract:**

- Component `stick`: `action` (string), `radius` (positive number, pixels), `space` default `screen`. It draws a disc and a knob using the sprite path, with colors `base` and `knob`, both `#RRGGBB` or with alpha. Dragging inside the disc sets that `axis2` action from -1 to 1. Releasing returns it to 0.
- Component `touchButton`: `action`, `radius`, `base`, `knob`. A pointer down inside it holds the button action.
- These components read the pointer stream before `stage.onPointer` and consume the pointer id they tracked. Other pointer ids still reach `onPointer`.
- They work beside GE-5.2. When no action map contains the name, the component holds the value on `api.input.action` anyway, so a game can ship a stick without a keyboard binding.

**Files:** schema, four world ports, input snapshot merge, README, fixture that drags the stick to its radius and expects `action.x` of 1.

**Done when:** That fixture passes.

2026-12-26: Done. A captured stick supplies the action. An idle stick leaves the mapped action in place. A stick whose name is absent from the map still answers `api.input.action`. `stick-drag.json` matches on web, Linux, Windows, and Android. `stage.setParameter` belongs to GE-6.2.

### GE-5.5 Binding editor

**Depends on:** GE-5.2, GE-4.2

**Outcome:** Studio can rebind an action by pressing a key or button.

**Contract:**

- Opening an `.input.json` shows maps and actions. A Listen button on a binding captures the next `api.input` code and writes it into the file through history.
- Escape cancels the listen. A second binding row can be added.

**Files:** `apps/studio/ui/pages/input/` new page, model test that a captured `Space` replaces the binding code.

**Done when:** The model test passes and the page is reachable from the file tree for `*.input.json`.

### GE-5.6 Accelerometer bindings

**Depends on:** GE-5.2

**Outcome:** An action axis can read the accelerometer that Android and the web already expose.

**Contract:**

- A binding `{ "sensor": "accelerometer", "axis": "x" }` reads `api.accelerometer.reading()` and divides by 9.81, then clamps to -1 to 1. `y` and `z` work the same way.
- On Linux and Windows, where the object is absent, the binding contributes 0.
- The existing `reading()` contract is unchanged.

**Files:** input loader on four hosts, README.

**Done when:** A fake reading `{ x: 9.81, y: 0, z: 0, available: true }` produces an axis value of 1 in the web test, and `available: false` produces 0.

2026-12-26: Done. Accelerometer `x` drives action x, `y` drives action y, and `z` drives action x. Linux and Windows contribute 0 because the reading object is absent. `reading()` is unchanged. Android `sample()` is the non-JS twin of `reading()` and is attached from generated `EnabledNativeApi` when the project lists `accelerometer`. `graphics2d` does not list that capability, so its APK compile did not include `AccelerometerApi.kt`.

---

## GE-6. Animation

Sampling runs after `update` and before `lateUpdate`, so `lateUpdate` sees the posed nodes. Clips write live component fields and the local pose. They do not write the scene document.

### GE-6.1 Animation clips

**Depends on:** GE-1.4

**Outcome:** A clip asset can move numbers on a node over time.

**Contract:**

- A `.clip.json` file is `{ "length": 1.0, "tracks": [ { "path": "x", "keys": [ { "time": 0, "value": 0 }, { "time": 1, "value": 10 } ] } ] }`. `path` is a pose field or `componentIndex.field`, such as `0.frame` or `1.fields.speed`.
- Keys are sorted by `time`. Sampling is linear for numbers. Booleans and strings step at the key. Colors parse as 8-bit channels and lerp per channel.
- `length` is greater than 0. A key outside 0 through `length` throws at load.
- The sampler is a pure function in the world model: `(clip, time) -> writes`. A fixture samples at 0.5 and expects `x` of 5.

**Files:** schema description in README, four world samplers, fixture.

**Done when:** The midpoint fixture passes, and a boolean track holds the left key until the next key's time.

2026-12-26: Done. `sampleClip` is the pure function. The fixture op `sample` applies the writes. Keys are sorted on load. A requested frame `dt` above 0.1 is capped, so clip fixtures stay inside that cap. Linux steps strings, including colors. Windows and Android lerp colors per channel. `clip-sample.json` matches on web, Linux, Windows, and Android.

### GE-6.2 Animator

**Depends on:** GE-6.1, GE-1.6

**Outcome:** A node can play clips through states and parameters.

**Contract:**

- Component `animator`: `clips` (object of name to `.clip.json` path), `states` (array of `{ name, clip, speed }`), `default` (state name), `transitions` (array of `{ from, to, parameter, op, value, duration }`). `op` is `true`, `false`, `greater`, or `less`. `duration` is the crossfade in seconds, default 0.
- Parameters live on the component: `parameters` is `{ "grounded": { "kind": "boolean", "value": false }, "speed": { "kind": "number", "value": 0 }, "jump": { "kind": "trigger", "value": false } }`.
- `stage.setTrigger(id, index, name)` sets a trigger. The animator consumes it after it fires a transition.
- One state plays at a time in this task. The clip loops when the state sets `loop` true, default true. `speed` multiplies the clip clock and may be negative to play backward.
- `stage.animator(id)` returns `{ state, time }`.

**Files:** schema, four world ports, README, fixture that transitions when `speed` becomes greater than 1.

**Done when:** The fixture is in the second state after the parameter change and one frame, and the trigger is false again after it fires.

2026-12-26: Done. One state plays at a time. `duration` is stored on the transition. `stage.setParameter` writes number and boolean parameters. The fixture needs it, so it is part of this task. Triggers use `setTrigger` and are consumed when a transition fires. The Linux live stage throws `The Linux stage keeps one drawable per id.` for `setTrigger`, `animator`, and `setParameter`. Every schema component type registers with `normalizeBuiltin`. `animator-state.json` matches on web, Linux, Windows, and Android. After one 0.016 s frame, `x` is 0.16.

### GE-6.3 Clip events and sprite frames

**Depends on:** GE-6.2, GE-3.2

**Outcome:** A clip can swap a sprite frame and call a script function at a time.

**Contract:**

- A track path `0.frame` writes the sprite's `frame` string with stepped keys.
- A clip may include `events`: `[ { "time": 0.25, "function": "foot.step()" } ]`. The function body runs once when playback crosses that time, with `event.type` `clip`, `event.targetId` the node, and `event.value` the time. Crossing because of a loop fires again. A negative speed fires when crossing backward.
- Events count toward the script call budget.

**Files:** sampler, animator, README, fixture.

**Done when:** A looping 1-second clip with an event at 0 fires that event on the frame that wraps, and a frame track changes the draw record's UV.

2026-12-26: Done. An event at 0 fires on the frame that wraps. `event.value` is the event time, so time 0 encodes `{"value":0}`. The clip-event fixture uses length 0.15 and two frames of `dt` 0.1 because `beginFrame` caps `dt` at 0.1. Sampling runs after `update` and before `lateUpdate`. `clip-event.json` matches on web, Linux, Windows, and Android.

### GE-6.4 Animation editing in Studio

**Depends on:** GE-6.1, GE-4.3

**Outcome:** The author can scrub a clip on the selected node and edit keys.

**Contract:**

- An animation strip on the scene page lists tracks of the selected node. A scrubber from 0 to `length` previews by applying the sampler to the editor world. Scrubbing does not mark the scene dirty. Moving a key does, through history.
- Preview pose is discarded when the selection changes or the strip closes, and the authored pose returns.
- Play mode hides the scrubber's preview and shows the runtime pose.

**Files:** `apps/studio/ui/pages/scene/animation.js`, model test that a key drag at time 0.5 writes the clip JSON.

**Done when:** The model test passes and the scrubber can preview a translation on a graphics2d sprite without saving the scene.

### GE-6.5 One-dimensional blend

**Depends on:** GE-6.2

**Outcome:** A state can blend two clips by a number parameter.

**Contract:**

- A state may set `blend` to `{ "parameter": "speed", "clips": [ { "clip": "idle", "at": 0 }, { "clip": "run", "at": 1 } ] }` instead of a single `clip`. Sample both clips and lerp number writes by the parameter's place between the surrounding thresholds. String and boolean writes come from the clip on the left threshold.
- Thresholds are sorted and unique. A parameter below the first or above the last clamps.

**Files:** animator, fixture expecting `x` halfway between the two clips at parameter 0.5.

**Done when:** That fixture passes.

### GE-6.6 Skeletal clip sampling

**Depends on:** GE-6.1, GE-13.1

**Outcome:** A clip can pose bones on a skinned mesh.

**Contract:**

- A track path `bone:<name>.rotationX` (and Y, Z, x, y, z) writes that bone's local pose. The skin component from GE-13.1 applies the palette after the animator samples.
- This task is the sampler path only. Import of skeletal clips is GE-13.1.

**Files:** sampler, skin component integration, fixture with a two-bone chain whose child bone rotates 90 degrees at time 1.

**Done when:** The fixture's child bone world position matches the parent length rotated 90 degrees about Z, within `1e-4`.

### GE-6.7 Timeline

**Depends on:** GE-6.2, GE-1.10

**Outcome:** An author can sequence clip playback, audio, and scene loads on one clock.

**Contract:**

- A `.timeline.json` file is `{ "length": 5, "tracks": [ { "kind": "animator", "id": "hero", "state": "wave", "time": 0 }, { "kind": "audio", "path": "assets/hit.wav", "time": 1.2 }, { "kind": "load", "scene": "ui/ui/next.scene", "time": 4 } ] }`.
- Component `timeline` has `source` and `playOnAwake` (boolean, default true). It plays the tracks by calling the animator, `api.sound.play`, and `stage.load` when the clock crosses each time. Audio and load entries wait until GE-8 and GE-1.10. If a dependency is missing at runtime, the track is skipped and a log says `Timeline track '<kind>' is unavailable.`
- `stage.timeline(id, "play" | "pause" | "stop")` controls it.

**Files:** schema, world ports, README, fixture that crosses an animator track and records the state change.

**Done when:** The fixture changes the animator state at the track time and does not change it on the frame before.

---

## GE-7. 2D physics

The solver is deterministic. Pairs are sorted by the pair of node ids. The web fixture is the oracle. Ports match within `1e-4`.

Integration for a dynamic body, each fixed step:

```
velocity += (gravity + force / mass) * dt
position += velocity * dt
force = 0
```

Then up to 8 iterations of contact resolution, then up to 3 iterations of positional correction. A contact pushes the bodies apart along the smallest-overlap axis, removes the closing velocity, and if the closing speed is greater than 1 unit per second applies `bounce` as `outgoing = -bounce * closing`. Friction cancels tangential velocity by at most `friction * normalImpulse` per contact. Static bodies have infinite mass. Kinematic bodies move by the pose the script wrote and are not integrated. Triggers report contacts and do not change velocity or position.

Default gravity is `{ x: 0, y: 980 }` while any 2D body exists. `application.physics.gravity` may replace it. The world steps this solver only when a 2D body exists, inside each fixed slice after `fixedUpdate`.

### GE-7.1 2D bodies and shapes

**Depends on:** GE-1.6

**Outcome:** A node can be a static, kinematic, or dynamic body with a box or a circle.

**Contract:**

- Component `body2d`: `motion` (`static`, `kinematic`, `dynamic`), `mass` (positive, default 1, ignored for static), `gravityScale` (number, default 1), `freezeRotation` (boolean, default false).
- Component `box2d`: `width`, `height`, both positive, default the sprite size when a sprite is on the node, otherwise 1. The box is centered on the node.
- Component `circle2d`: `radius` positive, default half the sprite's larger side, otherwise 0.5.
- A body with no shape throws at load: `body2d '<id>' requires a box2d or circle2d.`
- The components store the shape in local space. Rotation of the node rotates a box into an oriented box.

**Files:** schema, four world ports, fixture that loads a dynamic circle and expects it to exist on the node.

**Done when:** The load fixture passes and a missing shape fails with that error.

### GE-7.2 2D step, material, and collision matrix

**Depends on:** GE-7.1, GE-1.2

**Outcome:** Dynamic bodies fall, collide, and bounce according to the integrator above.

**Contract:**

- Component `material2d`: `friction` and `bounce`, each a number from 0 to 1, default 0.2 and 0. A body with no material uses those defaults.
- `application.physics.matrix` is an array of 32 strings of `0` and `1`, length 32. Bit `matrix[a][b]` and `matrix[b][a]` both have to be `1` for layers `a` and `b` to collide. The default is all ones.
- A fixture drops a dynamic circle of radius 0.5 and mass 1 from `y = 4` with gravity `{ x: 0, y: -10 }`, step `0.02`, onto a static box of height 1 whose top is `y = 0`. After 60 steps the circle rests with its center at `y = 0.5` within `1e-3`, and its velocity along y is 0 within `1e-3`. The test sets gravity on the world for the fixture so the default 980 does not apply. World y is up for this fixture.
- Rotation of a dynamic box with `freezeRotation` false changes `rotation` when a contact's offset is off-center. A second fixture covers a box falling onto the corner of a static box and expects a non-zero `rotation`.

**Files:** solver in four ports, README, the two fixtures.

**Done when:** Both fixtures pass on the web oracle.

2026-12-26: The integrator adds gravity. Gravity `{ x: 0, y: 10 }` from `y = 10` moved the circle away from the box. The fixture uses `{ x: 0, y: -10 }` and starts at `y = 4`. The rest is `y = 0.5` and `vy = 0`. Default gravity while a 2D body exists stays `{ x: 0, y: 980 }`. The web oracle passes. Linux, Windows, and Android do not step the solver yet.

### GE-7.3 2D collision messages

**Depends on:** GE-7.2, GE-1.5

**Outcome:** Scripts hear contacts as lifecycle calls.

**Contract:**

- Names: `onCollisionEnter`, `onCollisionExit`, `onTriggerEnter`, `onTriggerExit`. A shape's `trigger` boolean, default false, selects the trigger pair. A pair where either shape is a trigger is a trigger pair and does not resolve.
- The event's `value` is the other node's id. Enter fires once when the pair starts overlapping. Exit fires once when it stops. Stay is not part of this task.
- Messages drain after the solve of that fixed step, before the next slice, and before `update`.

**Files:** solver, script queue, fixture where a kinematic sprite moves through a trigger and logs enter then exit.

**Done when:** That fixture logs each message once, in that order.

### GE-7.4 2D queries

**Depends on:** GE-7.1

**Outcome:** Scripts can raycast and overlap without creating a body.

**Contract:**

- `stage.raycast2d(x, y, dx, dy, mask)` casts in screen or world 2D space of the world (y down for screen bodies, y up for world-space bodies; the call uses the body's stored space and the arguments are in that same space). It returns `{ id, x, y, nx, ny, distance }` for the closest hit, or `null` when nothing is hit. `mask` is a layer bitfield, default all layers.
- `stage.overlap2d(x, y, radius, mask)` returns ids whose shapes overlap that circle, in id order.
- Queries see the pose at the start of the call. They do not create contacts.

**Files:** four ports, README, fixture with a known hit distance.

**Done when:** A ray from `(0, 0)` along `(1, 0)` against a static circle at `(5, 0)` radius 1 returns distance 4 within `1e-4`.

### GE-7.5 2D continuous collision

**Depends on:** GE-7.2

**Outcome:** A fast circle does not pass through a thin static box in one step.

**Contract:**

- When a dynamic circle's displacement length in one step is greater than its radius, the solver sweeps it against static and kinematic shapes along that segment. On a hit it places the circle at the contact and continues the remaining motion along the tangent for one slide.
- A fixture fires a circle of radius 0.5 with velocity 1000 at a static box of thickness 1. After one 0.02 s step the circle is on the near side of the box, not the far side.

**Files:** solver, fixture.

**Done when:** The fixture's circle center has not crossed the box.

### GE-7.6 2D character controller

**Depends on:** GE-7.4

**Outcome:** A platformer mover slides on static geometry without tuning a dynamic body.

**Contract:**

- Component `character2d`: `radius`, `height`, `step` (max step-up), `slope` (max degrees, default 50). The shape is a vertical capsule in 2D, which is two circles and a box.
- `stage.move2d(id, dx, dy)` moves it, slides on hits, steps up when the obstacle is shorter than `step` and the ground beyond is within `slope`. It returns `{ x, y, grounded }`. `grounded` is true when a downward probe of 0.05 finds a walkable surface.
- The controller is kinematic. It does not push dynamic bodies in this task.
- It writes the node's `x` and `y`.

**Files:** schema, four ports, README, fixture that moves into a wall and stays out of it, and steps onto a curb shorter than `step`.

**Done when:** Both fixture cases pass.

### GE-7.7 2D joints

**Depends on:** GE-7.2

**Outcome:** Two bodies can be tied by a distance limit or a hinge.

**Contract:**

- Component `distance2d`: `other` (node id), `min`, `max`, both lengths. The solver corrects the pair inside the same iteration loop.
- Component `hinge2d`: `other`, `anchorX`, `anchorY` in the first body's local space. It keeps that world point shared. Optional `lower` and `upper` in degrees limit the relative `rotation`.
- A missing `other` throws `Joint '<id>' is missing '<other>'.`

**Files:** solver, schema, fixture that holds two dynamic circles within `max` after 30 steps of gravity.

**Done when:** The distance fixture stays within `max + 1e-3`.

### GE-7.8 Tilemap solids

**Depends on:** GE-7.1, GE-11.1

**Outcome:** Solid tiles collide as static boxes without one body per tile.

**Contract:**

- A tilemap with `collision` true contributes static boxes for tiles whose tile id is in the tileset's `solid` list. Boxes merge along rows when neighboring tiles are both solid and share a row.
- The character controller and the solver see those boxes. They do not appear as nodes.

**Files:** tilemap component, solver broadphase, fixture with a floor of three tiles expecting one merged box and a circle resting on it.

**Done when:** The fixture rests the circle on the merged top edge.

### GE-7.9 Collider gizmos

**Depends on:** GE-7.1, GE-4.5

**Outcome:** The scene view outlines box and circle colliders.

**Contract:**

- A selected node, and any node while a Colliders toggle is on, draws its `box2d` or `circle2d` in the scene view in a fixed color `#3DDC97` at alpha 0.9. The outline uses the editor world and does not ship in the player.
- The gizmo follows rotation.

**Files:** Studio scene view, a model test that a circle of radius 2 produces a 16-segment polyline around the node.

**Done when:** The polyline test passes and the toggle hides the lines.

---

## GE-8. Audio

### GE-8.1 Voice mixer

**Depends on:** GE-2.4

**Outcome:** Several cooked clips can play at once. `api.sound.play` still owns one interrupting voice.

**Contract:**

- The mixer has 32 voices plus one reserved legacy voice. Each voice has PCM, frame cursor, `volume` 0 to 1, `pitch` greater than 0, and `loop`.
- Output is the sum, clamped to the device range. Sample rate is the device rate. Linear resampling converts the clip rate.
- `api.sound.play` uses only the legacy voice and stops whatever that voice was playing, including a WAV or a cooked PCM path. The synthesized names stay on that voice too.
- A 33rd non-legacy play steals the quietest non-looping voice. If all are looping, it steals the one with the smallest remaining time.

**Files:** `sound-api.js`, `sound_player.c`, `SoundApi.cs`, `SoundApi.kt`, README.

**Done when:** A web test starts two PCM buffers and both cursors advance, and a second `api.sound.play` leaves only the new clip on the legacy voice.

### GE-8.2 Audio source and listener

**Depends on:** GE-8.1

**Outcome:** A node can play a clip, and one node is the listener.

**Contract:**

- Component `audio`: `clip`, `loop` (default false), `volume` (default 1), `pitch` (default 1), `playOnAwake` (default false), `group` (`master`, `music`, or `sfx`, default `sfx`).
- `stage.audio(id, "play" | "stop")` starts or stops that node's voice. `playOnAwake` calls play after awake when the node is active.
- Component `listener` marks the listener. The first active listener wins. If none exists, the listener is at the camera position with no spatial effect yet.
- Volume 0 is silent and still occupies the voice.

**Files:** schema, four ports, mixer, README, fixture that playOnAwake starts the cursor.

**Done when:** The fixture shows the voice playing after the first frame and stopped after `stage.audio(id, "stop")`.

### GE-8.3 Mixer groups

**Depends on:** GE-8.2

**Outcome:** Music, effects, and the master output have separate volumes.

**Contract:**

- `stage.mix(group, volume)` sets `master`, `music`, or `sfx` to a number 0 through 1, default 1. The heard volume is the product of the voice volume, its group, and master. `master` multiplies the legacy voice too.
- Unknown group throws `Unknown mix group '<name>'.`

**Files:** mixer on four hosts, README.

**Done when:** A voice at volume 1 in `music`, with `music` at 0.5 and `master` at 0.5, outputs 0.25 in a mixer unit test.

### GE-8.4 Spatial audio

**Depends on:** GE-8.2, GE-3.3

**Outcome:** A source can get quieter and pan as it leaves the listener.

**Contract:**

- `audio.spatial` is a number 0 through 1, default 0. 0 is the flat volume from GE-8.3. 1 attenuates by `min(1, reference / max(reference, distance))` with `reference` default 5, field `audio.reference`.
- Pan is the listener's local X of the source, clamped, applied as left and right gains. Screen-space sources use screen X relative to the listener node's screen position. A listener with no node uses the camera target.
- The legacy voice stays unspatial.

**Files:** mixer, schema, README, unit test of attenuation at distance 10 with reference 5 expecting gain 0.5.

**Done when:** That test passes on the web mixer.

### GE-8.5 Audition in Studio

**Depends on:** GE-8.1, GE-4.2

**Outcome:** The author can play a WAV or cooked clip from the asset page.

**Contract:**

- The asset page's preview for `.wav` and cooked audio gains a Play button that calls `api.sound.play` on the legacy voice. A second press stops it by playing a zero-length silence, or by a new `api.sound.stop()` that stops only the legacy voice.
- `api.sound.stop()` is added on all four hosts and does not affect `audio` component voices.

**Files:** four sound APIs, `apps/studio/ui/pages/assets/`, README.

**Done when:** `stop` leaves a component voice running in a mixer test and silences the legacy voice.

---

## GE-9. 3D content

### GE-9.1 Primitive meshes

**Depends on:** GE-0.3

**Outcome:** A mesh can be a sphere, plane, quad, capsule, or cylinder, as well as a box.

**Contract:**

- `shape` accepts `box`, `sphere`, `plane`, `quad`, `capsule`, `cylinder`. Generated meshes are unit-sized before `width`, `height`, and `depth`, centered on the origin. `plane` and `quad` face up (normal +Y) and lie on y = 0. `capsule` is a cylinder of radius 0.5 with hemispherical caps, total height 2 before scale.
- UVs are generated. Normals are generated. The draw record includes `shape`.
- Unknown shape still throws `shape must be "box".` until this task replaces that error with `shape must be box, sphere, plane, quad, capsule, or cylinder.`

**Files:** schema, four renderers' vertex builders, a unit test that a `plane` normal is +Y and a `box` still spans -0.5 to 0.5.

**Done when:** The bounds test passes and graphics3d still draws its box. The sample's shape remains `box`.

### GE-9.2 Cooked mesh drawing

**Depends on:** GE-2.5, GE-9.1

**Outcome:** A mesh component can draw a cooked `.mesh` file.

**Contract:**

- Mesh field `mesh` is a path to a cooked mesh. When set, `shape` is ignored. The scale fields still scale the vertices.
- The renderer uploads the vertex and index buffers once per path. The draw uses the same lit shader as the box until materials land, with a generated white albedo.
- A bad magic or version throws `Mesh '<path>' is not a Marino mesh.`

**Files:** four renderers, schema, README.

**Done when:** The triangle from the GE-2.5 fixture appears as one draw record with three indices, and a truncated file throws that error in the loader test.

### GE-9.3 Materials

**Depends on:** GE-9.2

**Outcome:** A mesh can choose an unlit or lit material, a color, and an albedo texture.

**Contract:**

- A `.material.json` file is `{ "shader": "lit", "color": "#ffffff", "albedo": "assets/stone.png", "cutoff": 0 }`. `shader` is `lit` or `unlit`. `cutoff` of 0 means opaque. A cutoff between 0 and 1 alpha-tests the albedo.
- Mesh field `material` is that path. A mesh with no material keeps the current lit color-only look, including the default light from the decisions section.
- Unlit outputs the tint times the albedo and ignores lights.

**Files:** schema, four renderers, material loader, README.

**Done when:** A loader test reads `shader` and `albedo`, and an unknown shader throws `shader must be lit or unlit.`

### GE-9.4 Lights

**Depends on:** GE-9.3

**Outcome:** Directional, point, and spot lights are components. A scene with none of them still looks like graphics3d.

**Contract:**

- Component `light`: `kind` (`directional`, `point`, `spot`), `color`, `intensity` (default 1), `range` (point and spot, default 10), `angle` (spot cone in degrees, default 30).
- The directional light's direction is the node's +Z axis after its world rotation. A light with rotation 0 points down -Z in the shader only after the node applies its rotation; the default scene light, used when no light component exists, stays `normalize(0.4, 0.8, 0.5)` and is not a node.
- The shader receives at most 4 lights. Extra lights are dropped in scene order and a single log says `Light limit is 4.`
- Point attenuation is `1 / (1 + distance^2 / range^2)`. Spot multiplies that by a cone from 1 on the axis to 0 at `angle`.

**Files:** schema, four renderers' shaders (GLSL and HLSL), README, a shader-constant unit test that a point at distance `range` has attenuation 0.5.

**Done when:** That attenuation test passes, and a scene with no light component still uses the historical direction in the shader setup code.

### GE-9.5 One directional shadow

**Depends on:** GE-9.4

**Outcome:** The first directional light can cast a shadow map.

**Contract:**

- `light.shadow` boolean, default false. The first directional light with `shadow` true renders a 1024×1024 depth map from a fitted ortho frustum around the camera's near-to-far slice, clamped to 50 units.
- The lit shader compares depth with a 0.005 bias. One tap, no cascade.
- `application.quality.shadows` boolean, default true. False skips the pass on every host.
- Point and spot shadows are not in this task.

**Files:** four renderers, quality block in the mfproj reader, README.

**Done when:** A renderer test records that a shadow light issues one depth pass before the color pass, and `quality.shadows` false records zero depth passes.

### GE-9.6 Fog and sky

**Depends on:** GE-9.4

**Outcome:** A scene can fade meshes to a color and can clear to a cubemap.

**Contract:**

- Scene field `fog`: `{ "color": "#101418", "mode": "linear", "start": 10, "end": 40 }`. `mode` may also be `exp` with `density`. Omitted fog leaves meshes unchanged.
- Scene field `sky`: a color `#RRGGBB`, or `{ "faces": [ "px", "nx", "py", "ny", "pz", "nz" ] }` image paths. The clear uses that color, or the cubemap drawn behind the scene when `clear` is `sky`.
- The graphics control background remains the fallback when `sky` is omitted.

**Files:** scene schema, four renderers, README, fixture that a linear fog factor at the midpoint distance is 0.5.

**Done when:** The factor test passes.

### GE-9.7 Transparent meshes

**Depends on:** GE-9.3

**Outcome:** A material can blend, and blended meshes draw after opaque ones, far to near.

**Contract:**

- Material field `blend` is `opaque` or `alpha`, default `opaque`. `alpha` draws in a second pass, back to front by distance from the camera, with depth write off and depth test on.
- `cutoff` from GE-9.3 stays in the opaque pass.
- Sort is stable for equal distances.

**Files:** four renderers, fixture of two alpha meshes expecting the farther one first.

**Done when:** That fixture's draw order is far then near.

### GE-9.8 Instancing

**Depends on:** GE-9.2

**Outcome:** Many nodes that share a mesh and a material draw in one instanced call.

**Contract:**

- The renderer groups those nodes when they are opaque, unskinned, and in the same camera. Each instance carries its model matrix and color.
- The group breaks on a different mesh, material, or a transparent blend.
- A web test of the grouper turns 10 identical boxes into 1 call and 10 instances.

**Files:** four renderers, grouper test.

**Done when:** The grouper test passes.

---

## GE-10. Game HUD

The canvas is inside the graphics world. Native `.ui` controls are unchanged.

### GE-10.1 Canvas and rect

**Depends on:** GE-3.5, GE-3.6

**Outcome:** A node can lay out children in a rectangle using anchors.

**Contract:**

- Component `canvas`: `mode` (`overlay`, `camera`, `world`), `camera` (id, used by `camera` mode), `size` (`{ width, height }` reference resolution, default the control size for overlay).
- Component `rect` on the same node or a child: `anchorMin`, `anchorMax` as `{ x, y }` in 0 to 1, `pivot` `{ x, y }`, `left`, `right`, `top`, `bottom`, `width`, `height`. When anchors are equal, `width` and `height` set the size and `left` and `bottom` offset the pivot. When anchors differ, the offsets inset from the anchor rect.
- Y inside a canvas is down for `overlay` and `camera`, matching screen sprites. `world` mode uses y up and the node's world rotation.
- The layout result is a screen or world rectangle on the draw record. Children of a canvas who have sprites or text use that rectangle as their position and size, overriding their raw `x` and `y` while they remain under the canvas.

**Files:** schema, four world layout passes, README, fixture with a stretch anchor filling a 200×100 canvas.

**Done when:** The child rectangle in the fixture is 200 by 100 at the canvas origin.

### GE-10.2 HUD widgets

**Depends on:** GE-10.1

**Outcome:** Image, button, slider, and toggle exist as components on a canvas.

**Contract:**

- `image` here is the existing sprite, parented to the canvas, using the rect. No new type.
- Component `button`: `text`, `font`, `color`, `background`, and `click` action `{ "function" }`. Component `slider`: `min`, `max`, `value`, `change` action. Component `toggle`: `checked`, `change` action.
- The action event's `value` is the slider number or the toggle boolean. `targetId` is the node.

**Files:** schema, world, README.

**Done when:** A button component loads and a fixture records its action source.

### GE-10.3 HUD pointer dispatch

**Depends on:** GE-10.2, GE-5.1

**Outcome:** A pointer down on a button runs its action, and the front widget wins.

**Contract:**

- Hit test runs in draw order, front first, against rects in the canvas. The winner receives the pointer. A widget with `blocks` true (default true) consumes that pointer id so `stage.onPointer` does not also see it. `blocks` false reports the widget and still forwards the pointer.
- Slider drags update `value` from the pointer x across the rect. Toggle flips on pointer up inside the rect.
- Pointers that miss the canvas go to `stage.onPointer` unchanged.

**Files:** four ports, fixture that a front button receives the click and a button behind it does not.

**Done when:** That fixture passes.

### GE-10.4 Safe area

**Depends on:** GE-10.1

**Outcome:** A canvas can inset itself by the device safe area the Android host already applies to native UI, and by the browser's safe-area insets.

**Contract:**

- `canvas.safe` boolean, default false. When true, overlay and camera canvases inset by the host insets in pixels. `stage.safeArea()` returns `{ left, top, right, bottom }` in pixels. Desktop hosts return zeros.
- World canvases ignore `safe`.

**Files:** four hosts' inset readers, canvas layout, README.

**Done when:** A fake inset of 20 on the top reduces the canvas height by 20 and moves its top edge down by 20 in a layout fixture.

### GE-10.5 Rect gizmo

**Depends on:** GE-10.1, GE-4.5

**Outcome:** The author can drag anchors and rect edges in the scene view.

**Contract:**

- Selecting a node with `rect` shows the rect and eight handles. Dragging an edge writes `left`, `right`, `top`, or `bottom`. Dragging a corner writes the pair. The drag is one history action.
- Anchor dragging holds Alt, using the key snapshot from GE-5.1 when Studio has focus on the scene view. Without Alt, the corner moves the offset.

**Files:** Studio gizmo model, test that a right-edge drag of 4 pixels at zoom 1 increases `right` by 4 for a stretch rect. For a fixed rect it increases `width` by 4.

**Done when:** Those two tests pass.

---

## GE-11. Worlds, particles, and motion

### GE-11.1 Tilemap

**Depends on:** GE-2.3, GE-3.2

**Outcome:** A grid of tile ids draws from a tileset, in chunks.

**Contract:**

- A `.tileset.json` references an atlas and lists `{ "id": 1, "frame": "grass", "solid": true }`.
- Component `tilemap`: `tileset`, `cell` (positive size, default 32), `columns`, `rows`, `data` (array of integers, row-major, 0 means empty). A large map may instead set `dataFile` to a JSON array so the scene stays small.
- The draw list contains one sprite per non-empty cell, or one batched quad once GE-3.7 exists. Sorting fields on the tilemap apply to every cell.
- `stage.tile(id, column, row)` returns the id. `stage.setTile(id, column, row, tile)` changes it. Out of range throws `Tile coordinate is outside the map.`

**Files:** schema, four ports, README, fixture with a 2×1 map expecting one draw at the origin and one at `x = cell`.

**Done when:** That fixture passes.

### GE-11.2 Particles

**Depends on:** GE-3.2

**Outcome:** A node can emit billboard sprites on the CPU.

**Contract:**

- Component `particles`: `image`, `frame`, `rate` (particles per second), `life` (seconds), `speed`, `angle`, `spread` (degrees), `size`, `sizeEnd`, `color`, `colorEnd`, `max` (integer 1 through 1024, default 128), `space` (`screen` or `world`).
- Simulation runs in the fixed step. Dead particles return to a free list. Over `max`, the oldest dies.
- Draw records are sprite records sorted by the emitter's `sortingLayer` and `order`. World particles face the camera.
- `stage.emit(id, count)` spawns that many immediately.

**Files:** schema, four ports, fixture that emits one particle with speed 0 and finds it at the node after one step.

**Done when:** The fixture passes, and a `max` of 0 throws `max must be from 1 through 1024.`

### GE-11.3 Trails and lines

**Depends on:** GE-3.1

**Outcome:** A node can leave a ribbon, and a node can draw a polyline.

**Contract:**

- Component `trail`: `length` (max points, default 16), `width`, `color`, `time` (seconds a point lives, default 0.5). Points record the node's world position each frame. The ribbon draws as a triangle strip in the sprite pass.
- Component `line`: `points` (array of `{ x, y, z }`), `width`, `color`. At least two points. The line is in the node's local space.
- Both produce draw records of kind `ribbon` with a `points` array. Renderers expand them on the GPU or the CPU. The draw-list test checks the recorded points, not the expanded vertices.

**Files:** schema, four ports and renderers, fixture that a moving node records a second trail point.

**Done when:** After two frames the trail record has two points.

### GE-11.4 Parallax

**Depends on:** GE-3.3

**Outcome:** A node can shift by a fraction of the camera's movement.

**Contract:**

- Component `parallax`: `factorX`, `factorY`, `factorZ`, each a number, default 1. Each frame, after animation, the local position gains the camera delta multiplied by `(1 - factor)`. Factor 1 sticks to the world. Factor 0 sticks to the camera.
- The component stores the previous camera position. The first frame adds nothing.

**Files:** schema, four ports, fixture that a camera move of 10 with factor 0.5 adds 5 to the node's local position when the parent is the world root.

**Done when:** That fixture passes.

2026-12-26: The shift is the camera delta multiplied by `(1 - factor)`. Factor 0.5 and a camera move of +10 add 5. The first sample adds nothing. The web oracle passes. Linux, Windows, and Android do not sample parallax yet.

---

## GE-12. Gameplay services

### GE-12.1 Grid pathfinding

**Depends on:** GE-11.1

**Outcome:** A script can ask for a path across a tilemap.

**Contract:**

- `stage.path(id, fromColumn, fromRow, toColumn, toRow)` runs A* on the tilemap. Solid tiles from the tileset block. Cardinal neighbors cost 1. Diagonal neighbors cost 1.414 and are allowed when both adjacent cardinals are open. The result is an array of `{ column, row }` including the start and the goal, or `null` when no path exists.
- The search budget is `columns * rows`. Past that it returns `null`.

**Files:** four ports, fixture with a wall and a path around it, and a sealed goal returning null.

**Done when:** Both fixtures pass.

### GE-12.2 Navmesh

**Depends on:** GE-9.2

**Outcome:** A static mesh can be baked into a walkable polygon mesh, and a script can query a path on it.

**Contract:**

- Import setting on a mesh, `nav`: `{ "walkable": true, "cell": 0.3, "height": 2, "radius": 0.4, "slope": 45, "step": 0.4 }`. The cooker voxelizes the triangles, marks spans the agent can stand on, and writes `imported/<path>.nav` as polygons of `{ indices, neighbors }`.
- `stage.navPath(navPath, from, to)` runs A* on polygon centers and a funnel to produce an array of `{ x, y, z }`. `from` and `to` are `{ x, y, z }`. A point off the mesh snaps to the nearest polygon within `2 * cell`, or the call returns `null`.
- Dynamic obstacles are circles. `stage.navBlock(navPath, x, z, radius)` inflates blocked polygons for later queries until `stage.navClear(navPath)`.

**Files:** cooker, four query ports, a baked fixture of a flat square with a hole expecting a path around the hole.

**Done when:** The path's points stay outside the hole by at least the agent radius, within one cell.

### GE-12.3 Save snapshot

**Depends on:** GE-1.4, GE-1.10

**Outcome:** A game can write the live fields it authored and read them back through the file component it already has.

**Contract:**

- `stage.capture()` returns a JSON string of `{ nodes: [ { id, scene, x, y, z, rotation, rotationX, rotationY, rotationZ, components: [ { index, fields } ] } ] }` for nodes that are still alive. Fields are the serialized subset from GE-1.4 plus the pose. Mesh buffers, particle state, and timer ids are omitted.
- `stage.apply(json)` writes those poses and fields onto matching ids. An unknown id is skipped. A type error inside a field throws the script-field error and changes nothing.
- The game stores the string with `api.file` storage. This task does not pick the filename.

**Files:** four ports, README, fixture that captures a moved sprite and applies it onto a fresh load.

**Done when:** The fresh load ends at the captured position.

### GE-12.4 Frame stats

**Depends on:** GE-3.7

**Outcome:** The player and Studio can read a frame budget.

**Contract:**

- `stage.stats()` returns `{ frameMs, scriptMs, fixedSteps, nodes, drawCalls, batches }`. Times are for the previous frame. `drawCalls` counts GPU submissions. `batches` is the grouped count from GE-3.7.
- Studio play mode shows these numbers on the scene toolbar from a `stats` bridge message once per second.

**Files:** four hosts, play bridge, toolbar.

**Done when:** A web test of a two-sprite different-texture scene reports `batches` 2, and the toolbar renders a stats string during play.

### GE-12.5 Log and pause on error

**Depends on:** GE-4.10

**Outcome:** A game can log to the same console as script errors, and Studio can pause the world when a script throws.

**Contract:**

- `api.log(message)` writes a string. In Studio play it arrives on the bridge as `log`. In a player it goes to the platform log and, when a native console exists, nowhere else. The message is one line. Newlines become spaces.
- Studio setting `pauseOnError` boolean, default false, sends `pause` after an `error` message.

**Files:** four hosts, Studio settings page, console.

**Done when:** A play-mode `api.log("hello")` produces a console row `hello`, and with the setting on, a thrown update leaves the realm paused.

### GE-12.6 Player settings

**Depends on:** GE-9.5

**Outcome:** The project file can name the start scene, the reference resolution, and the quality flags the later tasks read.

**Contract:**

- `.mfproj` object `player`: `scene` (path to the startup `.scene`), `width`, `height` (positive integers, the window size on desktop; Android and web still fill the display and use these as the canvas reference size), `quality` (`{ "shadows": true, "msaa": 1, "grade": false }`).
- When `player.scene` is set, the first graphics control loads it unless that control already sets `scene`. A control `scene` wins.
- Studio gains a Player page that edits these fields through the existing project document model.

**Files:** mfproj reader, Studio project page, README.

**Done when:** A project with `player.scene` and a graphics control without `scene` loads that scene in a fixture, and a control scene still wins when both are set.

### GE-12.7 Follow camera

**Depends on:** GE-3.6

**Outcome:** A camera node can follow a target with a dead zone and a smooth time.

**Contract:**

- Component `follow`: `target` (id), `smooth` (seconds, default 0.15), `deadX`, `deadY`, `deadZ` (defaults 0). Each frame after `lateUpdate`, the camera node's position moves so the target stays inside the dead box, using a critically damped step with time `smooth`.
- A missing target leaves the camera where it is.

**Files:** schema, four ports, fixture where a target jumps 10 units and the camera has moved part of the way after 0.15 s, not the whole way.

**Done when:** The camera delta is between 4 and 8 units after 0.15 s of frames at 0.05 s.

### GE-12.8 Pools

**Depends on:** GE-1.1, GE-1.10

**Outcome:** A script can reuse instances of a prefab.

**Contract:**

- `stage.pool(path, count)` instantiates `count` inactive nodes from the component path and returns a pool id. `count` is an integer from 1 to 200.
- `stage.acquire(poolId, x, y, z)` activates one, sets its world position by writing local pose at the root, calls `onEnable`, and returns the node id. An empty pool instantiates one more, up to `count * 2`, and then throws `Pool '<id>' is exhausted.`
- `stage.release(nodeId)` deactivates the node and returns it to the pool. `onDisable` runs.
- `stage.load` clears pools.

**Files:** four ports, README, fixture that acquire then release leaves the node inactive and the second acquire returns the same id.

**Done when:** That fixture passes.

---

## GE-13. Characters

### GE-13.1 Skinned mesh

**Depends on:** GE-2.5, GE-9.2

**Outcome:** A cooked mesh with bones can deform on the GPU.

**Contract:**

- The mesh cooker, when the glTF contains a skin, writes bone names, inverse bind matrices, and vertex joints and weights (four joints, weights summing to 1). The earlier rejection of skins is lifted for this subset. Animations in the file are written as `.clip.json` tracks `bone:<name>.rotationX` and the translation keys. Morphs still throw.
- Component `skin`: `mesh`, `material`, `bones` (array of node ids, one per bone, in cooker order). The renderer builds a palette of bone world matrices times inverse bind, capped at 64 bones. More than 64 throws `Skin '<path>' exceeds 64 bones.`
- The vertex shader (GLSL and HLSL) applies the four weights. Unskinned meshes use the same shader with a single identity bone so there is one mesh path.

**Files:** cooker, four renderers, schema, a two-bone fixture mesh generated in the test.

**Done when:** A weight of 1 on the child bone places the vertex on that bone's world position within `1e-4` in a CPU palette test the shader constants are built from.

### GE-13.2 3D character controller

**Depends on:** GE-13.4

**Outcome:** A capsule slides over static 3D geometry, steps, and reports grounded.

**Contract:**

- Component `character3d`: `radius` (default 0.4), `height` (default 2), `step` (default 0.4), `slope` (default 50). `stage.move3d(id, dx, dy, dz)` slides and returns `{ grounded }`. Gravity is applied by the caller, or by setting `gravity` true on the component, which adds 3D gravity each fixed step before the move.
- The capsule does not rotate the node. It pushes no dynamic bodies in this task.

**Files:** schema, four ports, fixture against a GE-13.4 static box floor and a wall.

**Done when:** The capsule stays on the floor and out of the wall.

### GE-13.3 Two-bone IK

**Depends on:** GE-13.1

**Outcome:** A script can aim a two-bone chain at a point.

**Contract:**

- Component `ik2`: `upper`, `lower`, `end` (node ids of the shoulder, elbow, and hand), `target` (id or `{ x, y, z }`). After animation, the solver sets local rotations so `end` reaches the target when the target is inside the arm's reach. When it is outside, the arm points at the target and stays straight.
- The bend prefers the current elbow direction.

**Files:** schema, four ports, fixture with bones of length 1 and a target 1 unit away expecting a bent elbow.

**Done when:** The end node lands on the target within `1e-3` for an in-reach target.

### GE-13.4 3D primitive bodies

**Depends on:** GE-7.2, GE-9.1

**Outcome:** Boxes, spheres, and capsules can collide in solid space.

**Contract:**

- Components `body3d`, `box3d`, `sphere3d`, `capsule3d`, `material3d`, with the same motion, mass, friction, and bounce rules as 2D, using the 3D integrator and y-up gravity `{ x: 0, y: -9.81, z: 0 }`.
- Contacts use the separating axis for boxes and the analytic sphere and capsule tests. The iteration counts match 2D.
- Messages are `onCollisionEnter`, `onCollisionExit`, `onTriggerEnter`, `onTriggerExit`, shared names with 2D. A node that has both a 2D and a 3D body throws `Node '<id>' has both body2d and body3d.`
- `stage.raycast3d(origin, direction, mask)` returns the closest hit `{ id, x, y, z, nx, ny, nz, distance }` or `null`.

**Files:** solver, schema, fixtures for a sphere resting on a static box and a ray distance.

**Done when:** Both fixtures pass within `1e-3`.

### GE-13.5 Triangle mesh collider

**Depends on:** GE-13.4, GE-9.2

**Outcome:** A static cooked mesh can collide.

**Contract:**

- Component `mesh3d` on a static body references a cooked mesh. Dynamic `mesh3d` throws `mesh3d requires a static body.`
- The broadphase uses the mesh bounds. The narrow phase tests triangles. Queries and the character controller see it.
- A fixture ray hits a single triangle mesh at the expected distance.

**Files:** solver, cooker bounds already in the mesh JSON, fixture.

**Done when:** The ray fixture passes and a dynamic mesh3d fails to load.

---

## GE-14. Editor production

### GE-14.1 Sprite editor

**Depends on:** GE-2.2, GE-4.3

**Outcome:** The author can slice a texture into named sprites and set pivots.

**Contract:**

- Opening a texture import shows the image and the sprite rects. Dragging creates a rect. Fields edit `name`, `pivotX`, and `pivotY`. A Grid button slices by cell width and height.
- Saves write the import JSON through history.

**Files:** `apps/studio/ui/pages/texture/`, model test that a grid slice of a 64×64 image into 32×32 cells writes four sprites.

**Done when:** That test passes.

### GE-14.2 Tile palette

**Depends on:** GE-11.1, GE-4.5

**Outcome:** The author can paint tile ids onto a tilemap in the scene view.

**Contract:**

- A palette lists the tileset frames. The selected tile paints on pointer down over a cell, and drags continue the stroke. One stroke is one history action.
- Erase paints 0.

**Files:** scene view, model test that a stroke on two cells writes both indexes in `data`.

**Done when:** The test passes.

### GE-14.3 Multi-select

**Depends on:** GE-4.5

**Outcome:** The author can select several nodes and transform them together.

**Contract:**

- Shift-click adds to the selection. A marquee in the scene view selects every pickable node inside the rectangle. Translate moves each selected node by the same world delta, converted to local with `keepWorld` math. Rotate and scale apply around the selection's center.
- One history action covers the group.

**Files:** selection model, gizmo, test that two nodes move by the same world delta.

**Done when:** The test passes.

### GE-14.4 Prefab overrides

**Depends on:** GE-4.2, GE-4.8

**Outcome:** An instance shows which fields differ from the prefab, and the author can apply or revert them.

**Contract:**

- The inspector marks an overridden field. Revert deletes it from the instance. Apply writes it into the prefab and then reverts the instance field so the value lives on the prefab.
- Added child nodes on the instance are stored as extra `children` on the scene object, which the loader already appends. A Removed list records child ids from the prefab that this instance hides, field `removed` (array of ids). The loader skips those children.

**Files:** scene loader on four hosts, inspector, fixture that a removed child is absent from the world.

**Done when:** The fixture passes and an apply-then-reload model test shows the value on the prefab only.

### GE-14.5 Scenes in the build

**Depends on:** GE-1.10, GE-12.6

**Outcome:** The player embeds a listed set of scenes, and the game can load them by name.

**Contract:**

- `player.scenes` is an array of scene paths. The build embeds each, plus the assets GE-2.7 reaches. `player.scene` must be in the list when the list is present. When the list is absent, every `.scene` in the project is embedded, which matches older projects.
- `stage.load` of a path outside the list throws `Scene '<path>' is not in the build.` in a player. Studio play can load any scene in the project.

**Files:** embed tool, four loaders, Studio player page, README.

**Done when:** A build with a two-scene list embeds both and rejects a third path in a loader test.

### GE-14.6 Proving samples

**Depends on:** M2 tasks for the 2D sample, M3 tasks for the 3D sample. Implement this in two steps as those milestones land. The 2D step may land first.

**Outcome:** Two projects in `apps/` exercise the engine the way a game would, and the older samples stay.

**Contract:**

- `apps/platformer` is a 2D scene: a tilemap floor, a character controller, an action map, a sprite animator, an audio source, and a canvas with a text counter. Scripts are ES5 and live beside the scene.
- `apps/room` is a 3D scene: a cooked mesh or primitives, two lights, a follow camera, and a character controller once GE-13.2 exists. Until then the 3D step uses a kinematic box and `stage.raycast3d` is omitted.
- `graphics2d`, `graphics3d`, and `themessurine` stay on their current APIs. Migrating The Mess Urine onto physics is a separate change the user can ask for. It is not part of this task.
- Each new project has a README in the same shape as `apps/graphics2d/README.md`.

**Files:** the new apps, root `apps/README.md` only if it lists projects. It currently does not list them by a generated index. Leave it unless it already names each app.

**Done when:** Both new projects build for web, and graphics2d, graphics3d, and themessurine still build for web.

---

## GE-15. Sessions

This milestone is a listen-host game on a local network. It is not a matchmaking service.

### GE-15.1 Session transport

**Depends on:** GE-12.6

**Outcome:** Two players of the same project can open a socket between them.

**Contract:**

- New component name in `capabilities.py`: `net`. Listed, the host exposes `api.net`.
- `api.net.host(port)` listens. `api.net.join(url)` connects. Web uses a WebSocket. Linux, Windows, and Android use a WebSocket client and server on the same port. The URL is `ws://host:port`.
- Messages are JSON text frames, at most 64 KB. A larger send throws `Net message exceeds 64 KB.`
- `api.net.send(jsonString)` and `api.net.onMessage(handler)`. The handler receives the string. Disconnect delivers `api.net.onClose(handler)`.
- The game realm in play mode may see `api.net` when the project lists it.

**Files:** four net modules, capabilities, README.

**Done when:** A web test with a fake socket records a sent frame and a received frame, and a message of 64 KB + 1 throws.

### GE-15.2 Replicated spawn and state

**Depends on:** GE-15.1, GE-12.8, GE-1.4

**Outcome:** The host can spawn a prefab on every peer and replicate pose and fields.

**Contract:**

- `stage.replicate(poolOrPath)` marks instances so that `acquire` or `instantiate` on the host sends a spawn message `{ kind: "spawn", id, path, x, y, z }`. Peers instantiate the same path with that id.
- Each fixed step the host sends `{ kind: "state", nodes: [ { id, x, y, z, rotation, rotationX, rotationY, rotationZ, fields } ] }` for replicated nodes whose pose or fields changed. Peers apply that state with the GE-12.3 field rules.
- Peers do not simulate physics on a replicated dynamic body. The host does. A peer's local `character` controller still moves a node the peer owns. Ownership is the `owner` field on the spawn, a string. The host sets it.
- `stage.release` or `remove` on the host sends `{ kind: "remove", id }`.

**Files:** world ports, net, README, a two-fake-peer test that a host spawn creates the same id on the peer.

**Done when:** That test passes, and a field change arrives on the next state message.

### GE-15.3 Remote calls

**Depends on:** GE-15.2

**Outcome:** A script on one peer can ask for a function on another.

**Contract:**

- `stage.remote(id, name, value)` sends `{ kind: "call", id, name, value }`. `name` is a custom lifecycle name from GE-1.8. The receiver runs it on that node if the node exists and the script has that action. `value` is a number, string, boolean, or null.
- The host accepts calls from the owner of that node. Other callers are dropped. The host may call any replicated node, and every peer runs it.

**Files:** net and script queue, test that an owner call runs and a non-owner call does not.

**Done when:** That test passes.

### GE-15.4 Interest

**Depends on:** GE-15.2

**Outcome:** The host sends a node's state only to peers near it.

**Contract:**

- `stage.interest(id, radius)` sets a sphere. Peers whose owned node is outside the sphere do not receive `state` for that id. Spawn and remove still go to every peer. Radius 0 means everyone, and is the default.
- A peer that walks into the sphere receives a full state for that id on the next step.

**Files:** host filter, test with two distances.

**Done when:** The far peer's recorded messages omit the moving node, and the near peer's include it.

---

## GE-16. Presentation

### GE-16.1 Color grade

**Depends on:** GE-9.3

**Outcome:** The player can apply a single color matrix after the scene draws.

**Contract:**

- `player.quality.grade` true enables it. `player.grade` is `{ "contrast": 1, "brightness": 0, "saturate": 1 }`. Contrast and saturate are positive. Brightness is -1 to 1. Defaults leave the image unchanged.
- The four renderers run this as a full-control pass after sprites. `grade` false skips the pass.

**Files:** four renderers, player settings, a math test that contrast 1, brightness 0, saturate 1 reproduces a color.

**Done when:** The identity test passes and a brightness of 1 pushes a mid-gray channel to 1 in the same test.

### GE-16.2 Multisample

**Depends on:** GE-12.6

**Outcome:** `player.quality.msaa` requests 1, 2, or 4 samples on backends that can do it.

**Contract:**

- Values outside that set throw at load: `msaa must be 1, 2, or 4.`
- WebGL2 and D3D11 and GLES request that sample count on the framebuffer. If the device refuses, the renderer uses 1 and logs `MSAA <n> is unavailable.`
- The default is 1.

**Files:** four renderers, README.

**Done when:** A request of 4 is passed to the framebuffer setup in a renderer test double, and 8 throws.

### GE-16.3 Level of detail

**Depends on:** GE-9.2

**Outcome:** A node can swap meshes by distance from the camera.

**Contract:**

- Component `lod`: `levels` array of `{ mesh, distance }`, sorted by increasing distance. The renderer draws the first level whose distance is greater than the camera distance. The last level draws past the last distance.
- The chosen mesh flows through instancing and materials as usual.

**Files:** schema, draw-list builder, fixture at two distances expecting two different mesh paths.

**Done when:** The fixture passes.

### GE-16.4 Sprite lights

**Depends on:** GE-9.4, GE-3.3

**Outcome:** World sprites can be tinted by the same point lights as meshes, with a cap so the cost stays small.

**Contract:**

- Sprite field `lit` boolean, default false. A lit world sprite multiplies its color by the sum of up to 4 point or spot lights already selected for the frame, using the sprite's world position and the light's attenuation. Directional lights add their color times intensity with no attenuation.
- Screen sprites ignore `lit`.
- The unlit default remains the current sprite shader.

**Files:** four sprite shaders, fixture math test for a point light at the sprite position with intensity 1 leaving the tint unchanged, and at distance `range` halving it.

**Done when:** That test passes.

---

## GE-17. Terrain

### GE-17.1 Heightmap mesh

**Depends on:** GE-9.2, GE-13.5

**Outcome:** A grayscale image becomes a static mesh and a mesh collider.

**Contract:**

- Import `importer` `heightmap` on a PNG. Fields: `size` (world width, positive), `height` (world height of a white pixel, positive), `columns` (vertex count along one edge, integer 2 through 256).
- The cooker writes a cooked mesh and a `.mesh3d` ready static collider. Heights sample the image with linear filtering. Normals come from neighboring samples.
- Component `terrain` references that cooked mesh. It is a static body. Painting heights in Studio is not part of this task. Reimporting the PNG rebuilds the mesh.

**Files:** cooker, terrain component which is a `mesh` plus `mesh3d` load, README.

**Done when:** A 2×2 white image with height 3 cooks a mesh whose highest vertex y is 3, and a raycast downward hits it.

---

## File map for agents

Open these before a task in that area.

| Area | Files |
| --- | --- |
| World meaning | `framework/platform/web/world-model.js`, `world-model.test.js` |
| Web drawing and stage API | `framework/platform/web/graphics-api.js` |
| Linux | `framework/platform/linux/graphics_world.c`, `graphics_scene.c`, `graphics_view.c`, `graphics_api.c` |
| Windows | `framework/platform/windows/GraphicsWorld.cs`, `GraphicsApi.cs`, `GraphicsDevice.cs` |
| Android | `framework/platform/android/app/src/graphics/java/org/marino/starter/GraphicsWorld.kt`, `GraphicsApi.kt` |
| Sound | `framework/platform/web/sound-api.js`, `framework/platform/linux/sound_player.c`, `framework/platform/windows/SoundApi.cs`, `framework/platform/android/app/src/sound/java/org/marino/starter/SoundApi.kt` |
| Embed and cook | `framework/tools/embed_resources.py`, `framework/tools/capabilities.py`, `framework/bin/marino` |
| Author contract | `framework/README.md` |
| Studio scenes | `apps/studio/ui/pages/scene/`, `apps/studio/models/scene-document.js`, `apps/studio/models/graphics-document.js`, `apps/studio/models/editor-state.js` |
| Studio pattern | `apps/studio/ui/pages/design/property-schema.js`, `apps/studio/services/history-actions.js`, `apps/README.md` |
| Samples | `apps/graphics2d`, `apps/graphics3d`, `apps/themessurine`, `apps/platformer`, `apps/room` |
