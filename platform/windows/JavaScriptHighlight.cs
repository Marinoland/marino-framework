using System.Drawing;
using System.Drawing.Drawing2D;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using Acornima;
using Jint;

namespace Marino.Windows;

// Token rules match the web, Linux, and Android highlighters.
internal static class JavaScriptHighlight
{
    internal enum Kind { Comment = 1, String = 2, Keyword = 3, Number = 4 }

    internal readonly record struct Token(int Start, int End, Kind Kind);

    // Line and column are 1-based. Column is 0 when the parser does not report one.
    internal readonly record struct SyntaxIssue(int Line, int Column, string Message);

    private sealed class UnderlineMark
    {
        public int Start;
        public int Length;
        public int Depth;
        public string Text = "";
    }

    private static readonly ConditionalWeakTable<RichTextBox, UnderlineMark> Underlines = new();

    private static readonly HashSet<string> Keywords = new(StringComparer.Ordinal)
    {
        "async", "await", "break", "case", "catch", "class", "const", "continue",
        "debugger", "default", "delete", "do", "else", "export", "extends", "false",
        "finally", "for", "function", "if", "import", "in", "instanceof", "let",
        "new", "null", "of", "return", "static", "super", "switch", "this", "throw",
        "true", "try", "typeof", "undefined", "var", "void", "while", "with", "yield",
    };

    private static readonly HashSet<string> PrefixKeywords = new(StringComparer.Ordinal)
    {
        "await", "case", "delete", "do", "else", "in", "instanceof", "new", "of",
        "return", "throw", "typeof", "void", "yield",
    };

    private const int WM_SETREDRAW = 0x000B;
    private const int EM_GETSCROLLPOS = 0x04DD;
    private const int EM_SETSCROLLPOS = 0x04DE;

    [StructLayout(LayoutKind.Sequential)]
    private struct ScrollPoint
    {
        public int X;
        public int Y;
    }

    [DllImport("user32.dll", EntryPoint = "SendMessageW")]
    private static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll", EntryPoint = "SendMessageW")]
    private static extern IntPtr SendMessagePoint(IntPtr hWnd, int msg, IntPtr wParam, ref ScrollPoint point);

    internal static List<Token> Tokenize(string text)
    {
        var tokens = new List<Token>();
        int length = text.Length;
        int index = 0;
        string previous = "start";
        while (index < length)
        {
            char character = text[index];
            if (character is ' ' or '\t' or '\n' or '\r' or '\f')
            {
                index += 1;
                continue;
            }
            if (character == '/' && index + 1 < length && text[index + 1] == '/')
            {
                int start = index;
                index += 2;
                while (index < length && text[index] != '\n') index += 1;
                tokens.Add(new Token(start, index, Kind.Comment));
                continue;
            }
            if (character == '/' && index + 1 < length && text[index + 1] == '*')
            {
                int start = index;
                index += 2;
                while (index < length && !(text[index] == '*' && index + 1 < length && text[index + 1] == '/'))
                {
                    index += 1;
                }
                if (index < length) index += 2;
                tokens.Add(new Token(start, index, Kind.Comment));
                continue;
            }
            if (character is '\'' or '"' or '`')
            {
                char quote = character;
                int start = index;
                index += 1;
                while (index < length)
                {
                    if (text[index] == '\\')
                    {
                        index += index + 1 < length ? 2 : 1;
                        continue;
                    }
                    if (text[index] == quote)
                    {
                        index += 1;
                        break;
                    }
                    if (quote != '`' && text[index] == '\n') break;
                    index += 1;
                }
                tokens.Add(new Token(start, index, Kind.String));
                previous = "other";
                continue;
            }
            if (character == '/' && (previous == "start" || previous == "prefix"))
            {
                int end = ReadRegex(text, index);
                if (end > index)
                {
                    tokens.Add(new Token(index, end, Kind.String));
                    index = end;
                    previous = "other";
                    continue;
                }
            }
            if (IsDigit(character) || (character == '.' && index + 1 < length && IsDigit(text[index + 1])))
            {
                int start = index;
                index = ReadNumber(text, index);
                tokens.Add(new Token(start, index, Kind.Number));
                previous = "other";
                continue;
            }
            if (IsIdentStart(character))
            {
                int start = index;
                index += 1;
                while (index < length && IsIdentPart(text[index])) index += 1;
                string word = text.Substring(start, index - start);
                if (Keywords.Contains(word))
                {
                    tokens.Add(new Token(start, index, Kind.Keyword));
                    previous = PrefixKeywords.Contains(word) ? "prefix" : "other";
                }
                else
                {
                    previous = "other";
                }
                continue;
            }
            char op = character;
            bool doubled = (op == '+' || op == '-') && index > 0 && text[index - 1] == op;
            index += 1;
            previous = doubled || op is ')' or ']' or '}' or '.' ? "other" : "prefix";
        }
        return tokens;
    }

    internal static SyntaxIssue? Check(string? text)
    {
        if (string.IsNullOrEmpty(text)) return null;
        try
        {
            Engine.PrepareScript(text);
            return null;
        }
        catch (ScriptPreparationException exception) when (exception.InnerException is ParseErrorException error)
        {
            string message = string.IsNullOrEmpty(error.Description) ? "Syntax error" : error.Description;
            int column = error.Column < 0 ? 0 : error.Column + 1;
            return new SyntaxIssue(Math.Max(0, error.LineNumber), column, message);
        }
        catch (ScriptPreparationException)
        {
            return new SyntaxIssue(0, 0, "Syntax error");
        }
    }

    internal static string Describe(SyntaxIssue? issue)
    {
        if (issue is not SyntaxIssue found) return "";
        string message = found.Message;
        if (message.StartsWith("SyntaxError: ", StringComparison.Ordinal))
        {
            message = message.Substring("SyntaxError: ".Length);
        }
        if (message.StartsWith("Line ", StringComparison.Ordinal)) return message;
        if (found.Line > 0 && found.Column > 0)
        {
            return $"Line {found.Line}, column {found.Column}: {message}";
        }
        if (found.Line > 0) return $"Line {found.Line}: {message}";
        return message;
    }

    private sealed class HighlightMode
    {
        public string Language = "javascript";
        public Label? Message;
        public List<Token> Tokens = new();
        public bool TokensValid;
    }

    private static readonly ConditionalWeakTable<RichTextBox, HighlightMode> Modes = new();

    internal static void Attach(RichTextBox box, Label message)
    {
        HighlightMode mode = Modes.GetOrCreateValue(box);
        mode.Message = message;
        box.TextChanged += (_, _) => mode.TokensValid = false;
    }

    internal static bool UsesJavaScript(RichTextBox box) =>
        !Modes.TryGetValue(box, out HighlightMode? mode) || mode.Language != "text";

    internal static void SetLanguage(RichTextBox box, string language)
    {
        HighlightMode mode = Modes.GetOrCreateValue(box);
        mode.Language = language == "text" ? "text" : "javascript";
        SyntaxIssue? issue = mode.Language == "javascript" ? Check(box.Text) : null;
        if (mode.Message is Label message)
        {
            string description = Describe(issue);
            message.Text = description;
            message.Visible = description.Length > 0;
        }
        Apply(box, issue, mode.Language == "javascript");
    }

    internal static bool IsUpdating(RichTextBox box) =>
        Underlines.TryGetValue(box, out UnderlineMark? mark) && mark.Depth > 0;

    internal static void Apply(RichTextBox box, SyntaxIssue? issue, bool colorTokens = true)
    {
        UnderlineMark mark = Underlines.GetOrCreateValue(box);
        ScrollPoint scroll = new();
        try
        {
            mark.Depth++;
            string text = box.Text ?? "";
            List<Token>? tokens = colorTokens ? CachedTokens(box, text) : null;
            (int start, int end) = VisibleSpan(box, text);
            int caret = box.SelectionStart;
            int selection = box.SelectionLength;
            SendMessagePoint(box.Handle, EM_GETSCROLLPOS, IntPtr.Zero, ref scroll);
            SendMessage(box.Handle, WM_SETREDRAW, IntPtr.Zero, IntPtr.Zero);
            Color plain = box.ForeColor;
            bool dark = Luminance(plain) > 0.6;
            if (end > start)
            {
                box.Select(start, end - start);
                box.SelectionColor = plain;
            }
            if (tokens != null)
            {
                int low = 0;
                int high = tokens.Count;
                while (low < high)
                {
                    int middle = low + (high - low) / 2;
                    if (tokens[middle].End <= start) low = middle + 1;
                    else high = middle;
                }
                for (int index = low; index < tokens.Count; index++)
                {
                    Token token = tokens[index];
                    if (token.Start >= end) break;
                    int from = Math.Max(token.Start, start);
                    int to = Math.Min(token.End, end);
                    if (to <= from) continue;
                    box.Select(from, to - from);
                    box.SelectionColor = TokenColor(token.Kind, dark);
                }
            }

            ClearUnderline(box, text, mark);
            (int Start, int Length)? range = issue is SyntaxIssue found
                ? ErrorRange(text, found)
                : null;
            if (range is (int errorStart, int errorLength))
            {
                box.Select(errorStart, errorLength);
                SetUnderline(box, true);
                mark.Start = errorStart;
                mark.Length = errorLength;
            }
            mark.Text = text;
            int clamped = Math.Clamp(caret, 0, text.Length);
            box.Select(clamped, Math.Clamp(selection, 0, text.Length - clamped));
        }
        finally
        {
            mark.Depth--;
            SendMessagePoint(box.Handle, EM_SETSCROLLPOS, IntPtr.Zero, ref scroll);
            SendMessage(box.Handle, WM_SETREDRAW, new IntPtr(1), IntPtr.Zero);
            box.Invalidate();
        }
    }

    private static List<Token> CachedTokens(RichTextBox box, string text)
    {
        HighlightMode mode = Modes.GetOrCreateValue(box);
        if (!mode.TokensValid)
        {
            mode.Tokens = Tokenize(text);
            mode.TokensValid = true;
        }
        return mode.Tokens;
    }

    // RichTextBox keeps character formatting attached to the characters, so an
    // edit before the underline moves it. Map the saved span through that edit
    // and clear only that span. Selecting the whole buffer to clear it is slow.
    private static void ClearUnderline(RichTextBox box, string text, UnderlineMark mark)
    {
        if (mark.Length <= 0)
        {
            mark.Start = 0;
            return;
        }
        int start = mark.Start;
        int length = mark.Length;
        if (!string.Equals(mark.Text, text, StringComparison.Ordinal))
        {
            FindEdit(mark.Text, text, out int index, out int removed, out int added);
            (start, length) = MapRange(start, length, index, removed, added);
        }
        mark.Start = 0;
        mark.Length = 0;
        int from = Math.Clamp(start, 0, text.Length);
        int count = Math.Clamp(length, 0, text.Length - from);
        if (count <= 0) return;
        box.Select(from, count);
        SetUnderline(box, false);
    }

    private static void FindEdit(string before, string after, out int index, out int removed, out int added)
    {
        int prefix = 0;
        int limit = Math.Min(before.Length, after.Length);
        while (prefix < limit && before[prefix] == after[prefix]) prefix++;
        int suffix = 0;
        int beforeTail = before.Length - prefix;
        int afterTail = after.Length - prefix;
        while (suffix < beforeTail && suffix < afterTail &&
               before[before.Length - 1 - suffix] == after[after.Length - 1 - suffix])
        {
            suffix++;
        }
        index = prefix;
        removed = before.Length - prefix - suffix;
        added = after.Length - prefix - suffix;
    }

    private static (int Start, int Length) MapRange(
        int start, int length, int editAt, int removed, int added)
    {
        if (length <= 0) return (0, 0);
        int end = start + length;
        int editEnd = editAt + removed;
        if (end <= editAt) return (start, length);
        if (start >= editEnd) return (start + added - removed, length);
        int clearStart = start < editAt ? start : editAt;
        int tail = end > editEnd ? end - editEnd : 0;
        int clearEnd = editAt + added + tail;
        if (clearEnd < clearStart) clearEnd = clearStart;
        return (clearStart, clearEnd - clearStart);
    }

    private static (int Start, int Length)? ErrorRange(string text, SyntaxIssue issue)
    {
        if (issue.Line <= 0 || text.Length == 0) return null;
        int line = 1;
        int start = 0;
        for (int index = 0; index <= text.Length; index++)
        {
            if (index != text.Length && text[index] != '\n') continue;
            if (line == issue.Line)
            {
                int from = start;
                if (issue.Column > 1) from = Math.Min(index, start + issue.Column - 1);
                if (from >= index && index > start) from = index - 1;
                if (from >= index) return null;
                return (from, index - from);
            }
            start = index + 1;
            line++;
        }
        return null;
    }

    private const int EM_SETCHARFORMAT = 0x0444;
    private const int SCF_SELECTION = 1;
    private const uint CFM_UNDERLINE = 0x4;
    private const uint CFM_UNDERLINETYPE = 0x00800000;
    private const uint CFE_UNDERLINE = 0x4;
    private const byte CFU_UNDERLINENONE = 0;
    private const byte CFU_UNDERLINEWAVE = 8;

    [StructLayout(LayoutKind.Sequential, Pack = 4, CharSet = CharSet.Unicode)]
    private struct CharFormat2
    {
        public int cbSize;
        public uint dwMask;
        public uint dwEffects;
        public int yHeight;
        public int yOffset;
        public int crTextColor;
        public byte bCharSet;
        public byte bPitchAndFamily;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)]
        public string szFaceName;
        public short wWeight;
        public short sSpacing;
        public int crBackColor;
        public int lcid;
        public uint dwReserved;
        public short sStyle;
        public short wKerning;
        public byte bUnderlineType;
        public byte bAnimation;
        public byte bRevAuthor;
        public byte bUnderlineColor;
    }

    [DllImport("user32.dll", EntryPoint = "SendMessageW", CharSet = CharSet.Unicode)]
    private static extern IntPtr SendMessageFormat(
        IntPtr hWnd, int msg, IntPtr wParam, ref CharFormat2 format);

    private static void SetUnderline(RichTextBox box, bool wave)
    {
        var format = new CharFormat2
        {
            cbSize = Marshal.SizeOf<CharFormat2>(),
            dwMask = CFM_UNDERLINE | CFM_UNDERLINETYPE,
            dwEffects = wave ? CFE_UNDERLINE : 0,
            bUnderlineType = wave ? CFU_UNDERLINEWAVE : CFU_UNDERLINENONE,
            szFaceName = ""
        };
        SendMessageFormat(box.Handle, EM_SETCHARFORMAT, new IntPtr(SCF_SELECTION), ref format);
    }

    // Coloring every token freezes the UI on a large script, so paint the
    // visible lines plus a few lines of overscan. Scroll and resize paint again.
    private static (int start, int end) VisibleSpan(RichTextBox box, string text)
    {
        int length = text.Length;
        if (length == 0 || !box.IsHandleCreated || box.ClientSize.Height <= 0)
        {
            return (0, length);
        }
        int top = box.GetCharIndexFromPosition(new Point(0, 0));
        int bottom = box.GetCharIndexFromPosition(new Point(0, box.ClientSize.Height - 1));
        if (bottom < top) bottom = top;
        int start = LineStart(text, top);
        int end = LineEnd(text, bottom);
        for (int extra = 0; extra < 20 && start > 0; extra++)
        {
            start = LineStart(text, start - 1);
        }
        for (int extra = 0; extra < 20 && end < length; extra++)
        {
            end = LineEnd(text, end);
        }
        return (start, end);
    }

    private static int LineStart(string text, int index)
    {
        if (index <= 0) return 0;
        if (index > text.Length) index = text.Length;
        int newline = text.LastIndexOf('\n', index - 1);
        return newline < 0 ? 0 : newline + 1;
    }

    private static int LineEnd(string text, int index)
    {
        if (index < 0) index = 0;
        if (index >= text.Length) return text.Length;
        int newline = text.IndexOf('\n', index);
        return newline < 0 ? text.Length : newline + 1;
    }

    private static int ReadNumber(string text, int index)
    {
        int length = text.Length;
        int cursor = index;
        if (text[cursor] == '0' && cursor + 1 < length &&
            text[cursor + 1] is 'x' or 'X' or 'b' or 'B' or 'o' or 'O')
        {
            cursor += 2;
            while (cursor < length && IsHex(text[cursor])) cursor += 1;
            return cursor;
        }
        if (text[cursor] == '.') cursor += 1;
        while (cursor < length && IsDigit(text[cursor])) cursor += 1;
        if (cursor < length && text[cursor] == '.' && cursor + 1 < length && IsDigit(text[cursor + 1]))
        {
            cursor += 1;
            while (cursor < length && IsDigit(text[cursor])) cursor += 1;
        }
        if (cursor < length && text[cursor] is 'e' or 'E')
        {
            int exponent = cursor + 1;
            if (exponent < length && text[exponent] is '+' or '-') exponent += 1;
            if (exponent < length && IsDigit(text[exponent]))
            {
                cursor = exponent;
                while (cursor < length && IsDigit(text[cursor])) cursor += 1;
            }
        }
        return cursor;
    }

    private static int ReadRegex(string text, int index)
    {
        int length = text.Length;
        int cursor = index + 1;
        if (cursor >= length || text[cursor] == '\n') return -1;
        while (cursor < length)
        {
            char character = text[cursor];
            if (character == '\n') return -1;
            if (character == '\\')
            {
                cursor += cursor + 1 < length ? 2 : 1;
                continue;
            }
            if (character == '[')
            {
                cursor += 1;
                while (cursor < length && text[cursor] != ']' && text[cursor] != '\n')
                {
                    cursor += text[cursor] == '\\' && cursor + 1 < length ? 2 : 1;
                }
                if (cursor >= length || text[cursor] != ']') return -1;
                cursor += 1;
                continue;
            }
            if (character == '/')
            {
                cursor += 1;
                while (cursor < length && IsRegexFlag(text[cursor])) cursor += 1;
                return cursor;
            }
            cursor += 1;
        }
        return -1;
    }

    private static bool IsIdentStart(char character) =>
        character is >= 'A' and <= 'Z' or >= 'a' and <= 'z' or '_' or '$' || character > '\u007f';

    private static bool IsIdentPart(char character) =>
        IsIdentStart(character) || IsDigit(character);

    private static bool IsDigit(char character) => character is >= '0' and <= '9';

    private static bool IsHex(char character) =>
        IsDigit(character) || character is >= 'a' and <= 'f' or >= 'A' and <= 'F';

    private static bool IsRegexFlag(char character) =>
        character is >= 'a' and <= 'z' or >= 'A' and <= 'Z';

    private static double Luminance(Color color)
    {
        double Channel(int value)
        {
            double channel = value / 255.0;
            return channel <= 0.04045
                ? channel / 12.92
                : Math.Pow((channel + 0.055) / 1.055, 2.4);
        }
        return 0.2126 * Channel(color.R) + 0.7152 * Channel(color.G) + 0.0722 * Channel(color.B);
    }

    private static Color TokenColor(Kind kind, bool dark) => kind switch
    {
        Kind.Keyword => dark ? ColorTranslator.FromHtml("#6cb6ff") : ColorTranslator.FromHtml("#0033cc"),
        Kind.String => dark ? ColorTranslator.FromHtml("#e6a07a") : ColorTranslator.FromHtml("#a31515"),
        Kind.Comment => dark ? ColorTranslator.FromHtml("#8fbc8f") : ColorTranslator.FromHtml("#3d7a3d"),
        _ => dark ? ColorTranslator.FromHtml("#d4c07a") : ColorTranslator.FromHtml("#0b6a3c"),
    };

    // Indent rules match the web, Linux, and Android editors. Offsets are in
    // RichTextBox.Text, which uses '\n' the same way those editors do.
    private readonly record struct IndentEdit(int Start, int End, string Insert, int Caret);

    internal static bool HandleKeyDown(RichTextBox box, KeyEventArgs args)
    {
        if (box.ReadOnly || args.Control || args.Alt) return false;
        string text = box.Text ?? "";
        int start = box.SelectionStart;
        int end = start + box.SelectionLength;
        if (args.KeyCode == Keys.Enter)
        {
            ApplyIndent(box, IndentEnter(text, start, end));
            return true;
        }
        if (args.KeyCode == Keys.Tab)
        {
            ApplyIndent(box, IndentTab(text, start, end, args.Shift));
            return true;
        }
        if (args.KeyCode == Keys.Back)
        {
            if (IndentBackspace(text, start, end) is not IndentEdit edit) return false;
            ApplyIndent(box, edit);
            return true;
        }
        return false;
    }

    internal static bool HandleKeyPress(RichTextBox box, KeyPressEventArgs args)
    {
        if (box.ReadOnly) return false;
        if ((Control.ModifierKeys & (Keys.Control | Keys.Alt)) != 0) return false;
        char character = args.KeyChar;
        if (character != '}' && character != ']' && character != ')') return false;
        string text = box.Text ?? "";
        int start = box.SelectionStart;
        int end = start + box.SelectionLength;
        if (IndentClose(text, start, end, character) is not IndentEdit edit) return false;
        ApplyIndent(box, edit);
        return true;
    }

    private static void ApplyIndent(RichTextBox box, IndentEdit edit)
    {
        string text = box.Text ?? "";
        int start = Math.Clamp(edit.Start, 0, text.Length);
        int end = Math.Clamp(edit.End, start, text.Length);
        string current = text.Substring(start, end - start);
        if (!string.Equals(current, edit.Insert, StringComparison.Ordinal))
        {
            box.SelectionStart = start;
            box.SelectionLength = end - start;
            box.SelectedText = edit.Insert;
            text = box.Text ?? "";
        }
        int caret = Math.Clamp(edit.Caret, 0, text.Length);
        box.SelectionStart = caret;
        box.SelectionLength = 0;
    }

    private static int Gcd(int left, int right)
    {
        int a = left;
        int b = right;
        while (b != 0)
        {
            int next = a % b;
            a = b;
            b = next;
        }
        return a < 0 ? -a : a;
    }

    private static bool IndentReady;
    private static bool IndentTabs;
    private static int IndentSpaces = 2;

    internal static void Configure(bool useTabs, int spaces)
    {
        if (spaces < 1) spaces = 1;
        if (spaces > 8) spaces = 8;
        IndentReady = true;
        IndentTabs = useTabs;
        IndentSpaces = spaces;
    }

    private static string IndentUnit(string text)
    {
        if (IndentReady) return IndentTabs ? "\t" : new string(' ', IndentSpaces);
        int tabs = 0;
        var spaces = new List<int>();
        int index = 0;
        while (index <= text.Length)
        {
            int line = index;
            while (index < text.Length && text[index] != '\n') index++;
            int end = index;
            if (end > line && text[end - 1] == '\r') end--;
            if (end > line)
            {
                if (text[line] == '\t')
                {
                    int count = 0;
                    while (line + count < end && text[line + count] == '\t') count++;
                    if (line + count < end && text[line + count] != ' ') tabs++;
                }
                else if (text[line] == ' ')
                {
                    int count = 0;
                    while (line + count < end && text[line + count] == ' ') count++;
                    if (count > 0 && line + count < end && text[line + count] != '\t')
                    {
                        spaces.Add(count);
                    }
                }
            }
            index++;
        }
        if (tabs > spaces.Count) return "\t";
        if (spaces.Count == 0) return "  ";
        int width = spaces[0];
        for (int spaceIndex = 1; spaceIndex < spaces.Count; spaceIndex++)
        {
            width = Gcd(width, spaces[spaceIndex]);
        }
        if (width < 2) return "  ";
        return new string(' ', width);
    }

    private static int LineContentEnd(string text, int index)
    {
        int cursor = index;
        if (cursor < 0) cursor = 0;
        while (cursor < text.Length && text[cursor] != '\n') cursor++;
        return cursor;
    }

    private static bool IsIndentChar(char character) => character is ' ' or '\t';

    private static string LeadingWhitespace(string text, int start, int limit)
    {
        int cursor = start;
        while (cursor < limit && cursor < text.Length && IsIndentChar(text[cursor])) cursor++;
        return text.Substring(start, cursor - start).Replace("\r", "");
    }

    private static (int Start, int End, char Last, char First) AnalyzeLine(string text, int cursor)
    {
        if (cursor < 0) cursor = 0;
        if (cursor > text.Length) cursor = text.Length;
        int start = LineStart(text, cursor);
        int end = LineContentEnd(text, cursor);
        bool inBlock = false;
        char quote = '\0';
        char last = '\0';
        char first = '\0';
        for (int index = 0; index < end;)
        {
            char character = text[index];
            char next = index + 1 < text.Length ? text[index + 1] : '\0';
            if (inBlock)
            {
                if (character == '*' && next == '/')
                {
                    inBlock = false;
                    index += 2;
                    continue;
                }
                index++;
                continue;
            }
            if (quote != '\0')
            {
                if (character == '\\')
                {
                    index += 2;
                    continue;
                }
                if (character == '\n' && quote != '`')
                {
                    quote = '\0';
                    index++;
                    continue;
                }
                if (character == quote)
                {
                    quote = '\0';
                    index++;
                    continue;
                }
                index++;
                continue;
            }
            if (character == '/' && next == '*')
            {
                inBlock = true;
                index += 2;
                continue;
            }
            if (character == '/' && next == '/')
            {
                if (index >= start) break;
                while (index < end && text[index] != '\n') index++;
                continue;
            }
            if (character is '"' or '\'' or '`')
            {
                quote = character;
                index++;
                continue;
            }
            if (index >= cursor)
            {
                if (first == '\0' && character != ' ' && character != '\t' && character != '\r')
                {
                    first = character;
                }
                index++;
                continue;
            }
            if (index >= start && character != ' ' && character != '\t' && character != '\r')
            {
                last = character;
            }
            index++;
        }
        return (start, end, last, first);
    }

    private static bool OpensBlock(char character) => character is '{' or '(' or '[';

    private static bool ClosesBlock(char open, char close) =>
        (open == '{' && close == '}') ||
        (open == '(' && close == ')') ||
        (open == '[' && close == ']');

    private static string OneLess(string indent, string unit)
    {
        if (unit.Length > 0 && indent.EndsWith(unit, StringComparison.Ordinal))
        {
            return indent.Substring(0, indent.Length - unit.Length);
        }
        char piece = unit.Length > 0 && unit[0] == '\t' ? '\t' : ' ';
        int limit = unit.Length > 0 && unit[0] == '\t' ? 1 : unit.Length;
        int removed = 0;
        int length = indent.Length;
        while (removed < limit && length > 0 && indent[length - 1] == piece)
        {
            length--;
            removed++;
        }
        return indent.Substring(0, length);
    }

    private static bool AllIndent(string text, bool allowCr)
    {
        foreach (char character in text)
        {
            if (character is ' ' or '\t') continue;
            if (allowCr && character == '\r') continue;
            return false;
        }
        return true;
    }

    private static IndentEdit IndentEnter(string text, int selStart, int selEnd)
    {
        int from = Math.Min(selStart, selEnd);
        int to = Math.Max(selStart, selEnd);
        if (from < 0) from = 0;
        if (to > text.Length) to = text.Length;
        if (from > text.Length) from = text.Length;
        string baseText = text.Substring(0, from) + text.Substring(to);
        (int start, int end, char last, char first) = AnalyzeLine(baseText, from);
        string full = LeadingWhitespace(baseText, start, end);
        int indentEnd = start + full.Length;
        int replaceEnd = to;
        if (from == to && from < indentEnd) replaceEnd = indentEnd;
        string unit = IndentUnit(baseText);
        string extra = OpensBlock(last) ? unit : "";
        if (ClosesBlock(last, first))
        {
            string insert = "\n" + full + extra + "\n" + full;
            return new IndentEdit(from, replaceEnd, insert, from + 1 + full.Length + extra.Length);
        }
        string plain = "\n" + full + extra;
        return new IndentEdit(from, replaceEnd, plain, from + plain.Length);
    }

    private static IndentEdit? IndentClose(string text, int selStart, int selEnd, char character)
    {
        if (selStart != selEnd) return null;
        if (character != '}' && character != ']' && character != ')') return null;
        if (selStart < 0 || selStart > text.Length) return null;
        int start = LineStart(text, selStart);
        string before = text.Substring(start, selStart - start).Replace("\r", "");
        if (before.Length == 0 || !AllIndent(before, false)) return null;
        string indent = OneLess(before, IndentUnit(text));
        if (indent == before) return null;
        return new IndentEdit(start, selStart, indent + character, start + indent.Length + 1);
    }

    private static IndentEdit? IndentBackspace(string text, int selStart, int selEnd)
    {
        if (selStart != selEnd || selStart <= 0) return null;
        if (selStart > text.Length) return null;
        int start = LineStart(text, selStart);
        string before = text.Substring(start, selStart - start);
        if (!AllIndent(before, true)) return null;
        string clean = before.Replace("\r", "");
        string unit = IndentUnit(text);
        if (!clean.EndsWith(unit, StringComparison.Ordinal)) return null;
        return new IndentEdit(selStart - unit.Length, selStart, "", selStart - unit.Length);
    }

    private static string IndentOneLine(string line, string unit, bool shift)
    {
        bool carriage = line.EndsWith("\r", StringComparison.Ordinal);
        string raw = carriage ? line.Substring(0, line.Length - 1) : line;
        int width = 0;
        while (width < raw.Length && IsIndentChar(raw[width])) width++;
        string leading = raw.Substring(0, width);
        if (!shift) return unit + raw + (carriage ? "\r" : "");
        return OneLess(leading, unit) + raw.Substring(width) + (carriage ? "\r" : "");
    }

    private static int MapIndentCaret(
        int blockStart, string[] parts, string[] nextParts, int position, bool shift)
    {
        int oldIndex = blockStart;
        int newIndex = 0;
        for (int index = 0; index < parts.Length; index++)
        {
            string line = parts[index];
            string next = nextParts[index];
            int lineEnd = oldIndex + line.Length;
            if (position <= lineEnd)
            {
                int column = position - oldIndex;
                if (!shift) return blockStart + newIndex + column + (next.Length - line.Length);
                int removed = line.Length - next.Length;
                return blockStart + newIndex + Math.Max(0, column - removed);
            }
            oldIndex = lineEnd + 1;
            newIndex += next.Length + 1;
        }
        return blockStart + newIndex;
    }

    private static IndentEdit IndentTab(string text, int selStart, int selEnd, bool shift)
    {
        int from = Math.Min(selStart, selEnd);
        int to = Math.Max(selStart, selEnd);
        if (from < 0) from = 0;
        if (to > text.Length) to = text.Length;
        if (from > to) from = to;
        string unit = IndentUnit(text);
        if (from == to)
        {
            if (!shift) return new IndentEdit(from, to, unit, from + unit.Length);
            int start = LineStart(text, from);
            int end = LineContentEnd(text, from);
            string line = text.Substring(start, end - start);
            string next = IndentOneLine(line, unit, true);
            if (next == line) return new IndentEdit(from, from, "", from);
            int removed = line.Length - next.Length;
            return new IndentEdit(start, end, next, Math.Max(start, from - removed));
        }
        int blockStart = LineStart(text, from);
        int blockEnd = LineContentEnd(text, to);
        if (to > from && to == LineStart(text, to)) blockEnd = to - 1;
        if (blockEnd < blockStart) return new IndentEdit(from, from, "", from);
        string chunk = text.Substring(blockStart, blockEnd - blockStart);
        string[] parts = chunk.Split('\n');
        var nextParts = new string[parts.Length];
        for (int index = 0; index < parts.Length; index++)
        {
            nextParts[index] = IndentOneLine(parts[index], unit, shift);
        }
        return new IndentEdit(
            blockStart,
            blockEnd,
            string.Join("\n", nextParts),
            MapIndentCaret(blockStart, parts, nextParts, to, shift));
    }
}

internal sealed class CodeTextBox : RichTextBox
{
    private const int WM_PAINT = 0x000F;
    private const int WM_PRINTCLIENT = 0x0318;
    private const int PRF_CLIENT = 0x0004;
    private const int PRF_ERASEBKGND = 0x0008;

    [StructLayout(LayoutKind.Sequential)]
    private struct NativeRect
    {
        public int Left;
        public int Top;
        public int Right;
        public int Bottom;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct PaintStruct
    {
        public IntPtr Hdc;
        [MarshalAs(UnmanagedType.Bool)] public bool Erase;
        public NativeRect Paint;
        [MarshalAs(UnmanagedType.Bool)] public bool Restore;
        [MarshalAs(UnmanagedType.Bool)] public bool IncUpdate;
        public long Reserved0;
        public long Reserved1;
        public long Reserved2;
        public long Reserved3;
    }

    [DllImport("user32.dll", EntryPoint = "BeginPaint")]
    private static extern IntPtr BeginPaint(IntPtr hwnd, out PaintStruct paint);

    [DllImport("user32.dll", EntryPoint = "EndPaint")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool EndPaint(IntPtr hwnd, ref PaintStruct paint);

    [DllImport("user32.dll", EntryPoint = "SendMessageW")]
    private static extern IntPtr SendPrintClient(IntPtr hwnd, int message, IntPtr hdc, IntPtr flags);

    protected override void WndProc(ref Message m)
    {
        if (m.Msg != WM_PAINT || IsDisposed || !IsHandleCreated)
        {
            base.WndProc(ref m);
            return;
        }

        IntPtr hdc = BeginPaint(Handle, out PaintStruct paint);
        try
        {
            if (hdc == IntPtr.Zero || ClientSize.Width <= 0 || ClientSize.Height <= 0) return;
            SendPrintClient(
                Handle,
                WM_PRINTCLIENT,
                hdc,
                new IntPtr(PRF_CLIENT | PRF_ERASEBKGND));
            using Graphics graphics = Graphics.FromHdc(hdc);
            PaintWhitespace(graphics);
        }
        finally
        {
            EndPaint(Handle, ref paint);
        }
    }

    private void PaintWhitespace(Graphics graphics)
    {
        string text = Text ?? "";
        if (text.Length == 0 || ClientSize.Height <= 0) return;
        int first = GetCharIndexFromPosition(new Point(0, 0));
        int last = GetCharIndexFromPosition(new Point(0, ClientSize.Height - 1));
        if (first < 0) first = 0;
        if (last < first) last = first;
        if (first > text.Length) first = text.Length;
        if (last > text.Length) last = text.Length;
        int start = first == 0 ? 0 : text.LastIndexOf('\n', first - 1);
        start = start < 0 ? 0 : start + 1;
        int end = text.IndexOf('\n', last);
        if (end < 0) end = text.Length;
        Color ink = Color.FromArgb(120, ForeColor);
        using var brush = new SolidBrush(ink);
        using var pen = new Pen(ink, 1f);
        graphics.SmoothingMode = SmoothingMode.AntiAlias;
        pen.StartCap = LineCap.Round;
        pen.EndCap = LineCap.Round;
        for (int index = start; index < end && index < text.Length; index++)
        {
            char character = text[index];
            if (character != ' ' && character != '\t') continue;
            Point origin = GetPositionFromCharIndex(index);
            if (origin.Y > ClientSize.Height || origin.Y + Font.Height < 0) continue;
            int right = origin.X + Font.Height;
            if (index + 1 <= TextLength)
            {
                Point next = GetPositionFromCharIndex(index + 1);
                if (next.Y == origin.Y && next.X > origin.X) right = next.X;
            }
            int mid = origin.Y + Font.Height / 2;
            if (character == ' ')
            {
                int center = (origin.X + right) / 2;
                graphics.FillEllipse(brush, center - 1, mid - 1, 2, 2);
            }
            else
            {
                int length = Math.Min(Math.Max(right - origin.X - 2, 4), 12);
                int ax = origin.X + 1;
                graphics.DrawLine(pen, ax, mid, ax + length, mid);
                graphics.DrawLine(pen, ax + length - 3, mid - 3, ax + length, mid);
                graphics.DrawLine(pen, ax + length - 3, mid + 3, ax + length, mid);
            }
        }
    }
}

internal sealed class EditorGutter : Control
{
    private readonly CodeTextBox box;

    internal EditorGutter(CodeTextBox box)
    {
        this.box = box;
        SetStyle(
            ControlStyles.AllPaintingInWmPaint |
            ControlStyles.OptimizedDoubleBuffer |
            ControlStyles.ResizeRedraw |
            ControlStyles.UserPaint,
            true);
        TabStop = false;
        Font = box.Font;
        BackColor = SystemColors.Window;
        ForeColor = SystemColors.GrayText;
        box.TextChanged += (_, _) => SyncWidth();
        box.VScroll += (_, _) => Invalidate();
        box.Resize += (_, _) => Invalidate();
        box.FontChanged += (_, _) =>
        {
            Font = box.Font;
            SyncWidth();
        };
        SyncWidth();
    }

    private static int LineCount(string text)
    {
        int lines = 1;
        for (int index = 0; index < text.Length; index++)
        {
            if (text[index] == '\n') lines++;
        }
        return lines;
    }

    private void SyncWidth()
    {
        string text = box.Text ?? "";
        int digits = Math.Max(2, LineCount(text).ToString().Length);
        int digit = TextRenderer.MeasureText(
            "0", Font, new Size(int.MaxValue, int.MaxValue), TextFormatFlags.NoPadding).Width;
        if (digit < 1) digit = 8;
        int next = digit * digits + 10;
        if (Width != next) Width = next;
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        base.OnPaint(e);
        if (box.IsDisposed || !box.IsHandleCreated || ClientSize.Height <= 0) return;
        string text = box.Text ?? "";
        int first = box.GetCharIndexFromPosition(new Point(0, 0));
        int last = box.GetCharIndexFromPosition(new Point(0, box.ClientSize.Height - 1));
        if (first < 0) first = 0;
        if (last < first) last = first;
        if (first > text.Length) first = text.Length;
        if (last > text.Length) last = text.Length;
        int start = first == 0 ? 0 : text.LastIndexOf('\n', first - 1);
        start = start < 0 ? 0 : start + 1;
        int end = text.IndexOf('\n', last);
        if (end < 0) end = text.Length;
        int line = 1;
        for (int position = 0; position < start; position++)
        {
            if (text[position] == '\n') line++;
        }
        Point boxOrigin = box.PointToScreen(Point.Empty);
        Point origin = PointToScreen(Point.Empty);
        int dy = boxOrigin.Y - origin.Y;
        Color ink = Color.FromArgb(150, box.ForeColor);
        TextFormatFlags flags = TextFormatFlags.NoPadding | TextFormatFlags.Right |
                                TextFormatFlags.VerticalCenter | TextFormatFlags.NoClipping;
        int index = start;
        while (index <= end && index <= text.Length)
        {
            Point pos = box.GetPositionFromCharIndex(Math.Min(index, box.TextLength));
            int y = pos.Y + dy;
            if (y <= ClientSize.Height && y + box.Font.Height >= 0)
            {
                var rect = new Rectangle(0, y, Math.Max(1, Width - 6), box.Font.Height);
                TextRenderer.DrawText(e.Graphics, line.ToString(), Font, rect, ink, flags);
            }
            if (y > ClientSize.Height) break;
            if (index >= text.Length) break;
            int next = text.IndexOf('\n', index);
            if (next < 0) break;
            index = next + 1;
            line++;
        }
        using var pen = new Pen(Color.FromArgb(90, box.ForeColor));
        e.Graphics.DrawLine(pen, Width - 1, 0, Width - 1, Height);
    }
}
