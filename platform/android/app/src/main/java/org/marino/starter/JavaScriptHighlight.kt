package org.marino.starter

import android.graphics.Color
import android.text.Editable
import android.text.Spannable
import android.text.style.ForegroundColorSpan
import android.text.style.UnderlineSpan
import android.view.KeyEvent
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputConnectionWrapper
import android.widget.EditText
import kotlin.math.pow
import org.mozilla.javascript.Context
import org.mozilla.javascript.EvaluatorException

// Token rules match the web, Linux, and Windows highlighters.
internal object JavaScriptHighlight {
    private enum class Kind { COMMENT, STRING, KEYWORD, NUMBER }

    private class Token(val start: Int, val end: Int, val kind: Kind)

    class SyntaxIssue(val line: Int, val column: Int, val message: String)

    private class ColorSpan(color: Int) : ForegroundColorSpan(color)

    private class ErrorSpan : UnderlineSpan()

    private val scriptSuffix = Regex("""\s*\([^)]*#\d+\)\s*$""")

    private val keywords = hashSetOf(
        "async", "await", "break", "case", "catch", "class", "const", "continue",
        "debugger", "default", "delete", "do", "else", "export", "extends", "false",
        "finally", "for", "function", "if", "import", "in", "instanceof", "let",
        "new", "null", "of", "return", "static", "super", "switch", "this", "throw",
        "true", "try", "typeof", "undefined", "var", "void", "while", "with", "yield"
    )

    private val prefixKeywords = hashSetOf(
        "await", "case", "delete", "do", "else", "in", "instanceof", "new", "of",
        "return", "throw", "typeof", "void", "yield"
    )

    fun check(source: String): SyntaxIssue? {
        if (source.isEmpty()) return null
        val existing = Context.getCurrentContext()
        val context = existing ?: enterJavaScript()
        try {
            context.compileString(source, "script", 1, null)
            return null
        } catch (error: EvaluatorException) {
            var message = (error.message ?: "syntax error").replace(scriptSuffix, "")
            if (message.isEmpty()) message = "syntax error"
            val column = if (error.columnNumber() < 0) 0 else error.columnNumber()
            val line = if (error.lineNumber() < 0) 0 else error.lineNumber()
            return SyntaxIssue(line, column, message)
        } finally {
            if (existing == null) Context.exit()
        }
    }

    fun describe(issue: SyntaxIssue?): String {
        if (issue == null) return ""
        var message = issue.message
        if (message.startsWith("SyntaxError: ")) {
            message = message.removePrefix("SyntaxError: ")
        }
        if (message.startsWith("Line ")) return message
        if (issue.line > 0 && issue.column > 0) {
            return "Line ${issue.line}, column ${issue.column}: $message"
        }
        if (issue.line > 0) return "Line ${issue.line}: $message"
        return message
    }

    fun apply(edit: EditText, text: Editable, issue: SyntaxIssue? = null) {
        val dark = luminance(edit.currentTextColor) > 0.6
        for (span in text.getSpans(0, text.length, ColorSpan::class.java)) {
            text.removeSpan(span)
        }
        for (token in tokenize(text.toString())) {
            text.setSpan(
                ColorSpan(tokenColor(token.kind, dark)),
                token.start,
                token.end,
                Spannable.SPAN_EXCLUSIVE_EXCLUSIVE
            )
        }
        for (span in text.getSpans(0, text.length, ErrorSpan::class.java)) {
            text.removeSpan(span)
        }
        val range = if (issue == null) null else errorRange(text.toString(), issue.line, issue.column)
        if (range != null) {
            text.setSpan(
                ErrorSpan(),
                range.first,
                range.second,
                Spannable.SPAN_EXCLUSIVE_EXCLUSIVE
            )
        }
    }

    private fun errorRange(text: String, line: Int, column: Int): Pair<Int, Int>? {
        if (line <= 0 || text.isEmpty()) return null
        var current = 1
        var start = 0
        var index = 0
        while (index <= text.length) {
            if (index == text.length || text[index] == '\n') {
                if (current == line) {
                    var from = start
                    if (column > 1) from = minOf(index, start + column - 1)
                    if (from >= index && index > start) from = index - 1
                    return if (from < index) from to index else null
                }
                start = index + 1
                current += 1
            }
            index += 1
        }
        return null
    }

    private fun tokenize(text: String): List<Token> {
        val tokens = ArrayList<Token>()
        val length = text.length
        var index = 0
        var previous = "start"
        while (index < length) {
            val character = text[index]
            if (character == ' ' || character == '\t' || character == '\n' ||
                character == '\r' || character == '\u000c'
            ) {
                index += 1
                continue
            }
            if (character == '/' && index + 1 < length && text[index + 1] == '/') {
                val start = index
                index += 2
                while (index < length && text[index] != '\n') index += 1
                tokens.add(Token(start, index, Kind.COMMENT))
                continue
            }
            if (character == '/' && index + 1 < length && text[index + 1] == '*') {
                val start = index
                index += 2
                while (index < length &&
                    !(text[index] == '*' && index + 1 < length && text[index + 1] == '/')
                ) {
                    index += 1
                }
                if (index < length) index += 2
                tokens.add(Token(start, index, Kind.COMMENT))
                continue
            }
            if (character == '\'' || character == '"' || character == '`') {
                val quote = character
                val start = index
                index += 1
                while (index < length) {
                    if (text[index] == '\\') {
                        index += if (index + 1 < length) 2 else 1
                        continue
                    }
                    if (text[index] == quote) {
                        index += 1
                        break
                    }
                    if (quote != '`' && text[index] == '\n') break
                    index += 1
                }
                tokens.add(Token(start, index, Kind.STRING))
                previous = "other"
                continue
            }
            if (character == '/' && (previous == "start" || previous == "prefix")) {
                val end = readRegex(text, index)
                if (end > index) {
                    tokens.add(Token(index, end, Kind.STRING))
                    index = end
                    previous = "other"
                    continue
                }
            }
            if (isDigit(character) ||
                (character == '.' && index + 1 < length && isDigit(text[index + 1]))
            ) {
                val start = index
                index = readNumber(text, index)
                tokens.add(Token(start, index, Kind.NUMBER))
                previous = "other"
                continue
            }
            if (isIdentStart(character)) {
                val start = index
                index += 1
                while (index < length && isIdentPart(text[index])) index += 1
                val word = text.substring(start, index)
                if (keywords.contains(word)) {
                    tokens.add(Token(start, index, Kind.KEYWORD))
                    previous = if (prefixKeywords.contains(word)) "prefix" else "other"
                } else {
                    previous = "other"
                }
                continue
            }
            val operator = character
            val doubled = (operator == '+' || operator == '-') &&
                index > 0 && text[index - 1] == operator
            index += 1
            previous = if (doubled || operator == ')' || operator == ']' ||
                operator == '}' || operator == '.'
            ) "other" else "prefix"
        }
        return tokens
    }

    private fun readNumber(text: String, index: Int): Int {
        val length = text.length
        var cursor = index
        if (text[cursor] == '0' && cursor + 1 < length &&
            text[cursor + 1] in charArrayOf('x', 'X', 'b', 'B', 'o', 'O')
        ) {
            cursor += 2
            while (cursor < length && isHex(text[cursor])) cursor += 1
            return cursor
        }
        if (text[cursor] == '.') cursor += 1
        while (cursor < length && isDigit(text[cursor])) cursor += 1
        if (cursor < length && text[cursor] == '.' &&
            cursor + 1 < length && isDigit(text[cursor + 1])
        ) {
            cursor += 1
            while (cursor < length && isDigit(text[cursor])) cursor += 1
        }
        if (cursor < length && (text[cursor] == 'e' || text[cursor] == 'E')) {
            var exponent = cursor + 1
            if (exponent < length && (text[exponent] == '+' || text[exponent] == '-')) {
                exponent += 1
            }
            if (exponent < length && isDigit(text[exponent])) {
                cursor = exponent
                while (cursor < length && isDigit(text[cursor])) cursor += 1
            }
        }
        return cursor
    }

    private fun readRegex(text: String, index: Int): Int {
        val length = text.length
        var cursor = index + 1
        if (cursor >= length || text[cursor] == '\n') return -1
        while (cursor < length) {
            val character = text[cursor]
            if (character == '\n') return -1
            if (character == '\\') {
                cursor += if (cursor + 1 < length) 2 else 1
                continue
            }
            if (character == '[') {
                cursor += 1
                while (cursor < length && text[cursor] != ']' && text[cursor] != '\n') {
                    cursor += if (text[cursor] == '\\' && cursor + 1 < length) 2 else 1
                }
                if (cursor >= length || text[cursor] != ']') return -1
                cursor += 1
                continue
            }
            if (character == '/') {
                cursor += 1
                while (cursor < length && isRegexFlag(text[cursor])) cursor += 1
                return cursor
            }
            cursor += 1
        }
        return -1
    }

    private fun isIdentStart(character: Char): Boolean =
        character in 'A'..'Z' || character in 'a'..'z' ||
            character == '_' || character == '$' || character.code > 127

    private fun isIdentPart(character: Char): Boolean =
        isIdentStart(character) || isDigit(character)

    private fun isDigit(character: Char): Boolean = character in '0'..'9'

    private fun isHex(character: Char): Boolean =
        isDigit(character) || character in 'a'..'f' || character in 'A'..'F'

    private fun isRegexFlag(character: Char): Boolean =
        character in 'a'..'z' || character in 'A'..'Z'

    private fun luminance(color: Int): Double {
        fun channel(value: Int): Double {
            val scaled = value / 255.0
            return if (scaled <= 0.04045) scaled / 12.92
            else ((scaled + 0.055) / 1.055).pow(2.4)
        }
        return 0.2126 * channel(Color.red(color)) +
            0.7152 * channel(Color.green(color)) +
            0.0722 * channel(Color.blue(color))
    }

    private fun tokenColor(kind: Kind, dark: Boolean): Int = when (kind) {
        Kind.KEYWORD -> if (dark) Color.parseColor("#6cb6ff") else Color.parseColor("#0033cc")
        Kind.STRING -> if (dark) Color.parseColor("#e6a07a") else Color.parseColor("#a31515")
        Kind.COMMENT -> if (dark) Color.parseColor("#8fbc8f") else Color.parseColor("#3d7a3d")
        Kind.NUMBER -> if (dark) Color.parseColor("#d4c07a") else Color.parseColor("#0b6a3c")
    }

    // Indent rules match the web, Linux, and Windows editors.
    private class IndentEdit(
        val start: Int,
        val end: Int,
        val insert: String,
        val caret: Int
    )

    fun handleKey(edit: EditText, keyCode: Int, event: KeyEvent): Boolean {
        if (event.action != KeyEvent.ACTION_DOWN) return false
        if (event.isCtrlPressed || event.isAltPressed || event.isMetaPressed) return false
        val value = edit.text?.toString() ?: return false
        val start = edit.selectionStart
        val end = edit.selectionEnd
        if (start < 0 || end < 0) return false
        val change = when (keyCode) {
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER ->
                indentEnter(value, start, end)
            KeyEvent.KEYCODE_TAB ->
                indentTab(value, start, end, event.isShiftPressed)
            KeyEvent.KEYCODE_DEL ->
                indentBackspace(value, start, end) ?: return false
            else -> {
                val symbol = event.unicodeChar
                if (symbol == 0) return false
                val character = symbol.toChar()
                if (character != '}' && character != ']' && character != ')') return false
                indentClose(value, start, end, character) ?: return false
            }
        }
        applyIndent(edit, change)
        return true
    }

    fun handleCommit(edit: EditText, committed: CharSequence): Boolean {
        if (committed.length != 1) return false
        val value = edit.text?.toString() ?: return false
        val start = edit.selectionStart
        val end = edit.selectionEnd
        if (start < 0 || end < 0) return false
        val change = when (val character = committed[0]) {
            '\n', '\r' -> indentEnter(value, start, end)
            '}', ']', ')' -> indentClose(value, start, end, character) ?: return false
            else -> return false
        }
        applyIndent(edit, change)
        return true
    }

    fun handleBackspace(edit: EditText): Boolean {
        val value = edit.text?.toString() ?: return false
        val start = edit.selectionStart
        val end = edit.selectionEnd
        if (start < 0 || end < 0) return false
        val change = indentBackspace(value, start, end) ?: return false
        applyIndent(edit, change)
        return true
    }

    private fun applyIndent(edit: EditText, change: IndentEdit) {
        val editable = edit.text ?: return
        val start = change.start.coerceIn(0, editable.length)
        val end = change.end.coerceIn(start, editable.length)
        val current = editable.subSequence(start, end).toString()
        if (current != change.insert) editable.replace(start, end, change.insert)
        val length = edit.text?.length ?: 0
        edit.setSelection(change.caret.coerceIn(0, length))
    }

    private fun gcd(left: Int, right: Int): Int {
        var a = left
        var b = right
        while (b != 0) {
            val next = a % b
            a = b
            b = next
        }
        return if (a < 0) -a else a
    }

    private var indentReady = false
    private var indentTabs = false
    private var indentSpaces = 2

    fun configure(useTabs: Boolean, spaces: Int) {
        indentSpaces = when {
            spaces < 1 -> 1
            spaces > 8 -> 8
            else -> spaces
        }
        indentReady = true
        indentTabs = useTabs
    }

    private fun indentUnit(text: String): String {
        if (indentReady) return if (indentTabs) "\t" else " ".repeat(indentSpaces)
        var tabs = 0
        val spaces = ArrayList<Int>()
        val lines = text.split('\n')
        for (rawLine in lines) {
            val line = if (rawLine.endsWith('\r')) rawLine.dropLast(1) else rawLine
            if (line.isEmpty()) continue
            if (line[0] == '\t') {
                var count = 0
                while (count < line.length && line[count] == '\t') count += 1
                if (count < line.length && line[count] != ' ') tabs += 1
                continue
            }
            if (line[0] == ' ') {
                var count = 0
                while (count < line.length && line[count] == ' ') count += 1
                if (count > 0 && count < line.length && line[count] != '\t') spaces.add(count)
            }
        }
        if (tabs > spaces.size) return "\t"
        if (spaces.isEmpty()) return "  "
        var width = spaces[0]
        for (index in 1 until spaces.size) width = gcd(width, spaces[index])
        if (width < 2) return "  "
        return " ".repeat(width)
    }

    private fun lineStartAt(text: String, index: Int): Int {
        var cursor = index.coerceAtMost(text.length)
        while (cursor > 0 && text[cursor - 1] != '\n') cursor -= 1
        return cursor
    }

    private fun lineEndAt(text: String, index: Int): Int {
        var cursor = index.coerceAtLeast(0)
        while (cursor < text.length && text[cursor] != '\n') cursor += 1
        return cursor
    }

    private fun isIndentChar(character: Char): Boolean =
        character == ' ' || character == '\t'

    private fun leadingWhitespace(text: String, start: Int, limit: Int): String {
        var cursor = start
        while (cursor < limit && isIndentChar(text[cursor])) cursor += 1
        return text.substring(start, cursor).replace("\r", "")
    }

    private class LineInfo(val start: Int, val end: Int, val last: Char, val first: Char)

    private fun analyzeLine(text: String, cursor: Int): LineInfo {
        val clamped = cursor.coerceIn(0, text.length)
        val start = lineStartAt(text, clamped)
        val end = lineEndAt(text, clamped)
        var inBlock = false
        var quote = '\u0000'
        var last = '\u0000'
        var first = '\u0000'
        var index = 0
        while (index < end) {
            val character = text[index]
            val next = if (index + 1 < text.length) text[index + 1] else '\u0000'
            if (inBlock) {
                if (character == '*' && next == '/') {
                    inBlock = false
                    index += 2
                    continue
                }
                index += 1
                continue
            }
            if (quote != '\u0000') {
                if (character == '\\') {
                    index += 2
                    continue
                }
                if (character == '\n' && quote != '`') {
                    quote = '\u0000'
                    index += 1
                    continue
                }
                if (character == quote) {
                    quote = '\u0000'
                    index += 1
                    continue
                }
                index += 1
                continue
            }
            if (character == '/' && next == '*') {
                inBlock = true
                index += 2
                continue
            }
            if (character == '/' && next == '/') {
                if (index >= start) break
                while (index < end && text[index] != '\n') index += 1
                continue
            }
            if (character == '"' || character == '\'' || character == '`') {
                quote = character
                index += 1
                continue
            }
            if (index >= clamped) {
                if (first == '\u0000' && character != ' ' && character != '\t' &&
                    character != '\r'
                ) {
                    first = character
                }
                index += 1
                continue
            }
            if (index >= start && character != ' ' && character != '\t' && character != '\r') {
                last = character
            }
            index += 1
        }
        return LineInfo(start, end, last, first)
    }

    private fun opensBlock(character: Char): Boolean =
        character == '{' || character == '(' || character == '['

    private fun closesBlock(open: Char, close: Char): Boolean =
        (open == '{' && close == '}') ||
            (open == '(' && close == ')') ||
            (open == '[' && close == ']')

    private fun oneLess(indent: String, unit: String): String {
        if (unit.isNotEmpty() && indent.endsWith(unit)) {
            return indent.substring(0, indent.length - unit.length)
        }
        val piece = if (unit.isNotEmpty() && unit[0] == '\t') '\t' else ' '
        val limit = if (unit.isNotEmpty() && unit[0] == '\t') 1 else unit.length
        var removed = 0
        var length = indent.length
        while (removed < limit && length > 0 && indent[length - 1] == piece) {
            length -= 1
            removed += 1
        }
        return indent.substring(0, length)
    }

    private fun allIndent(text: String, allowCr: Boolean): Boolean {
        for (character in text) {
            if (character == ' ' || character == '\t') continue
            if (allowCr && character == '\r') continue
            return false
        }
        return true
    }

    private fun indentEnter(text: String, selStart: Int, selEnd: Int): IndentEdit {
        val from = minOf(selStart, selEnd).coerceIn(0, text.length)
        val to = maxOf(selStart, selEnd).coerceIn(from, text.length)
        val base = text.substring(0, from) + text.substring(to)
        val info = analyzeLine(base, from)
        val full = leadingWhitespace(base, info.start, info.end)
        val indentEnd = info.start + full.length
        var replaceEnd = to
        if (from == to && from < indentEnd) replaceEnd = indentEnd
        val unit = indentUnit(base)
        val extra = if (opensBlock(info.last)) unit else ""
        if (closesBlock(info.last, info.first)) {
            val insert = "\n$full$extra\n$full"
            return IndentEdit(from, replaceEnd, insert, from + 1 + full.length + extra.length)
        }
        val insert = "\n$full$extra"
        return IndentEdit(from, replaceEnd, insert, from + insert.length)
    }

    private fun indentClose(
        text: String,
        selStart: Int,
        selEnd: Int,
        character: Char
    ): IndentEdit? {
        if (selStart != selEnd) return null
        if (character != '}' && character != ']' && character != ')') return null
        if (selStart < 0 || selStart > text.length) return null
        val start = lineStartAt(text, selStart)
        val before = text.substring(start, selStart).replace("\r", "")
        if (before.isEmpty() || !allIndent(before, false)) return null
        val indent = oneLess(before, indentUnit(text))
        if (indent == before) return null
        return IndentEdit(start, selStart, indent + character, start + indent.length + 1)
    }

    private fun indentBackspace(text: String, selStart: Int, selEnd: Int): IndentEdit? {
        if (selStart != selEnd || selStart <= 0 || selStart > text.length) return null
        val start = lineStartAt(text, selStart)
        val before = text.substring(start, selStart)
        if (!allIndent(before, true)) return null
        val clean = before.replace("\r", "")
        val unit = indentUnit(text)
        if (!clean.endsWith(unit)) return null
        return IndentEdit(selStart - unit.length, selStart, "", selStart - unit.length)
    }

    private fun indentOneLine(line: String, unit: String, shift: Boolean): String {
        val carriage = line.endsWith('\r')
        val raw = if (carriage) line.dropLast(1) else line
        var width = 0
        while (width < raw.length && isIndentChar(raw[width])) width += 1
        val leading = raw.substring(0, width)
        val ending = if (carriage) "\r" else ""
        if (!shift) return unit + raw + ending
        return oneLess(leading, unit) + raw.substring(width) + ending
    }

    private fun mapIndentCaret(
        blockStart: Int,
        parts: List<String>,
        nextParts: List<String>,
        position: Int,
        shift: Boolean
    ): Int {
        var oldIndex = blockStart
        var newIndex = 0
        for (index in parts.indices) {
            val line = parts[index]
            val next = nextParts[index]
            val lineEnd = oldIndex + line.length
            if (position <= lineEnd) {
                val column = position - oldIndex
                if (!shift) return blockStart + newIndex + column + (next.length - line.length)
                val removed = line.length - next.length
                return blockStart + newIndex + maxOf(0, column - removed)
            }
            oldIndex = lineEnd + 1
            newIndex += next.length + 1
        }
        return blockStart + newIndex
    }

    private fun indentTab(text: String, selStart: Int, selEnd: Int, shift: Boolean): IndentEdit {
        val from = minOf(selStart, selEnd).coerceIn(0, text.length)
        val to = maxOf(selStart, selEnd).coerceIn(from, text.length)
        val unit = indentUnit(text)
        if (from == to) {
            if (!shift) return IndentEdit(from, to, unit, from + unit.length)
            val start = lineStartAt(text, from)
            val end = lineEndAt(text, from)
            val line = text.substring(start, end)
            val next = indentOneLine(line, unit, true)
            if (next == line) return IndentEdit(from, from, "", from)
            val removed = line.length - next.length
            return IndentEdit(start, end, next, maxOf(start, from - removed))
        }
        val blockStart = lineStartAt(text, from)
        var blockEnd = lineEndAt(text, to)
        if (to > from && to == lineStartAt(text, to)) blockEnd = to - 1
        if (blockEnd < blockStart) return IndentEdit(from, from, "", from)
        val parts = text.substring(blockStart, blockEnd).split('\n')
        val nextParts = parts.map { line -> indentOneLine(line, unit, shift) }
        return IndentEdit(
            blockStart,
            blockEnd,
            nextParts.joinToString("\n"),
            mapIndentCaret(blockStart, parts, nextParts, to, shift)
        )
    }
}

internal class JavascriptEditor(context: android.content.Context) : EditText(context) {
    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (keyListener != null && JavaScriptHighlight.handleKey(this, keyCode, event)) {
            return true
        }
        return super.onKeyDown(keyCode, event)
    }

    override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection? {
        val base = super.onCreateInputConnection(outAttrs) ?: return null
        return object : InputConnectionWrapper(base, true) {
            override fun commitText(text: CharSequence?, newCursorPosition: Int): Boolean {
                if (keyListener != null && text != null &&
                    JavaScriptHighlight.handleCommit(this@JavascriptEditor, text)
                ) {
                    return true
                }
                return super.commitText(text, newCursorPosition)
            }

            override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                if (keyListener != null && beforeLength == 1 && afterLength == 0 &&
                    JavaScriptHighlight.handleBackspace(this@JavascriptEditor)
                ) {
                    return true
                }
                return super.deleteSurroundingText(beforeLength, afterLength)
            }
        }
    }
}
