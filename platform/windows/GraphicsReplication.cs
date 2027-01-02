namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    readonly HashSet<string> replicatedPaths = new();
    readonly Dictionary<string, double> replicationInterest = new();

    internal void Replicate(string path) => replicatedPaths.Add(path);

    internal bool Remote(string id, string name)
    {
        _ = name;
        return nodes.ContainsKey(id);
    }

    internal void Interest(string id, double radius) => replicationInterest[id] = radius;
}
