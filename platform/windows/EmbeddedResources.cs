using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Marino.Windows;

internal sealed class PlayerQuality
{
    internal int Msaa { get; init; } = 1;
    internal bool Grade { get; init; }
    internal float Contrast { get; init; } = 1f;
    internal float Brightness { get; init; } = 0f;
    internal float Saturate { get; init; } = 1f;
}

internal static class EmbeddedResources
{
    internal static byte[] ReadBytes(string relativePath)
    {
        string normalized = Normalize(relativePath);
        if (!EmbeddedResourceData.Files.TryGetValue(normalized, out byte[]? data) ||
            data == null)
        {
            throw new FileNotFoundException(
                $"Embedded resource '{normalized}' was not found.");
        }

        byte[] key = EmbeddedResourceData.Key;
        byte[] plain = new byte[data.Length];
        for (int index = 0; index < data.Length; index++)
        {
            int mask = key[index % key.Length] ^ ((index * 13 + 7) & 0xFF);
            plain[index] = (byte)(data[index] ^ mask);
        }
        return plain;
    }

    internal static string ReadText(string relativePath)
    {
        return Encoding.UTF8.GetString(ReadBytes(relativePath));
    }

    internal static string Resolve(string currentResource, string relativePath)
    {
        string normalizedCurrent = Normalize(currentResource);
        int slash = normalizedCurrent.LastIndexOf('/');
        string parent = slash < 0 ? "" : normalizedCurrent.Substring(0, slash);
        string combined = parent.Length == 0
            ? relativePath
            : parent + "/" + relativePath;
        return Normalize(combined);
    }

    internal static string Normalize(string relativePath)
    {
        if (string.IsNullOrEmpty(relativePath))
        {
            throw new InvalidDataException(
                "Resource path must be a non-empty relative path.");
        }

        string slashPath = relativePath.Replace('\\', '/');
        if (slashPath[0] == '/' ||
            (slashPath.Length >= 2 && char.IsLetter(slashPath[0]) && slashPath[1] == ':'))
        {
            throw new InvalidDataException(
                $"Resource path '{relativePath}' must stay inside the project.");
        }

        var parts = new List<string>();
        foreach (string segment in slashPath.Split('/'))
        {
            if (segment.Length == 0 || segment == ".")
            {
                continue;
            }
            if (segment == "..")
            {
                if (parts.Count == 0)
                {
                    throw new InvalidDataException(
                        $"Resource path '{relativePath}' must stay inside the project.");
                }
                parts.RemoveAt(parts.Count - 1);
                continue;
            }
            parts.Add(segment);
        }
        if (parts.Count == 0)
        {
            throw new InvalidDataException(
                "Resource path must be a non-empty relative path.");
        }
        return string.Join("/", parts);
    }

    internal static PlayerQuality ReadPlayerQuality()
    {
        string? project = null;
        foreach (string name in EmbeddedResourceData.Files.Keys)
        {
            if (name.EndsWith(".mfproj", StringComparison.Ordinal) && !name.Contains('/'))
            {
                project = name;
                break;
            }
        }
        if (project == null) return new PlayerQuality();
        JsonNode? root;
        try
        {
            root = JsonNode.Parse(ReadText(project));
        }
        catch (Exception)
        {
            return new PlayerQuality();
        }
        JsonNode? player = root?["player"];
        if (player is not JsonObject) return new PlayerQuality();
        JsonNode? quality = player["quality"];
        JsonNode? gradeNode = player["grade"];
        int msaa = 1;
        if (quality?["msaa"] is JsonValue msaaValue && msaaValue.TryGetValue<int>(out int parsed) &&
            (parsed == 1 || parsed == 2 || parsed == 4))
        {
            msaa = parsed;
        }
        bool grade = quality?["grade"] is JsonValue gradeValue && gradeValue.TryGetValue<bool>(out bool gradeOn) && gradeOn;
        float contrast = 1f, brightness = 0f, saturate = 1f;
        if (gradeNode?["contrast"] is JsonValue contrastValue && contrastValue.TryGetValue<double>(out double c)) contrast = (float)c;
        if (gradeNode?["brightness"] is JsonValue brightnessValue && brightnessValue.TryGetValue<double>(out double b)) brightness = (float)b;
        if (gradeNode?["saturate"] is JsonValue saturateValue && saturateValue.TryGetValue<double>(out double s)) saturate = (float)s;
        return new PlayerQuality
        {
            Msaa = msaa,
            Grade = grade,
            Contrast = contrast,
            Brightness = brightness,
            Saturate = saturate,
        };
    }

    internal static string? SceneListError(string path)
    {
        string? project = null;
        foreach (string name in EmbeddedResourceData.Files.Keys)
        {
            if (name.Contains('/')) continue;
            if (name.EndsWith(".mfproj", StringComparison.Ordinal))
            {
                project = name;
                break;
            }
        }
        if (project == null) return null;
        JsonNode? root;
        try
        {
            root = JsonNode.Parse(ReadText(project));
        }
        catch (Exception)
        {
            return null;
        }
        JsonNode? scenes = root?["player"]?["scenes"];
        if (scenes is not JsonArray list) return null;
        foreach (JsonNode? item in list)
        {
            if (item is JsonValue value && value.TryGetValue<string>(out string? scene))
            {
                if (scene == path) return null;
            }
        }
        return $"Scene '{path}' is not in the build.";
    }
}
