using System.Drawing;
using System.Text.Json;
using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class JavaScriptActionEvent(
    string type,
    string targetId,
    string? text,
    string? value,
    bool? checkedValue,
    int from = -1,
    int index = -1,
    string place = "")
{
    public string type { get; } = type;
    public string targetId { get; } = targetId;
    public string? text { get; } = text;
    public string? value { get; } = value;
    public bool? @checked { get; } = checkedValue;
    public int from { get; } = from;
    public int index { get; } = index;
    public string place { get; } = place;
}

internal sealed class JavaScriptActionRuntime
{
    private readonly JsonElement controls;
    private readonly UiDom dom;
    private readonly Engine engine;
    private readonly NativeApi api;
    private readonly HashSet<string> loadedFiles = new(StringComparer.Ordinal);
    private bool invoking;

    internal JavaScriptActionRuntime(JsonElement controls, UiDom dom)
    {
        this.controls = controls;
        this.dom = dom;
        engine = new Engine();
        api = new NativeApi(engine);
        api.ReportFailure = ReportScriptFailure;
        engine.SetValue("dom", dom).SetValue("api", api);
    }

    private void ReportScriptFailure(string message)
    {
        if (dom.HasStatus) dom.SetStatus(message);
        else api.messageBox(new JsString("Script"), new JsString(message));
    }

    internal void NotifyReady() => api.NotifyReady();

    internal void AttachWindow(Form form) => api.AttachWindow(form);

#if MARINO_CAP_GRAPHICS
    internal GraphicsApi Graphics => api.graphics;
#endif

    internal void NoteKey(string code, bool down, bool visible) => api.input.NoteKey(code, down, visible);

    internal void NotePointer(int index, double x, double y, bool down) =>
        api.input.NotePointer(index, x, y, down);

    internal void NoteWheel(double x, double y) => api.input.NoteWheel(x, y);

    internal void LoadInput(string json) => api.input.LoadText(json);

    internal bool TryGraphicsPoint(Point screen, out double x, out double y)
    {
#if MARINO_CAP_GRAPHICS
        return api.graphics.TryGraphicsPoint(screen, out x, out y);
#else
        x = 0;
        y = 0;
        return false;
#endif
    }

    internal void Prepare(JsonElement? menus = null)
    {
        var embeddedScripts = new List<string>();
        foreach (string path in EmbeddedResourceData.Files.Keys)
        {
            if (path.EndsWith(".js", StringComparison.OrdinalIgnoreCase) &&
                !IsExcludedScript(path))
            {
                embeddedScripts.Add(path);
            }
        }
        embeddedScripts.Sort(StringComparer.Ordinal);
        foreach (string path in embeddedScripts)
        {
            LoadScript(path, action: false);
        }
        foreach (JsonProperty control in controls.EnumerateObject())
        {
            if (!control.Value.TryGetProperty("actions", out JsonElement actions))
            {
                continue;
            }
            foreach (JsonProperty action in actions.EnumerateObject())
            {
                LoadAction(UiDefinition.GetString(action.Value, "function"));
            }
        }
        if (menus is JsonElement menuList && menuList.ValueKind == JsonValueKind.Array)
        {
            foreach (JsonElement menu in menuList.EnumerateArray())
            {
                LoadMenuActions(UiDefinition.GetArray(menu, "items"));
            }
        }
    }

    private void LoadMenuActions(JsonElement items)
    {
        foreach (JsonElement item in items.EnumerateArray())
        {
            if (item.TryGetProperty("items", out JsonElement children))
            {
                LoadMenuActions(children);
                continue;
            }
            if (!item.TryGetProperty("action", out JsonElement action)) continue;
            LoadAction(UiDefinition.GetString(action, "function"));
        }
    }

    internal void InvokeAction(string function)
    {
        if (invoking) return;
        LoadAction(function);
        var eventData = new JavaScriptActionEvent("menu", "", "", null, null);
        bool succeeded = false;
        dom.BeginAction();
        try
        {
            invoking = true;
            engine.Invoke(CompileAction(function), eventData);
            dom.EndAction();
            succeeded = true;
        }
        catch (JavaScriptException exception)
        {
            string message = $"JavaScript action failed: {exception.Message}";
            if (dom.HasStatus)
            {
                dom.SetStatus(message);
            }
            else
            {
                Form? owner = Form.ActiveForm;
                if (owner == null)
                {
                    MessageBox.Show(message, "Script",
                        MessageBoxButtons.OK, MessageBoxIcon.Information);
                }
                else
                {
                    MessageBox.Show(owner, message, "Script",
                        MessageBoxButtons.OK, MessageBoxIcon.Information);
                }
            }
        }
        finally
        {
            invoking = false;
            if (!succeeded) dom.EndAction();
        }
    }

    internal bool Invoke(
        string controlId,
        string eventType,
        int from = -1,
        int index = -1,
        string place = "")
    {
        if (invoking)
        {
            return false;
        }
        JsonElement definition = dom.Definition(controlId);
        if (!definition.TryGetProperty("actions", out JsonElement actions) ||
            !actions.TryGetProperty(eventType, out JsonElement action))
        {
            return false;
        }
        string function = UiDefinition.GetString(action, "function");
        LoadAction(function);
        var eventData = new JavaScriptActionEvent(
            eventType,
            controlId,
            dom.GetText(controlId),
            dom.GetValue(controlId),
            UiDefinition.GetString(definition, "type") == "checkbox"
                ? dom.GetChecked(controlId)
                : null,
            from,
            index,
            place);
        bool succeeded = false;
        bool accepted = false;
        dom.BeginAction();
        try
        {
            invoking = true;
            JsValue result = engine.Invoke(CompileAction(function), eventData);
            accepted = result.IsBoolean() && result.AsBoolean();
            if (eventType == "click") dom.FinishClick(controlId);
            else dom.EndAction();
            succeeded = true;
        }
        catch (JavaScriptException exception)
        {
            string message = $"JavaScript action failed: {exception.Message}";
            if (dom.HasStatus)
            {
                dom.SetStatus(message);
            }
            else
            {
                Form? owner = Form.ActiveForm;
                if (owner == null)
                {
                    MessageBox.Show(message, "Script",
                        MessageBoxButtons.OK, MessageBoxIcon.Information);
                }
                else
                {
                    MessageBox.Show(owner, message, "Script",
                        MessageBoxButtons.OK, MessageBoxIcon.Information);
                }
            }
        }
        finally
        {
            invoking = false;
            if (!succeeded) dom.EndAction();
        }
        return accepted;
    }

    internal bool DeliverKey(string key)
    {
        if (api.KeyHandlers.Count == 0) return false;
        bool consumed = false;
        foreach (JsValue handler in api.KeyHandlers.ToArray())
        {
            try
            {
                JsValue result = engine.Invoke(handler, new KeyEventData(key));
                if (result.IsBoolean() && result.AsBoolean()) consumed = true;
            }
            catch (JavaScriptException exception)
            {
                string message = $"JavaScript action failed: {exception.Message}";
                if (dom.HasStatus) dom.SetStatus(message);
                else api.messageBox(new JsString("Script"), new JsString(message));
            }
        }
        return consumed;
    }

    private sealed class KeyEventData
    {
        internal KeyEventData(string key)
        {
            this.key = key;
        }

        public string type => "key";
        public string key { get; }
    }

    private void LoadAction(string source)
    {
        CompileAction(source);
    }

    private JsValue CompileAction(string source)
    {
        try
        {
            return engine.Evaluate("(function(event) {\n" + source + "\n})");
        }
        catch (JavaScriptException exception)
        {
            throw new InvalidDataException(
                $"Action script is not valid JavaScript: {exception.Message}",
                exception);
        }
        catch (Exception exception) when (exception.GetType().Name == "ParserException")
        {
            throw new InvalidDataException(
                $"Action script is not valid JavaScript: {exception.Message}",
                exception);
        }
    }

    private static bool IsExcludedScript(string path)
    {
        string[] parts = path.Replace('\\', '/').TrimStart('/').Split('/');
        for (int index = 0; index < parts.Length - 1; index++)
        {
            string segment = parts[index];
            if (segment.Equals("build", StringComparison.OrdinalIgnoreCase) ||
                segment.Equals("tests", StringComparison.OrdinalIgnoreCase) ||
                segment.Equals("test", StringComparison.OrdinalIgnoreCase))
            {
                return true;
            }
        }
        string name = parts[^1];
        return name.EndsWith(".test.js", StringComparison.OrdinalIgnoreCase) ||
               name.EndsWith(".spec.js", StringComparison.OrdinalIgnoreCase);
    }

    private void LoadScript(string file, bool action)
    {
        string resourcePath = EmbeddedResources.Normalize(file);
        if (!resourcePath.EndsWith(".js", StringComparison.OrdinalIgnoreCase))
        {
            throw new InvalidDataException(action
                ? "Action files must be relative .js paths without parent segments."
                : "Script files must be relative .js paths without parent segments.");
        }
        if (loadedFiles.Add(resourcePath))
        {
            try
            {
                engine.Execute(EmbeddedResources.ReadText(resourcePath));
            }
            catch (JavaScriptException exception)
            {
                throw new InvalidDataException(
                    $"Could not evaluate {(action ? "action" : "script")} file {file}: {exception.Message}",
                    exception);
            }
        }
    }
}
