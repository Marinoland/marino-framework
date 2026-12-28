using System.Text.Json;

namespace Marino.Windows;

sealed class TilesetAsset
{
    internal string Atlas = "";
    internal Dictionary<double, string> Frames = new();
    internal HashSet<double> Solids = new();
}

sealed partial class GraphicsWorld
{
    readonly record struct TileBox(string Id, WorldNode Node, double X, double Y, double Width, double Height);
    internal readonly record struct TilePoint(int Column, int Row);
    readonly Dictionary<string, TilesetAsset> tilesets = new();

    static List<double> ReadTileData(RawValue value)
    {
        if (value is not RawArray array) throw Fail("data must be an array.");
        var data = new List<double>(array.Items.Count);
        foreach (RawValue item in array.Items)
        {
            double tile = Finite(item, "data");
            if (tile != Math.Truncate(tile)) throw Fail("data must be integers.");
            data.Add(tile);
        }
        return data;
    }

    static GfxComponent NormalizeTilemap(RawObject source)
    {
        RejectUnknown(source, new[] { "tileset", "cell", "columns", "rows", "data", "dataFile",
            "collision", "sortingLayer", "order", "enabled" }, "tilemap");
        var result = new GfxComponent { Type = "tilemap" };
        if (source.Has("tileset")) result.TileSet = ReadTextValue(source.Get("tileset"), "tileset");
        if (source.Has("cell")) result.TileCell = Positive(Finite(source.Get("cell"), "cell"), "cell");
        int Size(string name)
        {
            double value = Positive(Finite(source.Get(name), name), name);
            if (value != Math.Truncate(value) || value > int.MaxValue) throw Fail($"{name} must be an integer.");
            return (int)value;
        }
        if (source.Has("columns")) result.TileColumns = Size("columns");
        if (source.Has("rows")) result.TileRows = Size("rows");
        if ((long)result.TileColumns * result.TileRows > int.MaxValue) throw Fail("tilemap is too large.");
        if (source.Has("data")) result.TileData = ReadTileData(source.Get("data"));
        if (source.Has("dataFile")) result.TileDataFile = ReadTextValue(source.Get("dataFile"), "dataFile");
        if (result.TileDataFile.Length > 0)
        {
            try
            {
                using JsonDocument document = JsonDocument.Parse(ReadText(result.TileDataFile));
                result.TileData = ReadTileData(FromJson(document.RootElement));
            }
            catch (JsonException)
            {
                throw Fail($"Tile data '{result.TileDataFile}' is not valid JSON.");
            }
        }
        if (source.Has("collision")) result.TileCollision = ReadBool(source.Get("collision"), "collision");
        if (source.Has("sortingLayer")) result.SortingLayer = ReadWhole(source.Get("sortingLayer"), "sortingLayer");
        if (source.Has("order")) result.Order = ReadWhole(source.Get("order"), "order");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

    TilesetAsset Tileset(string path)
    {
        if (tilesets.TryGetValue(path, out TilesetAsset? found)) return found;
        var result = new TilesetAsset();
        if (path.Length > 0)
        {
            RawObject source = ParseDocument(ReadText(path), "Tileset", path);
            if (source.TryGet("atlas", out RawValue atlas) && atlas is RawString text) result.Atlas = text.Value;
            if (source.TryGet("tiles", out RawValue value) && value is RawArray tiles)
            {
                foreach (RawValue item in tiles.Items)
                {
                    if (item is not RawObject tile) throw Fail("a tile must be an object.");
                    double id = Finite(tile.Has("id") ? tile.Get("id") : new RawUndefined(), "id");
                    string frame = tile.TryGet("frame", out RawValue rawFrame) && rawFrame is RawString name ? name.Value : "";
                    result.Frames[id] = frame;
                    if (id != 0 && tile.TryGet("solid", out RawValue solid) && solid is RawBool flag && flag.Value) result.Solids.Add(id);
                }
            }
        }
        tilesets[path] = result;
        return result;
    }

    static double TileAt(GfxComponent map, int column, int row)
    {
        int index = row * map.TileColumns + column;
        return index < map.TileData.Count ? map.TileData[index] : 0;
    }

    GfxComponent TilemapOf(string id, string label)
    {
        WorldNode node = NodeOrThrow(id, label);
        return node.Components.FirstOrDefault(part => part.Type == "tilemap")
            ?? throw Fail($"Graphics object '{id}' has no tilemap.");
    }

    static int TileIndex(GfxComponent map, double column, double row)
    {
        if (!double.IsFinite(column) || !double.IsFinite(row) || column != Math.Truncate(column) ||
            row != Math.Truncate(row) || column < 0 || row < 0 || column >= map.TileColumns || row >= map.TileRows)
            throw Fail("Tile coordinate is outside the map.");
        return (int)row * map.TileColumns + (int)column;
    }

    internal double Tile(string id, double column, double row)
    {
        GfxComponent map = TilemapOf(id, "tile");
        int index = TileIndex(map, column, row);
        return index < map.TileData.Count ? map.TileData[index] : 0;
    }

    internal void SetTile(string id, double column, double row, double tile)
    {
        GfxComponent map = TilemapOf(id, "setTile");
        int index = TileIndex(map, column, row);
        FiniteNumber(tile, "tile");
        if (tile != Math.Truncate(tile)) throw Fail("tile must be an integer.");
        while (map.TileData.Count <= index) map.TileData.Add(0);
        map.TileData[index] = tile;
    }

    IEnumerable<TileBox> CollectTileBoxes()
    {
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? map = node.Components.FirstOrDefault(part => part.Type == "tilemap" && part.Enabled && part.TileCollision);
            if (map == null) continue;
            HashSet<double> solid = Tileset(map.TileSet).Solids;
            if (solid.Count == 0) continue;
            Pose pose = WorldPose(node);
            for (int row = 0; row < map.TileRows; row++)
            {
                int start = -1;
                for (int column = 0; ; column++)
                {
                    bool blocked = column < map.TileColumns && solid.Contains(TileAt(map, column, row));
                    if (blocked && start < 0) start = column;
                    if (!blocked && start >= 0)
                    {
                        int span = column - start;
                        yield return new TileBox($"~tile:{id}:{row}:{start}", node,
                            pose.X + (start + span / 2.0) * map.TileCell,
                            pose.Y + (row + 0.5) * map.TileCell, span * map.TileCell, map.TileCell);
                        start = -1;
                    }
                    if (column == map.TileColumns) break;
                }
            }
        }
    }

    internal List<TilePoint>? Path(string id, double fromColumn, double fromRow, double toColumn, double toRow)
    {
        GfxComponent map = TilemapOf(id, "path");
        bool Inside(double column, double row) => double.IsFinite(column) && double.IsFinite(row) &&
            column == Math.Truncate(column) && row == Math.Truncate(row) &&
            column >= 0 && row >= 0 && column < map.TileColumns && row < map.TileRows;
        if (!Inside(fromColumn, fromRow) || !Inside(toColumn, toRow)) return null;
        var start = new TilePoint((int)fromColumn, (int)fromRow);
        var goal = new TilePoint((int)toColumn, (int)toRow);
        HashSet<double> solids = Tileset(map.TileSet).Solids;
        bool Blocked(TilePoint point) => solids.Contains(TileAt(map, point.Column, point.Row));
        if (Blocked(start) || Blocked(goal)) return null;
        var open = new PriorityQueue<(TilePoint Point, double Cost), (double Priority, long Sequence)>();
        var costs = new Dictionary<TilePoint, double> { [start] = 0 };
        var came = new Dictionary<TilePoint, TilePoint>();
        var seen = new HashSet<TilePoint>();
        long sequence = 0;
        open.Enqueue((start, 0), (0, sequence++));
        (int X, int Y, double Cost)[] directions =
        {
            (1, 0, 1), (-1, 0, 1), (0, 1, 1), (0, -1, 1),
            (1, 1, 1.414), (1, -1, 1.414), (-1, 1, 1.414), (-1, -1, 1.414),
        };
        while (open.Count > 0)
        {
            var current = open.Dequeue();
            if (!seen.Add(current.Point)) continue;
            if (seen.Count > (long)map.TileColumns * map.TileRows) return null;
            if (current.Point == goal)
            {
                var result = new List<TilePoint> { goal };
                while (came.TryGetValue(result[^1], out TilePoint previous)) result.Add(previous);
                result.Reverse();
                return result;
            }
            foreach (var direction in directions)
            {
                double column = (double)current.Point.Column + direction.X, row = (double)current.Point.Row + direction.Y;
                if (!Inside(column, row)) continue;
                var next = new TilePoint((int)column, (int)row);
                if (Blocked(next)) continue;
                if (direction.X != 0 && direction.Y != 0 &&
                    (Blocked(new TilePoint(next.Column, current.Point.Row)) || Blocked(new TilePoint(current.Point.Column, next.Row)))) continue;
                double cost = current.Cost + direction.Cost;
                if (costs.TryGetValue(next, out double known) && cost >= known - 1e-9) continue;
                costs[next] = cost;
                came[next] = current.Point;
                double dx = goal.Column - column, dy = goal.Row - row;
                open.Enqueue((next, cost), (cost + Math.Sqrt(dx * dx + dy * dy), sequence++));
            }
        }
        return null;
    }
}
