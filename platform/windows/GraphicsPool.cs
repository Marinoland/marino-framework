namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    sealed class PoolState
    {
        internal Realized Template = new();
        internal List<string> Members = new();
        internal int Limit;
    }

    readonly Dictionary<string, PoolState> pools = new();
    readonly Dictionary<string, Realized> poolTemplates = new();
    int poolSerial;

    internal string Pool(string path, int count)
    {
        if (count < 1 || count > 200) throw Fail("count must be from 1 through 200.");
        if (!poolTemplates.TryGetValue(path, out Realized? template))
        {
            var placement = new Placement { Id = "pool-template", ComponentPath = path };
            template = Realize(placement, "app.scene", new List<string>(), new HashSet<string>(), "app.scene");
            poolTemplates[path] = template;
        }
        poolSerial++;
        string id = $"pool-{poolSerial}";
        var pool = new PoolState { Template = template, Limit = count * 2 };
        for (int index = 0; index < count; index++) pool.Members.Add(SpawnPooled(template));
        pools[id] = pool;
        return id;
    }

    string SpawnPooled(Realized template)
    {
        Realized Copy(Realized source, bool root) => new()
        {
            Id = UniqueId(),
            Enabled = !root && source.Enabled,
            Tag = source.Tag,
            Layer = source.Layer,
            Pose = source.Pose.Clone(),
            Components = source.Components.Select(component => component.Clone()).ToList(),
            Children = source.Children.Select(child => Copy(child, false)).ToList(),
        };
        Realized placement = Copy(template, true);
        Place(placement);
        return placement.Id;
    }

    internal string Acquire(string poolId, double x, double y, double z)
    {
        if (!pools.TryGetValue(poolId, out PoolState? pool)) throw Fail($"Pool '{poolId}' is exhausted.");
        FiniteNumber(x, "x");
        FiniteNumber(y, "y");
        FiniteNumber(z, "z");
        string? id = pool.Members.FirstOrDefault(member =>
            nodes.TryGetValue(member, out WorldNode? node) && !node.Enabled && !node.Removing);
        if (id == null)
        {
            if (pool.Members.Count >= pool.Limit) throw Fail($"Pool '{poolId}' is exhausted.");
            id = SpawnPooled(pool.Template);
            pool.Members.Add(id);
        }
        var fields = new RawObject();
        fields.Props["x"] = new RawNumber { Value = x };
        fields.Props["y"] = new RawNumber { Value = y };
        fields.Props["z"] = new RawNumber { Value = z };
        fields.Props["enabled"] = new RawBool { Value = true };
        ApplyRaw(id, fields);
        return id;
    }

    internal void Release(string id)
    {
        if (!nodes.ContainsKey(id)) return;
        var fields = new RawObject();
        fields.Props["enabled"] = new RawBool { Value = false };
        ApplyRaw(id, fields);
    }
}
