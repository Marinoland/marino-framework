import assert from "node:assert/strict";
import test from "node:test";
import { ClipboardApi, readClipboard, writeClipboard } from "./clipboard-api.js";
import {
  assignDragSource,
  checkInterval,
  clampSelection,
  contextItems,
  contextRowIndex,
  createIntervals,
  keepListedName,
  listHidden,
  normalizeContextItems,
  plainKeysActive,
  replaceContextItems,
} from "./host-model.js";
import { WorkspaceApi } from "./workspace-api.js";

const item = (text) => ({ text, message: text, action: { function: `${text}()` } });

test("an empty context click does not reuse the selected row", () => {
  assert.equal(contextRowIndex(-1), -1);
  assert.equal(contextRowIndex(undefined), -1);
  assert.equal(contextRowIndex(2), 2);
});

test("context menu items can be replaced before the menu is shown", () => {
  const holder = { items: [item("Open"), item("Delete")] };
  replaceContextItems(holder, [item("Delete")]);
  assert.deepEqual(contextItems(holder).map((entry) => entry.text), ["Delete"]);
  replaceContextItems(holder, []);
  assert.deepEqual(contextItems(holder), []);
  assert.throws(() => normalizeContextItems([{ text: " " }]), /menu item.text/);
  assert.throws(() => normalizeContextItems("nope"), /array of menu items/);
});

test("drag source follows the row after rows are inserted above it", () => {
  const drag = { from: 1, armed: true };
  assert.equal(assignDragSource(drag, 4, 3), true);
  assert.equal(drag.from, 3);
  const idle = { from: 0, armed: false };
  assert.equal(assignDragSource(idle, 2, 1), false);
  assert.equal(idle.from, 1);
  assert.throws(() => assignDragSource(null, 2, 0), /drag source/);
  assert.throws(() => assignDragSource(drag, 4, 4), /out of range/);
  assert.throws(() => assignDragSource(drag, 4, 1.5), /out of range/);
});

test("selection indexes are clamped and ordered", () => {
  assert.deepEqual(clampSelection(5, 1, 4), { start: 1, end: 4 });
  assert.deepEqual(clampSelection(5, 4, 1), { start: 1, end: 4 });
  assert.deepEqual(clampSelection(3, 10, 2), { start: 2, end: 3 });
  assert.throws(() => clampSelection(3, -1, 1), /zero or greater/);
});

test("plain keys stay on the focused control and leave shortcuts alone", () => {
  assert.equal(plainKeysActive(false, true), true);
  assert.equal(plainKeysActive(true, false), true);
  assert.equal(plainKeysActive(false, false), false);
});

test("workspace names skip dotfiles unless hidden is requested", () => {
  assert.equal(keepListedName(".git", false), false);
  assert.equal(keepListedName(".git", true), true);
  assert.equal(keepListedName("src", false), true);
  assert.equal(keepListedName(".", true), false);
  assert.equal(keepListedName("..", true), false);
  assert.equal(listHidden(undefined), false);
  assert.equal(listHidden(true), true);
  assert.throws(() => listHidden("yes"), /boolean/);
});

test("list rejects a hidden flag that is not a boolean", async () => {
  const api = new WorkspaceApi();
  await assert.rejects(() => api.list("demo", "", "yes"), /boolean/);
});

test("clipboard.write requires a string and read fails without a clipboard", async () => {
  const clipboard = new ClipboardApi();
  await assert.rejects(() => clipboard.write(1), /string/);
  await assert.rejects(() => clipboard.write("secret"), /unavailable/);
  await assert.rejects(() => clipboard.read(), /unavailable/);
});

test("clipboard.write uses the browser clipboard when it exists", async () => {
  const written = [];
  const nav = {
    clipboard: {
      writeText: async (text) => {
        written.push(text);
      },
      readText: async () => "saved",
    },
  };
  await writeClipboard("saved", nav, null);
  assert.deepEqual(written, ["saved"]);
  assert.equal(await readClipboard(nav), "saved");
  const copied = [];
  const doc = {
    body: { append() {} },
    createElement() {
      return {
        value: "",
        style: {},
        setAttribute() {},
        select() {},
        remove() {},
      };
    },
    execCommand() {
      copied.push("copy");
      return true;
    },
    append() {},
  };
  await writeClipboard("fallback", { clipboard: {} }, doc);
  assert.deepEqual(copied, ["copy"]);
});

test("a timer fires, reports a thrown handler, and clear stops it", () => {
  const pending = [];
  const reports = [];
  const clock = createIntervals(
    (fn) => {
      const token = { fn };
      pending.push(token);
      return token;
    },
    (token) => {
      token.cleared = true;
    },
    (message) => reports.push(message),
  );
  let ticks = 0;
  const id = clock.setInterval(() => {
    ticks += 1;
  }, 1000);
  pending[0].fn();
  assert.equal(ticks, 1);
  const bad = clock.setInterval(() => {
    throw new Error("boom");
  }, 100);
  pending[1].fn();
  assert.deepEqual(reports, ["boom"]);
  clock.clearInterval(id);
  assert.equal(pending[0].cleared, true);
  clock.clearInterval(id);
  assert.throws(() => clock.setInterval(() => {}, 50), /100 or more/);
  assert.throws(() => checkInterval("nope", 100), /function/);
  assert.equal(bad > id, true);
});
