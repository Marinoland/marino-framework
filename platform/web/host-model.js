/* Shared decisions for list drag, context menus, hidden names, plain keys,
 * and repeating timers. Hosts call these so the rules stay in one place. */

export function keepListedName(name, hidden) {
  if (name === "." || name === "..") return false;
  if (hidden === true) return true;
  return typeof name === "string" && name.length > 0 && !name.startsWith(".");
}

export function listHidden(hidden) {
  if (hidden === undefined) return false;
  if (typeof hidden !== "boolean") {
    throw new Error("list hidden must be a boolean.");
  }
  return hidden;
}

function menuText(value, name) {
  if (typeof value !== "string" || value.trim() === "") {
    throw new Error(`${name} must be a non-empty string.`);
  }
  return value;
}

/* An empty array hides the menu. A submenu still needs at least one item. */
export function normalizeContextItems(items) {
  if (!Array.isArray(items)) {
    throw new Error("setContextMenu requires an array of menu items.");
  }
  const groups = new Map();
  function visit(list, nested) {
    if (nested && list.length === 0) {
      throw new Error("menu.items must contain at least one item.");
    }
    list.forEach((item) => {
      if (item === null || typeof item !== "object" || Array.isArray(item)) {
        throw new Error("menu item must be an object.");
      }
      menuText(item.text, "menu item.text");
      if (item.items !== undefined) {
        if (item.action !== undefined || item.group !== undefined) {
          throw new Error("A submenu cannot have an action or a group.");
        }
        if (item.message !== undefined) menuText(item.message, "menu item.message");
        if (!Array.isArray(item.items)) {
          throw new Error("menu.items must contain at least one item.");
        }
        visit(item.items, true);
        return;
      }
      menuText(item.message, "menu item.message");
      if (item.action !== undefined) {
        if (item.action === null || typeof item.action !== "object" ||
            Array.isArray(item.action)) {
          throw new Error("menu action must specify a function.");
        }
        menuText(item.action.function, "menu action.function");
      }
      if (item.group !== undefined) {
        const group = menuText(item.group, "menu item.group");
        const seen = groups.get(group) ?? new Set();
        if (seen.has(item.text)) {
          throw new Error(`Menu group '${group}' repeats '${item.text}'.`);
        }
        seen.add(item.text);
        groups.set(group, seen);
      }
    });
  }
  visit(items, false);
  return items;
}

export function contextItems(holder) {
  return holder && Array.isArray(holder.items) ? holder.items : [];
}

export function replaceContextItems(holder, items) {
  const normalized = normalizeContextItems(items);
  holder.items = normalized;
  return normalized;
}

/* Updates the drag's from index. Returns true when the source mark should show. */
export function assignDragSource(drag, rowCount, index) {
  if (!drag) {
    throw new Error("Control does not expose a drag source.");
  }
  if (!Number.isInteger(index) || index < 0 || index >= rowCount) {
    throw new Error("Drag source index is out of range.");
  }
  drag.from = index;
  return drag.armed === true;
}

/* Right-click on empty space is -1, never the row that was selected before. */
export function contextRowIndex(rowIndex) {
  return Number.isInteger(rowIndex) && rowIndex >= 0 ? rowIndex : -1;
}

export function clampSelection(length, start, end) {
  if (!Number.isInteger(start) || !Number.isInteger(end) || start < 0 || end < 0) {
    throw new Error("Selection indexes must be zero or greater.");
  }
  const size = Number.isInteger(length) && length > 0 ? length : 0;
  let from = Math.min(start, size);
  let to = Math.min(end, size);
  if (to < from) {
    const swap = from;
    from = to;
    to = swap;
  }
  return { start: from, end: to };
}

export function plainKeysActive(viKeys, controlPlain) {
  return viKeys === true || controlPlain === true;
}

export function checkInterval(handler, milliseconds) {
  if (typeof handler !== "function") {
    throw new Error("setInterval requires a function.");
  }
  if (!Number.isInteger(milliseconds) || milliseconds < 100) {
    throw new Error("setInterval requires a millisecond count of 100 or more.");
  }
}

export function createIntervals(schedule, clear, report) {
  const intervals = new Map();
  let next = 1;
  return {
    setInterval(handler, milliseconds) {
      checkInterval(handler, milliseconds);
      const id = next;
      next += 1;
      const token = schedule(() => {
        try {
          handler();
        } catch (error) {
          const message = error && error.message ? error.message : String(error);
          report(message);
        }
      }, milliseconds);
      intervals.set(id, token);
      return id;
    },
    clearInterval(id) {
      if (!intervals.has(id)) return;
      clear(intervals.get(id));
      intervals.delete(id);
    },
  };
}
