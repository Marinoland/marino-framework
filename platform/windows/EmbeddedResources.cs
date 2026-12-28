using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Marino.Windows;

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
