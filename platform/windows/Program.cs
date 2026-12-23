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
            JsonElement? scripts = document.RootElement.TryGetProperty("scripts", out JsonElement scriptsElement)
                ? scriptsElement
                : null;
            var actionRuntime = new JavaScriptActionRuntime(controls, dom, scripts);
            actionRuntime.AttachWindow(form);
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
            form.KeyPress += (_, args) =>
            {
                if (args.KeyChar < ' ') return;
                if (form.ActiveControl is not TextBoxBase) return;
                if (!dom.ViKeys && !dom.HasPlainKeys(dom.focused())) return;
                if (actionRuntime.DeliverKey(args.KeyChar.ToString())) args.Handled = true;
            };
            Application.AddMessageFilter(new HistoryButtons(form, actionRuntime.DeliverKey));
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

    private sealed class HistoryButtons : IMessageFilter
    {
        private readonly Form form;
        private readonly Func<string, bool> deliver;

        public HistoryButtons(Form form, Func<string, bool> deliver)
        {
            this.form = form;
            this.deliver = deliver;
        }

        public bool PreFilterMessage(ref Message message)
        {
            if (message.Msg != 0x020B || Form.ActiveForm != form) return false;
            int button = (int)((message.WParam.ToInt64() >> 16) & 0xFFFF);
            string? name = button == 1 ? "MouseBack" : button == 2 ? "MouseForward" : null;
            if (name == null) return false;
            return deliver(name);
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
