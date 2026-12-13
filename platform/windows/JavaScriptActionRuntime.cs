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
    bool? checkedValue)
{
    public string type { get; } = type;
    public string targetId { get; } = targetId;
    public string? text { get; } = text;
    public string? value { get; } = value;
    public bool? @checked { get; } = checkedValue;
}

internal sealed class JavaScriptActionRuntime
{
    private readonly JsonElement controls;
    private readonly UiDom dom;
    private readonly Engine engine;
    private readonly NativeApi api;
    private readonly JsonElement? scripts;
    private readonly HashSet<string> loadedFiles = new(StringComparer.Ordinal);
    private bool invoking;

    internal JavaScriptActionRuntime(JsonElement controls, UiDom dom, JsonElement? scripts = null)
    {
        this.controls = controls;
        this.dom = dom;
        this.scripts = scripts;
        engine = new Engine();
        api = new NativeApi(engine);
        engine.SetValue("dom", dom).SetValue("api", api);
    }

    internal void NotifyReady() => api.NotifyReady();

    internal void AttachWindow(Form form) => api.AttachWindow(form);

#if MARINO_CAP_GRAPHICS
    internal GraphicsApi Graphics => api.graphics;
#endif

    internal void Prepare(JsonElement? menus = null)
    {
        if (scripts is JsonElement files)
        {
            if (files.ValueKind != JsonValueKind.Array)
            {
                throw new InvalidDataException("scripts must be an array.");
            }
            foreach (JsonElement file in files.EnumerateArray())
            {
                if (file.ValueKind != JsonValueKind.String ||
                    string.IsNullOrWhiteSpace(file.GetString()))
                {
                    throw new InvalidDataException("scripts must contain non-empty paths.");
                }
                LoadScript(file.GetString()!, action: false);
            }
        }
        foreach (JsonProperty control in controls.EnumerateObject())
        {
            if (!control.Value.TryGetProperty("actions", out JsonElement actions))
            {
                continue;
            }
            foreach (JsonProperty action in actions.EnumerateObject())
            {
                LoadAction(UiDefinition.GetString(action.Value, "file"),
                    UiDefinition.GetString(action.Value, "function"));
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
            LoadAction(UiDefinition.GetString(action, "file"),
                UiDefinition.GetString(action, "function"));
        }
    }

    internal void InvokeAction(string file, string function)
    {
        if (invoking) return;
        LoadAction(file, function);
        var eventData = new JavaScriptActionEvent("menu", "", "", null, null);
        bool succeeded = false;
        dom.BeginAction();
        try
        {
            invoking = true;
            engine.Invoke(CompileAction(function, file), eventData);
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

    internal void Invoke(string controlId, string eventType)
    {
        if (invoking)
        {
            return;
        }
        JsonElement definition = dom.Definition(controlId);
        if (!definition.TryGetProperty("actions", out JsonElement actions) ||
            !actions.TryGetProperty(eventType, out JsonElement action))
        {
            return;
        }
        string file = UiDefinition.GetString(action, "file");
        string function = UiDefinition.GetString(action, "function");
        LoadAction(file, function);
        var eventData = new JavaScriptActionEvent(
            eventType,
            controlId,
            dom.GetText(controlId),
            dom.GetValue(controlId),
            UiDefinition.GetString(definition, "type") == "checkbox"
                ? dom.GetChecked(controlId)
                : null);
        bool succeeded = false;
        dom.BeginAction();
        try
        {
            invoking = true;
            engine.Invoke(CompileAction(function, file), eventData);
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

    private void LoadAction(string file, string source)
    {
        LoadScript(file, action: true);
        CompileAction(source, file);
    }

    private JsValue CompileAction(string source, string file)
    {
        try
        {
            return engine.Evaluate("(function(event) {\n" + source + "\n})");
        }
        catch (JavaScriptException exception)
        {
            throw new InvalidDataException(
                $"Action script in {file} is not valid JavaScript: {exception.Message}",
                exception);
        }
        catch (Exception exception) when (exception.GetType().Name == "ParserException")
        {
            throw new InvalidDataException(
                $"Action script in {file} is not valid JavaScript: {exception.Message}",
                exception);
        }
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
