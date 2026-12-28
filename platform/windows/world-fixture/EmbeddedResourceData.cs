namespace Marino.Windows;

internal static class EmbeddedResourceData
{
    internal static byte[] Key { get; } = new byte[16];
    internal static Dictionary<string, byte[]> Files { get; } = new();
}
