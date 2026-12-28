using System.Text;
using System.Text.Json;

namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    sealed class FontGlyph
    {
        internal double Advance, Width, Height, OffsetX, OffsetY, U0, V0, U1, V1;
    }

    sealed class FontAsset
    {
        internal double Size = 16, LineHeight = 16;
        internal string Image = "";
        internal Dictionary<string, FontGlyph> Glyphs = new();
    }

    readonly Dictionary<string, FontAsset?> fonts = new();

    static GfxComponent NormalizeText(RawObject source)
    {
        RejectUnknown(source, new[] { "font", "text", "size", "color", "align", "space",
            "sortingLayer", "order", "anchorX", "anchorY", "enabled" }, "text");
        var result = new GfxComponent { Type = "text" };
        if (source.Has("font")) result.TextFont = ReadTextValue(source.Get("font"), "font");
        if (source.Has("text")) result.TextValue = ReadTextValue(source.Get("text"), "text");
        if (source.Has("size")) result.TextSize = Positive(Finite(source.Get("size"), "size"), "size");
        if (source.Has("color")) result.Color = HexColor(source.Get("color"));
        if (source.Has("align"))
        {
            result.TextAlign = ReadTextValue(source.Get("align"), "align");
            if (result.TextAlign is not ("left" or "center" or "right")) throw Fail("align must be left, center, or right.");
        }
        if (source.Has("space")) result.Space = ReadEnum(source.Get("space"), "space", "screen", "world");
        if (source.Has("sortingLayer")) result.SortingLayer = ReadWhole(source.Get("sortingLayer"), "sortingLayer");
        if (source.Has("order")) result.Order = ReadWhole(source.Get("order"), "order");
        if (source.Has("anchorX")) result.TextAnchorX = Finite(source.Get("anchorX"), "anchorX");
        if (source.Has("anchorY")) result.TextAnchorY = Finite(source.Get("anchorY"), "anchorY");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

    FontAsset? Font(string path)
    {
        if (path.Length == 0) return null;
        string normalized;
        try { normalized = EmbeddedResources.Normalize(path); }
        catch (InvalidDataException error) { throw Fail(error.Message); }
        if (fonts.TryGetValue(normalized, out FontAsset? cached)) return cached;
        string metadata, image;
        if (normalized.EndsWith(".json", StringComparison.OrdinalIgnoreCase))
        {
            metadata = normalized;
            image = normalized.Substring(0, normalized.Length - 5) + ".png";
        }
        else if (normalized.EndsWith(".png", StringComparison.OrdinalIgnoreCase))
        {
            metadata = normalized.Substring(0, normalized.Length - 4) + ".json";
            image = normalized;
        }
        else
        {
            string stem = normalized.StartsWith("imported/", StringComparison.Ordinal) ? normalized : "imported/" + normalized;
            metadata = stem + ".json";
            image = stem + ".png";
        }
        string json;
        try { json = ResourceText != null ? ResourceText(metadata) : EmbeddedResources.ReadText(metadata); }
        catch (FileNotFoundException) { fonts[normalized] = null; return null; }
        catch (InvalidDataException error) { throw Fail(error.Message); }
        try
        {
            using JsonDocument document = JsonDocument.Parse(json);
            JsonElement root = document.RootElement;
            if (root.ValueKind != JsonValueKind.Object || !root.TryGetProperty("glyphs", out JsonElement glyphs) ||
                glyphs.ValueKind != JsonValueKind.Object) throw Fail($"Font '{metadata}' requires glyphs.");
            double Number(JsonElement item, string name, double fallback = 0)
            {
                if (!item.TryGetProperty(name, out JsonElement value)) return fallback;
                if (value.ValueKind != JsonValueKind.Number || !value.TryGetDouble(out double number) || !double.IsFinite(number))
                    throw Fail($"Font '{metadata}' has an invalid {name}.");
                return number;
            }
            double size = Number(root, "size", 16);
            if (size <= 0) size = 16;
            double lineHeight = Number(root, "lineHeight", size);
            if (lineHeight <= 0) lineHeight = size;
            var asset = new FontAsset { Size = size, LineHeight = lineHeight, Image = image };
            foreach (JsonProperty property in glyphs.EnumerateObject())
            {
                JsonElement item = property.Value;
                if (item.ValueKind != JsonValueKind.Object) throw Fail($"Font '{metadata}' has an invalid glyph.");
                asset.Glyphs[property.Name] = new FontGlyph
                {
                    Advance = Number(item, "advance"), Width = Number(item, "width"), Height = Number(item, "height"),
                    OffsetX = Number(item, "offsetX"), OffsetY = Number(item, "offsetY"),
                    U0 = Number(item, "u0"), V0 = Number(item, "v0"), U1 = Number(item, "u1"), V1 = Number(item, "v1"),
                };
            }
            fonts[normalized] = asset;
            return asset;
        }
        catch (JsonException) { throw Fail($"Font '{metadata}' is not valid JSON."); }
    }

    IEnumerable<VisualSnapshot> TextVisuals(WorldNode node, GfxComponent text, Pose pose, CanvasRect? layoutOverride = null)
    {
        FontAsset? font = Font(text.TextFont);
        if (font == null) yield break;
        double scale = (double.IsNaN(text.TextSize) ? font.Size : text.TextSize) / font.Size;
        string[] lines = text.TextValue.Split('\n');
        double Advance(string character) => (font.Glyphs.TryGetValue(character, out FontGlyph? glyph) && glyph.Advance != 0
            ? glyph.Advance : font.Size * 0.5) * scale;
        double[] widths = lines.Select(line => line.EnumerateRunes().Sum(rune => Advance(rune.ToString()))).ToArray();
        double blockWidth = widths.Max();
        double blockHeight = lines.Length * font.LineHeight * scale;
        double anchorX = double.IsNaN(text.TextAnchorX) ? text.TextAlign == "center" ? 0.5 : text.TextAlign == "right" ? 1 : 0 : text.TextAnchorX;
        double anchorY = double.IsNaN(text.TextAnchorY) ? 0 : text.TextAnchorY;
        double baseX = pose.X, baseY = pose.Y;
        double rotation = text.Space == "world" ? pose.RotationZ : pose.Rotation;
        double radians = rotation * Math.PI / 180;
        double cosine = Math.Cos(radians), sine = Math.Sin(radians);
        if (text.Space == "screen" && (layoutOverride ?? Layout(node)) is CanvasRect rect)
        {
            double x = anchorX * rect.Width * pose.ScaleX;
            double y = anchorY * rect.Height * pose.ScaleY;
            baseX = rect.X + cosine * x - sine * y;
            baseY = rect.Y + sine * x + cosine * y;
        }
        double originX = -anchorX * blockWidth, originY = -anchorY * blockHeight;
        string? image = null;
        int index = 0;
        for (int line = 0; line < lines.Length; line++)
        {
            double x = originX;
            if (text.TextAlign == "center") x += (blockWidth - widths[line]) / 2;
            else if (text.TextAlign == "right") x += blockWidth - widths[line];
            double y = originY + line * font.LineHeight * scale;
            foreach (Rune rune in lines[line].EnumerateRunes())
            {
                string character = rune.ToString();
                if (font.Glyphs.TryGetValue(character, out FontGlyph? glyph) && glyph.U1 > glyph.U0)
                {
                    image ??= ReadImage(new RawString { Value = font.Image });
                    double dx = (x + glyph.OffsetX * scale) * pose.ScaleX;
                    double dy = (y + glyph.OffsetY * scale) * pose.ScaleY;
                    double turnedX = cosine * dx - sine * dy;
                    double turnedY = sine * dx + cosine * dy;
                    yield return new VisualSnapshot
                    {
                        Id = $"{node.Id}#glyph{index++}", X = baseX + turnedX,
                        Y = baseY + (text.Space == "world" ? -turnedY : turnedY), Z = pose.Z,
                        Width = glyph.Width * scale * pose.ScaleX, Height = glyph.Height * scale * pose.ScaleY,
                        Rotation = rotation, Color = text.Color,
                        Image = image, Space = text.Space, HasUv = true,
                        U0 = (float)glyph.U0, V0 = (float)glyph.V0, U1 = (float)glyph.U1, V1 = (float)glyph.V1,
                    };
                }
                x += Advance(character);
            }
        }
    }
}
