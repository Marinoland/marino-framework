using System.Buffers.Binary;

namespace Marino.Windows;

static class GraphicsMeshAssets
{
    internal static Func<string, byte[]>? ResourceBytes = null;

    internal static (string Path, float[] Vertices, float[] Uvs, int[] Indices) Load(string path)
    {
        string normalized = EmbeddedResources.Normalize(path);
        string cooked = normalized.EndsWith(".mesh", StringComparison.OrdinalIgnoreCase)
            ? normalized
            : normalized.StartsWith("imported/", StringComparison.Ordinal)
                ? normalized + ".mesh" : "imported/" + normalized + ".mesh";
        byte[] bytes = ResourceBytes != null ? ResourceBytes(cooked) : EmbeddedResources.ReadBytes(cooked);
        var (vertices, uvs, indices) = Decode(bytes, cooked);
        return (cooked, vertices, uvs, indices);
    }

    internal static (float[] Vertices, float[] Uvs, int[] Indices) Decode(byte[] bytes, string path)
    {
        InvalidDataException Invalid() => new($"Mesh '{path}' is not a Marino mesh.");
        if (bytes.Length < 20 || bytes[0] != 'M' || bytes[1] != 'M' || bytes[2] != 'S' || bytes[3] != 'H')
            throw Invalid();
        uint Read(int offset) => BinaryPrimitives.ReadUInt32LittleEndian(bytes.AsSpan(offset, 4));
        if (Read(4) != 1) throw Invalid();
        uint vertices = Read(8), count = Read(12), flags = Read(16);
        if (vertices == 0 || vertices > 65535 || count == 0 || count % 3 != 0 || (flags & ~1u) != 0)
            throw Invalid();
        int stride = (flags & 1) != 0 ? 32 : 20;
        long payload = (long)vertices * stride + (long)count * 2;
        int header = bytes.LongLength == payload + 20 ? 20 : bytes.LongLength == payload + 24 ? 24 : 0;
        if (header == 0 || count > int.MaxValue / 6) throw Invalid();
        float Float(int offset)
        {
            float value = BitConverter.Int32BitsToSingle(unchecked((int)Read(offset)));
            if (!float.IsFinite(value)) throw Invalid();
            return value;
        }
        var source = new float[(int)vertices * 6];
        var sourceUvs = new float[(int)vertices * 2];
        for (int i = 0; i < vertices; i++)
        {
            int offset = header + i * stride;
            for (int axis = 0; axis < 3; axis++) source[i * 6 + axis] = Float(offset + axis * 4);
            if ((flags & 1) != 0)
                for (int axis = 0; axis < 3; axis++) source[i * 6 + 3 + axis] = Float(offset + 12 + axis * 4);
            int uv = offset + ((flags & 1) != 0 ? 24 : 12);
            sourceUvs[i * 2] = Float(uv); sourceUvs[i * 2 + 1] = Float(uv + 4);
        }
        int indexOffset = header + (int)vertices * stride;
        var result = new float[(int)count * 6];
        var uvs = new float[(int)count * 2];
        var indices = new int[(int)count];
        for (int i = 0; i < count; i++)
        {
            int index = BinaryPrimitives.ReadUInt16LittleEndian(bytes.AsSpan(indexOffset + i * 2, 2));
            if (index >= vertices) throw Invalid();
            indices[i] = index;
            Array.Copy(source, index * 6, result, i * 6, 6);
            Array.Copy(sourceUvs, index * 2, uvs, i * 2, 2);
        }
        if ((flags & 1) == 0)
        {
            for (int i = 0; i < result.Length; i += 18)
            {
                double ax = (double)result[i + 6] - result[i], ay = (double)result[i + 7] - result[i + 1], az = (double)result[i + 8] - result[i + 2];
                double bx = (double)result[i + 12] - result[i], by = (double)result[i + 13] - result[i + 1], bz = (double)result[i + 14] - result[i + 2];
                double x = ay * bz - az * by, y = az * bx - ax * bz, z = ax * by - ay * bx;
                double length = Math.Sqrt(x * x + y * y + z * z);
                if (length > 1e-20) { x /= length; y /= length; z /= length; }
                else { x = 0; y = 1; z = 0; }
                for (int vertex = 0; vertex < 3; vertex++)
                {
                    result[i + vertex * 6 + 3] = (float)x;
                    result[i + vertex * 6 + 4] = (float)y;
                    result[i + vertex * 6 + 5] = (float)z;
                }
            }
        }
        return (result, uvs, indices);
    }
}

sealed partial class GraphicsWorld
{
    readonly Dictionary<string, (string Path, float[] Vertices, float[] Uvs, int[] Indices)> meshAssets = new();

    (string Path, float[] Vertices, float[] Uvs, int[] Indices) MeshAsset(string path)
    {
        if (meshAssets.TryGetValue(path, out var cached)) return cached;
        try
        {
            var asset = GraphicsMeshAssets.Load(path);
            meshAssets[path] = asset;
            return asset;
        }
        catch (Exception error) when (error is FileNotFoundException or InvalidDataException)
        {
            throw Fail(error.Message);
        }
    }
}
