using System.Globalization;
using System.Text;

namespace Marino.Windows;

/* Handwritten component schema. The stored object matches the web
 * normalizeBuiltin authoring snapshot. Tables follow graphics-components.json. */
sealed partial class GraphicsWorld
{
    enum SchemaKind { Number, Integer, Positive, Angle, Bool, Color, String, Enum, Object, List }
    enum SchemaDefault { None, Num, Bool, String, Object, List }

    readonly record struct SchemaField(
        string Name, SchemaKind Kind, SchemaDefault DefaultKind, bool Skip,
        double Number, string? Text, string? Enums);

    sealed class SchemaType
    {
        internal string Name = "";
        internal SchemaField[] Fields = Array.Empty<SchemaField>();
        internal bool Script;
    }

    static readonly Dictionary<string, SchemaType> SchemaTypes = BuildSchema();

    internal static bool SchemaKnown(string? type) => type != null && SchemaTypes.ContainsKey(type);

    internal static Dictionary<string, object?> SchemaStore(RawObject source)
    {
        if (!source.TryGet("type", out RawValue? typeValue) || typeValue is not RawString typeText ||
            typeText.Value.Trim().Length == 0)
        {
            throw Fail("component.type must be a non-empty string.");
        }
        if (!SchemaTypes.TryGetValue(typeText.Value, out SchemaType? type))
        {
            throw Fail($"Unknown component type '{typeText.Value}'.");
        }
        return type.Script ? StoreScript(source, type) : StoreType(source, type);
    }

    internal string? ComponentField(string id, string type, string name)
    {
        if (!SchemaKnown(type)) throw Fail($"Unknown component type '{type}'.");
        WorldNode node = NodeOrThrow(id, "components");
        foreach (GfxComponent component in node.Components)
        {
            if (component.Type != type || component.Stored == null) continue;
            if (!component.Stored.ContainsKey(name)) return null;
            return Canonical(component.Stored[name]);
        }
        return null;
    }

    internal static string Canonical(object? value)
    {
        var builder = new StringBuilder();
        AppendCanonical(builder, value);
        return builder.ToString();
    }

    static void AppendCanonical(StringBuilder builder, object? value)
    {
        if (value == null)
        {
            builder.Append("null");
            return;
        }
        if (value is bool flag)
        {
            builder.Append(flag ? "true" : "false");
            return;
        }
        if (value is string text)
        {
            AppendJsonString(builder, text);
            return;
        }
        if (value is double number)
        {
            AppendJsonNumber(builder, number);
            return;
        }
        if (value is int whole)
        {
            AppendJsonNumber(builder, whole);
            return;
        }
        if (value is Dictionary<string, object?> map)
        {
            builder.Append('{');
            bool first = true;
            foreach (KeyValuePair<string, object?> pair in map)
            {
                if (!first) builder.Append(',');
                first = false;
                AppendJsonString(builder, pair.Key);
                builder.Append(':');
                AppendCanonical(builder, pair.Value);
            }
            builder.Append('}');
            return;
        }
        if (value is System.Collections.IList list)
        {
            builder.Append('[');
            for (int index = 0; index < list.Count; index++)
            {
                if (index > 0) builder.Append(',');
                AppendCanonical(builder, list[index]);
            }
            builder.Append(']');
            return;
        }
    }

    static void AppendJsonString(StringBuilder builder, string text)
    {
        builder.Append('"');
        foreach (char character in text)
        {
            if (character == '"' || character == '\\')
            {
                builder.Append('\\');
                builder.Append(character);
            }
            else if (character == '\b') builder.Append("\\b");
            else if (character == '\f') builder.Append("\\f");
            else if (character == '\n') builder.Append("\\n");
            else if (character == '\r') builder.Append("\\r");
            else if (character == '\t') builder.Append("\\t");
            else if (character < 0x20) builder.Append("\\u").Append(((int)character).ToString("x4"));
            else builder.Append(character);
        }
        builder.Append('"');
    }

    static void AppendJsonNumber(StringBuilder builder, double value)
    {
        if (value == 0)
        {
            builder.Append('0');
            return;
        }
        if (double.IsFinite(value) && value == Math.Floor(value) && Math.Abs(value) < 1e15)
        {
            builder.Append(value.ToString("0", CultureInfo.InvariantCulture));
            return;
        }
        builder.Append(value.ToString("G15", CultureInfo.InvariantCulture));
    }

    static SchemaField F(string name, SchemaKind kind, SchemaDefault def, bool skip, double number, string? text, string? enums)
        => new(name, kind, def, skip, number, text, enums);

    static SchemaType T(string name, bool script, params SchemaField[] fields)
        => new() { Name = name, Script = script, Fields = fields };

    static Dictionary<string, SchemaType> BuildSchema()
    {
        SchemaType[] types =
        {
            T("sprite", false,
                F("width", SchemaKind.Positive, SchemaDefault.Num, false, 32, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.Num, false, 32, null, null),
                F("anchorX", SchemaKind.Number, SchemaDefault.Num, false, 0.5, null, null),
                F("anchorY", SchemaKind.Number, SchemaDefault.Num, false, 0.5, null, null),
                F("circle", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("image", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("frame", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("space", SchemaKind.Enum, SchemaDefault.String, false, 0, "screen", "screen|world"),
                F("flipX", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("flipY", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("tile", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("slice", SchemaKind.Object, SchemaDefault.None, false, 0, null, null),
                F("sortingLayer", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("order", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("camera", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("lit", SchemaKind.Bool, SchemaDefault.None, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("mesh", false,
                F("shape", SchemaKind.Enum, SchemaDefault.String, false, 0, "box", "box|sphere|plane|quad|capsule|cylinder"),
                F("width", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("depth", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("mesh", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("material", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("camera", false,
                F("targetX", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("targetY", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("targetZ", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("fov", SchemaKind.Angle, SchemaDefault.Num, false, 45, null, null),
                F("projection", SchemaKind.Enum, SchemaDefault.String, false, 0, "perspective", "perspective|orthographic"),
                F("size", SchemaKind.Positive, SchemaDefault.Num, false, 5, null, null),
                F("near", SchemaKind.Positive, SchemaDefault.Num, true, 0.1, null, null),
                F("far", SchemaKind.Positive, SchemaDefault.Num, true, 100, null, null),
                F("rect", SchemaKind.Object, SchemaDefault.None, false, 0, null, null),
                F("clear", SchemaKind.Enum, SchemaDefault.String, false, 0, "sky", "sky|none"),
                F("mask", SchemaKind.Integer, SchemaDefault.Num, false, 4294967295d, null, null),
                F("depth", SchemaKind.Integer, SchemaDefault.Num, true, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("script", true,
                F("awake", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("start", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("update", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("fixedUpdate", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("lateUpdate", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("onEnable", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("onDisable", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("onDestroy", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("fields", SchemaKind.Object, SchemaDefault.None, false, 0, null, null),
                F("order", SchemaKind.Number, SchemaDefault.None, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.None, false, 0, null, null)),
            T("stick", false,
                F("action", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("radius", SchemaKind.Positive, SchemaDefault.Num, false, 64, null, null),
                F("space", SchemaKind.Enum, SchemaDefault.String, false, 0, "screen", "screen|world"),
                F("base", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("knob", SchemaKind.Color, SchemaDefault.String, false, 0, "#222222", null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("touchButton", false,
                F("action", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("radius", SchemaKind.Positive, SchemaDefault.Num, false, 48, null, null),
                F("base", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("knob", SchemaKind.Color, SchemaDefault.String, false, 0, "#222222", null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("animator", false,
                F("clips", SchemaKind.Object, SchemaDefault.Object, false, 0, null, null),
                F("states", SchemaKind.List, SchemaDefault.List, false, 0, null, null),
                F("default", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("transitions", SchemaKind.List, SchemaDefault.List, false, 0, null, null),
                F("parameters", SchemaKind.Object, SchemaDefault.Object, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("audio", false,
                F("clip", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("loop", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("volume", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("pitch", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("playOnAwake", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("group", SchemaKind.Enum, SchemaDefault.String, false, 0, "sfx", "master|music|sfx"),
                F("spatial", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("reference", SchemaKind.Positive, SchemaDefault.Num, false, 5, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("listener", false, F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("body2d", false,
                F("motion", SchemaKind.Enum, SchemaDefault.String, false, 0, "dynamic", "static|kinematic|dynamic"),
                F("mass", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("gravityScale", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("freezeRotation", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("box2d", false,
                F("width", SchemaKind.Positive, SchemaDefault.None, false, 0, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.None, false, 0, null, null),
                F("trigger", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("circle2d", false,
                F("radius", SchemaKind.Positive, SchemaDefault.None, false, 0, null, null),
                F("trigger", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("material2d", false,
                F("friction", SchemaKind.Number, SchemaDefault.Num, false, 0.2, null, null),
                F("bounce", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("character2d", false,
                F("radius", SchemaKind.Positive, SchemaDefault.Num, false, 0.5, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("step", SchemaKind.Number, SchemaDefault.Num, false, 0.4, null, null),
                F("slope", SchemaKind.Number, SchemaDefault.Num, false, 50, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("canvas", false,
                F("mode", SchemaKind.Enum, SchemaDefault.String, false, 0, "overlay", "overlay|camera|world"),
                F("camera", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("size", SchemaKind.Object, SchemaDefault.None, true, 0, null, null),
                F("safe", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("rect", false,
                F("anchorMin", SchemaKind.Object, SchemaDefault.None, false, 0, null, null),
                F("anchorMax", SchemaKind.Object, SchemaDefault.None, false, 0, null, null),
                F("pivot", SchemaKind.Object, SchemaDefault.None, false, 0, null, null),
                F("left", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("right", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("top", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("bottom", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("width", SchemaKind.Positive, SchemaDefault.Num, false, 100, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.Num, false, 100, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("button", false,
                F("text", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("font", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("background", SchemaKind.Color, SchemaDefault.String, false, 0, "#3d4856", null),
                F("click", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("blocks", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("slider", false,
                F("min", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("max", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("value", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("change", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("blocks", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("toggle", false,
                F("checked", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("change", SchemaKind.String, SchemaDefault.None, false, 0, null, null),
                F("blocks", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("parallax", false,
                F("factorX", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("factorY", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("factorZ", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("light", false,
                F("kind", SchemaKind.Enum, SchemaDefault.String, false, 0, "directional", "directional|point|spot"),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("intensity", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("range", SchemaKind.Positive, SchemaDefault.Num, false, 10, null, null),
                F("angle", SchemaKind.Angle, SchemaDefault.Num, false, 30, null, null),
                F("shadow", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("tilemap", false,
                F("tileset", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("cell", SchemaKind.Positive, SchemaDefault.Num, false, 32, null, null),
                F("columns", SchemaKind.Integer, SchemaDefault.Num, false, 1, null, null),
                F("rows", SchemaKind.Integer, SchemaDefault.Num, false, 1, null, null),
                F("data", SchemaKind.List, SchemaDefault.List, false, 0, null, null),
                F("dataFile", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("collision", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("sortingLayer", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("order", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("particles", false,
                F("image", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("frame", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("rate", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("life", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("speed", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("angle", SchemaKind.Number, SchemaDefault.Num, true, 0, null, null),
                F("spread", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("size", SchemaKind.Positive, SchemaDefault.Num, false, 8, null, null),
                F("sizeEnd", SchemaKind.Number, SchemaDefault.Num, false, 8, null, null),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("colorEnd", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("max", SchemaKind.Integer, SchemaDefault.Num, true, 128, null, null),
                F("space", SchemaKind.Enum, SchemaDefault.String, false, 0, "world", "screen|world"),
                F("sortingLayer", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("order", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("trail", false,
                F("length", SchemaKind.Integer, SchemaDefault.Num, false, 16, null, null),
                F("width", SchemaKind.Positive, SchemaDefault.Num, false, 4, null, null),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("time", SchemaKind.Positive, SchemaDefault.Num, false, 0.5, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("line", false,
                F("points", SchemaKind.List, SchemaDefault.None, false, 0, null, null),
                F("width", SchemaKind.Positive, SchemaDefault.Num, false, 2, null, null),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("timeline", false,
                F("source", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("playOnAwake", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("distance2d", false,
                F("other", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("min", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("max", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("hinge2d", false,
                F("other", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("anchorX", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("anchorY", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("lower", SchemaKind.Number, SchemaDefault.None, false, 0, null, null),
                F("upper", SchemaKind.Number, SchemaDefault.None, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("follow", false,
                F("target", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("smooth", SchemaKind.Number, SchemaDefault.Num, false, 0.15, null, null),
                F("deadX", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("deadY", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("deadZ", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("text", false,
                F("font", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("text", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("size", SchemaKind.Positive, SchemaDefault.None, true, 0, null, null),
                F("color", SchemaKind.Color, SchemaDefault.String, false, 0, "#ffffff", null),
                F("align", SchemaKind.Enum, SchemaDefault.String, false, 0, "left", "left|center|right"),
                F("space", SchemaKind.Enum, SchemaDefault.String, false, 0, "screen", "screen|world"),
                F("sortingLayer", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("order", SchemaKind.Integer, SchemaDefault.Num, false, 0, null, null),
                F("anchorX", SchemaKind.Number, SchemaDefault.None, true, 0, null, null),
                F("anchorY", SchemaKind.Number, SchemaDefault.None, true, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("skin", false,
                F("mesh", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("material", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("bones", SchemaKind.List, SchemaDefault.List, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("character3d", false,
                F("radius", SchemaKind.Positive, SchemaDefault.Num, false, 0.4, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.Num, false, 2, null, null),
                F("step", SchemaKind.Number, SchemaDefault.Num, false, 0.4, null, null),
                F("slope", SchemaKind.Number, SchemaDefault.Num, false, 50, null, null),
                F("gravity", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("ik2", false,
                F("upper", SchemaKind.String, SchemaDefault.String, true, 0, "", null),
                F("lower", SchemaKind.String, SchemaDefault.String, true, 0, "", null),
                F("end", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("target", SchemaKind.String, SchemaDefault.String, true, 0, "", null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("body3d", false,
                F("motion", SchemaKind.Enum, SchemaDefault.String, false, 0, "dynamic", "static|kinematic|dynamic"),
                F("mass", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("gravityScale", SchemaKind.Number, SchemaDefault.Num, false, 1, null, null),
                F("freezeRotation", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("box3d", false,
                F("width", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("depth", SchemaKind.Positive, SchemaDefault.Num, false, 1, null, null),
                F("trigger", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("sphere3d", false,
                F("radius", SchemaKind.Positive, SchemaDefault.Num, false, 0.5, null, null),
                F("trigger", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("capsule3d", false,
                F("radius", SchemaKind.Positive, SchemaDefault.Num, false, 0.4, null, null),
                F("height", SchemaKind.Positive, SchemaDefault.Num, false, 2, null, null),
                F("trigger", SchemaKind.Bool, SchemaDefault.Bool, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("material3d", false,
                F("friction", SchemaKind.Number, SchemaDefault.Num, false, 0.2, null, null),
                F("bounce", SchemaKind.Number, SchemaDefault.Num, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("mesh3d", false,
                F("mesh", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("lod", false,
                F("levels", SchemaKind.List, SchemaDefault.List, false, 0, null, null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
            T("terrain", false,
                F("mesh", SchemaKind.String, SchemaDefault.String, false, 0, "", null),
                F("enabled", SchemaKind.Bool, SchemaDefault.Bool, false, 1, null, null)),
        };
        var map = new Dictionary<string, SchemaType>();
        foreach (SchemaType type in types) map[type.Name] = type;
        return map;
    }

    static bool Named(SchemaField[] fields, string name)
    {
        foreach (SchemaField field in fields)
        {
            if (field.Name == name) return true;
        }
        return false;
    }

    static void RejectSchema(RawObject source, SchemaType type)
    {
        foreach (string key in source.Props.Keys)
        {
            if (key == "type" || Named(type.Fields, key)) continue;
            if (type.Script && IsOnActionName(key)) continue;
            throw Fail($"{type.Name} does not support '{key}'.");
        }
    }

    static void ApplyDefault(Dictionary<string, object?> stored, SchemaField field)
    {
        switch (field.DefaultKind)
        {
            case SchemaDefault.Num: stored[field.Name] = field.Number; break;
            case SchemaDefault.Bool: stored[field.Name] = field.Number != 0; break;
            case SchemaDefault.String: stored[field.Name] = field.Text ?? ""; break;
            case SchemaDefault.Object: stored[field.Name] = new Dictionary<string, object?>(); break;
            case SchemaDefault.List: stored[field.Name] = new List<object?>(); break;
        }
    }

    static Dictionary<string, object?> StoreScript(RawObject source, SchemaType type)
    {
        var stored = new Dictionary<string, object?>
        {
            ["type"] = "script",
            ["enabled"] = true,
            ["order"] = 0d,
        };
        bool found = false;
        foreach (SchemaField field in type.Fields)
        {
            if (field.Name == "enabled" || !source.Has(field.Name)) continue;
            if (field.Name == "fields")
            {
                stored["fields"] = GfxComponent.CopyFieldsRecord(ReadFields(source.Get("fields")));
                continue;
            }
            if (field.Name == "order")
            {
                stored["order"] = Finite(source.Get("order"), "order");
                continue;
            }
            stored[field.Name] = ActionSource(source.Get(field.Name), $"script {field.Name}");
            found = true;
        }
        foreach (string key in source.Props.Keys)
        {
            if (key == "type" || Named(type.Fields, key)) continue;
            if (!IsOnActionName(key)) throw Fail($"script does not support '{key}'.");
            stored[key] = ActionSource(source.Get(key), $"script {key}");
            found = true;
        }
        if (source.Has("enabled")) stored["enabled"] = ReadBool(source.Get("enabled"), "enabled");
        if (!found) throw Fail("script requires a lifecycle function.");
        return stored;
    }

    static Dictionary<string, object?> StoreType(RawObject source, SchemaType type)
    {
        RejectSchema(source, type);
        var stored = new Dictionary<string, object?> { ["type"] = type.Name };
        foreach (SchemaField field in type.Fields) ApplyDefault(stored, field);
        foreach (SchemaField field in type.Fields)
        {
            if (field.Skip || !source.Has(field.Name)) continue;
            if (field.Name is "click" or "change")
            {
                stored[field.Name] = ActionSource(source.Get(field.Name), field.Name);
                continue;
            }
            stored[field.Name] = ReadField(field, source.Get(field.Name));
        }
        FinishSpecial(type, stored, source);
        return stored;
    }

    static bool Whole(double value)
    {
        return double.IsFinite(value) && value == Math.Floor(value) && Math.Abs(value) < 9007199254740992d;
    }

    static object? ReadField(SchemaField field, RawValue node)
    {
        switch (field.Kind)
        {
            case SchemaKind.Number:
            case SchemaKind.Integer:
            case SchemaKind.Positive:
            case SchemaKind.Angle:
            {
                double number = Finite(node, field.Name);
                if (field.Kind == SchemaKind.Integer && !Whole(number)) throw Fail($"{field.Name} must be an integer.");
                if (field.Kind == SchemaKind.Positive && !(number > 0)) throw Fail($"{field.Name} must be greater than 0.");
                if (field.Kind == SchemaKind.Angle && !(number > 0 && number < 180))
                {
                    throw Fail($"{field.Name} must be between 0 and 180 degrees.");
                }
                return number;
            }
            case SchemaKind.Bool:
                return ReadBool(node, field.Name);
            case SchemaKind.Color:
                return HexColor(node);
            case SchemaKind.String:
                return ReadTextValue(node, field.Name);
            case SchemaKind.Enum:
            {
                if (node is not RawString) 
                {
                    if (field.Name == "shape") throw Fail("shape must be a string.");
                    throw Fail($"{field.Name} must be a string.");
                }
                string text = ((RawString)node).Value;
                if (field.Name == "shape")
                {
                    if (text is not ("box" or "sphere" or "plane" or "quad" or "capsule" or "cylinder"))
                    {
                        throw Fail("shape must be box, sphere, plane, quad, capsule, or cylinder.");
                    }
                    return text;
                }
                if (field.Enums == null || !field.Enums.Split('|').Contains(text)) throw Fail(EnumMessage(field.Name, field.Enums));
                return text;
            }
            case SchemaKind.Object:
                return ReadObjectField(field.Name, node);
            case SchemaKind.List:
                return ReadListField(field.Name, node);
            default:
                throw Fail($"{field.Name} must be a finite number.");
        }
    }

    static string EnumMessage(string name, string? enums)
    {
        string[] parts = (enums ?? "").Split('|');
        var builder = new StringBuilder();
        builder.Append(name).Append(" must be ");
        for (int index = 0; index < parts.Length; index++)
        {
            if (index > 0) builder.Append(" or ");
            builder.Append('"').Append(parts[index]).Append('"');
        }
        builder.Append('.');
        return builder.ToString();
    }

    static RawObject RequireObject(RawValue node, string message)
    {
        if (node is not RawObject source) throw Fail(message);
        return source;
    }

    static object? BoxRaw(RawValue value)
    {
        return value switch
        {
            RawNull => null,
            RawBool flag => flag.Value,
            RawString text => text.Value,
            RawNumber number => number.Value,
            RawArray array => array.Items.Select(BoxRaw).ToList(),
            RawObject obj => obj.Props.ToDictionary(pair => pair.Key, pair => BoxRaw(pair.Value)),
            _ => null,
        };
    }

    static Dictionary<string, object?> MakeXy(RawObject source, string label, bool unit)
    {
        double x = 0;
        double y = 0;
        if (source.Has("x")) x = Finite(source.Get("x"), $"{label}.x");
        if (source.Has("y")) y = Finite(source.Get("y"), $"{label}.y");
        if (unit && (x < 0 || x > 1 || y < 0 || y > 1)) throw Fail($"{label} must be from 0 through 1.");
        return new Dictionary<string, object?> { ["x"] = x, ["y"] = y };
    }

    static Dictionary<string, object?> ReadSliceObject(RawValue node)
    {
        RawObject source = RequireObject(node, "slice must be an object.");
        var stored = new Dictionary<string, object?>();
        foreach (string name in new[] { "left", "right", "top", "bottom" })
        {
            if (!source.Has(name)) throw Fail($"slice needs {name}.");
            double value = Finite(source.Get(name), $"slice.{name}");
            if (value < 0) throw Fail($"slice.{name} must be 0 or more.");
            stored[name] = value;
        }
        return stored;
    }

    static Dictionary<string, object?> ReadClips(RawValue node)
    {
        RawObject source = RequireObject(node, "clips must be an object.");
        var stored = new Dictionary<string, object?>();
        foreach (KeyValuePair<string, RawValue> pair in source.Props)
        {
            if (pair.Value is not RawString text || text.Value.Length == 0) throw Fail("a clip path must be a string.");
            stored[pair.Key] = text.Value;
        }
        return stored;
    }

    static Dictionary<string, object?> ReadParameters(RawValue node)
    {
        RawObject source = RequireObject(node, "parameters must be an object.");
        var stored = new Dictionary<string, object?>();
        foreach (KeyValuePair<string, RawValue> pair in source.Props)
        {
            RawObject item = RequireObject(pair.Value, "a parameter must be an object.");
            if (!item.TryGet("kind", out RawValue? kindValue) || kindValue is not RawString kindText ||
                kindText.Value is not ("boolean" or "number" or "trigger"))
            {
                throw Fail("a parameter kind must be boolean, number, or trigger.");
            }
            var one = new Dictionary<string, object?> { ["kind"] = kindText.Value };
            if (kindText.Value == "number")
            {
                one["value"] = item.Has("value") ? Finite(item.Get("value"), pair.Key) : 0d;
            }
            else
            {
                bool flag = item.TryGet("value", out RawValue? value) && value is RawBool raw && raw.Value;
                one["value"] = flag;
            }
            stored[pair.Key] = one;
        }
        return stored;
    }

    static Dictionary<string, object?> ReadRect(RawValue node)
    {
        RawObject source = RequireObject(node, "rect must be an object.");
        double x = 0, y = 0, width = 1, height = 1;
        if (source.Has("x")) x = Finite(source.Get("x"), "rect.x");
        if (source.Has("y")) y = Finite(source.Get("y"), "rect.y");
        if (source.Has("width")) width = Finite(source.Get("width"), "rect.width");
        if (source.Has("height")) height = Finite(source.Get("height"), "rect.height");
        return new Dictionary<string, object?>
        {
            ["x"] = x, ["y"] = y, ["width"] = width, ["height"] = height,
        };
    }

    static Dictionary<string, object?> ReadSizeObject(RawValue node)
    {
        RawObject source = RequireObject(node, "size must be an object.");
        if (!source.Has("width")) throw Fail("size.width must be a finite number.");
        double width = Finite(source.Get("width"), "size.width");
        if (!(width > 0)) throw Fail("size.width must be greater than 0.");
        if (!source.Has("height")) throw Fail("size.height must be a finite number.");
        double height = Finite(source.Get("height"), "size.height");
        if (!(height > 0)) throw Fail("size.height must be greater than 0.");
        return new Dictionary<string, object?> { ["width"] = width, ["height"] = height };
    }

    static object ReadObjectField(string name, RawValue node)
    {
        if (name == "slice") return ReadSliceObject(node);
        if (name == "clips") return ReadClips(node);
        if (name == "parameters") return ReadParameters(node);
        if (name is "anchorMin" or "anchorMax" or "pivot")
        {
            return MakeXy(RequireObject(node, $"{name} must be an object."), name, name != "pivot");
        }
        if (name == "rect") return ReadRect(node);
        if (name == "size") return ReadSizeObject(node);
        if (node is not RawObject) throw Fail($"{name} must be an object.");
        return BoxRaw(node)!;
    }

    static List<object?> ReadStates(RawValue node)
    {
        if (node is not RawArray source) throw Fail("states must be an array.");
        var stored = new List<object?>();
        foreach (RawValue itemNode in source.Items)
        {
            RawObject item = RequireObject(itemNode, "a state must be an object.");
            if (!item.TryGet("name", out RawValue? nameValue) || nameValue is not RawString nameText || nameText.Value.Length == 0)
            {
                throw Fail("a state needs a name.");
            }
            bool hasClip = item.TryGet("clip", out RawValue? clipValue) && clipValue is RawString clipText && clipText.Value.Length > 0;
            bool hasBlend = item.Has("blend") && item.Get("blend") is not RawNull;
            if (hasClip && hasBlend) throw Fail("a state cannot set clip and blend together.");
            if (!hasClip && !hasBlend) throw Fail("a state needs a clip.");
            double speed = 1;
            if (item.Has("speed")) speed = Finite(item.Get("speed"), "speed");
            bool loop = true;
            if (item.Has("loop")) loop = ReadBool(item.Get("loop"), "loop");
            var one = new Dictionary<string, object?>
            {
                ["name"] = nameText.Value,
                ["clip"] = hasClip ? ((RawString)clipValue!).Value : "",
                ["blend"] = hasBlend ? ReadBlend(item.Get("blend")) : null,
                ["speed"] = speed,
                ["loop"] = loop,
            };
            stored.Add(one);
        }
        return stored;
    }

    static Dictionary<string, object?> ReadBlend(RawValue node)
    {
        RawObject source = RequireObject(node, "blend must be an object.");
        if (!source.TryGet("parameter", out RawValue? parameterValue) || parameterValue is not RawString parameter ||
            parameter.Value.Length == 0)
        {
            throw Fail("blend needs a parameter.");
        }
        if (!source.TryGet("clips", out RawValue? clipsValue) || clipsValue is not RawArray clips || clips.Items.Count == 0)
        {
            throw Fail("blend needs clips.");
        }
        var storedClips = new List<Dictionary<string, object?>>();
        foreach (RawValue clipNode in clips.Items)
        {
            RawObject clip = RequireObject(clipNode, "a blend clip must be an object.");
            if (!clip.TryGet("clip", out RawValue? clipName) || clipName is not RawString clipText || clipText.Value.Length == 0)
            {
                throw Fail("a blend clip needs a clip.");
            }
            if (!clip.Has("at")) throw Fail("at must be a finite number.");
            double at = Finite(clip.Get("at"), "at");
            storedClips.Add(new Dictionary<string, object?> { ["clip"] = clipText.Value, ["at"] = at });
        }
        storedClips.Sort((left, right) => ((double)left["at"]!).CompareTo((double)right["at"]!));
        for (int index = 1; index < storedClips.Count; index++)
        {
            if ((double)storedClips[index - 1]["at"]! == (double)storedClips[index]["at"]!)
            {
                throw Fail("blend thresholds must be unique.");
            }
        }
        return new Dictionary<string, object?>
        {
            ["parameter"] = parameter.Value,
            ["clips"] = storedClips.Cast<object?>().ToList(),
        };
    }

    static List<object?> ReadTransitions(RawValue node)
    {
        if (node is not RawArray source) throw Fail("transitions must be an array.");
        var stored = new List<object?>();
        foreach (RawValue itemNode in source.Items)
        {
            RawObject item = RequireObject(itemNode, "a transition must be an object.");
            string from = RequiredText(item, "from", "a transition needs from.");
            string to = RequiredText(item, "to", "a transition needs to.");
            string parameter = RequiredText(item, "parameter", "a transition needs parameter.");
            if (!item.TryGet("op", out RawValue? opValue) || opValue is not RawString opText ||
                opText.Value is not ("true" or "false" or "greater" or "less"))
            {
                throw Fail("a transition op must be \"true\", \"false\", \"greater\", or \"less\".");
            }
            double duration = 0;
            if (item.Has("duration"))
            {
                duration = Finite(item.Get("duration"), "duration");
                if (duration < 0) throw Fail("duration must be 0 or more.");
            }
            var one = new Dictionary<string, object?>
            {
                ["from"] = from,
                ["to"] = to,
                ["parameter"] = parameter,
                ["op"] = opText.Value,
            };
            if (opText.Value is "greater" or "less")
            {
                if (!item.Has("value")) throw Fail("value must be a finite number.");
                one["value"] = Finite(item.Get("value"), "value");
            }
            else if (!item.Has("value")) one["value"] = false;
            else one["value"] = BoxRaw(item.Get("value"));
            one["duration"] = duration;
            stored.Add(one);
        }
        return stored;
    }

    static string RequiredText(RawObject source, string name, string message)
    {
        if (!source.TryGet(name, out RawValue? value) || value is not RawString text || text.Value.Length == 0)
        {
            throw Fail(message);
        }
        return text.Value;
    }

    static object ReadListField(string name, RawValue node)
    {
        if (name == "states") return ReadStates(node);
        if (name == "transitions") return ReadTransitions(node);
        if (node is not RawArray array) throw Fail($"{name} must be an array.");
        return BoxRaw(array)!;
    }

    static double MemberNumber(Dictionary<string, object?> source, string name)
    {
        if (!source.TryGetValue(name, out object? value) || value == null) return 0;
        if (value is not double number || !double.IsFinite(number)) throw Fail($"{name} must be a finite number.");
        return number;
    }

    static void FinishSpecial(SchemaType type, Dictionary<string, object?> stored, RawObject source)
    {
        if (type.Name == "camera") FinishCamera(stored, source);
        if (type.Name == "audio")
        {
            CheckUnit(stored, "volume");
            CheckUnit(stored, "spatial");
        }
        if (type.Name is "material2d" or "material3d")
        {
            CheckUnit(stored, "friction");
            CheckUnit(stored, "bounce");
        }
        if (type.Name == "text") FinishText(stored, source);
        if (type.Name == "ik2") FinishIk(stored, source);
        if (type.Name == "lod") FinishLod(stored);
        if (type.Name == "skin") FinishSkin(stored);
        if (type.Name == "sprite")
        {
            bool tile = stored.TryGetValue("tile", out object? tileValue) && tileValue is bool on && on;
            if (tile && stored.ContainsKey("slice")) throw Fail("sprite does not support tile and slice together.");
        }
        if (type.Name == "particles") FinishParticles(stored, source);
        if (type.Name == "tilemap") FinishTilemap(stored);
        if (type.Name == "line") FinishLine(stored);
        if (type.Name == "trail")
        {
            double length = stored.TryGetValue("length", out object? lengthValue) && lengthValue is double number ? number : 0;
            if (!(length > 0)) throw Fail("length must be greater than 0.");
        }
        if (type.Name == "canvas" && source.Has("size")) stored["size"] = ReadSizeObject(source.Get("size"));
        foreach (SchemaField field in type.Fields)
        {
            if (field.Kind != SchemaKind.Angle || !stored.TryGetValue(field.Name, out object? angleValue)) continue;
            if (angleValue is not double angle || !(angle > 0 && angle < 180))
            {
                throw Fail($"{field.Name} must be between 0 and 180 degrees.");
            }
        }
    }

    static void CheckUnit(Dictionary<string, object?> stored, string name)
    {
        if (!stored.TryGetValue(name, out object? value) || value is not double number) return;
        if (number < 0 || number > 1) throw Fail($"{name} must be from 0 through 1.");
    }

    static void FinishCamera(Dictionary<string, object?> stored, RawObject source)
    {
        double near = stored.TryGetValue("near", out object? nearValue) && nearValue is double nearNumber ? nearNumber : 0;
        double far = stored.TryGetValue("far", out object? farValue) && farValue is double farNumber ? farNumber : 0;
        if (source.Has("near")) stored["near"] = near = Finite(source.Get("near"), "near");
        if (source.Has("far")) stored["far"] = far = Finite(source.Get("far"), "far");
        if (source.Has("depth"))
        {
            double depth = Finite(source.Get("depth"), "depth");
            if (!Whole(depth)) throw Fail("depth must be an integer.");
            stored["depth"] = depth;
        }
        if (source.Has("rect")) stored["rect"] = ReadRect(source.Get("rect"));
        else stored["rect"] = new Dictionary<string, object?> { ["x"] = 0d, ["y"] = 0d, ["width"] = 1d, ["height"] = 1d };
        if (!(near > 0) || !(near < far)) throw Fail("near must be greater than 0 and less than far.");
    }

    static void FinishText(Dictionary<string, object?> stored, RawObject source)
    {
        if (source.Has("size") && source.Get("size") is not RawNull)
        {
            double size = Finite(source.Get("size"), "size");
            if (!(size > 0)) throw Fail("size must be greater than 0.");
            stored["size"] = size;
        }
        else stored["size"] = null;
        if (source.Has("anchorX")) stored["anchorX"] = Finite(source.Get("anchorX"), "anchorX");
        if (source.Has("anchorY")) stored["anchorY"] = Finite(source.Get("anchorY"), "anchorY");
    }

    static void FinishIk(Dictionary<string, object?> stored, RawObject source)
    {
        string upper = "";
        string lower = "";
        if (source.Has("upper")) upper = ReadTextValue(source.Get("upper"), "upper");
        if (source.Has("lower")) lower = ReadTextValue(source.Get("lower"), "lower");
        stored["upper"] = upper;
        stored["lower"] = lower;
        if (!source.Has("target") || source.Get("target") is RawNull)
        {
            stored["target"] = "";
            return;
        }
        RawValue target = source.Get("target");
        if (target is RawString text)
        {
            stored["target"] = text.Value;
            return;
        }
        if (target is RawObject point)
        {
            stored["target"] = new Dictionary<string, object?>
            {
                ["x"] = point.Has("x") ? Finite(point.Get("x"), "x") : 0d,
                ["y"] = point.Has("y") ? Finite(point.Get("y"), "y") : 0d,
                ["z"] = point.Has("z") ? Finite(point.Get("z"), "z") : 0d,
            };
            return;
        }
        throw Fail("target must be an id or a point.");
    }

    static void FinishLod(Dictionary<string, object?> stored)
    {
        if (stored.GetValueOrDefault("levels") is not List<object?> levels || levels.Count == 0)
        {
            throw Fail("lod needs levels.");
        }
        var next = new List<Dictionary<string, object?>>();
        foreach (object? item in levels)
        {
            if (item is not Dictionary<string, object?> level) throw Fail("a lod level must be an object.");
            if (!level.TryGetValue("mesh", out object? meshValue) || meshValue is not string mesh || mesh.Length == 0)
            {
                throw Fail("a lod level needs a mesh.");
            }
            if (!level.ContainsKey("distance")) throw Fail("distance must be a finite number.");
            double distance = MemberNumber(level, "distance");
            next.Add(new Dictionary<string, object?> { ["mesh"] = mesh, ["distance"] = distance });
        }
        next.Sort((left, right) => ((double)left["distance"]!).CompareTo((double)right["distance"]!));
        stored["levels"] = next.Cast<object?>().ToList();
    }

    static void FinishSkin(Dictionary<string, object?> stored)
    {
        if (stored.GetValueOrDefault("bones") is List<object?> bones && bones.Count > 64)
        {
            string mesh = stored.TryGetValue("mesh", out object? meshValue) && meshValue is string text ? text : "";
            throw Fail($"Skin '{mesh}' exceeds 64 bones.");
        }
    }

    static void FinishParticles(Dictionary<string, object?> stored, RawObject source)
    {
        double angle = 0;
        double max = stored.TryGetValue("max", out object? maxValue) && maxValue is double maxNumber ? maxNumber : 0;
        if (source.Has("angle")) angle = Finite(source.Get("angle"), "angle");
        stored["angle"] = angle;
        if (source.Has("max"))
        {
            max = Finite(source.Get("max"), "max");
            if (!Whole(max)) throw Fail("max must be an integer.");
            stored["max"] = max;
        }
        if (!Whole(max) || max < 1 || max > 1024) throw Fail("max must be from 1 through 1024.");
    }

    static void FinishTilemap(Dictionary<string, object?> stored)
    {
        double columns = stored.TryGetValue("columns", out object? columnsValue) && columnsValue is double columnsNumber ? columnsNumber : 0;
        double rows = stored.TryGetValue("rows", out object? rowsValue) && rowsValue is double rowsNumber ? rowsNumber : 0;
        if (!(columns > 0)) throw Fail("columns must be greater than 0.");
        if (!(rows > 0)) throw Fail("rows must be greater than 0.");
        if (!Whole(columns) || !Whole(rows)) throw Fail("columns must be an integer.");
        if (stored.GetValueOrDefault("data") is not List<object?> data) throw Fail("data must be an array.");
        var next = new List<object?>();
        foreach (object? item in data)
        {
            if (item is not double number || !double.IsFinite(number)) throw Fail("data must be a finite number.");
            if (!Whole(number)) throw Fail("data must be integers.");
            next.Add(number);
        }
        stored["data"] = next;
    }

    static void FinishLine(Dictionary<string, object?> stored)
    {
        if (stored.GetValueOrDefault("points") is not List<object?> points || points.Count < 2)
        {
            throw Fail("line needs at least two points.");
        }
        var next = new List<object?>();
        foreach (object? item in points)
        {
            if (item is not Dictionary<string, object?> point) throw Fail("a line point must be an object.");
            next.Add(new Dictionary<string, object?>
            {
                ["x"] = MemberNumber(point, "x"),
                ["y"] = MemberNumber(point, "y"),
                ["z"] = MemberNumber(point, "z"),
            });
        }
        stored["points"] = next;
    }
}
