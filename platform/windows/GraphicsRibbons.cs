namespace Marino.Windows;

readonly record struct RibbonPoint(double X, double Y, double Z, double Age = 0);

sealed partial class GraphicsWorld
{
    static GfxComponent NormalizeRibbon(RawObject source, string type)
    {
        RejectUnknown(source, type == "line"
            ? new[] { "points", "width", "color", "enabled" }
            : new[] { "length", "width", "color", "time", "enabled" }, type);
        var result = new GfxComponent { Type = type, RibbonWidth = type == "line" ? 2 : 4 };
        if (source.Has("width")) result.RibbonWidth = Positive(Finite(source.Get("width"), "width"), "width");
        if (source.Has("color")) result.Color = HexColor(source.Get("color"));
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        if (type == "trail")
        {
            if (source.Has("length")) result.RibbonLength = ReadWhole(source.Get("length"), "length");
            if (result.RibbonLength <= 0) throw Fail("length must be greater than 0.");
            if (source.Has("time")) result.RibbonTime = Positive(Finite(source.Get("time"), "time"), "time");
        }
        else
        {
            if (!source.Has("points") || source.Get("points") is not RawArray points || points.Items.Count < 2)
                throw Fail("line needs at least two points.");
            foreach (RawValue value in points.Items)
            {
                if (value is not RawObject point) throw Fail("a line point must be an object.");
                double Read(string name) => point.Has(name) ? Finite(point.Get(name), name) : 0;
                result.RibbonPoints.Add(new RibbonPoint(Read("x"), Read("y"), Read("z")));
            }
        }
        return result;
    }

    void StepTrails()
    {
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? trail = node.Components.FirstOrDefault(part => part.Type == "trail" && part.Enabled);
            if (trail == null) continue;
            for (int i = 0; i < trail.RibbonSamples.Count; i++)
                trail.RibbonSamples[i] = trail.RibbonSamples[i] with { Age = trail.RibbonSamples[i].Age + FrameDt };
            trail.RibbonSamples.RemoveAll(point => point.Age > trail.RibbonTime);
            Pose pose = WorldPose(node);
            trail.RibbonSamples.Add(new RibbonPoint(pose.X, pose.Y, pose.Z));
            if (trail.RibbonSamples.Count > trail.RibbonLength)
                trail.RibbonSamples.RemoveRange(0, trail.RibbonSamples.Count - trail.RibbonLength);
        }
    }

    static IEnumerable<VisualSnapshot> RibbonVisuals(
        string id, GfxComponent ribbon, Pose pose, CameraState camera)
    {
        List<RibbonPoint> points = ribbon.Type == "trail" ? ribbon.RibbonSamples : ribbon.RibbonPoints.Select(point =>
        {
            var turned = RotateEuler(point.X * pose.ScaleX, point.Y * pose.ScaleY, point.Z * pose.ScaleZ,
                pose.RotationX, pose.RotationY, pose.RotationZ);
            return new RibbonPoint(pose.X + turned.X, pose.Y + turned.Y, pose.Z + turned.Z);
        }).ToList();
        points = points.Where((point, index) => index == 0 ||
            Math.Abs(point.X - points[index - 1].X) + Math.Abs(point.Y - points[index - 1].Y) +
            Math.Abs(point.Z - points[index - 1].Z) >= 1e-12).ToList();
        var sides = new List<CanvasVector>();
        static double Length(CanvasVector vector) =>
            Math.Sqrt(vector.X * vector.X + vector.Y * vector.Y + vector.Z * vector.Z);
        for (int i = 0; i + 1 < points.Count; i++)
        {
            RibbonPoint a = points[i], b = points[i + 1];
            double dx = b.X - a.X, dy = b.Y - a.Y, dz = b.Z - a.Z;
            double vx = camera.Projection == "orthographic" ? camera.X - camera.TargetX : camera.X - (a.X + b.X) / 2;
            double vy = camera.Projection == "orthographic" ? camera.Y - camera.TargetY : camera.Y - (a.Y + b.Y) / 2;
            double vz = camera.Projection == "orthographic" ? camera.Z - camera.TargetZ : camera.Z - (a.Z + b.Z) / 2;
            var side = new CanvasVector(dy * vz - dz * vy, dz * vx - dx * vz, dx * vy - dy * vx);
            double length = Length(side);
            sides.Add(length < 1e-12 ? new CanvasVector() : side * (1 / length));
        }
        CanvasVector Join(int index, CanvasVector side)
        {
            CanvasVector other = index > 0 && sides[index - 1] != new CanvasVector()
                ? sides[index - 1] : side;
            CanvasVector next = index < sides.Count && sides[index] != new CanvasVector()
                ? sides[index] : side;
            CanvasVector sum = other + next;
            double sumLength = Length(sum);
            if (sumLength < 1e-12) return side * ribbon.RibbonWidth;
            CanvasVector unit = sum * (1 / sumLength);
            double dot = unit.X * side.X + unit.Y * side.Y + unit.Z * side.Z;
            return unit * (ribbon.RibbonWidth / Math.Max(0.25, dot));
        }
        for (int i = 0; i < sides.Count; i++)
        {
            CanvasVector side = sides[i];
            if (side == new CanvasVector()) continue;
            RibbonPoint a = points[i], b = points[i + 1];
            CanvasVector startDown = Join(i, side), endDown = Join(i + 1, side);
            var start = new CanvasVector(a.X, a.Y, a.Z) - startDown * 0.5;
            var end = new CanvasVector(b.X, b.Y, b.Z) - endDown * 0.5;
            CanvasVector right = end - start;
            yield return new VisualSnapshot
            {
                Id = $"{id}#{ribbon.Type}{i}", Plane = true, Space = "world", Color = ribbon.Color,
                X = start.X, Y = start.Y, Z = start.Z,
                RightX = right.X, RightY = right.Y, RightZ = right.Z,
                DownX = startDown.X, DownY = startDown.Y, DownZ = startDown.Z,
                HasEndDown = true, EndDownX = endDown.X, EndDownY = endDown.Y, EndDownZ = endDown.Z,
                Width = Length(right), Height = ribbon.RibbonWidth,
            };
        }
    }
}
