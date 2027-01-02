using System.Runtime.CompilerServices;
using System.Text.Json;
using System.Windows.Forms;

namespace Marino.Windows;

internal static class GraphicsUiHost
{
    [ModuleInitializer]
    internal static void Register()
    {
        GraphicsUiHooks.Create = Create;
    }

    static Control Create(string controlId, JsonElement spec, JavaScriptActionRuntime actionRuntime)
    {
#if MARINO_CAP_GRAPHICS
        Color background = UiDefinition.GetBackgroundColor(spec) ??
            Color.FromArgb(255, 16, 20, 24);
        string? scene = null;
        if (spec.TryGetProperty("scene", out JsonElement sceneValue) &&
            sceneValue.ValueKind == JsonValueKind.String)
        {
            scene = sceneValue.GetString();
        }
        return new GraphicsControl(controlId, actionRuntime.Graphics, background, scene);
#else
        _ = controlId;
        _ = spec;
        _ = actionRuntime;
        return new Panel
        {
            BackColor = Color.FromArgb(255, 16, 20, 24)
        };
#endif
    }
}
