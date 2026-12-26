using System.Text.Json.Nodes;

namespace Marino.Windows;

internal static class ConfigurationLoader
{
    internal static JsonObject Load(string path, HashSet<string>? includeStack = null)
    {
        string fullPath = EmbeddedResources.Normalize(path);
        includeStack ??= new HashSet<string>(StringComparer.Ordinal);
        if (!includeStack.Add(fullPath))
        {
            throw new InvalidDataException($"Configuration include cycle at: {fullPath}");
        }

        JsonNode? node = JsonNode.Parse(EmbeddedResources.ReadText(fullPath));
        if (node is not JsonObject config)
        {
            throw new InvalidDataException($"Configuration {fullPath} must be a JSON object.");
        }

        var merged = new JsonObject();
        if (config.TryGetPropertyValue("includes", out JsonNode? includeNode))
        {
            if (includeNode is not JsonArray includes)
            {
                throw new InvalidDataException("includes must be an array.");
            }
            foreach (JsonNode? item in includes)
            {
                if (item is not JsonValue value ||
                    !value.TryGetValue(out string? include) ||
                    string.IsNullOrWhiteSpace(include))
                {
                    throw new InvalidDataException("includes must contain non-empty paths.");
                }
                string includePath = EmbeddedResources.Resolve(fullPath, include);
                JsonObject included = Load(includePath, includeStack);
                MergeInto(merged, included);
            }
        }
        MergeInto(merged, config);
        includeStack.Remove(fullPath);
        return merged;
    }

    private static void MergeInto(JsonObject target, JsonObject source)
    {
        foreach (KeyValuePair<string, JsonNode?> property in source)
        {
            if (property.Key == "includes" || property.Key == "scripts")
            {
                continue;
            }
            if (property.Value is JsonObject sourceObject &&
                target[property.Key] is JsonObject targetObject)
            {
                MergeInto(targetObject, sourceObject);
                continue;
            }
            target[property.Key] = property.Value?.DeepClone();
        }
    }
}
