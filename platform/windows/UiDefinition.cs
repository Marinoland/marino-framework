using System.Text.Json;
using System.Text.Json.Nodes;
using System.Globalization;

namespace Marino.Windows;

internal static class UiDefinition
{
    internal static void NormalizeControlTree(JsonObject config)
    {
        if (config["ui"] is not JsonObject ui ||
            ui["window"] is not JsonObject window ||
            window["layout"] is not JsonObject layout ||
            layout["children"] is not JsonArray order)
        {
            throw new InvalidDataException("The UI definition has missing or invalid values.");
        }

        var flat = new JsonObject();
        if (ui.TryGetPropertyValue("controls", out JsonNode? controlsNode) && controlsNode != null)
        {
            if (controlsNode is not JsonObject controls)
            {
                throw new InvalidDataException("controls must be an object.");
            }
            foreach (KeyValuePair<string, JsonNode?> property in controls.ToArray())
            {
                if (property.Value is not JsonObject spec)
                {
                    throw new InvalidDataException($"Control '{property.Key}' must be an object.");
                }
                RegisterControl(flat, property.Key, spec.DeepClone().AsObject());
            }
        }

        var normalized = new JsonArray();
        foreach (JsonNode? child in order.ToArray())
        {
            if (child is JsonValue value && value.TryGetValue(out string? id))
            {
                if (string.IsNullOrWhiteSpace(id))
                {
                    throw new InvalidDataException("Control references must be non-empty strings.");
                }
                normalized.Add(id);
                continue;
            }
            if (child is JsonObject inline)
            {
                JsonObject spec = inline.DeepClone().AsObject();
                string inlineId = RequiredNestedId(spec, "window.layout.children");
                RegisterControl(flat, inlineId, spec);
                normalized.Add(inlineId);
                continue;
            }
            throw new InvalidDataException(
                "window.layout.children entries must be control ids or control objects.");
        }

        layout["children"] = normalized;
        ui["controls"] = flat;
    }

    private static void RegisterControl(JsonObject flat, string id, JsonObject spec)
    {
        if (string.IsNullOrWhiteSpace(id))
        {
            throw new InvalidDataException("control.id must be a non-empty string.");
        }
        if (spec.TryGetPropertyValue("id", out JsonNode? idNode) && idNode != null)
        {
            if (idNode is not JsonValue idValue ||
                !idValue.TryGetValue(out string? declaredId) ||
                !string.Equals(declaredId, id, StringComparison.Ordinal))
            {
                throw new InvalidDataException($"Control '{id}' has a mismatched id.");
            }
            spec.Remove("id");
        }
        if (spec["children"] is JsonNode childrenNode)
        {
            if (childrenNode is not JsonArray children)
            {
                throw new InvalidDataException($"Control '{id}' children must be an array.");
            }
            var childIds = new JsonArray();
            foreach (JsonNode? child in children.ToArray())
            {
                if (child is JsonValue childValue && childValue.TryGetValue(out string? childId))
                {
                    if (string.IsNullOrWhiteSpace(childId))
                    {
                        throw new InvalidDataException("Control references must be non-empty strings.");
                    }
                    childIds.Add(childId);
                    continue;
                }
                if (child is JsonObject childSpec)
                {
                    JsonObject nested = childSpec.DeepClone().AsObject();
                    string nestedId = RequiredNestedId(nested, $"{id}.children");
                    RegisterControl(flat, nestedId, nested);
                    childIds.Add(nestedId);
                    continue;
                }
                throw new InvalidDataException($"Control '{id}' children must be control objects.");
            }
            spec["children"] = childIds;
        }
        if (spec["leading"] is JsonNode leadingNode)
        {
            if (leadingNode is not JsonArray leading)
            {
                throw new InvalidDataException($"Control '{id}' leading must be an array.");
            }
            var leadingIds = new JsonArray();
            foreach (JsonNode? child in leading.ToArray())
            {
                if (child is JsonValue childValue && childValue.TryGetValue(out string? childId))
                {
                    if (string.IsNullOrWhiteSpace(childId))
                    {
                        throw new InvalidDataException("Control references must be non-empty strings.");
                    }
                    leadingIds.Add(childId);
                    continue;
                }
                if (child is JsonObject childSpec)
                {
                    JsonObject nested = childSpec.DeepClone().AsObject();
                    string nestedId = RequiredNestedId(nested, $"{id}.leading");
                    RegisterControl(flat, nestedId, nested);
                    leadingIds.Add(nestedId);
                    continue;
                }
                throw new InvalidDataException($"Control '{id}' leading must be control objects.");
            }
            spec["leading"] = leadingIds;
        }
        if (flat.ContainsKey(id))
        {
            throw new InvalidDataException($"Control id is declared more than once: {id}");
        }
        flat[id] = spec;
    }

    private static string RequiredNestedId(JsonObject spec, string name)
    {
        if (spec["id"] is not JsonValue value ||
            !value.TryGetValue(out string? id) ||
            string.IsNullOrWhiteSpace(id))
        {
            throw new InvalidDataException($"{name} must include a non-empty id.");
        }
        return id;
    }

    internal static void ValidateMenus(JsonElement menus)
    {
        var groups = new Dictionary<string, HashSet<string>>(StringComparer.Ordinal);
        foreach (JsonElement menu in menus.EnumerateArray())
        {
            GetString(menu, "label");
            ValidateMenuItems(GetArray(menu, "items"), groups);
        }
    }

    private static void ValidateMenuItems(
        JsonElement items, Dictionary<string, HashSet<string>> groups)
    {
        if (items.GetArrayLength() == 0)
        {
            throw new InvalidDataException("Menus must contain at least one item.");
        }
        foreach (JsonElement item in items.EnumerateArray())
        {
            if (item.ValueKind != JsonValueKind.Object)
            {
                throw new InvalidDataException("A menu item must be an object.");
            }
            string text = GetString(item, "text");
            if (item.TryGetProperty("items", out JsonElement children))
            {
                if (item.TryGetProperty("action", out _) || item.TryGetProperty("group", out _))
                {
                    throw new InvalidDataException("A submenu cannot have an action or a group.");
                }
                if (item.TryGetProperty("message", out _)) GetString(item, "message");
                ValidateMenuItems(children, groups);
                continue;
            }
            GetString(item, "message");
            if (item.TryGetProperty("action", out JsonElement action))
            {
                ValidateActionObject(action, "menu action");
            }
            if (item.TryGetProperty("group", out _))
            {
                string group = GetString(item, "group");
                if (!groups.TryGetValue(group, out HashSet<string>? seen))
                {
                    seen = new HashSet<string>(StringComparer.Ordinal);
                    groups[group] = seen;
                }
                if (!seen.Add(text))
                {
                    throw new InvalidDataException($"Menu group '{group}' repeats '{text}'.");
                }
            }
        }
    }

    internal static void ValidateControlTree(JsonElement controls, JsonElement order)
    {
        var visited = new HashSet<string>(StringComparer.Ordinal);
        var visiting = new HashSet<string>(StringComparer.Ordinal);
        foreach (JsonElement root in order.EnumerateArray())
        {
            VisitControl(GetControlId(root), controls, visited, visiting);
        }
        foreach (JsonProperty control in controls.EnumerateObject())
        {
            if (!visited.Contains(control.Name) &&
                GetString(control.Value, "type") == "panel")
            {
                VisitControl(control.Name, controls, visited, visiting);
            }
        }
        foreach (JsonProperty control in controls.EnumerateObject())
        {
            if (!visited.Contains(control.Name))
            {
                throw new InvalidDataException(
                    $"Control '{control.Name}' is not reachable from window.layout.children.");
            }
        }
    }

    private static void VisitControl(
        string id, JsonElement controls, HashSet<string> visited, HashSet<string> visiting)
    {
        if (!controls.TryGetProperty(id, out JsonElement spec))
        {
            throw new InvalidDataException($"Unknown control id: {id}");
        }
        if (visiting.Contains(id))
        {
            throw new InvalidDataException($"Control hierarchy contains a cycle at: {id}");
        }
        if (!visited.Add(id))
        {
            throw new InvalidDataException($"Control id is referenced more than once: {id}");
        }

        visiting.Add(id);
        ValidateControl(spec);
        if (GetString(spec, "type") is "scrollPanel" or "panel" or "group" or "dialog" or "tabs")
        {
            foreach (JsonElement child in GetArray(spec, "children").EnumerateArray())
            {
                VisitControl(GetControlId(child), controls, visited, visiting);
            }
        }
        if (GetString(spec, "type") == "tabs" &&
            spec.TryGetProperty("leading", out JsonElement leading))
        {
            foreach (JsonElement child in leading.EnumerateArray())
            {
                VisitControl(GetControlId(child), controls, visited, visiting);
            }
        }
        visiting.Remove(id);
    }

    private static readonly HashSet<string> ButtonIconNames = new()
    {
        "add", "apply", "assets", "back", "delete", "design", "down",
        "edit", "embed", "forward", "import", "open", "preview", "save", "script", "settings", "up",
    };

    internal static bool IsButtonIcon(string name) => ButtonIconNames.Contains(name);

    internal static string? ButtonIcon(JsonElement spec)
    {
        if (!spec.TryGetProperty("icon", out JsonElement icon))
        {
            return null;
        }
        string? name = icon.ValueKind == JsonValueKind.String ? icon.GetString() : null;
        if (name is null || !ButtonIconNames.Contains(name))
        {
            throw new InvalidDataException(
                "button.icon must be add, apply, assets, back, delete, design, down, edit, embed, forward, import, open, preview, save, script, settings, or up.");
        }
        return name;
    }

    private static string GetControlId(JsonElement value)
    {
        if (value.ValueKind != JsonValueKind.String ||
            string.IsNullOrWhiteSpace(value.GetString()))
        {
            throw new InvalidDataException("Control references must be non-empty strings.");
        }
        return value.GetString()!;
    }

    private static void ValidateControl(JsonElement spec)
    {
        GetBackgroundColor(spec);
        GetForegroundColor(spec);
        GetBorderColor(spec);
        if (spec.TryGetProperty("borderStyle", out JsonElement borderStyle) &&
            (borderStyle.ValueKind != JsonValueKind.String ||
             borderStyle.GetString() is not ("solid" or "dashed" or "dotted" or "none")))
        {
            throw new InvalidDataException(
                "borderStyle must be solid, dashed, dotted, or none.");
        }
        if (spec.TryGetProperty("borderWidth", out _))
        {
            GetNonNegativeInt(spec, "borderWidth");
        }
        if (spec.TryGetProperty("fontSize", out _))
        {
            GetFontSize(spec);
        }
        if (spec.TryGetProperty("maxWidth", out _))
        {
            GetPositiveInt(spec, "maxWidth");
        }
        if (spec.TryGetProperty("aspectRatio", out JsonElement aspectRatio) &&
            (aspectRatio.ValueKind != JsonValueKind.Number ||
             aspectRatio.GetDouble() <= 0 ||
             double.IsNaN(aspectRatio.GetDouble()) ||
             double.IsInfinity(aspectRatio.GetDouble())))
        {
            throw new InvalidDataException("aspectRatio must be a positive number.");
        }
        if (spec.TryGetProperty("media", out JsonElement controlMedia))
        {
            ValidateControlMedia(controlMedia);
        }
        ValidateActions(spec);
        if (spec.TryGetProperty("contextMenu", out JsonElement contextMenu))
        {
            if (GetString(spec, "type") != "list")
            {
                throw new InvalidDataException("Only a list can have a contextMenu.");
            }
            ValidateMenuItems(contextMenu, new Dictionary<string, HashSet<string>>(StringComparer.Ordinal));
        }
        foreach (string dimension in new[] { "width", "height" })
        {
            if (spec.TryGetProperty(dimension, out _))
            {
                GetDimension(spec, dimension);
            }
        }
        if (spec.TryGetProperty("center", out JsonElement center) &&
            center.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
        {
            throw new InvalidDataException("center must be a boolean.");
        }
        if (spec.TryGetProperty("matchField", out _))
        {
            OptionalBoolean(spec, "matchField");
        }
        if (spec.TryGetProperty("title", out _))
        {
            GetString(spec, "title");
        }
        switch (GetString(spec, "type"))
        {
            case "label":
                GetString(spec, "text");
                break;
            case "button":
                GetString(spec, "text", allowWhitespace: true);
                GetString(spec, "clickedText", allowWhitespace: true);
                ButtonIcon(spec);
                break;
            case "comboBox":
                if (spec.TryGetProperty("label", out _))
                {
                    GetString(spec, "label");
                }
                GetSelectedIndex(spec, GetOptions(spec).Length);
                break;
            case "radioGroup":
            case "list":
                GetString(spec, "label");
                GetSelectedIndex(spec, GetOptions(spec).Length);
                break;
            case "textField":
                if (spec.TryGetProperty("label", out _))
                {
                    GetString(spec, "label");
                }
                GetString(spec, "value", allowEmpty: true);
                if (spec.TryGetProperty("placeholder", out JsonElement placeholder) &&
                    placeholder.ValueKind != JsonValueKind.String)
                {
                    throw new InvalidDataException("textField.placeholder must be a string.");
                }
                if (spec.TryGetProperty("autocomplete", out JsonElement autocomplete) &&
                    autocomplete.ValueKind != JsonValueKind.String)
                {
                    throw new InvalidDataException("textField.autocomplete must be a string.");
                }
                if (spec.TryGetProperty("plainKeys", out JsonElement fieldPlainKeys) &&
                    fieldPlainKeys.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
                {
                    throw new InvalidDataException("textField.plainKeys must be a boolean.");
                }
                break;
            case "textArea":
                GetString(spec, "label");
                GetString(spec, "value", allowEmpty: true);
                if (spec.TryGetProperty("highlight", out JsonElement highlight) &&
                    (highlight.ValueKind != JsonValueKind.String ||
                     highlight.GetString() != "javascript"))
                {
                    throw new InvalidDataException("textArea.highlight must be \"javascript\".");
                }
                if (spec.TryGetProperty("readOnly", out JsonElement readOnly) &&
                    readOnly.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
                {
                    throw new InvalidDataException("textArea.readOnly must be a boolean.");
                }
                if (spec.TryGetProperty("followEnd", out JsonElement followEnd) &&
                    followEnd.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
                {
                    throw new InvalidDataException("textArea.followEnd must be a boolean.");
                }
                if (spec.TryGetProperty("plainKeys", out JsonElement areaPlainKeys) &&
                    areaPlainKeys.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
                {
                    throw new InvalidDataException("textArea.plainKeys must be a boolean.");
                }
                break;
            case "checkbox":
                GetString(spec, "label");
                GetBoolean(spec, "checked");
                break;
            case "slider":
            {
                GetString(spec, "label");
                int min = GetInt(spec, "min");
                int max = GetInt(spec, "max");
                int value = GetInt(spec, "value");
                if (min >= max || value < min || value > max)
                {
                    throw new InvalidDataException("Slider range or value is invalid.");
                }
                break;
            }
            case "scrollPanel":
                GetString(spec, "label");
                GetDimension(spec, "height");
                foreach (JsonElement child in GetArray(spec, "children").EnumerateArray())
                {
                    GetControlId(child);
                }
                break;
            case "panel":
                foreach (JsonElement child in GetArray(spec, "children").EnumerateArray())
                {
                    GetControlId(child);
                }
                break;
            case "group":
                if (spec.TryGetProperty("layout", out JsonElement groupLayout))
                {
                    ValidateLayout(groupLayout, false, "group.layout");
                }
                foreach (JsonElement child in GetArray(spec, "children").EnumerateArray())
                {
                    GetControlId(child);
                }
                break;
            case "dialog":
                GetString(spec, "label");
                foreach (JsonElement child in GetArray(spec, "children").EnumerateArray())
                {
                    GetControlId(child);
                }
                break;
            case "tabs":
            {
                JsonElement pages = GetArray(spec, "children");
                int count = pages.GetArrayLength();
                if (count == 0)
                {
                    throw new InvalidDataException("tabs.children must contain a page.");
                }
                foreach (JsonElement child in pages.EnumerateArray())
                {
                    GetControlId(child);
                }
                int selected = GetInt(spec, "selectedIndex");
                if (selected < 0 || selected >= count)
                {
                    throw new InvalidDataException("tabs.selectedIndex is out of range.");
                }
                if (spec.TryGetProperty("leading", out JsonElement leading))
                {
                    if (leading.ValueKind != JsonValueKind.Array)
                    {
                        throw new InvalidDataException("tabs.leading must be an array.");
                    }
                    foreach (JsonElement child in leading.EnumerateArray())
                    {
                        GetControlId(child);
                    }
                }
                break;
            }
            case "image":
            case "wireframe":
                break;
#if MARINO_CAP_GRAPHICS || MARINO_CAP_GRAPHICS_UI
            case "graphics":
                if (spec.TryGetProperty("scene", out JsonElement scene))
                {
                    if (scene.ValueKind != JsonValueKind.String || string.IsNullOrEmpty(scene.GetString()))
                    {
                        throw new InvalidDataException("graphics.scene must be a non-empty relative path.");
                    }
                    EmbeddedResources.Normalize(scene.GetString()!);
                }
                break;
#endif
            default:
                throw new InvalidDataException("Unsupported control type.");
        }
    }

    internal static void ValidateLayout(JsonElement layout, bool allowCenter, string name)
    {
        if (layout.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException($"{name} must be an object.");
        }
        string type = GetString(layout, "type");
        if (type is not ("vertical" or "horizontal") && !(allowCenter && type == "center"))
        {
            throw new InvalidDataException($"{name}.type is not supported.");
        }
        if (layout.TryGetProperty("spread", out JsonElement spread) &&
            spread.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
        {
            throw new InvalidDataException($"{name}.spread must be a boolean.");
        }
        if (layout.TryGetProperty("align", out JsonElement align) &&
            (align.ValueKind != JsonValueKind.String ||
             align.GetString() is not ("start" or "center" or "end")))
        {
            throw new InvalidDataException($"{name}.align must be start, center, or end.");
        }
        if (!layout.TryGetProperty("media", out JsonElement media))
        {
            return;
        }
        if (type == "center" || media.ValueKind != JsonValueKind.Array)
        {
            throw new InvalidDataException(
                $"{name}.media must be an array and is not supported for center layouts.");
        }
        foreach (JsonElement rule in media.EnumerateArray())
        {
            if (rule.ValueKind != JsonValueKind.Object ||
                GetString(rule, "type") is not ("vertical" or "horizontal"))
            {
                throw new InvalidDataException($"{name}.media type must be 'vertical' or 'horizontal'.");
            }
            bool hasMin = rule.TryGetProperty("minWidth", out _);
            bool hasMax = rule.TryGetProperty("maxWidth", out _);
            if (!hasMin && !hasMax)
            {
                throw new InvalidDataException($"{name}.media rules need minWidth or maxWidth.");
            }
            if ((hasMin && GetInt(rule, "minWidth") < 0) || (hasMax && GetInt(rule, "maxWidth") < 0))
            {
                throw new InvalidDataException($"{name}.media widths must not be negative.");
            }
        }
    }

    internal static string ResolveLayoutType(JsonElement layout, int width)
    {
        string type = GetString(layout, "type");
        if (!layout.TryGetProperty("media", out JsonElement media))
        {
            return type;
        }
        foreach (JsonElement rule in media.EnumerateArray())
        {
            if ((!rule.TryGetProperty("minWidth", out JsonElement min) || width >= min.GetInt32()) &&
                (!rule.TryGetProperty("maxWidth", out JsonElement max) || width <= max.GetInt32()))
            {
                type = GetString(rule, "type");
            }
        }
        return type;
    }

    private static void ValidateControlMedia(JsonElement media)
    {
        if (media.ValueKind != JsonValueKind.Array)
        {
            throw new InvalidDataException("control.media must be an array.");
        }
        foreach (JsonElement rule in media.EnumerateArray())
        {
            if (rule.ValueKind != JsonValueKind.Object)
            {
                throw new InvalidDataException("control.media rules must be objects.");
            }
            bool hasMin = rule.TryGetProperty("minWidth", out _);
            bool hasMax = rule.TryGetProperty("maxWidth", out _);
            if (!hasMin && !hasMax)
            {
                throw new InvalidDataException("control.media rules need minWidth or maxWidth.");
            }
            if ((hasMin && GetInt(rule, "minWidth") < 0) ||
                (hasMax && GetInt(rule, "maxWidth") < 0))
            {
                throw new InvalidDataException("control.media widths must not be negative.");
            }
            if (!rule.TryGetProperty("visible", out JsonElement visible) ||
                visible.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
            {
                throw new InvalidDataException("control.media visible must be a boolean.");
            }
        }
    }

    internal static bool ResolveControlVisibility(JsonElement media, int width)
    {
        bool visible = true;
        foreach (JsonElement rule in media.EnumerateArray())
        {
            if ((!rule.TryGetProperty("minWidth", out JsonElement min) ||
                 width >= min.GetInt32()) &&
                (!rule.TryGetProperty("maxWidth", out JsonElement max) ||
                 width <= max.GetInt32()))
            {
                visible = rule.GetProperty("visible").GetBoolean();
            }
        }
        return visible;
    }

    private static void ValidateActions(JsonElement spec)
    {
        if (!spec.TryGetProperty("actions", out JsonElement actions))
        {
            return;
        }
        if (actions.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException("control.actions must be an object.");
        }
        string type = GetString(spec, "type");
        string[] supportedEvents = type switch
        {
            "button" or "group" => ["click"],
            "comboBox" or "checkbox" or "radioGroup" => ["change"],
            "list" => ["change", "reorder", "context"],
            "tabs" => ["change"],
            "textField" => ["input", "enter"],
            "textArea" or "slider" => ["input"],
            _ => []
        };
        foreach (JsonProperty action in actions.EnumerateObject())
        {
            if (!supportedEvents.Contains(action.Name))
            {
                throw new InvalidDataException(
                    $"{type} does not support the '{action.Name}' action event.");
            }
            ValidateActionObject(action.Value, $"{action.Name} action");
        }
    }

    private static void ValidateActionObject(JsonElement action, string label)
    {
        if (action.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException($"{label} must specify a function.");
        }
        GetString(action, "function");
    }

    internal readonly struct ThemeColors
    {
        internal Color? Background { get; init; }
        internal Color? Foreground { get; init; }
    }

    internal static Color? GetBackgroundColor(JsonElement spec) =>
        OptionalColor(spec, "backgroundColor", "control.backgroundColor");

    internal static Color? GetForegroundColor(JsonElement spec) =>
        OptionalColor(spec, "foregroundColor", "control.foregroundColor");

    internal static Color? GetBorderColor(JsonElement spec) =>
        OptionalColor(spec, "borderColor", "control.borderColor");

    internal static ThemeColors GetTheme(JsonElement ui)
    {
        if (!ui.TryGetProperty("theme", out JsonElement theme))
        {
            return new ThemeColors();
        }
        if (theme.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException("theme must be an object.");
        }
        return new ThemeColors
        {
            Background = OptionalColor(theme, "backgroundColor", "theme.backgroundColor"),
            Foreground = OptionalColor(theme, "foregroundColor", "theme.foregroundColor")
        };
    }

    internal sealed class SplashScreen
    {
        internal required string Image { get; init; }
        internal required int Duration { get; init; }
        internal Color? Background { get; init; }
    }

    internal static SplashScreen? GetSplash(JsonElement ui)
    {
        if (!ui.TryGetProperty("splash", out JsonElement splash))
        {
            return null;
        }
        if (splash.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException("splash must be an object.");
        }
        if (!splash.TryGetProperty("image", out JsonElement imageValue) ||
            imageValue.ValueKind != JsonValueKind.String ||
            string.IsNullOrWhiteSpace(imageValue.GetString()))
        {
            throw new InvalidDataException(
                "splash.image must be a non-empty path inside the project.");
        }
        int duration = 2000;
        if (splash.TryGetProperty("duration", out _))
        {
            duration = GetPositiveInt(splash, "duration");
        }
        return new SplashScreen
        {
            Image = SplashImage(imageValue.GetString()!.Trim()),
            Duration = duration,
            Background = OptionalColor(splash, "backgroundColor", "splash.backgroundColor")
        };
    }

    private static string SplashImage(string image)
    {
        string normalized;
        try
        {
            normalized = EmbeddedResources.Normalize(image);
        }
        catch (InvalidDataException)
        {
            throw new InvalidDataException("splash.image must stay inside the project.");
        }
        string extension = Path.GetExtension(normalized).ToLowerInvariant();
        if (extension is not (".jpg" or ".jpeg" or ".png" or ".gif"))
        {
            throw new InvalidDataException("splash.image must be a JPEG, PNG, or GIF file.");
        }
        return normalized;
    }

    internal static ThemeColors GetChromeColors(JsonElement window)
    {
        Color? background = OptionalColor(window, "backgroundColor", "window.backgroundColor");
        Color? foreground = OptionalColor(window, "foregroundColor", "window.foregroundColor");
        if (foreground == null && background != null)
        {
            foreground = ContrastForeground(background.Value);
        }
        return new ThemeColors { Background = background, Foreground = foreground };
    }

    internal static Color ContrastForeground(Color background)
    {
        double luminance = RelativeLuminance(background);
        double black = (luminance + 0.05) / 0.05;
        double white = 1.05 / (luminance + 0.05);
        return black >= white ? Color.Black : Color.White;
    }

    private static Color? OptionalColor(JsonElement parent, string name, string label)
    {
        if (!parent.TryGetProperty(name, out JsonElement value))
        {
            return null;
        }
        if (value.ValueKind != JsonValueKind.String)
        {
            throw new InvalidDataException($"{label} must be a #RRGGBB color.");
        }
        string color = value.GetString()!;
        if (color.Length != 7 || color[0] != '#' ||
            color.Skip(1).Any(character => !Uri.IsHexDigit(character)))
        {
            throw new InvalidDataException($"{label} must be a #RRGGBB color.");
        }
        int rgb = Convert.ToInt32(color.Substring(1), 16);
        return Color.FromArgb((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    }

    private static double RelativeLuminance(Color color)
    {
        static double Linearize(int channel)
        {
            double value = channel / 255.0;
            return value <= 0.04045
                ? value / 12.92
                : Math.Pow((value + 0.055) / 1.055, 2.4);
        }
        return 0.2126 * Linearize(color.R) +
            0.7152 * Linearize(color.G) +
            0.0722 * Linearize(color.B);
    }

    internal static string[] GetOptions(JsonElement spec)
    {
        JsonElement options = GetArray(spec, "options");
        string[] values = options.EnumerateArray()
            .Select((option, index) => option.ValueKind == JsonValueKind.String &&
                !string.IsNullOrWhiteSpace(option.GetString())
                    ? option.GetString()!
                    : throw new InvalidDataException($"options[{index}] must be a non-empty string."))
            .ToArray();
        if (values.Length == 0)
        {
            throw new InvalidDataException("At least one option is required.");
        }
        return values;
    }

    internal static int GetSelectedIndex(JsonElement spec, int optionCount)
    {
        int index = GetInt(spec, "selectedIndex");
        if (index < 0 || index >= optionCount)
        {
            throw new InvalidDataException("selectedIndex is out of range.");
        }
        return index;
    }

    internal static JsonElement GetObject(JsonElement parent, string name)
    {
        if (!parent.TryGetProperty(name, out JsonElement value) ||
            value.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException($"{name} must be an object.");
        }
        return value;
    }

    internal static JsonElement GetArray(JsonElement parent, string name)
    {
        if (!parent.TryGetProperty(name, out JsonElement value) ||
            value.ValueKind != JsonValueKind.Array)
        {
            throw new InvalidDataException($"{name} must be an array.");
        }
        return value;
    }

    internal static string GetString(
        JsonElement parent,
        string name,
        bool allowEmpty = false,
        bool allowWhitespace = false)
    {
        if (!parent.TryGetProperty(name, out JsonElement value) ||
            value.ValueKind != JsonValueKind.String)
        {
            throw new InvalidDataException($"{name} must be a string.");
        }
        string text = value.GetString()!;
        bool missing = allowWhitespace ? text.Length == 0 : string.IsNullOrWhiteSpace(text);
        if (!allowEmpty && missing)
        {
            throw new InvalidDataException($"{name} must not be empty.");
        }
        return text;
    }

    internal static int GetInt(JsonElement parent, string name)
    {
        if (!parent.TryGetProperty(name, out JsonElement value) ||
            value.ValueKind != JsonValueKind.Number ||
            !value.TryGetInt32(out int number))
        {
            throw new InvalidDataException($"{name} must be an integer.");
        }
        return number;
    }

    internal readonly struct FontSizeSpec
    {
        internal double Value { get; init; }
        internal bool Points { get; init; }

        internal float SizeInPoints =>
            Points ? (float)Value : (float)(Value * 72.0 / 96.0);
    }

    internal static FontSizeSpec GetFontSize(JsonElement parent)
    {
        if (!parent.TryGetProperty("fontSize", out JsonElement value))
        {
            throw new InvalidDataException(
                "fontSize must be a positive pixel count or a px or pt size.");
        }
        if (value.ValueKind == JsonValueKind.Number)
        {
            if (!value.TryGetInt32(out int pixels) || pixels <= 0)
            {
                throw new InvalidDataException(
                    "fontSize must be a positive pixel count or a px or pt size.");
            }
            return new FontSizeSpec { Value = pixels, Points = false };
        }
        if (value.ValueKind == JsonValueKind.String &&
            TryParseFontSize(value.GetString() ?? "", out double size, out bool points))
        {
            return new FontSizeSpec { Value = size, Points = points };
        }
        throw new InvalidDataException(
            "fontSize must be a positive pixel count or a px or pt size.");
    }

    private static bool TryParseFontSize(string text, out double size, out bool points)
    {
        size = 0;
        points = false;
        int index = 0;
        while (index < text.Length && char.IsAsciiDigit(text[index]))
        {
            index++;
        }
        if (index == 0)
        {
            return false;
        }
        if (index < text.Length && text[index] == '.')
        {
            index++;
            int fraction = index;
            while (index < text.Length && char.IsAsciiDigit(text[index]))
            {
                index++;
            }
            if (index == fraction)
            {
                return false;
            }
        }
        string unit = text[index..];
        if (unit == "pt")
        {
            points = true;
        }
        else if (unit != "px")
        {
            return false;
        }
        return double.TryParse(
                text[..index],
                NumberStyles.Float,
                CultureInfo.InvariantCulture,
                out size) &&
            size > 0 &&
            !double.IsInfinity(size);
    }

    internal static int GetPositiveInt(JsonElement parent, string name)
    {
        int value = GetInt(parent, name);
        if (value <= 0)
        {
            throw new InvalidDataException($"{name} must be positive.");
        }
        return value;
    }

    internal static int GetNonNegativeInt(JsonElement parent, string name)
    {
        int value = GetInt(parent, name);
        if (value < 0)
        {
            throw new InvalidDataException($"{name} must be non-negative.");
        }
        return value;
    }

    internal static ControlDimension GetDimension(JsonElement parent, string name)
    {
        if (!parent.TryGetProperty(name, out JsonElement value))
        {
            throw new InvalidDataException($"{name} must be a positive pixel value or percentage.");
        }
        if (value.ValueKind == JsonValueKind.Number &&
            value.TryGetInt32(out int pixels) && pixels > 0)
        {
            return new ControlDimension(pixels, null);
        }
        if (value.ValueKind == JsonValueKind.String)
        {
            string text = value.GetString()!;
            if (System.Text.RegularExpressions.Regex.IsMatch(
                    text, @"^\d+(?:\.\d+)?%$") &&
                double.TryParse(text[..^1], NumberStyles.AllowDecimalPoint,
                    CultureInfo.InvariantCulture, out double percent) &&
                percent > 0 && percent <= 100)
            {
                return new ControlDimension(0, percent);
            }
        }
        throw new InvalidDataException(
            $"{name} must be a positive pixel value or a percentage greater than 0% and at most 100%.");
    }

    internal readonly record struct ControlDimension(int Pixels, double? Percent)
    {
        internal int Resolve(int available) =>
            Percent is double percent
                ? (int)Math.Round(available * percent / 100, MidpointRounding.AwayFromZero)
                : Pixels;
    }

    internal static bool GetBoolean(JsonElement parent, string name)
    {
        if (!parent.TryGetProperty(name, out JsonElement value) ||
            value.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
        {
            throw new InvalidDataException($"{name} must be a boolean.");
        }
        return value.GetBoolean();
    }

    internal static bool OptionalBoolean(JsonElement parent, string name, bool defaultValue = false)
    {
        if (!parent.TryGetProperty(name, out JsonElement value))
        {
            return defaultValue;
        }
        if (value.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
        {
            throw new InvalidDataException($"{name} must be a boolean.");
        }
        return value.GetBoolean();
    }

    internal static void OptionalOrientation(JsonElement window)
    {
        if (!window.TryGetProperty("orientation", out JsonElement value))
        {
            return;
        }
        string text = value.ValueKind == JsonValueKind.String ? value.GetString() ?? "" : "";
        if (text != "landscape" && text != "portrait")
        {
            throw new InvalidDataException("window.orientation must be \"landscape\" or \"portrait\".");
        }
    }

    internal static string OptionalString(JsonElement parent, string name) =>
        parent.TryGetProperty(name, out JsonElement value) &&
        value.ValueKind == JsonValueKind.String
            ? value.GetString()!
            : "";
}
