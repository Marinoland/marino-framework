using System.Text.Json;

namespace Marino.Windows;

sealed class GraphicsMaterial
{
    internal string Shader = "lit";
    internal string Color = "#ffffff";
    internal string Albedo = "";
    internal string Blend = "opaque";
    internal double Cutoff;
}

sealed partial class GraphicsWorld
{
    readonly Dictionary<string, GraphicsMaterial> materials = new();

    GraphicsMaterial MaterialAsset(string path)
    {
        string normalized;
        try { normalized = EmbeddedResources.Normalize(path); }
        catch (InvalidDataException error) { throw Fail(error.Message); }
        if (materials.TryGetValue(normalized, out GraphicsMaterial? cached)) return cached;
        string json = ReadText(normalized);
        JsonDocument document;
        try { document = JsonDocument.Parse(json); }
        catch (JsonException) { throw Fail($"Material '{normalized}' is not valid JSON."); }
        using (document)
        {
            JsonElement root = document.RootElement;
            if (root.ValueKind != JsonValueKind.Object) throw Fail("a material must be an object.");
            string shader = root.TryGetProperty("shader", out JsonElement shaderValue) &&
                shaderValue.ValueKind == JsonValueKind.String ? shaderValue.GetString() ?? "" : "";
            if (shader is not ("lit" or "unlit")) throw Fail("shader must be lit or unlit.");
            string blend = root.TryGetProperty("blend", out JsonElement blendValue)
                ? blendValue.ValueKind == JsonValueKind.String ? blendValue.GetString() ?? "" : ""
                : "opaque";
            if (blend is not ("opaque" or "alpha")) throw Fail("blend must be \"opaque\" or \"alpha\".");
            double cutoff = 0;
            if (root.TryGetProperty("cutoff", out JsonElement cutoffValue) &&
                (cutoffValue.ValueKind != JsonValueKind.Number || !cutoffValue.TryGetDouble(out cutoff) ||
                 !double.IsFinite(cutoff) || cutoff < 0 || cutoff > 1))
                throw Fail("cutoff must be from 0 through 1.");
            string color = root.TryGetProperty("color", out JsonElement colorValue) && colorValue.ValueKind == JsonValueKind.String
                ? HexColor(new RawString { Value = colorValue.GetString() ?? "" }) : "#ffffff";
            string albedo = root.TryGetProperty("albedo", out JsonElement albedoValue) && albedoValue.ValueKind == JsonValueKind.String
                ? ReadImage(new RawString { Value = albedoValue.GetString() ?? "" }) : "";
            var material = new GraphicsMaterial { Shader = shader, Color = color, Albedo = albedo, Blend = blend, Cutoff = cutoff };
            materials[normalized] = material;
            return material;
        }
    }

    void AttachMeshAssets(VisualSnapshot visual, GfxComponent component)
    {
        if (component.MeshPath.Length > 0)
        {
            visual.MeshPath = component.MeshPath;
            var asset = MeshAsset(component.MeshPath);
            visual.MeshVertices = asset.Vertices;
            visual.MeshUvs = asset.Uvs;
        }
        visual.MaterialPath = component.MaterialPath;
        if (component.MaterialPath.Length > 0) visual.Material = MaterialAsset(component.MaterialPath);
    }

    void ValidateMaterialChange(WorldNode node, Dictionary<string, object> look)
    {
        if (look.TryGetValue("material", out object? value) && value is string path && path.Length > 0 &&
            node.Components.Any(component => component.Type == "mesh"))
            MaterialAsset(path);
    }

    void ValidateMaterials(Realized placement)
    {
        foreach (GfxComponent component in placement.Components)
            if (component.Type == "mesh" && component.MaterialPath.Length > 0) MaterialAsset(component.MaterialPath);
        foreach (Realized child in placement.Children) ValidateMaterials(child);
    }
}
