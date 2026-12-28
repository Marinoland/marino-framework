using System.Text.Json;
using System.Text.Json.Nodes;
using System.Windows.Forms;

namespace Marino.Windows;

internal static class Program
{
    private const string ProjectName = EmbeddedResourceData.ProjectName;

    [STAThread]
    private static void Main()
    {
        ApplicationConfiguration.Initialize();

        string configPath = $"{ProjectName}.mfproj";
        try
        {
            JsonObject config = ConfigurationLoader.Load(configPath);
            UiDefinition.NormalizeControlTree(config);
            using JsonDocument document = JsonDocument.Parse(config.ToJsonString());
            JsonElement ui = UiDefinition.GetObject(document.RootElement, "ui");
            JsonElement window = UiDefinition.GetObject(ui, "window");
            JsonElement layout = UiDefinition.GetObject(window, "layout");
            string layoutType = UiDefinition.GetString(layout, "type");
            UiDefinition.ValidateLayout(layout, true, "window.layout");

            string title = UiDefinition.GetString(window, "title");
            int width = UiDefinition.GetPositiveInt(window, "width");
            int height = UiDefinition.GetPositiveInt(window, "height");
            bool fullscreen = UiDefinition.OptionalBoolean(window, "fullscreen");
            bool showStatus = UiDefinition.OptionalBoolean(window, "status", true);
            UiDefinition.OptionalOrientation(window);
            bool fullscreenCenter = fullscreen && layoutType == "center";
            JsonElement menus = UiDefinition.GetArray(ui, "menus");
            bool hasMenus = menus.GetArrayLength() > 0;
            JsonElement controls = UiDefinition.GetObject(ui, "controls");
            JsonElement controlOrder = UiDefinition.GetArray(layout, "children");
            UiDefinition.ValidateMenus(menus);
            UiDefinition.ValidateControlTree(controls, controlOrder);
            UiDefinition.ThemeColors theme = UiDefinition.GetTheme(ui);
            UiDefinition.ThemeColors chrome = UiDefinition.GetChromeColors(window);

            var form = new Form
            {
                Text = title,
                ClientSize = new Size(width, height),
                StartPosition = FormStartPosition.CenterScreen,
                FormBorderStyle = fullscreen ? FormBorderStyle.None : FormBorderStyle.Sizable,
                WindowState = fullscreen ? FormWindowState.Maximized : FormWindowState.Normal
            };
            Icon? windowIcon = LoadWindowIcon();
            if (windowIcon != null)
            {
                form.Icon = windowIcon;
            }
            ToolStripStatusLabel? status = null;
            StatusStrip? statusStrip = null;
            if (showStatus)
            {
                status = new StatusLabel("Ready");
                statusStrip = new StatusStrip();
                statusStrip.Items.Add(status);
            }
            var dom = new UiDom(controls, status);
            dom.DialogOwner = form;
            var actionRuntime = new JavaScriptActionRuntime(controls, dom);
            actionRuntime.AttachWindow(form);
            LoadInputDocument(config, actionRuntime);
            actionRuntime.Prepare(menus);

            var controlRenderer = new ControlRenderer(
                controls, status, dom, actionRuntime, width, theme, form);
            dom.Icons = controlRenderer;
            if (layoutType == "center")
            {
                var centeredLayout = new TableLayoutPanel
                {
                    Dock = DockStyle.Fill,
                    ColumnCount = 1,
                    RowCount = 1
                };
                centeredLayout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
                centeredLayout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
                var centeredControls = new BufferedFlowLayoutPanel
                {
                    AutoSize = true,
                    AutoSizeMode = AutoSizeMode.GrowAndShrink,
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false,
                    Anchor = AnchorStyles.None
                };
                foreach (JsonElement controlId in controlOrder.EnumerateArray())
                {
                    centeredControls.Controls.Add(controlRenderer.Render(controlId.GetString()!));
                }
                dom.AttachMount(
                    centeredControls,
                    controlRenderer.Render,
                    added => controlRenderer.ApplyWidth(
                        added,
                        Math.Max(1, centeredLayout.ClientSize.Width),
                        form.ClientSize.Width,
                        Math.Max(1, centeredLayout.ClientSize.Height)));
                centeredLayout.Controls.Add(centeredControls, 0, 0);
                bool layingOutCentered = false;
                void RelayoutCentered()
                {
                    if (layingOutCentered) return;
                    layingOutCentered = true;
                    try
                    {
                        controlRenderer.ApplyWidth(
                            centeredControls,
                            Math.Max(1, centeredLayout.ClientSize.Width),
                            form.ClientSize.Width,
                            centeredLayout.ClientSize.Height);
                    }
                    finally
                    {
                        layingOutCentered = false;
                    }
                }
                centeredLayout.SizeChanged += (_, _) => RelayoutCentered();
                dom.LayoutResumed = RelayoutCentered;
                RelayoutCentered();
                if (fullscreenCenter)
                {
                    form.Controls.Add(centeredLayout);
                }
                else
                {
                    int chromeRows = (hasMenus ? 1 : 0) + (showStatus ? 1 : 0);
                    var applicationLayout = new TableLayoutPanel
                    {
                        Dock = DockStyle.Fill,
                        ColumnCount = 1,
                        RowCount = 1 + chromeRows
                    };
                    applicationLayout.ColumnStyles.Add(
                        new ColumnStyle(SizeType.Percent, 100));
                    if (hasMenus)
                    {
                        applicationLayout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
                    }
                    applicationLayout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
                    if (showStatus)
                    {
                        applicationLayout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
                    }
                    if (hasMenus)
                    {
                        var header = new BufferedFlowLayoutPanel
                        {
                            AutoSize = true,
                            Dock = DockStyle.Fill,
                            FlowDirection = FlowDirection.TopDown,
                            WrapContents = false
                        };
                        form.MainMenuStrip = MenuRenderer.Create(menus, status, actionRuntime, dom);
                        header.Controls.Add(form.MainMenuStrip);
                        applicationLayout.Controls.Add(header, 0, 0);
                    }
                    int controlsRow = hasMenus ? 1 : 0;
                    applicationLayout.Controls.Add(centeredLayout, 0, controlsRow);
                    if (statusStrip != null)
                    {
                        applicationLayout.Controls.Add(statusStrip, 0, controlsRow + 1);
                    }
                    form.Controls.Add(applicationLayout);
                }
            }
            else
            {
                var controlList = new BufferedFlowLayoutPanel
                {
                    Dock = DockStyle.Fill,
                    AutoScroll = true,
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false
                };
                var body = new BufferedFlowLayoutPanel
                {
                    AutoSize = true,
                    AutoSizeMode = AutoSizeMode.GrowAndShrink,
                    FlowDirection = FlowDirection.TopDown,
                    WrapContents = false,
                    Margin = new Padding(0)
                };
                foreach (JsonElement controlId in controlOrder.EnumerateArray())
                {
                    body.Controls.Add(controlRenderer.Render(controlId.GetString()!));
                }
                controlRenderer.RegisterGroup(body, layout);
                controlList.Controls.Add(body);
                dom.AttachMount(
                    controlList,
                    controlRenderer.Render,
                    added => controlRenderer.ApplyWidth(
                        added,
                        Math.Max(1, controlList.ClientSize.Width),
                        form.ClientSize.Width,
                        Math.Max(1, controlList.ClientSize.Height)));
                form.Controls.Add(controlList);
                if (statusStrip != null)
                {
                    form.Controls.Add(statusStrip);
                }
                if (hasMenus)
                {
                    form.MainMenuStrip = MenuRenderer.Create(menus, status, actionRuntime, dom);
                    form.Controls.Add(form.MainMenuStrip);
                }
                bool layingOut = false;
                void Relayout()
                {
                    if (layingOut) return;
                    layingOut = true;
                    controlList.SuspendLayout();
                    try
                    {
                        controlRenderer.ApplyWidth(
                            controlList,
                            Math.Max(1, controlList.ClientSize.Width),
                            form.ClientSize.Width,
                            Math.Max(1, controlList.ClientSize.Height));
                    }
                    finally
                    {
                        controlList.ResumeLayout(true);
                        layingOut = false;
                    }
                }
                void WatchVisibility(Control control)
                {
                    control.VisibleChanged += (_, _) =>
                    {
                        if (!dom.IsLayoutSuspended) Relayout();
                    };
                    control.ControlAdded += (_, eventArgs) =>
                    {
                        if (eventArgs.Control is Control added)
                        {
                            WatchVisibility(added);
                        }
                    };
                    foreach (Control child in control.Controls)
                    {
                        WatchVisibility(child);
                    }
                }
                form.ClientSizeChanged += (_, _) => Relayout();
                dom.LayoutResumed = Relayout;
                WatchVisibility(controlList);
                Relayout();
            }
            form.KeyPreview = true;
            form.KeyDown += (_, args) =>
            {
                NoteSnapshotKey(form, dom, actionRuntime, args, true);
                bool ctrl = args.Control && !args.Alt;
                bool alt = args.Alt && !args.Control;
                if (args.Alt && args.Control) return;
                bool editorKeys = form.ActiveControl is TextBoxBase &&
                    (dom.ViKeys || dom.HasPlainKeys(dom.focused()));
                if (!ctrl && !alt && editorKeys)
                {
                    string? editor = EditorSpecial(args.KeyCode);
                    if (editor != null && actionRuntime.DeliverKey(editor))
                    {
                        args.SuppressKeyPress = true;
                        args.Handled = true;
                    }
                    return;
                }
                if (!ctrl && !alt && form.ActiveControl is TextBoxBase or ComboBox) return;
                string? name = KeyName(args.KeyCode);
                if (name == null) return;
                if (ctrl) name = args.Shift ? "ctrl+shift+" + name : "ctrl+" + name;
                else if (alt) name = args.Shift ? "alt+shift+" + name : "alt+" + name;
                if (actionRuntime.DeliverKey(name))
                {
                    args.SuppressKeyPress = true;
                    args.Handled = true;
                }
            };
            form.KeyUp += (_, args) => NoteSnapshotKey(form, dom, actionRuntime, args, false);
            form.KeyPress += (_, args) =>
            {
                if (args.KeyChar < ' ') return;
                if (form.ActiveControl is not TextBoxBase) return;
                if (!dom.ViKeys && !dom.HasPlainKeys(dom.focused())) return;
                if (actionRuntime.DeliverKey(args.KeyChar.ToString())) args.Handled = true;
            };
            Application.AddMessageFilter(new HistoryButtons(form, actionRuntime));
            actionRuntime.NotifyReady();
            PaintChrome(form, statusStrip, status, chrome);
            ShowSplash(form, ui, chrome);
            if (!fullscreen)
            {
                WindowGeometry.Attach(form, width, height);
            }
            Application.Run(form);
        }
        catch (Exception exception) when (
            exception is IOException or JsonException or InvalidDataException)
        {
            MessageBox.Show(exception.Message, "marino configuration error",
                MessageBoxButtons.OK, MessageBoxIcon.Error);
        }
    }

    private static void LoadInputDocument(JsonObject config, JavaScriptActionRuntime runtime)
    {
        if (!config.TryGetPropertyValue("input", out JsonNode? node) || node is not JsonValue value) return;
        if (!value.TryGetValue<string>(out string? path) || string.IsNullOrEmpty(path)) return;
        runtime.LoadInput(EmbeddedResources.ReadText(path));
    }

    private static void NoteSnapshotKey(
        Form form, UiDom dom, JavaScriptActionRuntime runtime, KeyEventArgs args, bool down)
    {
        string? code = SnapshotCode(args.KeyCode);
        if (code == null) return;
        runtime.NoteKey(code, down, SnapshotVisible(form, dom, args));
    }

    private static string? SnapshotCode(Keys key)
    {
        string? named = KeyName(key);
        if (named != null) return named;
        return key switch
        {
            Keys.Space => "Space",
            Keys.Enter or Keys.Return => "Enter",
            Keys.Tab => "Tab",
            Keys.ShiftKey or Keys.LShiftKey or Keys.RShiftKey => "Shift",
            Keys.ControlKey or Keys.LControlKey or Keys.RControlKey => "Control",
            Keys.Menu or Keys.LMenu or Keys.RMenu => "Alt",
            _ => null,
        };
    }

    private static bool SnapshotVisible(Form form, UiDom dom, KeyEventArgs args)
    {
        bool typing = form.ActiveControl is TextBoxBase or ComboBox;
        if (!typing) return true;
        if (args.Control || args.Alt) return true;
        if (form.ActiveControl is not TextBoxBase) return false;
        if (!dom.ViKeys && !dom.HasPlainKeys(dom.focused())) return false;
        if (EditorSpecial(args.KeyCode) != null) return true;
        return PlainCharacter(args.KeyCode);
    }

    private static bool PlainCharacter(Keys key)
    {
        if (key is >= Keys.A and <= Keys.Z) return true;
        if (key is >= Keys.D0 and <= Keys.D9) return true;
        if (key is >= Keys.NumPad0 and <= Keys.NumPad9) return true;
        if (key == Keys.Space) return true;
        return key is >= Keys.OemSemicolon and <= Keys.Oem102;
    }

    private sealed class HistoryButtons : IMessageFilter
    {
        private readonly Form form;
        private readonly JavaScriptActionRuntime runtime;
        private MouseButtons held;

        public HistoryButtons(Form form, JavaScriptActionRuntime runtime)
        {
            this.form = form;
            this.runtime = runtime;
        }

        public bool PreFilterMessage(ref Message message)
        {
            if (Form.ActiveForm != form) return false;
            switch (message.Msg)
            {
                case 0x0200:
                    NotePointer(held != MouseButtons.None || Control.MouseButtons != MouseButtons.None);
                    return false;
                case 0x0201:
                    NoteMouse("MouseLeft", MouseButtons.Left, true);
                    return false;
                case 0x0202:
                    NoteMouse("MouseLeft", MouseButtons.Left, false);
                    return false;
                case 0x0207:
                    NoteMouse("MouseMiddle", MouseButtons.Middle, true);
                    return false;
                case 0x0208:
                    NoteMouse("MouseMiddle", MouseButtons.Middle, false);
                    return false;
                case 0x0204:
                    NoteMouse("MouseRight", MouseButtons.Right, true);
                    return false;
                case 0x0205:
                    NoteMouse("MouseRight", MouseButtons.Right, false);
                    return false;
                case 0x020A:
                    NoteWheel(message);
                    return false;
                case 0x020B:
                    return NoteXButton(message, true);
                case 0x020C:
                    NoteXButton(message, false);
                    return false;
                default:
                    return false;
            }
        }

        private bool NoteXButton(Message message, bool down)
        {
            int button = (int)((message.WParam.ToInt64() >> 16) & 0xFFFF);
            if (button == 1) NoteMouse("MouseBack", MouseButtons.XButton1, down);
            else if (button == 2) NoteMouse("MouseForward", MouseButtons.XButton2, down);
            else return false;
            if (!down) return false;
            string name = button == 1 ? "MouseBack" : "MouseForward";
            return runtime.DeliverKey(name);
        }

        private void NoteMouse(string name, MouseButtons button, bool down)
        {
            if (down) held |= button;
            else held &= ~button;
            runtime.NoteKey(name, down, true);
            NotePointer(down);
        }

        private void NotePointer(bool down)
        {
            runtime.TryGraphicsPoint(Cursor.Position, out double x, out double y);
            runtime.NotePointer(0, x, y, down);
        }

        /* Win32 delta is positive away from the user. Browser deltaY is positive
         * toward the user, and the snapshot stores y = -browserDelta. One notch
         * is 100 pixels when the system scrolls three lines, matching the browser. */
        private void NoteWheel(Message message)
        {
            int raw = (short)((message.WParam.ToInt64() >> 16) & 0xFFFF);
            int lines = SystemInformation.MouseWheelScrollLines;
            if (lines < 0) lines = 1;
            int unit = SystemInformation.MouseWheelScrollDelta;
            if (unit == 0) unit = 120;
            double away = raw / (double)unit * (100.0 / 3.0) * lines;
            runtime.NoteWheel(0, away);
        }
    }

    private static string? EditorSpecial(Keys key)
    {
        return key switch
        {
            Keys.Escape => "Escape",
            Keys.Back => "Backspace",
            Keys.Delete => "Delete",
            Keys.Enter => "Enter",
            Keys.Tab => "Tab",
            Keys.Left => "ArrowLeft",
            Keys.Right => "ArrowRight",
            Keys.Up => "ArrowUp",
            Keys.Down => "ArrowDown",
            _ => null
        };
    }

    private static string? KeyName(Keys key)
    {
        if (key >= Keys.D0 && key <= Keys.D9)
        {
            return ((char)('0' + ((int)key - (int)Keys.D0))).ToString();
        }
        if (key >= Keys.NumPad0 && key <= Keys.NumPad9)
        {
            return ((char)('0' + ((int)key - (int)Keys.NumPad0))).ToString();
        }
        if (key >= Keys.A && key <= Keys.Z)
        {
            return ((char)('a' + ((int)key - (int)Keys.A))).ToString();
        }
        return key switch
        {
            Keys.Left => "ArrowLeft",
            Keys.Right => "ArrowRight",
            Keys.Up => "ArrowUp",
            Keys.Down => "ArrowDown",
            Keys.Back => "Backspace",
            Keys.Delete => "Delete",
            Keys.Escape => "Escape",
            _ => null
        };
    }

    private static void ShowSplash(Form form, JsonElement ui, UiDefinition.ThemeColors chrome)
    {
        UiDefinition.SplashScreen? splash = UiDefinition.GetSplash(ui);
        if (splash == null)
        {
            return;
        }

        byte[] bytes = EmbeddedResources.ReadBytes(splash.Image);
        Color background = splash.Background ?? chrome.Background ?? Color.Black;
        var stream = new MemoryStream(bytes);
        Image image;
        try
        {
            image = Image.FromStream(stream);
        }
        catch (ArgumentException exception)
        {
            stream.Dispose();
            throw new InvalidDataException("splash.image could not be decoded.", exception);
        }
        var cover = new Panel
        {
            Tag = "marino-splash",
            Dock = DockStyle.Fill,
            BackColor = background,
            Padding = new Padding(24)
        };
        var picture = new PictureBox
        {
            Dock = DockStyle.Fill,
            SizeMode = PictureBoxSizeMode.Zoom,
            BackColor = background,
            Image = image
        };
        cover.Controls.Add(picture);
        var covered = form.Controls.Cast<Control>().ToList();
        foreach (Control control in covered)
        {
            if (Equals(control.Tag, "marino-server-busy")) continue;
            control.Enabled = false;
        }
        form.Controls.Add(cover);
        cover.BringToFront();
        var timer = new System.Windows.Forms.Timer { Interval = splash.Duration };
        bool dismissed = false;
        void Dismiss()
        {
            if (dismissed)
            {
                return;
            }
            dismissed = true;
            timer.Stop();
            timer.Dispose();
            if (!form.IsDisposed)
            {
                form.Controls.Remove(cover);
                bool serverBusy = form.Controls.Cast<Control>().Any(control =>
                    Equals(control.Tag, "marino-server-busy") && control.Visible);
                if (!serverBusy)
                {
                    foreach (Control control in covered)
                    {
                        if (!control.IsDisposed)
                        {
                            control.Enabled = true;
                        }
                    }
                }
            }
            picture.Image = null;
            image.Dispose();
            cover.Dispose();
            stream.Dispose();
        }
        timer.Tick += (_, _) => Dismiss();
        form.FormClosed += (_, _) => Dismiss();
        timer.Start();
    }

    private static MemoryStream? windowIconStream;

    private static Icon? LoadWindowIcon()
    {
        if (EmbeddedIcon.Bytes.Length == 0)
        {
            return null;
        }
        try
        {
            windowIconStream = new MemoryStream(EmbeddedIcon.Bytes, writable: false);
            return new Icon(windowIconStream);
        }
        catch (ArgumentException exception)
        {
            throw new InvalidDataException("The application icon could not be loaded.", exception);
        }
    }

    private static void PaintChrome(
        Form form, StatusStrip? statusStrip, ToolStripStatusLabel? status,
        UiDefinition.ThemeColors chrome)
    {
        if (chrome.Background is Color background)
        {
            form.BackColor = background;
            if (statusStrip != null)
            {
                statusStrip.RenderMode = ToolStripRenderMode.Professional;
                statusStrip.BackColor = background;
            }
            if (form.MainMenuStrip != null)
            {
                form.MainMenuStrip.RenderMode = ToolStripRenderMode.Professional;
                form.MainMenuStrip.BackColor = background;
            }
        }
        if (chrome.Foreground is Color foreground)
        {
            form.ForeColor = foreground;
            if (status != null)
            {
                status.ForeColor = foreground;
            }
            if (statusStrip != null)
            {
                statusStrip.ForeColor = foreground;
            }
            if (form.MainMenuStrip != null)
            {
                form.MainMenuStrip.ForeColor = foreground;
                foreach (ToolStripItem item in form.MainMenuStrip.Items)
                {
                    item.ForeColor = foreground;
                }
            }
        }
    }

    /* The status row stays one line. A text area must not stretch it over the window. */
    internal sealed class StatusLabel : ToolStripStatusLabel
    {
        public StatusLabel(string text) : base(OneLine(text))
        {
            Spring = true;
        }

        public override string? Text
        {
            get => base.Text;
            set => base.Text = OneLine(value);
        }

        private static string OneLine(string? text)
        {
            if (string.IsNullOrEmpty(text)) return "";
            int limit = Math.Min(text.Length, 240);
            var chars = new char[limit];
            for (int index = 0; index < limit; index++)
            {
                char ch = text[index];
                chars[index] = ch == '\n' || ch == '\r' || ch == '\t' ? ' ' : ch;
            }
            return new string(chars);
        }
    }
}
