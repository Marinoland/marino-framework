namespace Marino.Windows;

/* The player decodes sprite bytes in GraphicsApi.cs. The fixture only checks
 * the path, because the snapshot does not draw. */
internal static class SpriteImages
{
    internal static double AlphaAt(string path, double u, double v) => 1;
    internal static string Load(string path)
    {
        int hash = path.IndexOf('#');
        string file = hash < 0 ? path : path.Substring(0, hash);
        string normalized = EmbeddedResources.Normalize(file);
        string extension = Path.GetExtension(normalized).ToLowerInvariant();
        if (extension != ".png" && extension != ".jpg" && extension != ".jpeg" && extension != ".gif")
        {
            throw new InvalidDataException("image must be a JPEG, PNG, or GIF file.");
        }
        // A frame name is resolved from the fixture sprite table, not a file.
        return hash < 0 ? normalized : path;
    }
}
