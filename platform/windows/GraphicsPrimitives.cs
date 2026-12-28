using System.Collections.Concurrent;

namespace Marino.Windows;

static class GraphicsPrimitives
{
    static readonly ConcurrentDictionary<string, float[]> Cache = new();
    static readonly ConcurrentDictionary<string, float[]> UvCache = new();

    internal static float[] Get(string shape)
    {
        return Cache.GetOrAdd(shape, Create);
    }

    internal static float[] GetUvs(string shape) => UvCache.GetOrAdd(shape, CreateUvs);

    static float[] CreateUvs(string shape)
    {
        float[] vertices = Get(shape);
        float[] uvs = new float[vertices.Length / 3];
        for (int vertex = 0; vertex < vertices.Length / 6; vertex++)
        {
            int i = vertex * 6;
            double x = vertices[i], y = vertices[i + 1], z = vertices[i + 2];
            double nx = vertices[i + 3], ny = vertices[i + 4], nz = vertices[i + 5];
            double u, v;
            if (shape is "sphere" or "capsule" || shape == "cylinder" && Math.Abs(ny) < 0.5)
            {
                u = Math.Atan2(z, x) / (Math.PI * 2);
                if (u < 0) u += 1;
                v = shape == "cylinder" ? y + 0.5 : Math.Acos(Math.Clamp(ny, -1, 1)) / Math.PI;
            }
            else if (Math.Abs(ny) > 0.5)
            {
                u = x + 0.5;
                v = (shape == "box" ? (ny > 0 ? -z : z) : (ny > 0 ? z : -z)) + 0.5;
            }
            else if (Math.Abs(nx) > 0.5)
            {
                u = (nx > 0 ? -z : z) + 0.5;
                v = y + 0.5;
            }
            else
            {
                u = (nz > 0 ? x : -x) + 0.5;
                v = y + 0.5;
            }
            uvs[vertex * 2] = (float)u;
            uvs[vertex * 2 + 1] = (float)v;
        }
        if (shape is "sphere" or "capsule" or "cylinder")
        {
            int rings = shape == "cylinder" ? 1 : 6;
            const int segments = 12;
            int cursor = 0;
            void Set(int ring, int step)
            {
                uvs[cursor++] = (float)step / segments;
                uvs[cursor++] = (float)ring / rings;
            }
            for (int ring = 0; ring < rings; ring++)
            for (int step = 0; step < segments; step++)
            {
                if (shape == "cylinder")
                {
                    Set(ring, step); Set(ring + 1, step + 1); Set(ring, step + 1);
                    Set(ring, step); Set(ring + 1, step); Set(ring + 1, step + 1);
                }
                else
                {
                    Set(ring, step); Set(ring, step + 1); Set(ring + 1, step + 1);
                    Set(ring, step); Set(ring + 1, step + 1); Set(ring + 1, step);
                }
            }
        }
        return uvs;
    }

    static float[] Box()
    {
        float[][] faces =
        {
            new float[]
            {
                0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f,
                0.5f, -0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 1, 0, 0
            },
            new float[]
            {
                -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f,
                -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, -0.5f, -1, 0, 0
            },
            new float[]
            {
                -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
                -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0, 1, 0
            },
            new float[]
            {
                -0.5f, -0.5f, 0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, -0.5f,
                -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0, -1, 0
            },
            new float[]
            {
                -0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
                -0.5f, -0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -0.5f, 0.5f, 0.5f, 0, 0, 1
            },
            new float[]
            {
                0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f,
                0.5f, -0.5f, -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f, -0.5f, 0, 0, -1
            }
        };
        float[] data = new float[36 * 6];
        int cursor = 0;
        foreach (float[] face in faces)
        {
            for (int vertex = 0; vertex < 6; vertex++)
            {
                int offset = vertex * 3;
                data[cursor++] = face[offset];
                data[cursor++] = face[offset + 1];
                data[cursor++] = face[offset + 2];
                data[cursor++] = face[18];
                data[cursor++] = face[19];
                data[cursor++] = face[20];
            }
        }
        return data;
    }

    static float[] Create(string shape)
    {
        if (shape == "box") return Box();
        var vertices = new List<float>();
        void Vertex(double x, double y, double z, double nx, double ny, double nz)
        {
            vertices.Add((float)x); vertices.Add((float)y); vertices.Add((float)z);
            vertices.Add((float)nx); vertices.Add((float)ny); vertices.Add((float)nz);
        }
        void Flat(double[][] points, double nx, double ny, double nz)
        {
            foreach (int i in new[] { 0, 2, 1, 0, 3, 2 })
                Vertex(points[i][0], points[i][1], points[i][2], nx, ny, nz);
        }
        if (shape is "plane" or "quad")
        {
            Flat(new[] { new[] { -0.5, 0d, -0.5 }, new[] { 0.5, 0d, -0.5 },
                new[] { 0.5, 0d, 0.5 }, new[] { -0.5, 0d, 0.5 } }, 0, 1, 0);
            return vertices.ToArray();
        }
        int rings = shape == "cylinder" ? 1 : 6;
        const int segments = 12;
        double[] Point(int ring, int step)
        {
            double theta = (double)step / segments * Math.PI * 2;
            double cos = Math.Cos(theta), sin = Math.Sin(theta);
            if (shape == "cylinder") return new[] { cos * 0.5, ring == 0 ? -0.5 : 0.5, sin * 0.5, cos, 0, sin };
            double phi = (double)ring / rings * Math.PI;
            double belt = Math.Sin(phi), ny = Math.Cos(phi), nx = belt * cos, nz = belt * sin;
            double y = ny * 0.5 + (shape == "capsule" ? (ny >= 0 ? 0.5 : -0.5) : 0);
            return new[] { nx * 0.5, y, nz * 0.5, nx, ny, nz };
        }
        void RoundVertex(int ring, int step)
        {
            double[] p = Point(ring, step);
            Vertex(p[0], p[1], p[2], p[3], p[4], p[5]);
        }
        for (int ring = 0; ring < rings; ring++)
        for (int step = 0; step < segments; step++)
        {
            if (shape == "cylinder")
            {
                RoundVertex(ring, step); RoundVertex(ring + 1, step + 1); RoundVertex(ring, step + 1);
                RoundVertex(ring, step); RoundVertex(ring + 1, step); RoundVertex(ring + 1, step + 1);
            }
            else
            {
                RoundVertex(ring, step); RoundVertex(ring, step + 1); RoundVertex(ring + 1, step + 1);
                RoundVertex(ring, step); RoundVertex(ring + 1, step + 1); RoundVertex(ring + 1, step);
            }
        }
        if (shape == "cylinder")
        {
            Flat(new[] { new[] { -0.5, 0.5, -0.5 }, new[] { 0.5, 0.5, -0.5 },
                new[] { 0.5, 0.5, 0.5 }, new[] { -0.5, 0.5, 0.5 } }, 0, 1, 0);
            Flat(new[] { new[] { -0.5, -0.5, 0.5 }, new[] { 0.5, -0.5, 0.5 },
                new[] { 0.5, -0.5, -0.5 }, new[] { -0.5, -0.5, -0.5 } }, 0, -1, 0);
        }
        return vertices.ToArray();
    }
}
