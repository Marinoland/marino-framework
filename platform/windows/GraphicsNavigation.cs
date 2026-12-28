using System.Text.Json;

namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    internal readonly record struct NavPoint(double X, double Y, double Z);
    sealed class NavPolygon
    {
        internal NavPoint Center;
        internal List<int> Neighbors = new();
        internal bool Blocked;
    }

    sealed class NavAsset
    {
        internal double Cell;
        internal List<NavPolygon> Polygons = new();
    }

    readonly Dictionary<string, NavAsset> navAssets = new();

    NavAsset? Navigation(string path)
    {
        try { path = EmbeddedResources.Normalize(path); }
        catch (InvalidDataException error) { throw Fail(error.Message); }
        if (navAssets.TryGetValue(path, out NavAsset? asset)) return asset;
        string text;
        try { text = ResourceText != null ? ResourceText(path) : EmbeddedResources.ReadText(path); }
        catch (FileNotFoundException) { return null; }
        catch (InvalidDataException error) { throw Fail(error.Message); }

        RawObject document;
        try
        {
            using JsonDocument json = JsonDocument.Parse(text);
            if (FromJson(json.RootElement) is not RawObject source) throw Fail($"Navmesh '{path}' must be an object.");
            document = source;
        }
        catch (JsonException) { throw Fail($"Navmesh '{path}' is not valid JSON."); }
        if (!document.TryGet("cell", out RawValue cell) ||
            !document.TryGet("polygons", out RawValue rawPolygons) || rawPolygons is not RawArray polygons)
            throw Fail($"Navmesh '{path}' requires cell and polygons.");
        var result = new NavAsset { Cell = Positive(Finite(cell, "cell"), "cell") };
        foreach (RawValue value in polygons.Items)
        {
            if (value is not RawObject polygon || !polygon.TryGet("center", out RawValue rawCenter) ||
                rawCenter is not RawObject center || !polygon.TryGet("neighbors", out RawValue rawNeighbors) ||
                rawNeighbors is not RawArray neighbors)
                throw Fail($"Navmesh '{path}' has an invalid polygon.");
            double Coordinate(string name) => Finite(center.Has(name) ? center.Get(name) : new RawUndefined(), $"center.{name}");
            var part = new NavPolygon { Center = new NavPoint(Coordinate("x"), Coordinate("y"), Coordinate("z")) };
            foreach (RawValue neighbor in neighbors.Items)
            {
                double index = Finite(neighbor, "neighbor");
                if (index != Math.Truncate(index) || index < 0 || index >= polygons.Items.Count)
                    throw Fail($"Navmesh '{path}' has an invalid neighbor.");
                part.Neighbors.Add((int)index);
            }
            result.Polygons.Add(part);
        }
        navAssets[path] = result;
        return result;
    }

    static double NavDistance(NavPoint a, NavPoint b)
    {
        double x = a.X - b.X, z = a.Z - b.Z;
        return Math.Sqrt(x * x + z * z);
    }

    static int NearestPolygon(NavAsset asset, NavPoint point)
    {
        int best = -1;
        double distance = double.PositiveInfinity;
        for (int i = 0; i < asset.Polygons.Count; i++)
        {
            NavPolygon polygon = asset.Polygons[i];
            if (polygon.Blocked) continue;
            double candidate = NavDistance(polygon.Center, point);
            if (candidate < distance) { best = i; distance = candidate; }
        }
        return distance <= asset.Cell * 2 ? best : -1;
    }

    internal List<NavPoint>? NavPath(string path, NavPoint from, NavPoint to)
    {
        NavAsset? asset = Navigation(path);
        if (asset == null) return null;
        int start = NearestPolygon(asset, from), goal = NearestPolygon(asset, to);
        if (start < 0 || goal < 0) return null;
        var open = new PriorityQueue<(int Index, double Cost), (double Priority, long Sequence)>();
        var costs = new Dictionary<int, double> { [start] = 0 };
        var came = new Dictionary<int, int>();
        var seen = new HashSet<int>();
        long sequence = 0;
        open.Enqueue((start, 0), (0, sequence++));
        while (open.TryDequeue(out var current, out _))
        {
            if (!seen.Add(current.Index)) continue;
            if (current.Index == goal)
            {
                var result = new List<NavPoint>();
                int index = goal;
                do
                {
                    result.Add(asset.Polygons[index].Center);
                } while (came.TryGetValue(index, out index));
                result.Reverse();
                return result;
            }
            NavPolygon polygon = asset.Polygons[current.Index];
            foreach (int next in polygon.Neighbors)
            {
                NavPolygon target = asset.Polygons[next];
                if (target.Blocked || seen.Contains(next)) continue;
                double cost = current.Cost + NavDistance(polygon.Center, target.Center);
                if (costs.TryGetValue(next, out double known) && cost >= known - 1e-9) continue;
                costs[next] = cost;
                came[next] = current.Index;
                open.Enqueue((next, cost), (cost + NavDistance(target.Center, asset.Polygons[goal].Center), sequence++));
            }
        }
        return null;
    }

    internal void NavBlock(string path, double x, double z, double radius)
    {
        if (!double.IsFinite(x) || !double.IsFinite(z) || !double.IsFinite(radius) || radius < 0)
            throw Fail("navBlock requires finite coordinates and a non-negative radius.");
        NavAsset? asset = Navigation(path);
        if (asset == null) return;
        var center = new NavPoint(x, 0, z);
        foreach (NavPolygon polygon in asset.Polygons)
            if (NavDistance(polygon.Center, center) <= radius) polygon.Blocked = true;
    }

    internal void NavClear(string path)
    {
        NavAsset? asset = Navigation(path);
        if (asset == null) return;
        foreach (NavPolygon polygon in asset.Polygons) polygon.Blocked = false;
    }
}
