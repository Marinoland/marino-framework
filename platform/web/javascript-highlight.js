// Token rules match the Linux, Windows, and Android highlighters.
const KEYWORDS = new Set([
  "async", "await", "break", "case", "catch", "class", "const", "continue",
  "debugger", "default", "delete", "do", "else", "export", "extends", "false",
  "finally", "for", "function", "if", "import", "in", "instanceof", "let",
  "new", "null", "of", "return", "static", "super", "switch", "this", "throw",
  "true", "try", "typeof", "undefined", "var", "void", "while", "with", "yield",
]);

const PREFIX_KEYWORDS = new Set([
  "await", "case", "delete", "do", "else", "in", "instanceof", "new", "of",
  "return", "throw", "typeof", "void", "yield",
]);

function isIdentStart(character) {
  return (character >= "A" && character <= "Z") ||
    (character >= "a" && character <= "z") ||
    character === "_" || character === "$" || character > "\u007f";
}

function isIdentPart(character) {
  return isIdentStart(character) || (character >= "0" && character <= "9");
}

function isDigit(character) {
  return character >= "0" && character <= "9";
}

function isHex(character) {
  return isDigit(character) ||
    (character >= "a" && character <= "f") ||
    (character >= "A" && character <= "F");
}

function isRegexFlag(character) {
  return (character >= "a" && character <= "z") ||
    (character >= "A" && character <= "Z");
}

function readNumber(text, index) {
  const length = text.length;
  let cursor = index;
  if (text[cursor] === "0" && (text[cursor + 1] === "x" || text[cursor + 1] === "X")) {
    cursor += 2;
    while (cursor < length && isHex(text[cursor])) cursor += 1;
    return cursor;
  }
  if (text[cursor] === "0" &&
      (text[cursor + 1] === "b" || text[cursor + 1] === "B" ||
       text[cursor + 1] === "o" || text[cursor + 1] === "O")) {
    cursor += 2;
    while (cursor < length && isHex(text[cursor])) cursor += 1;
    return cursor;
  }
  if (text[cursor] === ".") cursor += 1;
  while (cursor < length && isDigit(text[cursor])) cursor += 1;
  if (text[cursor] === "." && isDigit(text[cursor + 1])) {
    cursor += 1;
    while (cursor < length && isDigit(text[cursor])) cursor += 1;
  }
  if (text[cursor] === "e" || text[cursor] === "E") {
    let exponent = cursor + 1;
    if (text[exponent] === "+" || text[exponent] === "-") exponent += 1;
    if (isDigit(text[exponent])) {
      cursor = exponent;
      while (cursor < length && isDigit(text[cursor])) cursor += 1;
    }
  }
  return cursor;
}

function readRegex(text, index) {
  const length = text.length;
  let cursor = index + 1;
  if (cursor >= length || text[cursor] === "\n") return -1;
  while (cursor < length) {
    const character = text[cursor];
    if (character === "\n") return -1;
    if (character === "\\") {
      cursor += cursor + 1 < length ? 2 : 1;
      continue;
    }
    if (character === "[") {
      cursor += 1;
      while (cursor < length && text[cursor] !== "]" && text[cursor] !== "\n") {
        cursor += text[cursor] === "\\" && cursor + 1 < length ? 2 : 1;
      }
      if (text[cursor] !== "]") return -1;
      cursor += 1;
      continue;
    }
    if (character === "/") {
      cursor += 1;
      while (cursor < length && isRegexFlag(text[cursor])) cursor += 1;
      return cursor;
    }
    cursor += 1;
  }
  return -1;
}

export function tokenizeJavascript(text) {
  const tokens = [];
  const length = text.length;
  let index = 0;
  let previous = "start";
  while (index < length) {
    const character = text[index];
    if (character === " " || character === "\t" || character === "\n" ||
        character === "\r" || character === "\f") {
      index += 1;
      continue;
    }
    if (character === "/" && text[index + 1] === "/") {
      const start = index;
      index += 2;
      while (index < length && text[index] !== "\n") index += 1;
      tokens.push({ start, end: index, kind: "comment" });
      continue;
    }
    if (character === "/" && text[index + 1] === "*") {
      const start = index;
      index += 2;
      while (index < length && !(text[index] === "*" && text[index + 1] === "/")) {
        index += 1;
      }
      if (index < length) index += 2;
      tokens.push({ start, end: index, kind: "comment" });
      continue;
    }
    if (character === "'" || character === "\"" || character === "`") {
      const quote = character;
      const start = index;
      index += 1;
      while (index < length) {
        if (text[index] === "\\") {
          index += index + 1 < length ? 2 : 1;
          continue;
        }
        if (text[index] === quote) {
          index += 1;
          break;
        }
        if (quote !== "`" && text[index] === "\n") break;
        index += 1;
      }
      tokens.push({ start, end: index, kind: "string" });
      previous = "other";
      continue;
    }
    if (character === "/" && (previous === "start" || previous === "prefix")) {
      const end = readRegex(text, index);
      if (end > index) {
        tokens.push({ start: index, end, kind: "string" });
        index = end;
        previous = "other";
        continue;
      }
    }
    if (isDigit(character) || (character === "." && isDigit(text[index + 1]))) {
      const start = index;
      index = readNumber(text, index);
      tokens.push({ start, end: index, kind: "number" });
      previous = "other";
      continue;
    }
    if (isIdentStart(character)) {
      const start = index;
      index += 1;
      while (index < length && isIdentPart(text[index])) index += 1;
      const word = text.slice(start, index);
      if (KEYWORDS.has(word)) {
        tokens.push({ start, end: index, kind: "keyword" });
        previous = PREFIX_KEYWORDS.has(word) ? "prefix" : "other";
      } else {
        previous = "other";
      }
      continue;
    }
    const operator = character;
    const doubled = (operator === "+" || operator === "-") && text[index - 1] === operator;
    index += 1;
    previous = doubled || operator === ")" || operator === "]" ||
      operator === "}" || operator === "."
      ? "other"
      : "prefix";
  }
  return tokens;
}

function escapeHtml(text) {
  return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
}

export function javascriptSyntaxError(text) {
  if (!text) return null;
  let message;
  try {
    new Function(text);
    return null;
  } catch (error) {
    message = error && error.message ? String(error.message) : "Syntax error";
  }
  const lines = text.split("\n");
  let prefix = "";
  let line = lines.length;
  for (let index = 0; index < lines.length; index += 1) {
    prefix += index ? `\n${lines[index]}` : lines[index];
    try {
      new Function(prefix);
    } catch (error) {
      if (error && error.message === message) {
        line = index + 1;
        break;
      }
    }
  }
  const current = lines[line - 1] || "";
  const head = lines.slice(0, line - 1).join("\n");
  const lead = line === 1 ? "" : `${head}\n`;
  let column = 0;
  const limit = Math.min(current.length, 400);
  for (let index = 0; index <= limit; index += 1) {
    try {
      new Function(lead + current.slice(0, index));
    } catch (error) {
      if (error && error.message === message) {
        column = Math.max(1, index);
        break;
      }
    }
  }
  return { line, column, message };
}

export function javascriptErrorDescription(issue) {
  if (!issue) return "";
  let message = issue.message || "Syntax error";
  if (message.startsWith("SyntaxError: ")) message = message.slice("SyntaxError: ".length);
  if (message.startsWith("Line ")) return message;
  if (issue.line > 0 && issue.column > 0) {
    return `Line ${issue.line}, column ${issue.column}: ${message}`;
  }
  if (issue.line > 0) return `Line ${issue.line}: ${message}`;
  return message;
}

function lineSpan(text, line, column) {
  let current = 1;
  let start = 0;
  for (let index = 0; index <= text.length; index += 1) {
    if (index === text.length || text[index] === "\n") {
      if (current === line) {
        let from = start;
        if (column > 1) from = Math.min(index, start + column - 1);
        if (from >= index && index > start) from = index - 1;
        return from < index ? { start: from, end: index } : null;
      }
      start = index + 1;
      current += 1;
    }
  }
  return null;
}

function appendVisible(html, text, from, to, kind, inError) {
  const classes = [];
  if (kind) classes.push(`tok-${kind}`);
  if (inError) classes.push("tok-error");
  let index = from;
  while (index < to) {
    const mark = text[index];
    if (mark === " " || mark === "\t") {
      let end = index + 1;
      if (mark === " ") {
        while (end < to && text[end] === " ") end += 1;
      }
      const name = mark === " " ? "tok-space" : "tok-tab";
      html.push(`<span class="${classes.concat(name).join(" ")}">${text.slice(index, end)}</span>`);
      index = end;
      continue;
    }
    let end = index + 1;
    while (end < to && text[end] !== " " && text[end] !== "\t") end += 1;
    const piece = escapeHtml(text.slice(index, end));
    html.push(classes.length
      ? `<span class="${classes.join(" ")}">${piece}</span>`
      : piece);
    index = end;
  }
}

function appendStyled(html, text, from, to, kind, errorStart, errorEnd) {
  let cursor = from;
  while (cursor < to) {
    let next = to;
    let inError = false;
    if (errorEnd > errorStart && cursor < errorEnd && to > errorStart) {
      if (cursor < errorStart) next = Math.min(to, errorStart);
      else {
        next = Math.min(to, errorEnd);
        inError = true;
      }
    }
    appendVisible(html, text, cursor, next, kind, inError);
    cursor = next;
  }
}

export function renderJavascriptHighlight(text, error) {
  const tokens = tokenizeJavascript(text);
  const html = [];
  let cursor = 0;
  const errorStart = error ? error.start : -1;
  const errorEnd = error ? error.end : -1;
  tokens.forEach((token) => {
    appendStyled(html, text, cursor, token.start, "", errorStart, errorEnd);
    appendStyled(html, text, token.start, token.end, token.kind, errorStart, errorEnd);
    cursor = token.end;
  });
  appendStyled(html, text, cursor, text.length, "", errorStart, errorEnd);
  let rendered = html.join("");
  if (!rendered.endsWith("\n")) rendered += "\n";
  return rendered;
}

export function editorHighlight(text, language) {
  const source = text == null ? "" : String(text);
  if (language === "text") {
    const plain = [];
    appendVisible(plain, source, 0, source.length, "", false);
    let html = plain.join("");
    if (!html.endsWith("\n")) html += "\n";
    return { html, error: "" };
  }
  const issue = javascriptSyntaxError(source);
  const range = issue ? lineSpan(source, issue.line, issue.column) : null;
  return {
    html: renderJavascriptHighlight(source, range),
    error: javascriptErrorDescription(issue),
  };
}

function gcd(left, right) {
  let a = left;
  let b = right;
  while (b !== 0) {
    const next = a % b;
    a = b;
    b = next;
  }
  return a < 0 ? -a : a;
}

// Indent rules match the Linux, Windows, and Android editors.
let indentConfigured = false;
let indentTabs = false;
let indentSpaces = 2;

export function configureJavascriptIndent(useTabs, spaces) {
  const count = Number(spaces);
  if (count < 1) indentSpaces = 1;
  else if (count > 8) indentSpaces = 8;
  else indentSpaces = count;
  indentConfigured = true;
  indentTabs = !!useTabs;
}

export function javascriptIndentUnit(text) {
  if (indentConfigured) return indentTabs ? "\t" : " ".repeat(indentSpaces);
  let tabs = 0;
  const spaces = [];
  const lines = text.split("\n");
  for (let line of lines) {
    if (line.endsWith("\r")) line = line.slice(0, -1);
    if (line.length === 0) continue;
    if (line[0] === "\t") {
      let count = 0;
      while (count < line.length && line[count] === "\t") count += 1;
      if (count < line.length && line[count] !== " ") tabs += 1;
      continue;
    }
    if (line[0] === " ") {
      let count = 0;
      while (count < line.length && line[count] === " ") count += 1;
      if (count > 0 && count < line.length && line[count] !== "\t") spaces.push(count);
    }
  }
  if (tabs > spaces.length) return "\t";
  if (spaces.length === 0) return "  ";
  let width = spaces[0];
  for (let index = 1; index < spaces.length; index += 1) {
    width = gcd(width, spaces[index]);
  }
  if (width < 2) return "  ";
  return " ".repeat(width);
}

function lineStartAt(text, index) {
  let cursor = index;
  while (cursor > 0 && text[cursor - 1] !== "\n") cursor -= 1;
  return cursor;
}

function lineEndAt(text, index) {
  let cursor = index;
  while (cursor < text.length && text[cursor] !== "\n") cursor += 1;
  return cursor;
}

function isIndentChar(character) {
  return character === " " || character === "\t";
}

function leadingWhitespace(text, start, limit) {
  let cursor = start;
  while (cursor < limit && isIndentChar(text[cursor])) cursor += 1;
  return text.slice(start, cursor).replace(/\r/g, "");
}

function lineIndent(text, lineStart, cursor) {
  const contentEnd = lineEndAt(text, lineStart);
  const indent = leadingWhitespace(text, lineStart, contentEnd);
  if (cursor < lineStart + indent.length) {
    return text.slice(lineStart, cursor).replace(/\r/g, "");
  }
  return indent;
}

function analyzeLine(text, cursor) {
  const start = lineStartAt(text, cursor);
  const end = lineEndAt(text, cursor);
  let inBlock = false;
  let quote = "";
  let last = "";
  let first = "";
  for (let index = 0; index < end;) {
    const character = text[index];
    const next = index + 1 < text.length ? text[index + 1] : "";
    if (inBlock) {
      if (character === "*" && next === "/") {
        inBlock = false;
        index += 2;
        continue;
      }
      index += 1;
      continue;
    }
    if (quote) {
      if (character === "\\") {
        index += 2;
        continue;
      }
      if (character === "\n" && quote !== "`") {
        quote = "";
        index += 1;
        continue;
      }
      if (character === quote) {
        quote = "";
        index += 1;
        continue;
      }
      index += 1;
      continue;
    }
    if (character === "/" && next === "*") {
      inBlock = true;
      index += 2;
      continue;
    }
    if (character === "/" && next === "/") {
      if (index >= start) break;
      while (index < end && text[index] !== "\n") index += 1;
      continue;
    }
    if (character === "\"" || character === "'" || character === "`") {
      quote = character;
      index += 1;
      continue;
    }
    if (index >= cursor) {
      if (!first && character !== " " && character !== "\t" && character !== "\r") {
        first = character;
      }
      index += 1;
      continue;
    }
    if (index >= start && character !== " " && character !== "\t" && character !== "\r") {
      last = character;
    }
    index += 1;
  }
  return { start, end, last, first };
}

function indentEdit(start, end, insert, caret) {
  return { start, end, insert, caret };
}

function opensBlock(character) {
  return character === "{" || character === "(" || character === "[";
}

function closesBlock(open, close) {
  return (open === "{" && close === "}") ||
    (open === "(" && close === ")") ||
    (open === "[" && close === "]");
}

function oneLess(indent, unit) {
  if (indent.endsWith(unit)) return indent.slice(0, -unit.length);
  let result = indent;
  let removed = 0;
  const limit = unit === "\t" ? 1 : unit.length;
  const piece = unit === "\t" ? "\t" : " ";
  while (removed < limit && result.endsWith(piece)) {
    result = result.slice(0, -1);
    removed += 1;
  }
  return result;
}

export function javascriptIndentEnter(text, selStart, selEnd) {
  const from = Math.min(selStart, selEnd);
  const to = Math.max(selStart, selEnd);
  const base = text.slice(0, from) + text.slice(to);
  const info = analyzeLine(base, from);
  const full = leadingWhitespace(base, info.start, info.end);
  const indentEnd = info.start + full.length;
  let replaceEnd = to;
  if (from === to && from < indentEnd) replaceEnd = indentEnd;
  const indent = from < indentEnd ? full : lineIndent(base, info.start, from);
  const unit = javascriptIndentUnit(base);
  const extra = opensBlock(info.last) ? unit : "";
  if (closesBlock(info.last, info.first)) {
    const insert = `\n${indent}${extra}\n${indent}`;
    return indentEdit(from, replaceEnd, insert, from + 1 + indent.length + extra.length);
  }
  const insert = `\n${indent}${extra}`;
  return indentEdit(from, replaceEnd, insert, from + insert.length);
}

export function javascriptIndentClose(text, selStart, selEnd, character) {
  if (selStart !== selEnd) return null;
  if (character !== "}" && character !== "]" && character !== ")") return null;
  const start = lineStartAt(text, selStart);
  const before = text.slice(start, selStart).replace(/\r/g, "");
  if (![...before].every(isIndentChar)) return null;
  if (before.length === 0) return null;
  const indent = oneLess(before, javascriptIndentUnit(text));
  if (indent === before) return null;
  return indentEdit(start, selStart, indent + character, start + indent.length + 1);
}

export function javascriptIndentBackspace(text, selStart, selEnd) {
  if (selStart !== selEnd || selStart === 0) return null;
  const start = lineStartAt(text, selStart);
  const before = text.slice(start, selStart);
  if (![...before].every((character) => isIndentChar(character) || character === "\r")) {
    return null;
  }
  const clean = before.replace(/\r/g, "");
  const unit = javascriptIndentUnit(text);
  if (!clean.endsWith(unit)) return null;
  return indentEdit(selStart - unit.length, selStart, "", selStart - unit.length);
}

function indentOneLine(line, unit, shift) {
  const carriage = line.endsWith("\r") ? "\r" : "";
  const raw = carriage ? line.slice(0, -1) : line;
  let width = 0;
  while (width < raw.length && isIndentChar(raw[width])) width += 1;
  const leading = raw.slice(0, width);
  if (!shift) return unit + raw + carriage;
  const next = oneLess(leading, unit);
  return next + raw.slice(width) + carriage;
}

function mapIndentCaret(blockStart, parts, nextParts, position, shift) {
  let oldIndex = blockStart;
  let newIndex = 0;
  for (let index = 0; index < parts.length; index += 1) {
    const line = parts[index];
    const next = nextParts[index];
    const lineEnd = oldIndex + line.length;
    if (position <= lineEnd) {
      const column = position - oldIndex;
      if (!shift) return blockStart + newIndex + column + (next.length - line.length);
      const removed = line.length - next.length;
      return blockStart + newIndex + Math.max(0, column - removed);
    }
    oldIndex = lineEnd + 1;
    newIndex += next.length + 1;
  }
  return blockStart + newIndex;
}

export function javascriptIndentTab(text, selStart, selEnd, shift) {
  const from = Math.min(selStart, selEnd);
  const to = Math.max(selStart, selEnd);
  const unit = javascriptIndentUnit(text);
  if (from === to) {
    if (!shift) return indentEdit(from, to, unit, from + unit.length);
    const start = lineStartAt(text, from);
    const end = lineEndAt(text, from);
    const line = text.slice(start, end);
    const next = indentOneLine(line, unit, true);
    if (next === line) return indentEdit(from, from, "", from);
    const removed = line.length - next.length;
    return indentEdit(start, end, next, Math.max(start, from - removed));
  }
  const blockStart = lineStartAt(text, from);
  let blockEnd = lineEndAt(text, to);
  if (to > from && to === lineStartAt(text, to)) blockEnd = to - 1;
  if (blockEnd < blockStart) return indentEdit(from, from, "", from);
  const chunk = text.slice(blockStart, blockEnd);
  const parts = chunk.split("\n");
  const nextParts = parts.map((line) => indentOneLine(line, unit, shift));
  return indentEdit(
    blockStart,
    blockEnd,
    nextParts.join("\n"),
    mapIndentCaret(blockStart, parts, nextParts, to, shift),
  );
}

function applyIndentEdit(textarea, change) {
  const current = textarea.value.slice(change.start, change.end);
  if (current !== change.insert) {
    textarea.setRangeText(change.insert, change.start, change.end, "end");
  }
  const caret = Math.max(0, Math.min(change.caret, textarea.value.length));
  textarea.setSelectionRange(caret, caret);
}

function syncEditorChrome(editor, textarea, highlight) {
  const gutter = editor.querySelector(".code-gutter-rows");
  const measure = editor.querySelector(".code-measure");
  if (!gutter || !measure) return;
  const lines = textarea.value.split("\n");
  const digits = Math.max(2, String(lines.length).length);
  editor.style.setProperty("--gutter-ch", String(digits + 1.4));
  while (gutter.childElementCount < lines.length) gutter.append(document.createElement("div"));
  while (measure.childElementCount < lines.length) measure.append(document.createElement("div"));
  while (gutter.childElementCount > lines.length) gutter.lastElementChild.remove();
  while (measure.childElementCount > lines.length) measure.lastElementChild.remove();
  const style = getComputedStyle(textarea);
  const left = parseFloat(style.paddingLeft) || 0;
  const right = parseFloat(style.paddingRight) || 0;
  const width = Math.max(1, textarea.clientWidth - left - right);
  measure.style.width = `${width}px`;
  for (let index = 0; index < lines.length; index += 1) {
    const label = String(index + 1);
    const row = gutter.children[index];
    if (row.textContent !== label) row.textContent = label;
    const sample = lines[index].length ? lines[index] : " ";
    const cell = measure.children[index];
    if (cell.textContent !== sample) cell.textContent = sample;
  }
  if (width < 2) {
    gutter.style.transform = `translateY(${-textarea.scrollTop}px)`;
    highlight.scrollTop = textarea.scrollTop;
    highlight.scrollLeft = textarea.scrollLeft;
    return;
  }
  let fallback = parseFloat(style.lineHeight);
  if (!Number.isFinite(fallback) || fallback <= 0) {
    const fontSize = parseFloat(style.fontSize);
    fallback = (Number.isFinite(fontSize) ? fontSize : 16) * 1.45;
  }
  for (let index = 0; index < lines.length; index += 1) {
    const height = measure.children[index].offsetHeight || fallback;
    gutter.children[index].style.height = `${height}px`;
  }
  gutter.style.transform = `translateY(${-textarea.scrollTop}px)`;
  highlight.scrollTop = textarea.scrollTop;
  highlight.scrollLeft = textarea.scrollLeft;
}

export function mountJavascriptEditor(textarea) {
  const stack = document.createElement("div");
  stack.className = "code-stack";
  const editor = document.createElement("div");
  editor.className = "code-editor";
  const gutter = document.createElement("div");
  gutter.className = "code-gutter";
  gutter.setAttribute("aria-hidden", "true");
  const rows = document.createElement("div");
  rows.className = "code-gutter-rows";
  gutter.append(rows);
  const highlight = document.createElement("pre");
  highlight.className = "code-highlight";
  highlight.setAttribute("aria-hidden", "true");
  const measure = document.createElement("div");
  measure.className = "code-measure";
  measure.setAttribute("aria-hidden", "true");
  const error = document.createElement("div");
  error.className = "code-error";
  error.setAttribute("role", "status");
  editor.append(highlight, textarea, measure, gutter);
  stack.append(editor, error);
  textarea.spellcheck = false;
  textarea.autocomplete = "off";
  textarea.autocapitalize = "off";
  textarea.setAttribute("autocorrect", "off");
  textarea.wrap = "soft";
  const paint = () => {
    const view = editorHighlight(textarea.value, textarea.highlightLanguage || "javascript");
    highlight.innerHTML = view.html;
    error.textContent = view.error;
    highlight.scrollTop = textarea.scrollTop;
    highlight.scrollLeft = textarea.scrollLeft;
  };
  const placeGutter = () => syncEditorChrome(editor, textarea, highlight);
  textarea.addEventListener("scroll", placeGutter);
  if (typeof ResizeObserver === "function") {
    const observer = new ResizeObserver(placeGutter);
    observer.observe(editor);
  }
  textarea.addEventListener("keydown", (event) => {
    if (textarea.readOnly || event.isComposing) return;
    if (event.ctrlKey || event.altKey || event.metaKey) return;
    const start = textarea.selectionStart;
    const end = textarea.selectionEnd;
    let change = null;
    if (event.key === "Enter") {
      change = javascriptIndentEnter(textarea.value, start, end);
    } else if (event.key === "Tab") {
      change = javascriptIndentTab(textarea.value, start, end, event.shiftKey);
    } else if (event.key === "Backspace") {
      change = javascriptIndentBackspace(textarea.value, start, end);
    } else if (event.key === "}" || event.key === "]" || event.key === ")") {
      change = javascriptIndentClose(textarea.value, start, end, event.key);
    }
    if (change === null) return;
    event.preventDefault();
    applyIndentEdit(textarea, change);
  });
  const show = () => {
    paint();
    syncEditorChrome(editor, textarea, highlight);
  };
  textarea.addEventListener("input", show);
  textarea.refreshHighlight = show;
  show();
  return stack;
}
