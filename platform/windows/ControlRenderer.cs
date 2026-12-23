using System.Drawing;
using System.Drawing.Drawing2D;
using System.Text.Json;
using System.Windows.Forms;

namespace Marino.Windows;

internal sealed class BufferedFlowLayoutPanel : FlowLayoutPanel
{
    internal BufferedFlowLayoutPanel()
    {
        DoubleBuffered = true;
        ResizeRedraw = true;
    }
}

internal sealed class CompositedPanel : Panel
{
    private const int WS_EX_COMPOSITED = 0x02000000;

    protected override CreateParams CreateParams
    {
        get
        {
            CreateParams parameters = base.CreateParams;
            parameters.ExStyle |= WS_EX_COMPOSITED;
            return parameters;
        }
    }
}

internal static class ListReorder
{
    internal sealed class State
    {
        public bool Armed;
        public bool Fixing;
        public bool PassedThreshold;
        public bool PendingClick;
        public bool Tracking;
        public int From = -1;
        public int Mark = -1;
        public string Place = "";
        public Point Press;
        public string LastKey = "";
        public System.Windows.Forms.Timer? Timer;
        public JavaScriptActionRuntime? Runtime;
        public string ControlId = "";
    }

    private static readonly Dictionary<ListBox, State> States = new();

    internal static bool IsArmed(ListBox list) =>
        States.TryGetValue(list, out State? state) && state.Armed;

    internal static bool PassedThreshold(ListBox list) =>
        States.TryGetValue(list, out State? state) && state.PassedThreshold;

    internal static bool DeferChange(ListBox list)
    {
        if (!States.TryGetValue(list, out State? state)) return false;
        if (state.Armed || state.Fixing) return true;
        if ((Control.MouseButtons & MouseButtons.Left) != 0)
        {
            state.PendingClick = true;
            return true;
        }
        state.PendingClick = false;
        return false;
    }

    internal static void SetMark(ListBox list, int index, string place)
    {
        if (!States.TryGetValue(list, out State? state))
        {
            state = new State();
            States[list] = state;
        }
        state.Mark = index;
        state.Place = place ?? "";
        list.Invalidate();
    }

    // setDropMark stores state on any list. Only a reorder list has a drag source.
    internal static bool HasDragSource(ListBox list) =>
        States.TryGetValue(list, out State? state) && state.Runtime != null;

    internal static void SetSource(ListBox list, int index)
    {
        if (!States.TryGetValue(list, out State? state) || state.Runtime == null)
        {
            throw new InvalidDataException("Control does not expose a drag source.");
        }
        if (index < 0 || index >= list.Items.Count)
        {
            throw new InvalidDataException("Drag source index is out of range.");
        }
        state.From = index;
        list.Invalidate();
    }

    internal static void Attach(ListBox list, string controlId, JavaScriptActionRuntime runtime)
    {
        var state = new State
        {
            Runtime = runtime,
            ControlId = controlId,
            Timer = new System.Windows.Forms.Timer { Interval = 50 }
        };
        States[list] = state;
        list.DrawMode = DrawMode.OwnerDrawFixed;
        list.DrawItem += (_, args) => DrawRow(list, state, args);
        state.Timer.Tick += (_, _) => Scroll(list, state);
        list.MouseDown += (_, args) =>
        {
            if (args.Button != MouseButtons.Left) return;
            state.Tracking = true;
            state.Armed = false;
            state.Press = args.Location;
            state.From = list.IndexFromPoint(args.Location);
            state.LastKey = "";
        };
        list.MouseMove += (_, args) => Move(list, state, args.Location);
        list.MouseUp += (_, args) =>
        {
            if (args.Button != MouseButtons.Left) return;
            End(list, state, false);
        };
        list.KeyDown += (_, args) =>
        {
            if (args.KeyCode != Keys.Escape || !state.Armed) return;
            args.Handled = true;
            End(list, state, true);
        };
        list.SelectedIndexChanged += (_, _) =>
        {
            if (!state.Armed || state.Fixing || list.SelectedIndex == state.From) return;
            state.Fixing = true;
            list.SelectedIndex = state.From;
            state.Fixing = false;
        };
        list.Disposed += (_, _) =>
        {
            state.Timer.Stop();
            state.Timer.Dispose();
            States.Remove(list);
        };
    }

    private static void DrawRow(ListBox list, State state, DrawItemEventArgs args)
    {
        if (args.Index < 0 || args.Index >= list.Items.Count) return;
        args.DrawBackground();
        string text = list.Items[args.Index]?.ToString() ?? "";
        bool source = state.Armed && args.Index == state.From;
        Color ink = (args.State & DrawItemState.Selected) != 0
            ? SystemColors.HighlightText
            : args.ForeColor;
        using SolidBrush brush = new(Color.FromArgb(source ? 115 : 255, ink));
        args.Graphics.DrawString(text, args.Font, brush, args.Bounds);
        if (args.Index == state.Mark && state.Place.Length > 0)
        {
            using Pen pen = new(Color.FromArgb(0x62, 0xA0, 0xEA), 3);
            Rectangle bounds = args.Bounds;
            if (state.Place == "before")
            {
                args.Graphics.DrawLine(pen, bounds.Left, bounds.Top + 1, bounds.Right, bounds.Top + 1);
            }
            else if (state.Place == "after")
            {
                args.Graphics.DrawLine(pen, bounds.Left, bounds.Bottom - 2, bounds.Right, bounds.Bottom - 2);
            }
            else if (state.Place == "into")
            {
                args.Graphics.DrawRectangle(pen, Rectangle.Inflate(bounds, -2, -2));
            }
        }
        args.DrawFocusRectangle();
    }

    private static bool TryPlace(ListBox list, Point point, out int index, out string place)
    {
        index = -1;
        place = "";
        if (list.Items.Count == 0) return false;
        index = list.IndexFromPoint(point);
        if (index < 0)
        {
            Rectangle first = list.GetItemRectangle(0);
            if (point.Y < first.Top + first.Height / 2)
            {
                index = 0;
                place = "before";
            }
            else
            {
                index = list.Items.Count - 1;
                place = "after";
            }
            return true;
        }
        Rectangle rect = list.GetItemRectangle(index);
        double fraction = rect.Height > 0 ? (point.Y - rect.Top) / (double)rect.Height : 0.5;
        if (fraction < 0.28) place = "before";
        else if (fraction > 0.72) place = "after";
        else place = "into";
        return true;
    }

    private static void Report(ListBox list, State state, Point point)
    {
        if (state.Runtime == null || !TryPlace(list, point, out int index, out string place)) return;
        string key = index + ":" + place;
        if (key == state.LastKey) return;
        state.LastKey = key;
        state.Runtime.Invoke(state.ControlId, "reorder", state.From, index, place);
    }

    private static void Move(ListBox list, State state, Point point)
    {
        if (!state.Tracking || state.Runtime == null) return;
        int dx = point.X - state.Press.X;
        int dy = point.Y - state.Press.Y;
        if (!state.Armed)
        {
            if (dx * dx + dy * dy < 64) return;
            state.PassedThreshold = true;
            state.PendingClick = false;
            if (state.From < 0)
            {
                state.Tracking = false;
                return;
            }
            if (!state.Runtime.Invoke(state.ControlId, "reorder", state.From, state.From, "start"))
            {
                state.Tracking = false;
                return;
            }
            state.Armed = true;
            state.PendingClick = false;
            list.Capture = true;
            list.Cursor = Cursors.SizeAll;
            state.Timer?.Start();
        }
        Report(list, state, point);
    }

    private static void Scroll(ListBox list, State state)
    {
        if (!state.Armed) return;
        Point point = list.PointToClient(Cursor.Position);
        if (point.Y < 24 && list.TopIndex > 0) list.TopIndex -= 1;
        else if (point.Y > list.ClientSize.Height - 24 && list.TopIndex < list.Items.Count - 1)
        {
            list.TopIndex += 1;
        }
        else
        {
            return;
        }
        Report(list, state, point);
    }

    private static void End(ListBox list, State state, bool cancel)
    {
        bool armed = state.Armed;
        bool pending = state.PendingClick;
        state.Tracking = false;
        state.Armed = false;
        state.PendingClick = false;
        state.PassedThreshold = false;
        state.Timer?.Stop();
        list.Capture = false;
        list.Cursor = Cursors.Default;
        state.Mark = -1;
        state.Place = "";
        list.Invalidate();
        if (state.Runtime == null) return;
        if (armed)
        {
            state.Runtime.Invoke(state.ControlId, "reorder", state.From, -1, cancel ? "cancel" : "drop");
            return;
        }
        if (pending && !cancel)
        {
            state.Runtime.Invoke(state.ControlId, "change");
        }
    }
}

internal sealed class TabStripState
{
    internal readonly List<Control> Pages = new();
    internal readonly List<Button> Tabs = new();
    internal int Index;

    internal bool Select(int index, bool reveal)
    {
        if (index < 0 || index >= Pages.Count) return false;
        bool open = reveal;
        if (!reveal)
        {
            foreach (Control page in Pages)
            {
                if (page.Visible) open = true;
            }
        }
        Index = index;
        for (int page = 0; page < Pages.Count; page++)
        {
            Pages[page].Visible = open && page == index;
            Button tab = Tabs[page];
            bool selected = page == index;
            tab.BackColor = selected
                ? Color.FromArgb(40, 128, 128, 128)
                : Color.Transparent;
            FontStyle style = selected ? FontStyle.Bold : FontStyle.Regular;
            if (tab.Font.Style != style)
            {
                Font previous = tab.Font;
                tab.Font = new Font(previous, style);
                if (!ReferenceEquals(previous, Control.DefaultFont)) previous.Dispose();
            }
        }
        return true;
    }
}

internal sealed class ControlRenderer
{
    private static readonly object ControlRootTag = new();
    private readonly JsonElement controls;
    private readonly ToolStripStatusLabel? status;
    private readonly UiDom dom;
    private readonly JavaScriptActionRuntime actionRuntime;
    private int width;
    private int availableHeight;
    private readonly Dictionary<Control, int> widthOffsets = new();
    private readonly Dictionary<Control, JsonElement> groups = new();
    private readonly Dictionary<Control, Padding> crossAlignBase = new();
    private readonly Dictionary<Control, double> aspectRatios = new();
    private readonly Dictionary<Control, ControlSizeSpec> sizes = new();
    private readonly HashSet<Control> wrappingLabels = new();
    private readonly Dictionary<Control, int> maxWidths = new();
    private readonly Dictionary<Button, string> iconButtons = new();
    private readonly HashSet<Control> matchFields = new();
    private bool sizingMatchField;
    private readonly Dictionary<Control, Control> heightFillers = new();
    private readonly HashSet<Control> assignedWidths = new();
    private readonly HashSet<Control> assignedHeights = new();
    private readonly Dictionary<Control, JsonElement> responsiveVisibility = new();
    private readonly Color? themeBackground;
    private readonly Color? themeForeground;
    private readonly Form? owner;

    internal ControlRenderer(
        JsonElement controls, ToolStripStatusLabel? status, UiDom dom,
        JavaScriptActionRuntime actionRuntime, int width, UiDefinition.ThemeColors theme,
        Form? owner)
    {
        this.controls = controls;
        this.status = status;
        this.dom = dom;
        this.actionRuntime = actionRuntime;
        this.width = width;
        themeBackground = theme.Background;
        themeForeground = theme.Foreground;
        this.owner = owner;
    }

    private void ShowStatus(string text)
    {
        if (status != null)
        {
            status.Text = text;
        }
    }

    private static readonly HashSet<ListBox> QuietLists = new();

    private static bool ListIsQuiet(ListBox list) => QuietLists.Contains(list);

    private static void RepeatListClick(ListBox list, Action repeat)
    {
        bool moved = false;
        list.SelectedIndexChanged += (_, _) =>
        {
            if (ListIsQuiet(list)) return;
            if ((Control.MouseButtons & MouseButtons.Left) != 0)
            {
                moved = true;
            }
        };
        list.MouseUp += (_, args) =>
        {
            bool wasMove = moved;
            moved = false;
            if (args.Button != MouseButtons.Left || wasMove ||
                ListReorder.IsArmed(list) || ListReorder.PassedThreshold(list)) return;
            int hit = list.IndexFromPoint(args.Location);
            if (hit >= 0 && hit == list.SelectedIndex)
            {
                repeat();
            }
        };
    }

    internal Control Render(string controlId)
    {
        JsonElement spec = controls.GetProperty(controlId);
        Control control = RenderControlContent(controlId);
        if (spec.TryGetProperty("margin", out JsonElement margin))
        {
            int pixels = UiDefinition.GetNonNegativeInt(spec, "margin");
            control.Margin = new Padding(pixels);
        }
        if (spec.TryGetProperty("padding", out JsonElement padding))
        {
            int pixels = UiDefinition.GetNonNegativeInt(spec, "padding");
            control.Padding = new Padding(pixels);
        }
        if (spec.TryGetProperty("maxWidth", out _))
        {
            int maxWidth = UiDefinition.GetPositiveInt(spec, "maxWidth");
            maxWidths[control] = maxWidth;
            control.MaximumSize = new Size(
                Math.Max(1, Math.Min(maxWidth, width - control.Margin.Horizontal)), 0);
        }
        UiDefinition.ControlDimension? controlWidth =
            spec.TryGetProperty("width", out _)
                ? UiDefinition.GetDimension(spec, "width") : null;
        UiDefinition.ControlDimension? controlHeight =
            spec.TryGetProperty("height", out _)
                ? UiDefinition.GetDimension(spec, "height")
                : UiDefinition.GetString(spec, "type") == "radioGroup"
                    ? new UiDefinition.ControlDimension(control.Height, null)
                    : null;
        if (controlWidth is UiDefinition.ControlDimension widthDimension)
        {
            control.AutoSize = false;
            control.Width = widthDimension.Resolve(width);
        }
        if (controlHeight is UiDefinition.ControlDimension heightDimension &&
            (UiDefinition.GetString(spec, "type") != "scrollPanel" ||
             heightDimension.Percent is not null))
        {
            control.AutoSize = false;
            if (heightDimension.Percent is null || availableHeight > 0)
            {
                control.Height = heightDimension.Resolve(availableHeight) +
                    (UiDefinition.GetString(spec, "type") == "scrollPanel" ? 28 : 0);
            }
        }
        if (UiDefinition.OptionalBoolean(spec, "matchField"))
        {
            matchFields.Add(control);
            control.AutoSize = false;
        }
        bool center = spec.TryGetProperty("center", out JsonElement centerValue) &&
            centerValue.GetBoolean();
        if (controlWidth is not null || controlHeight is not null || center)
        {
            sizes[control] = new ControlSizeSpec(
                controlWidth,
                UiDefinition.GetString(spec, "type") == "scrollPanel" &&
                    controlHeight is { Percent: null } ? null : controlHeight,
                center,
                control.Margin,
                UiDefinition.GetString(spec, "type") == "scrollPanel");
            if (center)
            {
                    int extra = Math.Max(0, width - control.Width -
                        control.Margin.Left - control.Margin.Right) / 2;
                    control.Margin = new Padding(
                        control.Margin.Left + extra, control.Margin.Top,
                        control.Margin.Right + extra, control.Margin.Bottom);
            }
        }
        if (spec.TryGetProperty("aspectRatio", out JsonElement aspectValue) &&
            aspectValue.ValueKind == JsonValueKind.Number)
        {
            aspectRatios[control] = aspectValue.GetDouble();
        }
        control.Tag = ControlRootTag;
        if (UiDefinition.GetString(spec, "type") is "textField" or "textArea" &&
            spec.TryGetProperty("plainKeys", out JsonElement plainKeys) &&
            plainKeys.ValueKind == JsonValueKind.True)
        {
            dom.setPlainKeys(controlId, true);
        }
        if (spec.TryGetProperty("media", out JsonElement media))
        {
            responsiveVisibility[control] = media;
            control.Visible = UiDefinition.ResolveControlVisibility(media, width);
        }
        ApplyFontSize(spec, control);
        ApplyColors(spec, control);
        if (control is Button iconButton &&
            iconButtons.TryGetValue(iconButton, out string? iconName))
        {
            Image? previous = iconButton.Image;
            iconButton.Image = ButtonIcons.Draw(iconName, iconButton.ForeColor);
            previous?.Dispose();
        }
        ApplyBorder(spec, control);
        dom.Register(controlId, control);
        BindActions(controlId, spec, control);
        return control;
    }

    internal void SetButtonIcon(Button button, string name)
    {
        iconButtons[button] = name;
        Image? previous = button.Image;
        button.Image = ButtonIcons.Draw(name, button.ForeColor);
        button.Text = "";
        previous?.Dispose();
    }

    private void BindActions(string controlId, JsonElement spec, Control root)
    {
        if (!spec.TryGetProperty("actions", out JsonElement actions))
        {
            return;
        }
        foreach (JsonProperty action in actions.EnumerateObject())
        {
            switch (action.Name)
            {
                case "click":
                    if (root is not Button)
                    {
                        root.Cursor = Cursors.Hand;
                        root.AccessibleName = "Choose color";
                    }
                    root.Click += (_, _) => actionRuntime.Invoke(controlId, "click");
                    break;
                case "change":
                    string type = UiDefinition.GetString(spec, "type");
                    if (type == "tabs")
                    {
                        break;
                    }
                    if (type == "checkbox")
                    {
                        Find<CheckBox>(root).First().CheckedChanged +=
                            (_, _) => actionRuntime.Invoke(controlId, "change");
                    }
                    else if (type == "radioGroup")
                    {
                        foreach (RadioButton radio in Find<RadioButton>(root))
                        {
                            radio.CheckedChanged += (_, _) =>
                            {
                                if (radio.Checked) actionRuntime.Invoke(controlId, "change");
                            };
                        }
                    }
                    else if (type == "comboBox")
                    {
                        Find<ComboBox>(root).First().SelectedIndexChanged +=
                            (_, _) => actionRuntime.Invoke(controlId, "change");
                    }
                    else
                    {
                        ListBox list = Find<ListBox>(root).First();
                        list.SelectedIndexChanged +=
                            (_, _) =>
                            {
                                if (ListIsQuiet(list) || ListReorder.DeferChange(list)) return;
                                actionRuntime.Invoke(controlId, "change");
                            };
                        RepeatListClick(list, () => actionRuntime.Invoke(controlId, "change"));
                    }
                    break;
                case "input":
                    if (UiDefinition.GetString(spec, "type") is "textField" or "textArea")
                    {
                        Find<TextBoxBase>(root).First().TextChanged += (sender, _) =>
                        {
                            if (sender is RichTextBox rich && JavaScriptHighlight.IsUpdating(rich))
                            {
                                return;
                            }
                            actionRuntime.Invoke(controlId, "input");
                        };
                    }
                    else
                    {
                        Find<TrackBar>(root).First().Scroll +=
                            (_, _) => actionRuntime.Invoke(controlId, "input");
                    }
                    break;
                case "enter":
                    Find<TextBox>(root).First().KeyDown += (_, eventArgs) =>
                    {
                        if (eventArgs.KeyCode == Keys.Enter)
                        {
                            eventArgs.Handled = true;
                            eventArgs.SuppressKeyPress = true;
                            actionRuntime.Invoke(controlId, "enter");
                        }
                    };
                    break;
            }
        }
    }

    private static IEnumerable<T> Find<T>(Control root) where T : Control
    {
        if (root is T matchingRoot)
        {
            yield return matchingRoot;
        }
        foreach (Control child in root.Controls)
        {
            if (child is T matching)
            {
                yield return matching;
            }
            foreach (T nested in Find<T>(child))
            {
                yield return nested;
            }
        }
    }

    private Control RenderControlContent(string controlId)
    {
        JsonElement spec = controls.GetProperty(controlId);
        string type = UiDefinition.GetString(spec, "type");
        switch (type)
        {
            case "label":
            {
                bool hasHeight = spec.TryGetProperty("height", out _);
                var label = new Label
                {
                    Text = UiDefinition.GetString(spec, "text"),
                    AutoSize = !hasHeight,
                    TextAlign = hasHeight ? ContentAlignment.MiddleLeft : ContentAlignment.TopLeft,
                    MaximumSize = new Size(Math.Max(1, width), 0),
                    Margin = new Padding(3, 6, 3, 6)
                };
                wrappingLabels.Add(label);
                return label;
            }
            case "button":
            {
                string text = UiDefinition.GetString(spec, "text", allowWhitespace: true);
                string clickedText = UiDefinition.GetString(spec, "clickedText", allowWhitespace: true);
                string? iconName = UiDefinition.ButtonIcon(spec);
                var button = new Button
                {
                    Text = iconName == null ? text : "",
                    AutoSize = true,
                    AccessibleName = text,
                    Margin = new Padding(3)
                };
                if (iconName != null)
                {
                    button.AutoSizeMode = AutoSizeMode.GrowAndShrink;
                    iconButtons[button] = iconName;
                    button.TextImageRelation = TextImageRelation.Overlay;
                    button.ImageAlign = ContentAlignment.MiddleCenter;
                    button.Padding = new Padding(6);
                    ButtonIcons.Tips.SetToolTip(button, text);
                }
                UsePointingHand(button);
                button.Click += (_, _) => ShowStatus(clickedText);
                return button;
            }
            case "comboBox":
            {
                string? caption = spec.TryGetProperty("label", out _)
                    ? UiDefinition.GetString(spec, "label")
                    : null;
                string statusLabel = caption ?? controlId;
                string[] options = UiDefinition.GetOptions(spec);
                var combo = new ComboBox
                {
                    DropDownStyle = ComboBoxStyle.DropDownList,
                    Width = width - 8
                };
                combo.Items.AddRange(options);
                Track(combo, -8);
                combo.SelectedIndex = UiDefinition.GetSelectedIndex(spec, options.Length);
                combo.SelectedIndexChanged += (_, _) =>
                {
                    if (combo.SelectedItem is string selected)
                    {
                        ShowStatus($"{statusLabel}: {selected}");
                    }
                };
                return caption == null ? combo : LabeledControl(caption, combo);
            }
            case "textField":
            {
                string? caption = spec.TryGetProperty("label", out _)
                    ? UiDefinition.GetString(spec, "label")
                    : null;
                string statusLabel = caption ?? controlId;
                bool isPassword = UiDefinition.OptionalBoolean(spec, "password");
                var textBox = new TextBox
                {
                    Text = UiDefinition.GetString(spec, "value", allowEmpty: true),
                    PlaceholderText = UiDefinition.OptionalString(spec, "placeholder"),
                    UseSystemPasswordChar = isPassword,
                    Width = width - 8
                };
                textBox.TextChanged += (_, _) =>
                {
                    ShowStatus(textBox.UseSystemPasswordChar
                        ? $"{statusLabel}: hidden"
                        : $"{statusLabel}: {textBox.Text}");
                };
                if (!isPassword)
                {
                    Track(textBox, -8);
                    return caption == null ? textBox : LabeledControl(caption, textBox);
                }

                int fieldHeight = Math.Max(textBox.PreferredSize.Height, 23);
                var toggle = new Button
                {
                    AutoSize = false,
                    Size = new Size(fieldHeight + 8, fieldHeight),
                    Margin = new Padding(6, 0, 0, 0),
                    Text = "",
                    TabStop = true,
                    Tag = PasswordField.ToggleTag
                };
                UsePointingHand(toggle);
                var row = new BufferedFlowLayoutPanel
                {
                    FlowDirection = FlowDirection.LeftToRight,
                    WrapContents = false,
                    AutoSize = false,
                    Width = width - 8,
                    Height = fieldHeight + textBox.Margin.Vertical,
                    Margin = new Padding(0),
                    Padding = new Padding(0)
                };
                void FitRow()
                {
                    int used = toggle.Width + toggle.Margin.Horizontal + textBox.Margin.Horizontal;
                    int available = row.ClientSize.Width - used;
                    if (available > 40 && textBox.Width != available)
                    {
                        textBox.Width = available;
                    }
                }
                row.SizeChanged += (_, _) => FitRow();
                toggle.ForeColorChanged += (_, _) =>
                    PasswordField.SyncToggle(toggle, textBox.UseSystemPasswordChar);
                toggle.Click += (_, _) =>
                {
                    textBox.UseSystemPasswordChar = !textBox.UseSystemPasswordChar;
                    PasswordField.SyncToggle(toggle, textBox.UseSystemPasswordChar);
                };
                row.Controls.Add(textBox);
                row.Controls.Add(toggle);
                Track(row, -8);
                PasswordField.SyncToggle(toggle, isPassword);
                FitRow();
                return caption == null ? row : LabeledControl(caption, row);
            }
            case "textArea":
            {
                string label = UiDefinition.GetString(spec, "label");
                string value = UiDefinition.GetString(spec, "value", allowEmpty: true);
                bool readOnly = UiDefinition.OptionalBoolean(spec, "readOnly");
                bool highlight = spec.TryGetProperty("highlight", out JsonElement highlightValue) &&
                                 highlightValue.ValueKind == JsonValueKind.String &&
                                 highlightValue.GetString() == "javascript";
                Control editor;
                Label? syntaxMessage = null;
                Control? syntaxHost = null;
                if (highlight)
                {
                    var box = new CodeTextBox
                    {
                        DetectUrls = false,
                        WordWrap = true,
                        ScrollBars = RichTextBoxScrollBars.Vertical,
                        Font = new Font(FontFamily.GenericMonospace, 10f),
                        ReadOnly = readOnly,
                        AcceptsTab = !readOnly,
                        Text = value,
                        Dock = DockStyle.Fill
                    };
                    var gutter = new EditorGutter(box) { Dock = DockStyle.Left };
                    var row = new CompositedPanel
                    {
                        Height = 96,
                        Width = width - 8,
                        BackColor = SystemColors.Window
                    };
                    row.Controls.Add(box);
                    row.Controls.Add(gutter);
                    box.KeyDown += (_, args) =>
                    {
                        if (JavaScriptHighlight.HandleKeyDown(box, args))
                        {
                            args.Handled = true;
                            args.SuppressKeyPress = true;
                        }
                    };
                    box.KeyPress += (_, args) =>
                    {
                        if (JavaScriptHighlight.HandleKeyPress(box, args))
                        {
                            args.Handled = true;
                        }
                    };
                    int lineHeight = box.Font.Height + 4;
                    syntaxMessage = new Label
                    {
                        AutoSize = false,
                        AutoEllipsis = true,
                        UseMnemonic = false,
                        Height = lineHeight,
                        MinimumSize = new Size(0, lineHeight),
                        MaximumSize = new Size(int.MaxValue, lineHeight),
                        Width = Math.Max(1, width - 8),
                        ForeColor = Color.FromArgb(0xD3, 0x2F, 0x2F),
                        Margin = new Padding(0, 2, 0, 0),
                        Visible = false
                    };
                    Label message = syntaxMessage;
                    JavaScriptHighlight.Attach(box, message);
                    JavaScriptHighlight.SyntaxIssue? issue = JavaScriptHighlight.Check(box.Text);
                    message.Text = JavaScriptHighlight.Describe(issue);
                    message.Visible = message.Text.Length > 0;
                    JavaScriptHighlight.Apply(box, issue);
                    int depth = 0;
                    bool recheck = false;
                    var refresh = new System.Windows.Forms.Timer { Interval = 40 };
                    refresh.Tick += (_, _) =>
                    {
                        refresh.Stop();
                        if (depth > 0 || box.IsDisposed) return;
                        bool parse = recheck;
                        recheck = false;
                        depth++;
                        try
                        {
                            bool javascript = JavaScriptHighlight.UsesJavaScript(box);
                            if (!javascript) issue = null;
                            else if (parse) issue = JavaScriptHighlight.Check(box.Text ?? "");
                            string description = JavaScriptHighlight.Describe(issue);
                            bool show = description.Length > 0;
                            bool relayout = message.Visible != show;
                            message.Width = Math.Max(1, box.Width);
                            message.Text = description;
                            message.Visible = show;
                            JavaScriptHighlight.Apply(box, issue, javascript);
                            if (relayout && syntaxHost is not null && syntaxHost.IsHandleCreated)
                            {
                                FitLabeledList(syntaxHost);
                            }
                        }
                        finally
                        {
                            depth--;
                        }
                    };
                    void Schedule(bool parse)
                    {
                        if (parse) recheck = true;
                        refresh.Stop();
                        refresh.Start();
                    }
                    box.TextChanged += (_, _) =>
                    {
                        if (depth > 0) return;
                        if (!readOnly) ShowStatus($"{label}: {box.Text}");
                        Schedule(true);
                    };
                    box.Resize += (_, _) =>
                    {
                        message.Width = Math.Max(1, box.Width);
                        Schedule(false);
                    };
                    box.VScroll += (_, _) => Schedule(false);
                    editor = row;
                }
                else
                {
                    var textBox = new TextBox
                    {
                        Multiline = true,
                        AcceptsReturn = true,
                        ScrollBars = ScrollBars.Vertical,
                        Height = 96,
                        ReadOnly = readOnly,
                        Text = value,
                        Width = width - 8
                    };
                    if (readOnly)
                    {
                        textBox.Font = new Font(FontFamily.GenericMonospace, 10f);
                    }
                    else
                    {
                        textBox.TextChanged += (_, _) => ShowStatus($"{label}: {textBox.Text}");
                    }
                    editor = textBox;
                }
                Track(editor, -8);
                Control labeled = LabeledControl(label, editor);
                if (syntaxMessage != null)
                {
                    labeled.Controls.Add(syntaxMessage);
                    syntaxHost = labeled;
                }
                if (spec.TryGetProperty("height", out _))
                {
                    heightFillers[labeled] = editor;
                }
                return labeled;
            }
            case "checkbox":
            {
                string label = UiDefinition.GetString(spec, "label");
                var checkBox = new CheckBox
                {
                    Text = label,
                    Checked = UiDefinition.GetBoolean(spec, "checked"),
                    AutoSize = true,
                    Margin = new Padding(3, 6, 3, 6)
                };
                checkBox.CheckedChanged += (_, _) =>
                    ShowStatus($"{label}: {(checkBox.Checked ? "on" : "off")}");
                return checkBox;
            }
            case "radioGroup":
            {
                string label = UiDefinition.GetString(spec, "label");
                string[] options = UiDefinition.GetOptions(spec);
                int selectedIndex = UiDefinition.GetSelectedIndex(spec, options.Length);
                var group = new GroupBox
                {
                    Text = label,
                    Width = width,
                    Height = Math.Max(64, 34 + options.Length * 28),
                    Margin = new Padding(3, 6, 3, 6)
                };
                Track(group, 0);
                var optionList = new BufferedFlowLayoutPanel
                {
                    Dock = DockStyle.Fill,
                    FlowDirection = FlowDirection.LeftToRight,
                    WrapContents = true,
                    Padding = new Padding(6)
                };
                for (int index = 0; index < options.Length; index++)
                {
                    int optionIndex = index;
                    var radio = new RadioButton
                    {
                        Text = options[index],
                        AutoSize = true,
                        Checked = index == selectedIndex
                    };
                    radio.CheckedChanged += (_, _) =>
                    {
                        if (radio.Checked)
                        {
                            ShowStatus($"{label}: {options[optionIndex]}");
                        }
                    };
                    optionList.Controls.Add(radio);
                }
                group.Controls.Add(optionList);
                return group;
            }
            case "slider":
            {
                string label = UiDefinition.GetString(spec, "label");
                int min = UiDefinition.GetInt(spec, "min");
                int max = UiDefinition.GetInt(spec, "max");
                int initialValue = UiDefinition.GetInt(spec, "value");
                var valueLabel = new Label
                {
                    Text = $"{label}: {initialValue}",
                    AutoSize = true
                };
                var trackBar = new TrackBar
                {
                    Minimum = min,
                    Maximum = max,
                    Value = initialValue,
                    TickStyle = TickStyle.None,
                    Width = width - 8
                };
                Track(trackBar, -8);
                trackBar.ValueChanged += (_, _) =>
                {
                    valueLabel.Text = $"{label}: {trackBar.Value}";
                    ShowStatus(valueLabel.Text);
                };
                var panel = NewControlPanel();
                panel.Controls.Add(valueLabel);
                panel.Controls.Add(trackBar);
                return panel;
            }
            case "list":
            {
                string label = UiDefinition.GetString(spec, "label");
                string[] options = UiDefinition.GetOptions(spec);
                var list = new ListBox
                {
                    Height = 96,
                    Width = width - 8
                };
                bool fillsHeight = spec.TryGetProperty("height", out _);
                if (fillsHeight)
                {
                    list.IntegralHeight = false;
                }
                list.Items.AddRange(options);
                Track(list, -8);
                list.SelectedIndex = UiDefinition.GetSelectedIndex(spec, options.Length);
                list.SelectedIndexChanged += (_, _) =>
                {
                    if (ListIsQuiet(list) || ListReorder.IsArmed(list)) return;
                    if (list.SelectedItem is string selected)
                    {
                        ShowStatus($"{label}: {selected}");
                    }
                };
                if (spec.TryGetProperty("contextMenu", out JsonElement contextMenu))
                {
                    dom.StoreContextMenu(controlId, MenuRenderer.FromJson(contextMenu));
                    var menu = new ContextMenuStrip();
                    MenuRenderer.Rebuild(
                        menu, dom.ContextMenuItems(controlId), status, actionRuntime, dom);
                    int rightIndex = -1;
                    bool rightClick = false;
                    list.ContextMenuStrip = menu;
                    list.MouseDown += (_, args) =>
                    {
                        if (args.Button != MouseButtons.Right) return;
                        rightClick = true;
                        rightIndex = list.IndexFromPoint(args.Location);
                        if (rightIndex < 0) return;
                        QuietLists.Add(list);
                        list.SelectedIndex = rightIndex;
                        QuietLists.Remove(list);
                    };
                    menu.Opening += (_, args) =>
                    {
                        int index = rightClick ? rightIndex : list.SelectedIndex;
                        rightClick = false;
                        if (index < 0) index = -1;
                        actionRuntime.Invoke(controlId, "context", index: index);
                        IReadOnlyList<MenuEntry> items = dom.ContextMenuItems(controlId);
                        MenuRenderer.Rebuild(menu, items, status, actionRuntime, dom);
                        if (items.Count == 0) args.Cancel = true;
                    };
                }
                RepeatListClick(list, () =>
                {
                    if (list.SelectedItem is string selected)
                    {
                        ShowStatus($"{label}: {selected}");
                    }
                });
                if (spec.TryGetProperty("actions", out JsonElement listActions) &&
                    listActions.TryGetProperty("reorder", out _))
                {
                    ListReorder.Attach(list, controlId, actionRuntime);
                }
                Control labeled = LabeledControl(label, list);
                if (fillsHeight)
                {
                    heightFillers[labeled] = list;
                }
                return labeled;
            }
            case "panel":
            {
                var panel = new BufferedFlowLayoutPanel
                {
                    AutoSize = true,
                    Width = width,
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false,
                    Margin = Padding.Empty
                };
                foreach (JsonElement child in UiDefinition.GetArray(spec, "children").EnumerateArray())
                {
                    panel.Controls.Add(Render(child.GetString()!));
                }
                Track(panel, 0);
                return panel;
            }
            case "tabs":
            {
                string PageTitle(JsonElement page, string id)
                {
                    if (page.TryGetProperty("title", out JsonElement title) &&
                        title.ValueKind == JsonValueKind.String &&
                        !string.IsNullOrWhiteSpace(title.GetString()))
                    {
                        return title.GetString()!;
                    }
                    if (page.TryGetProperty("label", out JsonElement label) &&
                        label.ValueKind == JsonValueKind.String &&
                        !string.IsNullOrWhiteSpace(label.GetString()))
                    {
                        return label.GetString()!;
                    }
                    if (page.TryGetProperty("text", out JsonElement text) &&
                        text.ValueKind == JsonValueKind.String &&
                        !string.IsNullOrWhiteSpace(text.GetString()))
                    {
                        return text.GetString()!;
                    }
                    return id;
                }
                var state = new TabStripState();
                var root = new BufferedFlowLayoutPanel
                {
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false,
                    AutoSize = true,
                    AutoSizeMode = AutoSizeMode.GrowAndShrink,
                    Margin = Padding.Empty
                };
                var header = new BufferedFlowLayoutPanel
                {
                    FlowDirection = FlowDirection.LeftToRight,
                    WrapContents = false,
                    AutoSize = true,
                    AutoSizeMode = AutoSizeMode.GrowAndShrink,
                    Margin = Padding.Empty
                };
                var pages = new BufferedFlowLayoutPanel
                {
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false,
                    AutoSize = true,
                    AutoSizeMode = AutoSizeMode.GrowAndShrink,
                    Margin = Padding.Empty
                };
                if (spec.TryGetProperty("leading", out JsonElement leading) &&
                    leading.ValueKind == JsonValueKind.Array)
                {
                    foreach (JsonElement child in leading.EnumerateArray())
                    {
                        header.Controls.Add(Render(child.GetString()!));
                    }
                }
                int pageIndex = 0;
                foreach (JsonElement child in UiDefinition.GetArray(spec, "children").EnumerateArray())
                {
                    string childId = child.GetString()!;
                    string title = PageTitle(controls.GetProperty(childId), childId);
                    Control page = Render(childId);
                    int captured = pageIndex;
                    string capturedTitle = title;
                    var tab = new Button
                    {
                        Text = title,
                        AutoSize = true,
                        AutoSizeMode = AutoSizeMode.GrowAndShrink,
                        FlatStyle = FlatStyle.Flat,
                        Margin = new Padding(0, 0, 2, 0),
                        Padding = new Padding(12, 4, 12, 4),
                        UseVisualStyleBackColor = false,
                        BackColor = Color.Transparent,
                        Cursor = Cursors.Hand
                    };
                    tab.FlatAppearance.BorderSize = 0;
                    tab.Click += (_, _) =>
                    {
                        state.Select(captured, true);
                        ShowStatus(capturedTitle);
                        actionRuntime.Invoke(controlId, "change");
                    };
                    header.Controls.Add(tab);
                    pages.Controls.Add(page);
                    state.Tabs.Add(tab);
                    state.Pages.Add(page);
                    pageIndex++;
                }
                root.Controls.Add(header);
                root.Controls.Add(pages);
                dom.TabStrips[root] = state;
                int selected = UiDefinition.GetInt(spec, "selectedIndex");
                state.Select(selected, true);
                return root;
            }
            case "group":
            {
                var group = new BufferedFlowLayoutPanel
                {
                    AutoSize = true,
                    AutoSizeMode = AutoSizeMode.GrowAndShrink,
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false,
                    Margin = new Padding(3)
                };
                foreach (JsonElement child in UiDefinition.GetArray(spec, "children").EnumerateArray())
                {
                    group.Controls.Add(Render(child.GetString()!));
                }
                if (spec.TryGetProperty("layout", out JsonElement groupLayout))
                {
                    RegisterGroup(group, groupLayout);
                }
                return group;
            }
            case "scrollPanel":
            {
                string label = UiDefinition.GetString(spec, "label");
                UiDefinition.ControlDimension panelHeightSpec =
                    UiDefinition.GetDimension(spec, "height");
                int panelHeight = panelHeightSpec.Percent is null
                    ? panelHeightSpec.Pixels : 0;
                var group = new GroupBox
                {
                    Text = label,
                    Width = width,
                    Height = panelHeight + 28,
                    Margin = new Padding(3, 6, 3, 6)
                };
                var scrollPanel = new Panel
                {
                    Dock = DockStyle.Fill,
                    AutoScroll = true,
                    Padding = new Padding(6)
                };
                var children = new BufferedFlowLayoutPanel
                {
                    Dock = DockStyle.Top,
                    AutoSize = true,
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false,
                    Width = width - 40
                };
                foreach (JsonElement child in UiDefinition.GetArray(spec, "children").EnumerateArray())
                {
                    children.Controls.Add(Render(child.GetString()!));
                }
                scrollPanel.Controls.Add(children);
                Track(group, 0);
                Track(children, -40);
                group.Controls.Add(scrollPanel);
                return group;
            }
            case "image":
            {
                return new PictureBox
                {
                    SizeMode = PictureBoxSizeMode.Zoom,
                    Margin = new Padding(3, 6, 3, 6)
                };
            }
            case "wireframe":
                return new WireframePanel();
            case "dialog":
                return RenderDialog(controlId, spec);
#if MARINO_CAP_GRAPHICS
            case "graphics":
            {
                Color background = UiDefinition.GetBackgroundColor(spec) ??
                    Color.FromArgb(255, 16, 20, 24);
                string? scene = null;
                if (spec.TryGetProperty("scene", out JsonElement sceneValue) &&
                    sceneValue.ValueKind == JsonValueKind.String)
                {
                    scene = sceneValue.GetString();
                }
                return new GraphicsControl(controlId, actionRuntime.Graphics, background, scene);
            }
#endif
            default:
                throw new InvalidDataException($"Unsupported control type: {type}");
        }
    }

    private Control RenderDialog(string controlId, JsonElement spec)
    {
        string label = UiDefinition.GetString(spec, "label");
        var dialog = new Form
        {
            Text = label,
            FormBorderStyle = FormBorderStyle.FixedDialog,
            MaximizeBox = false,
            MinimizeBox = false,
            ShowInTaskbar = false,
            StartPosition = FormStartPosition.CenterParent,
            AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink,
            MinimumSize = new Size(320, 0),
            Padding = new Padding(12)
        };
        if (themeBackground is Color dialogBackground)
        {
            dialog.BackColor = dialogBackground;
        }
        if (themeForeground is Color dialogForeground)
        {
            dialog.ForeColor = dialogForeground;
        }
        if (owner != null)
        {
            dialog.Owner = owner;
        }
        var body = new BufferedFlowLayoutPanel
        {
            AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink,
            FlowDirection = FlowDirection.TopDown,
            WrapContents = false,
            Width = 296,
            Margin = Padding.Empty,
            Padding = new Padding(4)
        };
        if (themeBackground is Color bodyBackground)
        {
            body.BackColor = bodyBackground;
        }
        if (themeForeground is Color bodyForeground)
        {
            body.ForeColor = bodyForeground;
        }
        foreach (JsonElement child in UiDefinition.GetArray(spec, "children").EnumerateArray())
        {
            body.Controls.Add(Render(child.GetString()!));
        }
        dialog.Controls.Add(body);
        dialog.FormClosing += (_, args) =>
        {
            if (args.CloseReason == CloseReason.UserClosing)
            {
                args.Cancel = true;
                dialog.DialogResult = DialogResult.Cancel;
                dialog.Hide();
            }
        };
        dom.RegisterDialog(controlId, dialog);
        return new Panel
        {
            Visible = false,
            Width = 0,
            Height = 0,
            Margin = Padding.Empty
        };
    }

    private Control LabeledControl(string label, Control control)
    {
        var panel = NewControlPanel();
        panel.Controls.Add(new Label
        {
            Text = label,
            AutoSize = true,
            Margin = new Padding(0, 0, 0, 3)
        });
        panel.Controls.Add(control);
        return panel;
    }

    private FlowLayoutPanel NewControlPanel()
    {
        var panel = new BufferedFlowLayoutPanel
        {
            AutoSize = true,
            Width = width,
            FlowDirection = FlowDirection.TopDown,
            WrapContents = false,
            Margin = new Padding(3, 6, 3, 6)
        };
        Track(panel, 0);
        return panel;
    }

    private void Track(Control control, int offset) => widthOffsets[control] = offset;

    internal void RegisterGroup(Control group, JsonElement layout) => groups[group] = layout;

    private void SetColumnWidth(Control control, int width)
    {
        int targetWidth = Math.Max(1, width);
        int preferredHeight = Math.Max(
            1, control.GetPreferredSize(new Size(targetWidth, 0)).Height);
        bool hasHeight = sizes.TryGetValue(control, out ControlSizeSpec? size) &&
            size?.Height is not null;
        control.AutoSize = false;
        control.Width = targetWidth;
        if (!hasHeight && !assignedHeights.Contains(control))
        {
            control.Height = preferredHeight;
        }
        assignedWidths.Add(control);
    }

    // Sizes controls to the available column width and picks each group's
    // direction from its media rules for the current window width.
    internal void ApplyWidth(Control root, int columnWidth, int windowWidth, int windowHeight)
    {
        width = columnWidth;
        availableHeight = windowHeight;
        assignedWidths.Clear();
        assignedHeights.Clear();
        ApplyVisibilityTree(root, windowWidth);
        ApplyColumnWidth(root, columnWidth, windowHeight, windowWidth, windowHeight);
    }

    private void ApplyVisibilityTree(Control control, int windowWidth)
    {
        ApplyResponsiveVisibility(control, windowWidth);
        foreach (Control child in control.Controls)
        {
            ApplyVisibilityTree(child, windowWidth);
        }
    }

    // True when this control, or a visible descendant, uses a percentage height.
    private bool SubtreeFillsHeight(Control control)
    {
        if (!control.Visible) return false;
        if (sizes.TryGetValue(control, out ControlSizeSpec? size) &&
            size.Height?.Percent is not null)
        {
            return true;
        }
        foreach (Control child in control.Controls)
        {
            if (SubtreeFillsHeight(child)) return true;
        }
        return false;
    }

    private bool ColumnHasHeightFiller(Control control)
    {
        foreach (Control child in control.Controls)
        {
            if (child.Visible && SubtreeFillsHeight(child)) return true;
        }
        return false;
    }

    // Gives leftover vertical space to children that asked for a percentage height.
    private void LayoutVerticalFillers(
        Control control, int childWidth, int windowWidth, int windowHeight)
    {
        int contentHeight = control.ClientSize.Height > 0
            ? control.ClientSize.Height
            : Math.Max(1, control.Height);
        int used = control.Padding.Vertical;
        var fillers = new List<Control>();
        foreach (Control child in control.Controls)
        {
            if (!child.Visible) continue;
            if (SubtreeFillsHeight(child))
            {
                fillers.Add(child);
                continue;
            }
            ApplyColumnWidth(
                child, childWidth, Math.Max(1, child.PreferredSize.Height),
                windowWidth, windowHeight);
            int childHeight = Math.Max(child.Height, child.PreferredSize.Height);
            used += childHeight + child.Margin.Vertical;
        }
        int remaining = Math.Max(1, contentHeight - used);
        int share = Math.Max(1, remaining / Math.Max(1, fillers.Count));
        foreach (Control child in fillers)
        {
            ApplyColumnWidth(child, childWidth, share, windowWidth, windowHeight);
        }
    }

    // The caption keeps its own height. The list viewport uses what is left.
    private void FitLabeledList(Control control)
    {
        if (!heightFillers.TryGetValue(control, out Control? inner)) return;
        int used = control.Padding.Vertical;
        foreach (Control child in control.Controls)
        {
            if (child == inner || !child.Visible) continue;
            int childHeight = child.Height > 0 ? child.Height : child.PreferredSize.Height;
            used += childHeight + child.Margin.Vertical;
        }
        int viewport = assignedHeights.Contains(control) && control.Height > 0
            ? control.Height - control.Padding.Vertical
            : control.ClientSize.Height > 0
                ? control.ClientSize.Height
                : control.Height;
        int available = viewport - used - inner.Margin.Vertical;
        inner.Height = Math.Max(1, available);
    }

    // The largest ratio-correct rectangle that fits beside the other controls.
    // Only this control's descendants share that rectangle equally.
    private void LayoutAspect(
        Control control, double ratio, int columnWidth, int windowHeight, int windowWidth)
    {
        Padding margin = sizes.TryGetValue(control, out ControlSizeSpec? size)
            ? size.Margin
            : control.Margin;
        int availableWidth = Math.Max(1, columnWidth - margin.Horizontal);
        if (size?.Width is UiDefinition.ControlDimension widthDimension)
        {
            availableWidth = Math.Min(
                availableWidth, widthDimension.Resolve(Math.Max(1, columnWidth)));
        }
        if (maxWidths.TryGetValue(control, out int maxWidth))
        {
            availableWidth = Math.Min(availableWidth, maxWidth);
        }
        int used = control.Parent?.Padding.Vertical ?? 0;
        if (control.Parent != null)
        {
            foreach (Control sibling in control.Parent.Controls)
            {
                if (sibling == control || !sibling.Visible) continue;
                int siblingHeight = sibling.Height > 0
                    ? sibling.Height
                    : sibling.PreferredSize.Height;
                used += siblingHeight + sibling.Margin.Vertical;
            }
        }
        int availableHeight = Math.Max(1, windowHeight - used - margin.Vertical);
        if (size?.Height is UiDefinition.ControlDimension heightDimension)
        {
            int cap = heightDimension.Percent is null
                ? heightDimension.Pixels
                : heightDimension.Resolve(Math.Max(1, windowHeight));
            availableHeight = Math.Min(availableHeight, Math.Max(1, cap));
        }
        if (availableHeight > 4) availableHeight -= 4;
        double byWidth = availableWidth / ratio;
        int width;
        int height;
        if (byWidth <= availableHeight)
        {
            width = availableWidth;
            height = Math.Max(1, (int)Math.Round(byWidth));
        }
        else
        {
            height = availableHeight;
            width = Math.Max(1, (int)Math.Round(height * ratio));
        }
        control.AutoSize = false;
        control.MinimumSize = Size.Empty;
        control.Width = width;
        control.Height = height;
        if (size?.Center == true)
        {
            int extra = Math.Max(0, columnWidth - width - margin.Horizontal) / 2;
            control.Margin = new Padding(
                margin.Left + extra, margin.Top, margin.Right + extra, margin.Bottom);
        }
        DivideAspect(
            control,
            Math.Max(1, width - control.Padding.Horizontal),
            Math.Max(1, height - control.Padding.Vertical),
            windowWidth);
    }

    // Shares a fitted rectangle across a group. Leaves keep the size assigned
    // by their parent. Spread on other groups is unchanged.
    private void DivideAspect(Control control, int innerWidth, int innerHeight, int windowWidth)
    {
        if (control is FlowLayoutPanel flow && groups.TryGetValue(flow, out JsonElement layout))
        {
            bool horizontal = UiDefinition.ResolveLayoutType(layout, windowWidth) == "horizontal";
            flow.FlowDirection = horizontal ? FlowDirection.LeftToRight : FlowDirection.TopDown;
            flow.WrapContents = false;
            flow.AutoSize = false;
            Control[] visible = flow.Controls.Cast<Control>().Where(child => child.Visible).ToArray();
            if (visible.Length == 0) return;
            int count = visible.Length;
            int main = horizontal ? innerWidth : innerHeight;
            int mainMargins = visible.Sum(child =>
                horizontal ? child.Margin.Horizontal : child.Margin.Vertical);
            int availableMain = Math.Max(count, main - mainMargins);
            int baseShare = availableMain / count;
            int remainder = availableMain % count;
            for (int index = 0; index < visible.Length; index++)
            {
                Control child = visible[index];
                int share = baseShare + (index < remainder ? 1 : 0);
                int childWidth = horizontal
                    ? share
                    : Math.Max(1, innerWidth - child.Margin.Horizontal);
                int childHeight = horizontal
                    ? Math.Max(1, innerHeight - child.Margin.Vertical)
                    : share;
                child.AutoSize = false;
                child.MinimumSize = Size.Empty;
                child.Width = Math.Max(1, childWidth);
                child.Height = Math.Max(1, childHeight);
                if (child is Button childButton)
                {
                    childButton.TextAlign = ContentAlignment.MiddleCenter;
                    childButton.Padding = new Padding(0);
                }
                DivideAspect(
                    child,
                    Math.Max(1, child.Width - child.Padding.Horizontal),
                    Math.Max(1, child.Height - child.Padding.Vertical),
                    windowWidth);
            }
            return;
        }
        control.AutoSize = false;
        control.MinimumSize = Size.Empty;
        if (control is Button button)
        {
            button.TextAlign = ContentAlignment.MiddleCenter;
            button.Padding = new Padding(0);
        }
    }

    // A pixel or percent width is the child's own width. The rest of a
    // horizontal row is shared by children that do not set one.
    private bool TryExplicitWidth(Control child, int availableWidth, out int width)
    {
        width = 0;
        if (!sizes.TryGetValue(child, out ControlSizeSpec? spec) || spec?.Width is not UiDefinition.ControlDimension widthSpec)
        {
            return false;
        }
        width = Math.Max(1, widthSpec.Resolve(Math.Max(1, availableWidth)));
        if (maxWidths.TryGetValue(child, out int cap))
        {
            width = Math.Min(width, cap);
        }
        return true;
    }

    private int MatchFieldSide(Control control)
    {
        if (control.Parent == null) return 0;
        int target = 0;
        foreach (Control sibling in control.Parent.Controls)
        {
            if (sibling == control || !sibling.Visible || matchFields.Contains(sibling)) continue;
            int height = sibling.PreferredSize.Height;
            if (height <= 0) height = sibling.Height;
            if (height > target) target = height;
        }
        return target;
    }

    private void ApplyColumnWidth(
        Control control, int columnWidth, int columnHeight, int windowWidth, int windowHeight)
    {
        if (matchFields.Contains(control))
        {
            int side = MatchFieldSide(control);
            if (side > 0 && !sizingMatchField)
            {
                sizingMatchField = true;
                try
                {
                    control.AutoSize = false;
                    if (control.Width != side) control.Width = side;
                    if (control.Height != side) control.Height = side;
                }
                finally
                {
                    sizingMatchField = false;
                }
            }
            return;
        }
        ApplyResponsiveVisibility(control, windowWidth);
        if (aspectRatios.TryGetValue(control, out double ratio))
        {
            LayoutAspect(control, ratio, columnWidth, windowHeight, windowWidth);
            return;
        }
        int? maxAllowedWidth = null;
        if (maxWidths.TryGetValue(control, out int configuredMaxWidth))
        {
            maxAllowedWidth = Math.Max(
                1, Math.Min(configuredMaxWidth, columnWidth - control.Margin.Horizontal));
        }
        if (wrappingLabels.Contains(control) && control.AutoSize)
        {
            int labelMaxWidth = Math.Max(1, columnWidth - control.Margin.Horizontal);
            maxAllowedWidth = maxAllowedWidth.HasValue
                ? Math.Min(maxAllowedWidth.Value, labelMaxWidth)
                : labelMaxWidth;
        }
        if (maxAllowedWidth.HasValue)
        {
            control.MaximumSize = new Size(maxAllowedWidth.Value, 0);
        }
        if (widthOffsets.TryGetValue(control, out int offset))
        {
            int requestedWidth = maxAllowedWidth.HasValue
                ? Math.Min(columnWidth + offset, maxAllowedWidth.Value)
                : columnWidth + offset;
            SetColumnWidth(control, requestedWidth);
        }
        if (sizes.TryGetValue(control, out ControlSizeSpec? size))
        {
            if (size.Width is UiDefinition.ControlDimension controlWidth)
            {
                int requestedWidth = controlWidth.Resolve(columnWidth);
                control.Width = maxAllowedWidth.HasValue
                    ? Math.Min(requestedWidth, maxAllowedWidth.Value)
                    : requestedWidth;
                assignedWidths.Add(control);
            }
            if (size.Height is UiDefinition.ControlDimension controlHeight)
            {
                control.AutoSize = false;
                int available = columnHeight > 0 ? columnHeight : windowHeight;
                if (control.Parent is FlowLayoutPanel parentFlow &&
                    groups.TryGetValue(parentFlow, out JsonElement parentLayout) &&
                    UiDefinition.ResolveLayoutType(parentLayout, windowWidth) == "horizontal" &&
                    parentFlow.ClientSize.Height > 0)
                {
                    available = Math.Max(
                        1, parentFlow.ClientSize.Height - parentFlow.Padding.Vertical);
                }
                if (controlHeight.Percent is null)
                {
                    if (control.Parent?.ClientSize.Height > 0 &&
                        !assignedHeights.Contains(control.Parent))
                    {
                        available = control.Parent.ClientSize.Height;
                    }
                    control.Height = controlHeight.Resolve(available) +
                        (size.ScrollPanel ? 28 : 0);
                }
                else
                {
                    int resolved = controlHeight.Resolve(Math.Max(1, available));
                    control.Height = Math.Max(1, resolved - control.Margin.Vertical);
                }
                assignedHeights.Add(control);
            }
            if (size.Center)
            {
                int left = size.Margin.Left;
                int right = size.Margin.Right;
                int extra = Math.Max(0, columnWidth - control.Width - left - right) / 2;
                control.Margin = new Padding(
                    left + extra, size.Margin.Top, right + extra, size.Margin.Bottom);
            }
        }
        bool centered = sizes.TryGetValue(control, out ControlSizeSpec? widthSize) &&
            widthSize?.Center == true;
        if (control.Dock != DockStyle.Fill &&
            !centered &&
            !assignedWidths.Contains(control) &&
            !widthOffsets.ContainsKey(control) &&
            !maxWidths.ContainsKey(control) &&
            !wrappingLabels.Contains(control))
        {
            SetColumnWidth(control, columnWidth - control.Margin.Horizontal);
        }
        bool ownPercentHeight = sizes.TryGetValue(control, out ControlSizeSpec? sized) &&
            sized?.Height?.Percent is not null;
        if (!ownPercentHeight &&
            SubtreeFillsHeight(control) &&
            control.Dock == DockStyle.None &&
            control is FlowLayoutPanel)
        {
            control.AutoSize = false;
            control.Height = Math.Max(1, columnHeight - control.Margin.Vertical);
            assignedHeights.Add(control);
        }
        int childWidth = assignedWidths.Contains(control) && control.Width > 0
            ? Math.Max(1, control.Width - control.Padding.Horizontal)
            : control.ClientSize.Width > 0
                ? control.ClientSize.Width
                : columnWidth;
        int childHeight = assignedHeights.Contains(control) && control.Height > 0
            ? Math.Max(1, control.Height - control.Padding.Vertical)
            : control.ClientSize.Height > 0
                ? control.ClientSize.Height
                : columnHeight;
        if (control is FlowLayoutPanel flow && groups.TryGetValue(control, out JsonElement layout))
        {
            bool horizontal = UiDefinition.ResolveLayoutType(layout, windowWidth) == "horizontal";
            bool spread = !layout.TryGetProperty("spread", out JsonElement spreadValue) ||
                spreadValue.ValueKind != JsonValueKind.False;
            flow.FlowDirection = horizontal ? FlowDirection.LeftToRight : FlowDirection.TopDown;
            if (horizontal && !spread)
            {
                foreach (Control child in flow.Controls)
                {
                    int preferred = Math.Max(1, child.PreferredSize.Width);
                    ApplyColumnWidth(child, preferred, childHeight, windowWidth, windowHeight);
                }
                FitLabeledList(control);
                AlignGroup(flow, layout, horizontal: true);
                return;
            }
            if (horizontal)
            {
                foreach (Control child in flow.Controls)
                {
                    ApplyResponsiveVisibility(child, windowWidth);
                }
                Control[] visibleChildren = flow.Controls
                    .Cast<Control>()
                    .Where(child => child.Visible)
                    .ToArray();
                if (visibleChildren.Length > 0)
                {
                    int availableWidth = Math.Max(
                        1,
                        childWidth - flow.Padding.Horizontal -
                            visibleChildren.Sum(child => child.Margin.Horizontal));
                    var explicitWidths = new Dictionary<Control, int>();
                    foreach (Control child in visibleChildren)
                    {
                        if (TryExplicitWidth(child, availableWidth, out int explicitWidth))
                        {
                            explicitWidths[child] = explicitWidth;
                        }
                    }
                    if (explicitWidths.Count > 0)
                    {
                        int explicitTotal = explicitWidths.Values.Sum();
                        Control[] cappedChildren = visibleChildren
                            .Where(child => !explicitWidths.ContainsKey(child) &&
                                maxWidths.ContainsKey(child))
                            .ToArray();
                        int cappedTotal = cappedChildren.Sum(
                            child => Math.Min(maxWidths[child], availableWidth));
                        Control[] flexibleChildren = visibleChildren
                            .Where(child => !explicitWidths.ContainsKey(child) &&
                                !maxWidths.ContainsKey(child))
                            .ToArray();
                        int remaining = Math.Max(0, availableWidth - explicitTotal - cappedTotal);
                        int flexibleShare = flexibleChildren.Length == 0
                            ? 0
                            : Math.Max(1, remaining / flexibleChildren.Length);
                        foreach (Control child in flow.Controls)
                        {
                            if (!child.Visible)
                            {
                                ApplyColumnWidth(
                                    child, childWidth, childHeight, windowWidth, windowHeight);
                                continue;
                            }
                            int contentWidth;
                            if (explicitWidths.TryGetValue(child, out int explicitWidth))
                            {
                                contentWidth = explicitWidth;
                            }
                            else if (maxWidths.TryGetValue(child, out int maxWidth))
                            {
                                contentWidth = Math.Min(maxWidth, availableWidth);
                            }
                            else
                            {
                                contentWidth = flexibleShare;
                            }
                            if (!explicitWidths.ContainsKey(child) &&
                                !wrappingLabels.Contains(child))
                            {
                                SetColumnWidth(child, contentWidth);
                            }
                            ApplyColumnWidth(
                                child,
                                contentWidth + child.Margin.Horizontal,
                                childHeight,
                                windowWidth,
                                windowHeight);
                        }
                        FitLabeledList(control);
                        AlignGroup(flow, layout, horizontal: true);
                        return;
                    }
                    Control[] fixedWidthChildren = visibleChildren
                        .Where(maxWidths.ContainsKey)
                        .ToArray();
                    int fixedWidthBudgetPerChild = fixedWidthChildren.Length == 0
                        ? 0
                        : availableWidth / fixedWidthChildren.Length;
                    int fixedWidthTotal = fixedWidthChildren.Sum(
                        child => Math.Min(maxWidths[child], fixedWidthBudgetPerChild));
                    int flexibleCount = visibleChildren.Length - fixedWidthChildren.Length;
                    int flexibleWidth = flexibleCount == 0
                        ? 0
                        : fixedWidthChildren.Length == 0
                            ? Math.Max(80, childWidth / visibleChildren.Length - 6)
                            : Math.Max(
                                1, (availableWidth - fixedWidthTotal) / flexibleCount);
                    foreach (Control child in flow.Controls)
                    {
                        int childColumnWidth = childWidth;
                        if (child.Visible && maxWidths.TryGetValue(child, out int maxWidth))
                        {
                            childColumnWidth = Math.Min(maxWidth, fixedWidthBudgetPerChild) +
                                child.Margin.Horizontal;
                        }
                        else if (child.Visible && fixedWidthChildren.Length > 0)
                        {
                            childColumnWidth = flexibleWidth + child.Margin.Horizontal;
                        }
                        else if (child.Visible)
                        {
                            childColumnWidth = flexibleWidth +
                                (fixedWidthChildren.Length > 0 ? child.Margin.Horizontal : 0);
                        }
                        if (child.Visible && !wrappingLabels.Contains(child))
                        {
                            SetColumnWidth(
                                child, childColumnWidth - child.Margin.Horizontal);
                        }
                        ApplyColumnWidth(
                            child, childColumnWidth, childHeight, windowWidth, windowHeight);
                    }
                    FitLabeledList(control);
                    AlignGroup(flow, layout, horizontal: true);
                    return;
                }
            }
        }
        if (ColumnHasHeightFiller(control))
        {
            LayoutVerticalFillers(control, childWidth, windowWidth, windowHeight);
            FitLabeledList(control);
            AlignGroupIfPresent(control, windowWidth);
            return;
        }
        foreach (Control child in control.Controls)
        {
            ApplyColumnWidth(child, childWidth, childHeight, windowWidth, windowHeight);
        }
        FitLabeledList(control);
        AlignGroupIfPresent(control, windowWidth);
    }

    // FlowLayoutPanel pins every child to the top. A later pass must add the
    // offset from the original margin, or the gap stacks and the row grows.
    private void AlignGroup(FlowLayoutPanel flow, JsonElement layout, bool horizontal)
    {
        string align = "";
        if (layout.TryGetProperty("align", out JsonElement alignValue) &&
            alignValue.ValueKind == JsonValueKind.String)
        {
            align = alignValue.GetString() ?? "";
        }
        if (align.Length == 0)
        {
            align = horizontal ? "center" : "";
        }
        if (!horizontal && align.Length == 0)
        {
            foreach (Control child in flow.Controls)
            {
                if (!crossAlignBase.TryGetValue(child, out Padding basis)) continue;
                Padding current = child.Margin;
                if (current.Top != basis.Top)
                {
                    child.Margin = new Padding(current.Left, basis.Top, current.Right, current.Bottom);
                }
            }
            return;
        }
        var measured = new List<(Control Child, Padding Basis, int Extent, bool Fill)>();
        int anchorStart = 0;
        int anchorExtent = 0;
        int anchorEdge = 0;
        foreach (Control child in flow.Controls)
        {
            if (!child.Visible) continue;
            if (!crossAlignBase.ContainsKey(child))
            {
                crossAlignBase[child] = child.Margin;
            }
            Padding basis = crossAlignBase[child];
            bool fill = horizontal && SubtreeFillsHeight(child);
            int extent = horizontal
                ? Math.Max(child.Height, child.PreferredSize.Height)
                : Math.Max(child.Width, child.PreferredSize.Width);
            int start = horizontal ? basis.Top : basis.Left;
            int edge = start + extent;
            measured.Add((child, basis, extent, fill));
            if (!fill && edge > anchorEdge)
            {
                anchorStart = start;
                anchorExtent = extent;
                anchorEdge = edge;
            }
        }
        foreach ((Control child, Padding basis, int extent, bool fill) in measured)
        {
            Padding current = child.Margin;
            bool centered = sizes.TryGetValue(child, out ControlSizeSpec? size) && size.Center;
            int start = horizontal ? basis.Top : basis.Left;
            int extra = 0;
            if (!fill && align == "end")
            {
                extra = Math.Max(0, anchorEdge - extent - start);
            }
            else if (!fill && align == "center" && anchorExtent > 0)
            {
                int target = anchorStart + (anchorExtent / 2) - (extent / 2);
                extra = Math.Max(0, target - start);
            }
            int left = horizontal
                ? centered ? current.Left : basis.Left
                : centered ? current.Left : basis.Left + extra;
            int top = horizontal ? basis.Top + extra : basis.Top;
            if (current.Left != left || current.Top != top)
            {
                child.Margin = new Padding(left, top, current.Right, current.Bottom);
            }
        }
    }

    private void AlignGroupIfPresent(Control control, int windowWidth)
    {
        if (control is FlowLayoutPanel flow && groups.TryGetValue(control, out JsonElement layout))
        {
            bool horizontal = UiDefinition.ResolveLayoutType(layout, windowWidth) == "horizontal";
            AlignGroup(flow, layout, horizontal);
        }
    }

    private void ApplyResponsiveVisibility(Control control, int windowWidth)
    {
        if (responsiveVisibility.TryGetValue(control, out JsonElement media))
        {
            control.Visible = UiDefinition.ResolveControlVisibility(media, windowWidth);
        }
    }

    private sealed record ControlSizeSpec(
        UiDefinition.ControlDimension? Width,
        UiDefinition.ControlDimension? Height,
        bool Center,
        Padding Margin,
        bool ScrollPanel);

    private void ApplyColors(JsonElement spec, Control control)
    {
        Color? background = UiDefinition.GetBackgroundColor(spec) ?? themeBackground;
        Color? foreground = UiDefinition.GetForegroundColor(spec) ?? themeForeground;
        if (foreground == null && background != null)
        {
            foreground = UiDefinition.ContrastForeground(background.Value);
        }
        if (background != null)
        {
            ApplyBackgroundColor(control, background.Value);
        }
        if (foreground != null)
        {
            ApplyForegroundColor(control, foreground.Value);
        }
    }

    private static void ApplyFontSize(JsonElement spec, Control control)
    {
        if (!spec.TryGetProperty("fontSize", out _))
        {
            return;
        }
        ApplyFontSize(control, UiDefinition.GetFontSize(spec).SizeInPoints);
    }

    private static void ApplyFontSize(Control control, float sizeInPoints)
    {
        control.Font = new Font(
            control.Font.FontFamily,
            sizeInPoints,
            control.Font.Style,
            GraphicsUnit.Point);
        foreach (Control child in control.Controls)
        {
            if (!ReferenceEquals(child.Tag, ControlRootTag))
            {
                ApplyFontSize(child, sizeInPoints);
            }
        }
    }

    private static void UsePointingHand(Button button)
    {
        void Apply()
        {
            button.Cursor = button.Enabled ? Cursors.Hand : Cursors.Default;
        }
        Apply();
        button.EnabledChanged += (_, _) => Apply();
    }

    private static void ApplyBorder(JsonElement spec, Control control)
    {
        if (!spec.TryGetProperty("borderStyle", out JsonElement styleValue) &&
            !spec.TryGetProperty("borderColor", out _) &&
            !spec.TryGetProperty("borderWidth", out _))
        {
            return;
        }

        string style = styleValue.ValueKind == JsonValueKind.String
            ? styleValue.GetString()!
            : "solid";
        if (style == "none")
        {
            return;
        }
        int width = spec.TryGetProperty("borderWidth", out _)
            ? UiDefinition.GetNonNegativeInt(spec, "borderWidth")
            : 1;
        if (width == 0)
        {
            return;
        }
        Color color = UiDefinition.GetBorderColor(spec) ?? Color.Black;
        DashStyle dashStyle = style switch
        {
            "dashed" => DashStyle.Dash,
            "dotted" => DashStyle.Dot,
            _ => DashStyle.Solid
        };
        if (control is Button button && dashStyle == DashStyle.Solid)
        {
            button.FlatStyle = FlatStyle.Flat;
            button.FlatAppearance.BorderColor = color;
            button.FlatAppearance.BorderSize = width;
            return;
        }

        control.Paint += (_, eventArgs) =>
        {
            Rectangle bounds = control.ClientRectangle;
            if (bounds.Width <= width || bounds.Height <= width)
            {
                return;
            }
            using var pen = new Pen(color, width) { DashStyle = dashStyle };
            int inset = width / 2;
            eventArgs.Graphics.DrawRectangle(
                pen, inset, inset, bounds.Width - width, bounds.Height - width);
        };
    }

    internal static void CaptureColors(
        Control control,
        Dictionary<Control, Color> backs,
        Dictionary<Control, Color> fores)
    {
        backs[control] = control.BackColor;
        fores[control] = control.ForeColor;
        foreach (Control child in control.Controls)
        {
            if (!ReferenceEquals(child.Tag, ControlRootTag))
            {
                CaptureColors(child, backs, fores);
            }
        }
    }

    internal static void PaintBackground(Control control, Color color) =>
        ApplyBackgroundColor(control, color);

    internal static void PaintForeground(Control control, Color color) =>
        ApplyForegroundColor(control, color);

    internal static void RestoreBackground(Control control, IReadOnlyDictionary<Control, Color> saved)
    {
        if (saved.TryGetValue(control, out Color color))
        {
            if (control is ButtonBase button)
            {
                button.UseVisualStyleBackColor = false;
            }
            control.BackColor = color;
        }
        foreach (Control child in control.Controls)
        {
            if (!ReferenceEquals(child.Tag, ControlRootTag))
            {
                RestoreBackground(child, saved);
            }
        }
    }

    internal static void RestoreForeground(Control control, IReadOnlyDictionary<Control, Color> saved)
    {
        if (saved.TryGetValue(control, out Color color))
        {
            control.ForeColor = color;
        }
        foreach (Control child in control.Controls)
        {
            if (!ReferenceEquals(child.Tag, ControlRootTag))
            {
                RestoreForeground(child, saved);
            }
        }
    }

    private static Color Mix(Color from, Color toward, double amount)
    {
        int Channel(byte start, byte end) =>
            (int)Math.Round(start + (end - start) * amount);
        return Color.FromArgb(
            Channel(from.R, toward.R),
            Channel(from.G, toward.G),
            Channel(from.B, toward.B));
    }

    private static bool DarkSurface(Color color) =>
        UiDefinition.ContrastForeground(color).ToArgb() == Color.White.ToArgb();

    /* A dark theme color painted onto a button or field matches the panel,
     * so the control's edges disappear. Lift that face and draw a border. */
    private static void ApplyBackgroundColor(Control control, Color color)
    {
        bool dark = DarkSurface(color);
        Color fill = dark ? Mix(color, Color.White, 0.16) : color;
        Color edge = dark ? Mix(color, Color.White, 0.58) : color;
        if (control is Button button)
        {
            button.UseVisualStyleBackColor = false;
            button.BackColor = dark ? fill : color;
            if (dark)
            {
                button.FlatStyle = FlatStyle.Flat;
                button.FlatAppearance.BorderColor = edge;
                button.FlatAppearance.BorderSize = 1;
                button.FlatAppearance.MouseOverBackColor = Mix(color, Color.White, 0.28);
                button.FlatAppearance.MouseDownBackColor = fill;
            }
        }
        else if (control is CheckBox || control is RadioButton)
        {
            if (control is ButtonBase toggle)
            {
                toggle.UseVisualStyleBackColor = false;
                toggle.BackColor = color;
                if (dark)
                {
                    toggle.FlatStyle = FlatStyle.Flat;
                    toggle.FlatAppearance.BorderColor = edge;
                    toggle.FlatAppearance.BorderSize = 1;
                    toggle.FlatAppearance.CheckedBackColor = fill;
                }
            }
        }
        else if (dark && control is TextBox textBox)
        {
            textBox.BackColor = fill;
            textBox.BorderStyle = BorderStyle.FixedSingle;
        }
        else if (dark && control is ComboBox combo)
        {
            combo.FlatStyle = FlatStyle.Flat;
            combo.BackColor = fill;
        }
        else if (dark && control is ListBox list)
        {
            list.BackColor = fill;
            list.BorderStyle = BorderStyle.FixedSingle;
        }
        else
        {
            if (control is ButtonBase other)
            {
                other.UseVisualStyleBackColor = false;
            }
            control.BackColor = color;
        }
        foreach (Control child in control.Controls)
        {
            if (!ReferenceEquals(child.Tag, ControlRootTag))
            {
                ApplyBackgroundColor(child, color);
            }
        }
    }

    private static void ApplyForegroundColor(Control control, Color color)
    {
        control.ForeColor = color;
        foreach (Control child in control.Controls)
        {
            if (!ReferenceEquals(child.Tag, ControlRootTag))
            {
                ApplyForegroundColor(child, color);
            }
        }
    }
}

internal static class ButtonIcons
{
    private static ToolTip? tips;

    internal static ToolTip Tips => tips ??= new ToolTip();

    internal static Bitmap Draw(string name, Color color) => Draw(name, color, 20);

    internal static Bitmap Draw(string name, Color color, int size)
    {
        if (size < 1) size = 1;
        var bitmap = new Bitmap(size, size);
        using Graphics graphics = Graphics.FromImage(bitmap);
        graphics.SmoothingMode = SmoothingMode.AntiAlias;
        graphics.Clear(Color.Transparent);
        using var pen = new Pen(color, Math.Max(1f, size * 1.6f / 20f));
        pen.LineJoin = LineJoin.Round;
        pen.StartCap = LineCap.Round;
        pen.EndCap = LineCap.Round;
        float Scale(float unit) => size * unit / 24f;
        void Line(float x1, float y1, float x2, float y2) =>
            graphics.DrawLine(pen, Scale(x1), Scale(y1), Scale(x2), Scale(y2));
        void Chain(params float[] xy)
        {
            var points = new PointF[xy.Length / 2];
            for (int index = 0; index < points.Length; index++)
            {
                points[index] = new PointF(Scale(xy[index * 2]), Scale(xy[index * 2 + 1]));
            }
            graphics.DrawLines(pen, points);
        }
        void Box(float x, float y, float w, float h) =>
            graphics.DrawRectangle(pen, Scale(x), Scale(y), Scale(w), Scale(h));
        void Oval(float x, float y, float w, float h) =>
            graphics.DrawEllipse(pen, Scale(x), Scale(y), Scale(w), Scale(h));

        switch (name)
        {
            case "edit":
            {
                float Px(float unit) => size * unit / 20f;
                graphics.DrawPolygon(pen, new[]
                {
                    new PointF(Px(4f), Px(13f)),
                    new PointF(Px(12f), Px(5f)),
                    new PointF(Px(15f), Px(8f)),
                    new PointF(Px(7f), Px(16f)),
                });
                graphics.DrawLine(pen, Px(4f), Px(13f), Px(3f), Px(17f));
                graphics.DrawLine(pen, Px(7f), Px(16f), Px(3f), Px(17f));
                break;
            }
            case "design":
                Box(3, 3, 7, 7);
                Box(14, 3, 7, 7);
                Box(3, 14, 7, 7);
                Box(14, 14, 7, 7);
                break;
            case "preview":
                Oval(2, 6, 20, 12);
                Oval(9, 9, 6, 6);
                break;
            case "script":
                Box(5, 3, 14, 18);
                Line(8, 8, 16, 8);
                Line(8, 12, 16, 12);
                Line(8, 16, 13, 16);
                break;
            case "assets":
                Box(3, 5, 18, 14);
                Oval(6.5f, 7.5f, 3, 3);
                Chain(5, 16, 10, 11, 14, 15, 19, 10);
                break;
            case "save":
                Chain(12, 4, 12, 14, 8, 10);
                Chain(12, 14, 16, 10);
                Line(5, 19, 19, 19);
                Line(5, 15, 5, 19);
                Line(19, 15, 19, 19);
                break;
            case "add":
                Line(12, 5, 12, 19);
                Line(5, 12, 19, 12);
                break;
            case "open":
                Chain(3, 7, 9, 7, 11, 9, 21, 9, 21, 18, 3, 18, 3, 7);
                break;
            case "back":
                Line(19, 12, 5, 12);
                Chain(10, 7, 5, 12, 10, 17);
                break;
            case "forward":
                Line(5, 12, 19, 12);
                Chain(14, 7, 19, 12, 14, 17);
                break;
            case "up":
                Chain(6, 14, 12, 8, 18, 14);
                break;
            case "down":
                Chain(6, 10, 12, 16, 18, 10);
                break;
            case "delete":
                Line(4, 7, 20, 7);
                Line(10, 4, 14, 4);
                Line(10, 4, 10, 7);
                Line(14, 4, 14, 7);
                Box(6, 7, 12, 13);
                Line(10, 11, 10, 17);
                Line(14, 11, 14, 17);
                break;
            case "apply":
                Chain(5, 12, 10, 17, 19, 7);
                break;
            case "import":
                Line(12, 3, 12, 13);
                Chain(8, 9, 12, 13, 16, 9);
                Line(4, 16, 4, 20);
                Line(4, 20, 20, 20);
                Line(20, 20, 20, 16);
                break;
            case "embed":
                Chain(15, 6, 10, 6, 8, 8, 8, 16, 11, 19, 15, 19, 17, 17, 17, 10, 14, 8, 12, 8, 11, 11, 11, 15);
                break;
            case "settings":
                Oval(9, 9, 6, 6);
                Line(12, 2, 12, 6);
                Line(12, 18, 12, 22);
                Line(2, 12, 6, 12);
                Line(18, 12, 22, 12);
                Line(4.9f, 4.9f, 7.8f, 7.8f);
                Line(16.2f, 16.2f, 19.1f, 19.1f);
                Line(19.1f, 4.9f, 16.2f, 7.8f);
                Line(7.8f, 16.2f, 4.9f, 19.1f);
                break;
            default:
                throw new InvalidDataException(
                    "button.icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up.");
        }
        return bitmap;
    }
}

internal static class PasswordField
{
    internal const string ToggleTag = "password-toggle";

    internal static void SyncToggle(Button button, bool secure)
    {
        Image? previous = button.Image;
        button.Image = EyeBitmap(secure, button.ForeColor, button.BackColor);
        previous?.Dispose();
        button.AccessibleName = secure ? "Show password" : "Hide password";
        button.Text = "";
    }

    private static Bitmap EyeBitmap(bool secure, Color color, Color background)
    {
        const int size = 20;
        var bitmap = new Bitmap(size, size);
        using Graphics graphics = Graphics.FromImage(bitmap);
        graphics.SmoothingMode = SmoothingMode.AntiAlias;
        graphics.Clear(background);
        using var pen = new Pen(color, 1.7f);
        using var brush = new SolidBrush(color);
        graphics.DrawEllipse(pen, 1.5f, 5.5f, 17f, 9f);
        graphics.FillEllipse(brush, 8f, 7.5f, 4.5f, 4.5f);
        if (!secure)
        {
            graphics.DrawLine(pen, 3f, 17f, 17f, 3f);
        }
        return bitmap;
    }
}

internal sealed class WireBox
{
    internal float X;
    internal float Y;
    internal float W;
    internal float H;
    internal string Text = "";
    internal bool Hot;
}

internal sealed class WireframePanel : Panel
{
    internal float CanvasWidth = 800;
    internal float CanvasHeight = 600;
    internal List<WireBox> Boxes = new();

    public WireframePanel()
    {
        SetStyle(ControlStyles.AllPaintingInWmPaint |
                 ControlStyles.UserPaint |
                 ControlStyles.OptimizedDoubleBuffer |
                 ControlStyles.ResizeRedraw, true);
        UpdateStyles();
    }

    protected override void OnPaintBackground(PaintEventArgs eventArgs)
    {
        using var paper = new SolidBrush(Color.FromArgb(247, 249, 252));
        eventArgs.Graphics.FillRectangle(paper, ClientRectangle);
    }

    protected override void OnPaint(PaintEventArgs eventArgs)
    {
        Graphics graphics = eventArgs.Graphics;
        int viewWidth = ClientSize.Width;
        int viewHeight = ClientSize.Height;
        if (viewWidth < 2 || viewHeight < 2) return;
        float canvasWidth = CanvasWidth > 0 ? CanvasWidth : 800;
        float canvasHeight = CanvasHeight > 0 ? CanvasHeight : 600;
        float scale = Math.Min(viewWidth / canvasWidth, viewHeight / canvasHeight);
        if (float.IsNaN(scale) || float.IsInfinity(scale) || scale <= 0) return;
        float originX = (viewWidth - canvasWidth * scale) / 2f;
        float originY = (viewHeight - canvasHeight * scale) / 2f;
        graphics.SmoothingMode = SmoothingMode.AntiAlias;
        using var frame = new Pen(Color.FromArgb(208, 215, 226));
        graphics.FillRectangle(Brushes.White, originX, originY, canvasWidth * scale, canvasHeight * scale);
        graphics.DrawRectangle(frame, originX, originY, canvasWidth * scale, canvasHeight * scale);
        using var border = new Pen(Color.FromArgb(107, 124, 144));
        using var hot = new Pen(Color.FromArgb(42, 111, 219), 2);
        using var textBrush = new SolidBrush(Color.FromArgb(28, 36, 48));
        using var format = new StringFormat
        {
            Alignment = StringAlignment.Near,
            LineAlignment = StringAlignment.Near,
            Trimming = StringTrimming.EllipsisCharacter,
            FormatFlags = StringFormatFlags.NoWrap
        };
        foreach (WireBox box in Boxes)
        {
            float rx = originX + box.X * scale;
            float ry = originY + box.Y * scale;
            float rw = box.W * scale;
            float rh = box.H * scale;
            if (rw < 2 || rh < 2) continue;
            graphics.FillRectangle(Brushes.White, rx, ry, rw, rh);
            graphics.DrawRectangle(box.Hot ? hot : border, rx, ry, rw, rh);
            if (string.IsNullOrEmpty(box.Text) || rh < 14) continue;
            float fontSize = rh < 18 ? 8f : 9f;
            using var font = new Font(Font.FontFamily, fontSize, FontStyle.Regular, GraphicsUnit.Point);
            var bounds = new RectangleF(rx + 4, ry + 3, Math.Max(1, rw - 8), Math.Max(1, rh - 6));
            graphics.SetClip(RectangleF.Inflate(new RectangleF(rx, ry, rw, rh), -2, -2));
            graphics.DrawString(box.Text, font, textBrush, bounds, format);
            graphics.ResetClip();
        }
    }
}
