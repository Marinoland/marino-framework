using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Native.Function;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class NativeApi
{
    private readonly Engine engine;
    private readonly List<JsValue> readyHandlers = new();
    private bool readyNotified;

#if MARINO_CAP_HTTP
    public HttpClientApi http { get; }
#endif
#if MARINO_CAP_FILE
    public FileApi file { get; }
#endif
#if MARINO_CAP_CRYPTO
    public CryptoApi crypto { get; }
#endif
#if MARINO_CAP_OAUTH
    public OauthApi oauth { get; }
#endif
#if MARINO_CAP_SOUND
    public SoundApi sound { get; }
#endif
#if MARINO_CAP_GRAPHICS
    public GraphicsApi graphics { get; }
#endif
#if MARINO_CAP_WORKSPACE
    public WorkspaceApi workspace { get; }
#endif
    internal List<JsValue> KeyHandlers { get; } = new();

    public NativeApi(Engine engine)
    {
        this.engine = engine;
#if MARINO_CAP_HTTP
        http = new HttpClientApi(engine);
#endif
#if MARINO_CAP_FILE
        file = new FileApi(engine);
#endif
#if MARINO_CAP_CRYPTO
        crypto = new CryptoApi(engine);
#endif
#if MARINO_CAP_OAUTH
        oauth = new OauthApi(engine);
#endif
#if MARINO_CAP_SOUND
        sound = new SoundApi();
#endif
#if MARINO_CAP_GRAPHICS
        graphics = new GraphicsApi(engine);
#endif
#if MARINO_CAP_WORKSPACE
        workspace = new WorkspaceApi(engine);
#endif
    }

    public void onKey(JsValue handler)
    {
        if (!handler.IsObject() || handler.AsObject() is not Function)
        {
            throw new JavaScriptException(new JsString("onKey requires a function."));
        }
        KeyHandlers.Add(handler);
    }

    public void onReady(JsValue handler)
    {
        if (!handler.IsObject() || handler.AsObject() is not Function)
        {
            throw new JavaScriptException(new JsString("onReady requires a function."));
        }
        if (readyNotified)
        {
            InvokeReady(handler);
            return;
        }
        readyHandlers.Add(handler);
    }

    internal void NotifyReady()
    {
        if (readyNotified) return;
        readyNotified = true;
        JsValue[] pending = readyHandlers.ToArray();
        readyHandlers.Clear();
        foreach (JsValue handler in pending)
        {
            InvokeReady(handler);
        }
    }

    private void InvokeReady(JsValue handler)
    {
        try
        {
            engine.Invoke(handler);
        }
        catch (JavaScriptException exception)
        {
            messageBox(new JsString("Script"), new JsString(
                "JavaScript startup failed: " + exception.Message));
        }
    }

#if MARINO_CAP_CRYPTO
    public CryptoThenable encrypt(JsValue plaintext, JsValue password) => crypto.encrypt(plaintext, password);
    public CryptoThenable decrypt(JsValue ciphertext, JsValue password) => crypto.decrypt(ciphertext, password);
#endif

    public string platform() => "windows";

    private Form? window;

    internal void AttachWindow(Form form) => window = form;

    public void quit()
    {
        Form? form = window;
        if (form == null || form.IsDisposed)
        {
            Application.Exit();
            return;
        }
        if (!form.IsHandleCreated)
        {
            form.Close();
            return;
        }
        form.BeginInvoke(new Action(() =>
        {
            if (!form.IsDisposed) form.Close();
        }));
    }

    public void setBusy(JsValue message)
    {
        string text = DisplayText(message).Trim();
        void Show()
        {
            busyText = text;
            ApplyBusy();
        }

        SynchronizationContext? context = SynchronizationContext.Current;
        if (context == null) Show();
        else context.Send(_ => Show(), null);
    }

    private void OnBusyIdle(object? sender, EventArgs e)
    {
        if (busyText.Length == 0)
        {
            Application.Idle -= OnBusyIdle;
            busyIdleHooked = false;
            return;
        }
        Form? form = Application.OpenForms.Cast<Form>().FirstOrDefault(item => !item.IsDisposed);
        if (form == null) return;
        Application.Idle -= OnBusyIdle;
        busyIdleHooked = false;
        ApplyBusy();
    }

    private void ApplyBusy()
    {
        string text = busyText;
        Form? form = Application.OpenForms.Cast<Form>().FirstOrDefault(item => !item.IsDisposed);
        if (form == null)
        {
            if (text.Length == 0)
            {
                if (busyIdleHooked)
                {
                    Application.Idle -= OnBusyIdle;
                    busyIdleHooked = false;
                }
                return;
            }
            if (!busyIdleHooked)
            {
                busyIdleHooked = true;
                Application.Idle += OnBusyIdle;
            }
            return;
        }
        if (busyPanel == null || busyLabel == null || busyPanel.IsDisposed)
        {
            busyPanel = new Panel
            {
                Tag = "marino-server-busy",
                BackColor = Color.FromArgb(12, 18, 30),
                Visible = false
            };
            busyLabel = new Label
            {
                Dock = DockStyle.Fill,
                TextAlign = ContentAlignment.MiddleCenter,
                ForeColor = Color.White,
                BackColor = Color.FromArgb(12, 18, 30),
                Font = new Font(form.Font.FontFamily, 16f),
                Padding = new Padding(32)
            };
            busyPanel.Controls.Add(busyLabel);
            form.Controls.Add(busyPanel);
            form.Resize += (_, _) =>
            {
                if (busyPanel != null && !busyPanel.IsDisposed)
                {
                    busyPanel.Bounds = form.ClientRectangle;
                }
            };
        }
        if (text.Length == 0)
        {
            busyPanel.Visible = false;
            bool splashVisible = form.Controls.Cast<Control>().Any(control =>
                Equals(control.Tag, "marino-splash") && control.Visible);
            if (!splashVisible)
            {
                foreach (Control control in form.Controls)
                {
                    if (!ReferenceEquals(control, busyPanel) && !control.IsDisposed)
                    {
                        control.Enabled = true;
                    }
                }
            }
            return;
        }
        busyLabel.Text = text;
        busyPanel.Bounds = form.ClientRectangle;
        busyPanel.Visible = true;
        busyPanel.BringToFront();
        foreach (Control control in form.Controls)
        {
            if (!ReferenceEquals(control, busyPanel) && !control.IsDisposed)
            {
                control.Enabled = false;
            }
        }
        busyPanel.Enabled = true;
    }

    private string busyText = "";
    private bool busyIdleHooked;
    private Panel? busyPanel;
    private Label? busyLabel;

    public ConfirmThenable confirm(JsValue title) =>
        AskConfirm(title, JsValue.Undefined, false, null, null);

    public ConfirmThenable confirm(JsValue title, JsValue message) =>
        AskConfirm(title, message, true, null, null);

    public ConfirmThenable confirm(
        JsValue title, JsValue message, JsValue positiveText, JsValue negativeText) =>
        AskConfirm(title, message, true, positiveText, negativeText);

    private ConfirmThenable AskConfirm(
        JsValue title,
        JsValue message,
        bool hasMessage,
        JsValue? positiveText,
        JsValue? negativeText)
    {
        string caption;
        string body;
        if (!hasMessage || message.IsUndefined())
        {
            caption = "Confirm";
            body = DisplayText(title);
        }
        else
        {
            caption = DisplayText(title);
            if (caption.Length == 0) caption = "Confirm";
            body = DisplayText(message);
        }
        string confirmLabel = positiveText == null ? "" : DisplayText(positiveText);
        string cancelLabel = negativeText == null ? "" : DisplayText(negativeText);
        if (confirmLabel.Length == 0) confirmLabel = "OK";
        if (cancelLabel.Length == 0) cancelLabel = "Cancel";
        bool accepted = false;
        void Show()
        {
            accepted = ShowConfirm(caption, body, confirmLabel, cancelLabel);
        }
        SynchronizationContext? context = SynchronizationContext.Current;
        if (context == null) Show();
        else context.Send(_ => Show(), null);
        return ConfirmThenable.Resolved(engine, accepted, context);
    }

    private static bool ShowConfirm(string caption, string body, string confirmLabel, string cancelLabel)
    {
        Form? owner = Form.ActiveForm;
        if (owner != null && owner.IsDisposed) owner = null;
        var confirmButton = new TaskDialogButton(confirmLabel);
        var cancelButton = new TaskDialogButton(cancelLabel);
        var page = new TaskDialogPage
        {
            Caption = caption,
            Heading = caption,
            Text = body,
            AllowCancel = true,
            DefaultButton = cancelButton
        };
        page.Buttons.Add(confirmButton);
        page.Buttons.Add(cancelButton);
        try
        {
            TaskDialogButton chosen = owner == null
                ? TaskDialog.ShowDialog(page)
                : TaskDialog.ShowDialog(owner, page);
            return ReferenceEquals(chosen, confirmButton);
        }
        catch (InvalidOperationException)
        {
            DialogResult result = owner == null
                ? MessageBox.Show(body, caption, MessageBoxButtons.OKCancel, MessageBoxIcon.Warning)
                : MessageBox.Show(owner, body, caption, MessageBoxButtons.OKCancel, MessageBoxIcon.Warning);
            return result == DialogResult.OK;
        }
    }

    public void messageBox(JsValue message) => ShowMessageBox(null, message);

    public void messageBox(JsValue title, JsValue message) => ShowMessageBox(title, message);

    private static void ShowMessageBox(JsValue? title, JsValue message)
    {
        string caption = title == null ? "Message" : DisplayText(title);
        if (caption.Length == 0)
        {
            caption = "Message";
        }
        string body = DisplayText(message);
        void Show()
        {
            Form? owner = Form.ActiveForm;
            if (owner == null)
            {
                MessageBox.Show(body, caption, MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
            else
            {
                MessageBox.Show(owner, body, caption, MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
        }

        SynchronizationContext? context = SynchronizationContext.Current;
        if (context == null)
        {
            Show();
            return;
        }
        context.Send(_ => Show(), null);
    }

    private static string DisplayText(JsValue value)
    {
        if (value.IsUndefined() || value.IsNull())
        {
            return "";
        }
        return value.IsString() ? value.AsString() : value.ToString();
    }
}

public sealed class ConfirmThenable
{
    private readonly Engine engine;
    private readonly Task<JsValue> task;
    private readonly SynchronizationContext? context;

    private ConfirmThenable(Engine engine, Task<JsValue> task, SynchronizationContext? context)
    {
        this.engine = engine;
        this.task = task;
        this.context = context;
    }

    public static ConfirmThenable Resolved(Engine engine, bool accepted, SynchronizationContext? context) =>
        new(engine, Task.FromResult<JsValue>((JsBoolean)accepted), context);

    public void then(JsValue onFulfilled) => Arm(onFulfilled, JsValue.Undefined);

    public void then(JsValue onFulfilled, JsValue onRejected) => Arm(onFulfilled, onRejected);

    private void Arm(JsValue onFulfilled, JsValue onRejected)
    {
        task.ContinueWith(completed =>
        {
            void Deliver()
            {
                try
                {
                    if (completed.IsFaulted || completed.IsCanceled)
                    {
                        string error = completed.Exception?.GetBaseException().Message ?? "Confirmation failed.";
                        Invoke(onRejected, error);
                        return;
                    }
                    Invoke(onFulfilled, completed.Result);
                }
                catch (JavaScriptException)
                {
                }
            }

            if (context != null) context.Post(_ => Deliver(), null);
            else Deliver();
        }, TaskScheduler.Default);
    }

    private void Invoke(JsValue callback, object argument)
    {
        if (callback.IsUndefined() || callback.IsNull()) return;
        engine.Invoke(callback, argument);
    }
}
