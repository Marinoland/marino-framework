using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class UiDom
{
    private readonly JsonElement definitions;
    private readonly ToolStripStatusLabel? status;
    private readonly Dictionary<string, Control> elements = new(StringComparer.Ordinal);
    private readonly Dictionary<string, Dictionary<Control, Color>> originalBack = new(StringComparer.Ordinal);
    private readonly Dictionary<string, Dictionary<Control, Color>> originalFore = new(StringComparer.Ordinal);
    private readonly HashSet<string> mutatedText = new(StringComparer.Ordinal);
    private readonly Dictionary<Control, string> groupIcons = new();
    internal readonly Dictionary<Control, TabStripState> TabStrips = new();
    internal ControlRenderer? Icons;
    private readonly HashSet<Control> iconResizeHooked = new();
    private bool actionOpen;
    public bool ViKeys { get; private set; }
    private readonly HashSet<string> plainKeys = new(StringComparer.Ordinal);
    private readonly Dictionary<string, List<MenuEntry>> contextMenus =
        new(StringComparer.Ordinal);
    private Control? mountParent;
    private Action<Control>? prepareMount;
    private readonly Dictionary<string, bool> pendingVisibility = new(StringComparer.Ordinal);
    private readonly List<Control> suspendedControls = new();
    private int layoutSuspendCount;
    internal bool IsLayoutSuspended => layoutSuspendCount > 0;
    internal Action? LayoutResumed { get; set; }
    private readonly Dictionary<string, List<ToolStripMenuItem>> menuGroups =
        new(StringComparer.Ordinal);
    private readonly Dictionary<string, string> menuChoices = new(StringComparer.Ordinal);
    private readonly Dictionary<string, List<ToolStripMenuItem>> menuCommands =
        new(StringComparer.Ordinal);
    private readonly Dictionary<string, Form> dialogs = new(StringComparer.Ordinal);
    private readonly HashSet<Form> pendingDialogs = new();
    private Func<string, Control>? renderControl;
    internal Form? DialogOwner { get; set; }

    internal UiDom(JsonElement definitions, ToolStripStatusLabel? status)
    {
        this.definitions = definitions;
        this.status = status;
    }

    internal void Register(string id, Control control) => elements[id] = control;

    internal void RegisterDialog(string id, Form dialog) => dialogs[id] = dialog;

    internal void RegisterMenuItem(string group, ToolStripMenuItem item)
    {
        if (!menuGroups.TryGetValue(group, out List<ToolStripMenuItem>? items))
        {
            items = new List<ToolStripMenuItem>();
            menuGroups[group] = items;
        }
        items.Add(item);
    }

    internal void ReleaseMenuItem(ToolStripMenuItem item)
    {
        foreach (List<ToolStripMenuItem> items in menuGroups.Values) items.Remove(item);
        foreach (List<ToolStripMenuItem> items in menuCommands.Values) items.Remove(item);
    }

    internal void RegisterMenuCommand(string text, ToolStripMenuItem item)
    {
        if (!menuCommands.TryGetValue(text, out List<ToolStripMenuItem>? items))
        {
            items = new List<ToolStripMenuItem>();
            menuCommands[text] = items;
        }
        items.Add(item);
    }

    public void setMenuEnabled(string text, bool enabled)
    {
        if (text == null || !menuCommands.TryGetValue(text, out List<ToolStripMenuItem>? items)) return;
        foreach (ToolStripMenuItem item in items) item.Enabled = enabled;
    }

    public void setMenuChoice(string group, string text)
    {
        if (!menuGroups.TryGetValue(group, out List<ToolStripMenuItem>? items)) return;
        bool found = false;
        foreach (ToolStripMenuItem item in items)
        {
            if (item.Text == text) found = true;
        }
        if (!found) return;
        menuChoices[group] = text;
        foreach (ToolStripMenuItem item in items)
        {
            item.Checked = item.Text == text;
        }
    }

    internal void ApplyMenuChoices()
    {
        foreach (KeyValuePair<string, string> choice in menuChoices.ToArray())
        {
            setMenuChoice(choice.Key, choice.Value);
        }
    }

    internal void AttachMount(
        Control parent,
        Func<string, Control> render,
        Action<Control> prepare)
    {
        mountParent = parent;
        renderControl = render;
        prepareMount = prepare;
    }

    public string GetText(string id)
    {
        JsonElement definition = Definition(id);
        Control control = Element(id);
        string type = UiDefinition.GetString(definition, "type");
        if (type is "label" or "button" or "checkbox" or "radioGroup" or "scrollPanel")
        {
            return control.Text;
        }
        return Find<Label>(control)?.Text ??
            (definition.TryGetProperty("label", out JsonElement label)
                ? label.GetString()!
                : "");
    }

    public string getText(string id) => GetText(id);

    public void SetText(string id, string text)
    {
        string type = UiDefinition.GetString(Definition(id), "type");
        Control control = Element(id);
        if (actionOpen) mutatedText.Add(id);
        if (type == "button" &&
            control is Button button &&
            UiDefinition.ButtonIcon(Definition(id)) != null)
        {
            button.AccessibleName = text;
            ButtonIcons.Tips.SetToolTip(button, text);
            return;
        }
        if (type is "label" or "button" or "checkbox")
        {
            control.Text = text;
            return;
        }
        if ((type is "radioGroup" or "scrollPanel") && control is GroupBox group)
        {
            group.Text = text;
            return;
        }
        Label? caption = Find<Label>(control);
        if (caption is null)
        {
            throw new InvalidDataException($"Control '{id}' does not expose writable text.");
        }
        caption.Text = text;
    }

    public void setText(string id, string text) => SetText(id, text);

    public void setIcon(string id, string? name)
    {
        string icon = name ?? "";
        JsonElement definition = Definition(id);
        Control control = Element(id);
        if (UiDefinition.GetString(definition, "type") == "button")
        {
            if (control is not Button button ||
                icon.Length == 0 ||
                !UiDefinition.IsButtonIcon(icon))
            {
                throw new JavaScriptException(new JsString(
                    "Icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up."));
            }
            if (Icons != null)
            {
                Icons.SetButtonIcon(button, icon);
            }
            else
            {
                Image? previous = button.Image;
                button.Image = ButtonIcons.Draw(icon, button.ForeColor);
                button.Text = "";
                previous?.Dispose();
            }
            return;
        }
        if (UiDefinition.GetString(definition, "type") != "group")
        {
            throw new JavaScriptException(new JsString($"Control '{id}' does not display an icon."));
        }
        if (icon.Length > 0 && !UiDefinition.IsButtonIcon(icon))
        {
            throw new JavaScriptException(new JsString(
                "Icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up."));
        }
        groupIcons[control] = icon;
        if (iconResizeHooked.Add(control))
        {
            control.Resize += (_, _) => FitGroupIcon(control);
        }
        FitGroupIcon(control);
    }

    private void FitGroupIcon(Control control)
    {
        if (!groupIcons.TryGetValue(control, out string? icon)) return;
        PictureBox? box = null;
        foreach (Control child in control.Controls)
        {
            if (child is PictureBox picture && picture.Tag as string == "marino-icon")
            {
                box = picture;
            }
        }
        if (icon.Length == 0)
        {
            if (box == null) return;
            control.Controls.Remove(box);
            box.Image?.Dispose();
            box.Dispose();
            return;
        }
        int limit = Math.Min(control.ClientSize.Width, control.ClientSize.Height);
        if (limit < 8) limit = Math.Min(control.Width, control.Height);
        int side = Math.Max(1, limit - 4);
        if (box == null)
        {
            box = new PictureBox
            {
                Tag = "marino-icon",
                SizeMode = PictureBoxSizeMode.Zoom,
                BackColor = Color.Transparent,
                Margin = new Padding(2)
            };
            control.Controls.Add(box);
        }
        box.Size = new Size(side, side);
        Image? previous = box.Image;
        box.Image = ButtonIcons.Draw(icon, control.ForeColor, side);
        previous?.Dispose();
    }

    public void setImage(string id, string? data)
    {
        if (Element(id) is not PictureBox picture ||
            UiDefinition.GetString(Definition(id), "type") != "image")
        {
            throw new JavaScriptException(new JsString($"Control '{id}' does not display an image."));
        }
        string text = data ?? "";
        if (text.Trim().Length == 0)
        {
            Image? previous = picture.Image;
            picture.Image = null;
            previous?.Dispose();
            return;
        }
        Bitmap copy;
        try
        {
            byte[] bytes = DecodeImage(text);
            using var stream = new MemoryStream(bytes, writable: false);
            using Image decoded = Image.FromStream(stream, false, true);
            copy = new Bitmap(decoded);
        }
        catch (Exception error) when (error is FormatException or ArgumentException or OutOfMemoryException)
        {
            throw new JavaScriptException(new JsString("image must be a JPEG, PNG, or GIF file."));
        }
        Image? shown = picture.Image;
        picture.Image = copy;
        shown?.Dispose();
    }

    public void setWireframe(string id, string? json)
    {
        if (Element(id) is not WireframePanel panel ||
            UiDefinition.GetString(Definition(id), "type") != "wireframe")
        {
            throw new JavaScriptException(new JsString(
                $"Control '{id}' does not display a wireframe."));
        }
        WirePicture parsed = ParseWireframe(json);
        panel.CanvasWidth = parsed.Width;
        panel.CanvasHeight = parsed.Height;
        panel.Boxes = parsed.Boxes;
        panel.Invalidate();
    }

    private readonly record struct WirePicture(float Width, float Height, List<WireBox> Boxes);

    private static WirePicture ParseWireframe(string? json)
    {
        string text = (json ?? "").Trim();
        if (text.Length == 0) return new WirePicture(800, 600, new List<WireBox>());
        JsonDocument document;
        try
        {
            document = JsonDocument.Parse(text);
        }
        catch (JsonException)
        {
            throw new JavaScriptException(new JsString("setWireframe requires a JSON picture."));
        }
        using (document)
        {
            if (document.RootElement.ValueKind != JsonValueKind.Object)
            {
                throw new JavaScriptException(new JsString("setWireframe requires a JSON picture."));
            }
            JsonElement root = document.RootElement;
            JsonElement boxes = default;
            if (root.TryGetProperty("boxes", out boxes) &&
                boxes.ValueKind != JsonValueKind.Array)
            {
                throw new JavaScriptException(new JsString("setWireframe requires a JSON picture."));
            }
            var parsed = new List<WireBox>();
            if (boxes.ValueKind == JsonValueKind.Array)
            {
                foreach (JsonElement box in boxes.EnumerateArray())
                {
                    if (parsed.Count >= 400) break;
                    if (box.ValueKind != JsonValueKind.Object) continue;
                    if (!WireValue(box, "x", out float x) ||
                        !WireValue(box, "y", out float y) ||
                        !WireValue(box, "w", out float w) ||
                        !WireValue(box, "h", out float h) ||
                        w <= 0 || h <= 0 || w > 100000 || h > 100000)
                    {
                        continue;
                    }
                    string label = "";
                    if (box.TryGetProperty("text", out JsonElement textValue) &&
                        textValue.ValueKind == JsonValueKind.String)
                    {
                        label = textValue.GetString() ?? "";
                        if (label.Length > 80) label = label[..80];
                    }
                    bool hot = box.TryGetProperty("hot", out JsonElement hotValue) &&
                        hotValue.ValueKind == JsonValueKind.True;
                    parsed.Add(new WireBox { X = x, Y = y, W = w, H = h, Text = label, Hot = hot });
                }
            }
            return new WirePicture(WireCanvas(root, "width"), WireCanvas(root, "height"), parsed);
        }
    }

    private static float WireCanvas(JsonElement root, string name)
    {
        if (!root.TryGetProperty(name, out _)) return 800;
        return WireValue(root, name, out float value) && value > 0 && value <= 100000 ? value : 800;
    }

    private static bool WireValue(JsonElement parent, string name, out float value)
    {
        value = 0;
        if (!parent.TryGetProperty(name, out JsonElement property) ||
            property.ValueKind != JsonValueKind.Number)
        {
            value = 0;
            return false;
        }
        double number = property.GetDouble();
        if (double.IsNaN(number) || double.IsInfinity(number))
        {
            value = 0;
            return false;
        }
        value = (float)number;
        return true;
    }

    private static byte[] DecodeImage(string data)
    {
        string payload = data.Trim();
        int marker = payload.IndexOf("base64,", StringComparison.Ordinal);
        if (payload.StartsWith("data:", StringComparison.Ordinal) && marker >= 0)
        {
            payload = payload[(marker + 7)..];
        }
        var clean = new System.Text.StringBuilder(payload.Length);
        foreach (char character in payload)
        {
            if (!char.IsWhiteSpace(character)) clean.Append(character);
        }
        return Convert.FromBase64String(clean.ToString());
    }

    internal void BeginAction()
    {
        mutatedText.Clear();
        actionOpen = true;
    }

    internal void EndAction() => actionOpen = false;

    internal void FinishClick(string id)
    {
        actionOpen = false;
        JsonElement definition = Definition(id);
        if (UiDefinition.GetString(definition, "type") != "button") return;
        if (definition.TryGetProperty("icon", out JsonElement icon) &&
            icon.ValueKind == JsonValueKind.String &&
            !string.IsNullOrEmpty(icon.GetString()))
        {
            return;
        }
        if (mutatedText.Contains(id)) return;
        if (Element(id) is Button button)
        {
            button.Text = UiDefinition.GetString(definition, "clickedText", allowWhitespace: true);
        }
    }

    public void setBackground(string id, string? color) => PaintChannel(id, color, true);

    public void SetBackground(string id, string? color) => PaintChannel(id, color, true);

    public void setForeground(string id, string? color) => PaintChannel(id, color, false);

    public void SetForeground(string id, string? color) => PaintChannel(id, color, false);

    private void PaintChannel(string id, string? color, bool background)
    {
        string usage = background
            ? "setBackground requires a control id and a #RRGGBB color."
            : "setForeground requires a control id and a #RRGGBB color.";
        if (color == null)
        {
            throw new JavaScriptException(new JsString(usage));
        }
        Control root = Element(id);
        if (!originalBack.ContainsKey(id))
        {
            var backs = new Dictionary<Control, Color>();
            var fores = new Dictionary<Control, Color>();
            ControlRenderer.CaptureColors(root, backs, fores);
            originalBack[id] = backs;
            originalFore[id] = fores;
        }
        if (color.Length == 0)
        {
            if (background) ControlRenderer.RestoreBackground(root, originalBack[id]);
            else ControlRenderer.RestoreForeground(root, originalFore[id]);
            return;
        }
        if (!IsHexColor(color))
        {
            throw new JavaScriptException(new JsString("Color must be #RRGGBB."));
        }
        Color parsed = ColorTranslator.FromHtml(color);
        if (background) ControlRenderer.PaintBackground(root, parsed);
        else ControlRenderer.PaintForeground(root, parsed);
    }

    private static bool IsHexColor(string color)
    {
        if (color.Length != 7 || color[0] != '#') return false;
        for (int index = 1; index < 7; index++)
        {
            char character = color[index];
            bool hex = character is >= '0' and <= '9' or >= 'a' and <= 'f' or >= 'A' and <= 'F';
            if (!hex) return false;
        }
        return true;
    }

    public void setScriptIndent(bool useTabs, int spaces)
    {
        if (spaces < 1 || spaces > 8)
        {
            throw new JavaScriptException(new JsString(
                "setScriptIndent requires a space count from 1 to 8."));
        }
        JavaScriptHighlight.Configure(useTabs, spaces);
    }

    public void setViKeys(bool enabled)
    {
        ViKeys = enabled;
    }

    public void setPlainKeys(string id, bool enabled)
    {
        string type = UiDefinition.GetString(Definition(id), "type");
        if (type is not ("textField" or "textArea"))
        {
            throw new JavaScriptException(new JsString(
                $"Control '{id}' does not accept plain keys."));
        }
        if (enabled) plainKeys.Add(id);
        else plainKeys.Remove(id);
    }

    public bool HasPlainKeys(string id) => id != null && plainKeys.Contains(id);

    public void setHighlight(string id, string language)
    {
        if (language != "javascript" && language != "text")
        {
            throw new JavaScriptException(new JsString(
                "setHighlight language must be \"javascript\" or \"text\"."));
        }
        Control control = Element(id);
        RichTextBox? box = control as RichTextBox ?? Find<RichTextBox>(control);
        if (box == null)
        {
            throw new JavaScriptException(new JsString(
                $"Highlight is not supported by control '{id}'."));
        }
        JavaScriptHighlight.SetLanguage(box, language);
    }

    public void setVisible(string id, bool visible)
    {
        if (layoutSuspendCount > 0)
        {
            if (!dialogs.ContainsKey(id)) _ = Element(id);
            pendingVisibility[id] = visible;
            return;
        }
        ApplyVisibility(id, visible);
    }

    public void suspendLayout()
    {
        if (layoutSuspendCount++ != 0) return;
        suspendedControls.Clear();
        if (DialogOwner != null)
        {
            SuspendControlTree(DialogOwner);
        }
    }

    public void resumeLayout()
    {
        if (layoutSuspendCount == 0)
        {
            throw new InvalidOperationException("resumeLayout requires a matching suspendLayout.");
        }
        if (layoutSuspendCount > 1)
        {
            layoutSuspendCount--;
            return;
        }

        bool hadVisibilityChanges = pendingVisibility.Count > 0;
        try
        {
            foreach (KeyValuePair<string, bool> change in pendingVisibility)
            {
                ApplyVisibility(change.Key, change.Value);
            }
        }
        finally
        {
            pendingVisibility.Clear();
            for (int index = suspendedControls.Count - 1; index >= 0; index--)
            {
                suspendedControls[index].ResumeLayout(false);
            }
            suspendedControls.Clear();
            layoutSuspendCount = 0;
        }

        if (hadVisibilityChanges)
        {
            LayoutResumed?.Invoke();
            DialogOwner?.PerformLayout();
        }
    }

    private static void SuspendControlTree(Control control, List<Control> suspended)
    {
        control.SuspendLayout();
        suspended.Add(control);
        foreach (Control child in control.Controls)
        {
            SuspendControlTree(child, suspended);
        }
    }

    private void SuspendControlTree(Control control)
    {
        SuspendControlTree(control, suspendedControls);
    }

    private void ApplyVisibility(string id, bool visible)
    {
        if (dialogs.TryGetValue(id, out Form? dialog))
        {
            if (visible)
            {
                if (!dialog.Visible && pendingDialogs.Add(dialog))
                {
                    void ShowDialog()
                    {
                        if (!pendingDialogs.Remove(dialog) ||
                            dialog.IsDisposed ||
                            dialog.Visible)
                        {
                            return;
                        }
                        dialog.DialogResult = DialogResult.None;
                        if (DialogOwner != null) dialog.ShowDialog(DialogOwner);
                        else dialog.ShowDialog();
                    }
                    Control dispatcher = DialogOwner ?? dialog;
                    _ = dispatcher.Handle;
                    dispatcher.BeginInvoke((Action)ShowDialog);
                }
            }
            else
            {
                pendingDialogs.Remove(dialog);
                if (dialog.Visible)
                {
                    dialog.DialogResult = DialogResult.Cancel;
                    dialog.Hide();
                }
            }
            return;
        }
        Element(id).Visible = visible;
    }

    public string? GetValue(string id)
    {
        Control control = Element(id);
        return control switch
        {
            TextBoxBase editor => editor.Text,
            _ when Find<TextBoxBase>(control) is TextBoxBase nestedEditor => nestedEditor.Text,
            _ when Find<ComboBox>(control) is ComboBox combo =>
                combo.SelectedItem?.ToString(),
            _ when Find<ListBox>(control) is ListBox list =>
                list.SelectedItem?.ToString(),
            _ when Find<TrackBar>(control) is TrackBar slider =>
                slider.Value.ToString(),
            _ when FindSelectedRadio(control) is RadioButton radio => radio.Text,
            _ => null
        };
    }

    public string? getValue(string id) => GetValue(id);

    private void AssignEditor(string id, TextBoxBase editor, string value)
    {
        editor.Text = value;
        if (!UiDefinition.OptionalBoolean(Definition(id), "followEnd")) return;
        editor.SelectionStart = editor.TextLength;
        editor.ScrollToCaret();
    }

    public void SetValue(string id, string value)
    {
        Control control = Element(id);
        if (control is TextBoxBase editor)
        {
            AssignEditor(id, editor, value);
            return;
        }
        if (Find<TextBoxBase>(control) is TextBoxBase nestedEditor)
        {
            AssignEditor(id, nestedEditor, value);
            return;
        }
        if (Find<ComboBox>(control) is ComboBox combo)
        {
            if (!combo.Items.Contains(value))
            {
                throw new InvalidDataException($"Value '{value}' is not an option of control '{id}'.");
            }
            combo.SelectedItem = value;
            return;
        }
        if (Find<ListBox>(control) is ListBox list)
        {
            if (!list.Items.Contains(value))
            {
                throw new InvalidDataException($"Value '{value}' is not an option of control '{id}'.");
            }
            list.SelectedItem = value;
            return;
        }
        if (Find<TrackBar>(control) is TrackBar slider &&
            int.TryParse(value, out int sliderValue))
        {
            slider.Value = Math.Clamp(sliderValue, slider.Minimum, slider.Maximum);
            return;
        }
        RadioButton? radio = Find<RadioButton>(control.Controls)
            .FirstOrDefault(option => option.Text == value);
        if (radio is not null)
        {
            radio.Checked = true;
            return;
        }
        throw new InvalidDataException($"Control '{id}' does not expose a writable value.");
    }

    public void setValue(string id, string value) => SetValue(id, value);

    public void reviseText(string id, string value)
    {
        Control control = Element(id);
        if (control is TextBoxBase editor)
        {
            ReviseEditor(editor, value);
            return;
        }
        if (Find<TextBoxBase>(control) is TextBoxBase nestedEditor)
        {
            ReviseEditor(nestedEditor, value);
            return;
        }
        SetValue(id, value);
    }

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

    // Assigning Text parks the caret and the scroll at the start. Put both back
    // while redraw is frozen so the editor does not flash the top of the file.
    private static void ReviseEditor(TextBoxBase editor, string value)
    {
        string next = value ?? "";
        if (string.Equals(editor.Text, next, StringComparison.Ordinal)) return;
        int start = editor.SelectionStart;
        int length = editor.SelectionLength;
        ScrollPoint scroll = new();
        if (editor.IsHandleCreated)
        {
            SendMessagePoint(editor.Handle, EM_GETSCROLLPOS, IntPtr.Zero, ref scroll);
        }
        SendMessage(editor.Handle, WM_SETREDRAW, IntPtr.Zero, IntPtr.Zero);
        try
        {
            editor.Text = next;
            int max = editor.TextLength;
            int caret = Math.Clamp(start, 0, max);
            int selected = Math.Clamp(length, 0, Math.Max(0, max - caret));
            editor.Select(caret, selected);
        }
        finally
        {
            if (editor.IsHandleCreated)
            {
                SendMessagePoint(editor.Handle, EM_SETSCROLLPOS, IntPtr.Zero, ref scroll);
                SendMessage(editor.Handle, WM_SETREDRAW, new IntPtr(1), IntPtr.Zero);
            }
            editor.Invalidate();
        }
    }

    public string getSelection(string id)
    {
        TextBoxBase editor = TextEditor(id);
        return editor.SelectedText ?? "";
    }

    public string selectionRange(string id)
    {
        TextBoxBase editor = TextEditor(id);
        return editor.SelectionStart + " " + (editor.SelectionStart + editor.SelectionLength);
    }

    public int editorPage(string id)
    {
        TextBoxBase editor = TextEditor(id);
        int fontHeight = editor.Font == null ? 0 : editor.Font.Height;
        int lines;
        if (fontHeight < 1) fontHeight = 1;
        lines = editor.ClientSize.Height / fontHeight;
        if (lines < 1) return 1;
        return lines;
    }

    public void setSelection(string id, int start, int end)
    {
        if (start < 0 || end < 0)
        {
            throw new InvalidDataException("Selection indexes must be zero or greater.");
        }
        TextBoxBase editor = TextEditor(id);
        int length = editor.TextLength;
        int from = Math.Min(start, length);
        int to = Math.Min(end, length);
        if (to < from)
        {
            int swap = from;
            from = to;
            to = swap;
        }
        editor.HideSelection = false;
        editor.Focus();
        Point target = editor.GetPositionFromCharIndex(from);
        bool targetVisible = target.Y >= 0 &&
            target.Y + editor.Font.Height <= editor.ClientSize.Height;
        ScrollPoint scroll = new();
        if (editor.IsHandleCreated)
        {
            SendMessagePoint(editor.Handle, EM_GETSCROLLPOS, IntPtr.Zero, ref scroll);
        }
        if (editor.IsHandleCreated) SendMessage(editor.Handle, WM_SETREDRAW, IntPtr.Zero, IntPtr.Zero);
        try
        {
            editor.Select(from, to - from);
            if (editor.IsHandleCreated && targetVisible)
            {
                SendMessagePoint(editor.Handle, EM_SETSCROLLPOS, IntPtr.Zero, ref scroll);
            }
            else
            {
                editor.ScrollToCaret();
            }
        }
        finally
        {
            if (editor.IsHandleCreated)
            {
                SendMessage(editor.Handle, WM_SETREDRAW, new IntPtr(1), IntPtr.Zero);
                editor.Invalidate();
            }
        }
    }

    private TextBoxBase TextEditor(string id)
    {
        string type = UiDefinition.GetString(Definition(id), "type");
        if (type is not ("textField" or "textArea"))
        {
            throw new InvalidDataException($"Control '{id}' does not expose a selection.");
        }
        Control control = Element(id);
        if (control is TextBoxBase editor) return editor;
        if (Find<TextBoxBase>(control) is TextBoxBase nested) return nested;
        throw new InvalidDataException($"Control '{id}' does not expose a selection.");
    }

    public bool GetChecked(string id)
    {
        if (Find<CheckBox>(Element(id)) is CheckBox checkBox)
        {
            return checkBox.Checked;
        }
        throw new InvalidDataException($"Control '{id}' does not expose a checked state.");
    }

    public bool getChecked(string id) => GetChecked(id);

    public void SetChecked(string id, bool checkedValue)
    {
        if (Find<CheckBox>(Element(id)) is CheckBox checkBox)
        {
            checkBox.Checked = checkedValue;
            return;
        }
        throw new InvalidDataException($"Control '{id}' does not expose a checked state.");
    }

    public void setChecked(string id, bool checkedValue) => SetChecked(id, checkedValue);

    public void SetSecure(string id, bool secure)
    {
        if (Find<TextBox>(Element(id)) is TextBox textBox)
        {
            textBox.UseSystemPasswordChar = secure;
            if (textBox.Parent != null)
            {
                foreach (Control child in textBox.Parent.Controls)
                {
                    if (child is Button button && Equals(button.Tag, PasswordField.ToggleTag))
                    {
                        PasswordField.SyncToggle(button, secure);
                    }
                }
            }
            return;
        }
        throw new InvalidDataException($"Control '{id}' does not expose a secure state.");
    }

    public void setSecure(string id, bool secure) => SetSecure(id, secure);

    public bool GetSecure(string id)
    {
        if (Find<TextBox>(Element(id)) is TextBox textBox)
        {
            return textBox.UseSystemPasswordChar;
        }
        return false;
    }

    public bool getSecure(string id) => GetSecure(id);

    internal bool HasStatus => status != null;

    public void SetStatus(string text)
    {
        if (status != null)
        {
            status.Text = text;
        }
    }
    public void setStatus(string text) => SetStatus(text);

    public void SetTitle(string? text)
    {
        if (DialogOwner == null) return;
        DialogOwner.Text = WindowTitle(text);
    }

    public void setTitle(string? text) => SetTitle(text);

    private static string WindowTitle(string? text)
    {
        if (string.IsNullOrEmpty(text)) return "";
        var chars = new char[text.Length];
        for (int index = 0; index < text.Length; index++)
        {
            char ch = text[index];
            chars[index] = ch == '\n' || ch == '\r' || ch == '\t' ? ' ' : ch;
        }
        return new string(chars);
    }

    public void AddPanel(string id) => addPanel(id);

    public void addPanel(string id)
    {
        if (UiDefinition.GetString(Definition(id), "type") != "panel")
        {
            throw new InvalidDataException($"Control '{id}' is not a panel.");
        }
        if (elements.ContainsKey(id))
        {
            throw new InvalidDataException($"Panel '{id}' is already shown.");
        }
        if (mountParent is null || renderControl is null || prepareMount is null)
        {
            throw new InvalidDataException("The window is not ready to add a panel.");
        }
        Control panel = renderControl(id);
        prepareMount(panel);
        mountParent.SuspendLayout();
        try
        {
            mountParent.Controls.Add(panel);
        }
        finally
        {
            mountParent.ResumeLayout(true);
        }
    }

    public void RemovePanel(string id) => removePanel(id);

    public void removePanel(string id)
    {
        if (UiDefinition.GetString(Definition(id), "type") != "panel")
        {
            throw new InvalidDataException($"Control '{id}' is not a panel.");
        }
        if (!elements.TryGetValue(id, out Control? control))
        {
            throw new InvalidDataException($"Panel '{id}' is not shown.");
        }
        UnregisterTree(id);
        control.Parent?.Controls.Remove(control);
        control.Dispose();
    }

    public void setDropMark(string id, int index, string place)
    {
        if (UiDefinition.GetString(Definition(id), "type") != "list")
        {
            throw new InvalidDataException($"Control '{id}' is not a list.");
        }
        if (Find<ListBox>(Element(id)) is not ListBox list)
        {
            throw new InvalidDataException($"Control '{id}' is not a list.");
        }
        if (index < 0 || string.IsNullOrEmpty(place))
        {
            ListReorder.SetMark(list, -1, "");
            return;
        }
        if (place is not ("before" or "after" or "into"))
        {
            throw new InvalidDataException("setDropMark place must be before, after, or into.");
        }
        if (index >= list.Items.Count)
        {
            throw new InvalidDataException("Drop mark index is out of range.");
        }
        ListReorder.SetMark(list, index, place);
    }

    public void setDragSource(string id, int index)
    {
        try
        {
            ApplyDragSource(id, index);
        }
        catch (InvalidDataException exception)
        {
            throw new JavaScriptException(new JsString(exception.Message));
        }
    }

    public void setDragSource(string id, JsValue index)
    {
        if (!TryWhole(index, out int row))
        {
            throw new JavaScriptException(new JsString("Drag source index is out of range."));
        }
        setDragSource(id, row);
    }

    private void ApplyDragSource(string id, int index)
    {
        if (UiDefinition.GetString(Definition(id), "type") != "list")
        {
            throw new InvalidDataException($"Control '{id}' is not a list.");
        }
        if (Find<ListBox>(Element(id)) is not ListBox list)
        {
            throw new InvalidDataException($"Control '{id}' is not a list.");
        }
        if (!ListReorder.HasDragSource(list))
        {
            throw new InvalidDataException($"Control '{id}' does not expose a drag source.");
        }
        ListReorder.SetSource(list, index);
    }

    internal void StoreContextMenu(string id, List<MenuEntry> items) => contextMenus[id] = items;

    internal bool ShowsContextMenu(string id) => contextMenus.ContainsKey(id);

    internal IReadOnlyList<MenuEntry> ContextMenuItems(string id) =>
        contextMenus.TryGetValue(id, out List<MenuEntry>? items)
            ? items
            : Array.Empty<MenuEntry>();

    public void setContextMenu(string id, JsValue items)
    {
        if (UiDefinition.GetString(Definition(id), "type") != "list")
        {
            throw new JavaScriptException(new JsString($"Control '{id}' is not a list."));
        }
        if (!ShowsContextMenu(id))
        {
            throw new JavaScriptException(new JsString(
                $"Control '{id}' does not show a context menu."));
        }
        contextMenus[id] = MenuRenderer.ParseScript(items);
    }

    private static bool TryWhole(JsValue index, out int row)
    {
        row = 0;
        if (!index.IsNumber()) return false;
        double number = index.AsNumber();
        if (!double.IsFinite(number) || number != Math.Truncate(number)) return false;
        if (number < int.MinValue || number > int.MaxValue) return false;
        row = (int)number;
        return true;
    }

    public void setOptions(string id, string[] options) => SetOptions(id, options, null);

    public void setOptions(string id, string[] options, int selectedIndex) =>
        SetOptions(id, options, selectedIndex);

    public void SetOptions(string id, string[] options, int? selectedIndex)
    {
        string type = UiDefinition.GetString(Definition(id), "type");
        if (type is not ("list" or "comboBox"))
        {
            throw new InvalidDataException($"Control '{id}' does not expose options.");
        }
        if (options.Any(option => string.IsNullOrWhiteSpace(option)))
        {
            throw new InvalidDataException("options must be non-empty strings.");
        }
        int index;
        if (options.Length == 0)
        {
            if (selectedIndex is int chosen && chosen != -1)
            {
                throw new InvalidDataException("selectedIndex is out of range.");
            }
            index = -1;
        }
        else if (selectedIndex is int chosen)
        {
            if (chosen < 0 || chosen >= options.Length)
            {
                throw new InvalidDataException("selectedIndex is out of range.");
            }
            index = chosen;
        }
        else
        {
            index = 0;
        }
        Control control = Element(id);
        if (type == "list")
        {
            if (Find<ListBox>(control) is not ListBox list)
            {
                throw new InvalidDataException($"Control '{id}' does not expose options.");
            }
            list.BeginUpdate();
            try
            {
                list.Items.Clear();
                list.Items.AddRange(options);
                list.SelectedIndex = index;
            }
            finally
            {
                list.EndUpdate();
            }
            return;
        }
        if (Find<ComboBox>(control) is not ComboBox combo)
        {
            throw new InvalidDataException($"Control '{id}' does not expose options.");
        }
        combo.BeginUpdate();
        try
        {
            combo.Items.Clear();
            combo.Items.AddRange(options);
            combo.SelectedIndex = index;
        }
        finally
        {
            combo.EndUpdate();
        }
    }

    public string focused()
    {
        if (DialogOwner == null || Form.ActiveForm != DialogOwner) return "";
        Control? control = DialogOwner.ActiveControl;
        while (control != null)
        {
            foreach (KeyValuePair<string, Control> pair in elements)
            {
                if (ReferenceEquals(pair.Value, control)) return pair.Key;
            }
            control = control.Parent;
        }
        return "";
    }

    public int GetSelectedIndex(string id) => getSelectedIndex(id);

    public int getSelectedIndex(string id)
    {
        string type = UiDefinition.GetString(Definition(id), "type");
        Control control = Element(id);
        if (type == "list" && Find<ListBox>(control) is ListBox list)
        {
            return list.SelectedIndex;
        }
        if (type == "comboBox" && Find<ComboBox>(control) is ComboBox combo)
        {
            return combo.SelectedIndex;
        }
        if (type == "tabs" && TabStrips.TryGetValue(control, out TabStripState? tabs))
        {
            return tabs.Index;
        }
        throw new InvalidDataException($"Control '{id}' does not expose a selection index.");
    }

    public void setSelectedIndex(string id, int index)
    {
        Control control = Element(id);
        if (UiDefinition.GetString(Definition(id), "type") != "tabs" ||
            !TabStrips.TryGetValue(control, out TabStripState? tabs))
        {
            throw new JavaScriptException(new JsString($"Control '{id}' is not a tabs control."));
        }
        if (!tabs.Select(index, false))
        {
            throw new JavaScriptException(new JsString("selectedIndex is out of range."));
        }
    }

    private void UnregisterTree(string id)
    {
        if (definitions.TryGetProperty(id, out JsonElement definition))
        {
            string type = UiDefinition.GetString(definition, "type");
            if (type is "panel" or "scrollPanel" or "tabs")
            {
                foreach (JsonElement child in UiDefinition.GetArray(definition, "children").EnumerateArray())
                {
                    UnregisterTree(child.GetString()!);
                }
                if (type == "tabs" &&
                    definition.TryGetProperty("leading", out JsonElement leading) &&
                    leading.ValueKind == JsonValueKind.Array)
                {
                    foreach (JsonElement child in leading.EnumerateArray())
                    {
                        UnregisterTree(child.GetString()!);
                    }
                }
            }
        }
        elements.Remove(id);
    }

    internal JsonElement Definition(string id)
    {
        if (!definitions.TryGetProperty(id, out JsonElement definition))
        {
            throw new InvalidDataException($"Unknown control id: {id}");
        }
        return definition;
    }

    internal Control Element(string id) =>
        elements.TryGetValue(id, out Control? control)
            ? control
            : throw new InvalidDataException($"Control '{id}' has not been rendered.");

    private static T? Find<T>(Control control) where T : Control =>
        control is T matching
            ? matching
            : Find<T>(control.Controls).FirstOrDefault();

    private static IEnumerable<T> Find<T>(Control.ControlCollection controls)
        where T : Control
    {
        foreach (Control control in controls)
        {
            if (control is T matching)
            {
                yield return matching;
            }
            foreach (T nested in Find<T>(control.Controls))
            {
                yield return nested;
            }
        }
    }

    private static RadioButton? FindSelectedRadio(Control control) =>
        Find<RadioButton>(control.Controls).FirstOrDefault(radio => radio.Checked);
}
