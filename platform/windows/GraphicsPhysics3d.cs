namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    readonly record struct Point3(double X, double Y, double Z)
    {
        public static Point3 operator +(Point3 a, Point3 b) => new(a.X + b.X, a.Y + b.Y, a.Z + b.Z);
        public static Point3 operator -(Point3 a, Point3 b) => new(a.X - b.X, a.Y - b.Y, a.Z - b.Z);
        public static Point3 operator *(Point3 a, double s) => new(a.X * s, a.Y * s, a.Z * s);
        internal double Dot(Point3 other) => X * other.X + Y * other.Y + Z * other.Z;
        internal double Length => Math.Sqrt(Dot(this));
    }

    sealed class Body3d
    {
        internal WorldNode Node = null!;
        internal GfxComponent Component = null!;
        internal string Shape = "";
        internal string Motion = "";
        internal Point3 Position, Velocity;
        internal double Width, Height, Depth, Radius, Friction, Bounce;
        internal bool Trigger;
        internal float[]? Mesh;
        internal double InvMass => Motion == "dynamic" ? 1 / Component.PhysicsMass : 0;
        internal double HalfSegment => Shape == "capsule" ? Math.Max(0, Height / 2 - Radius) : 0;
    }

    internal readonly record struct MoveResult3d(double X, double Y, double Z, bool Grounded);
    internal readonly record struct RayHit3d(string Id, double X, double Y, double Z, double Nx, double Ny, double Nz, double Distance);
    readonly record struct Bounds3d(double MinX, double MaxX, double MinY, double MaxY, double MinZ, double MaxZ);
    readonly record struct Contact3d(Body3d A, Body3d B, Point3 Normal, double Penetration)
    {
        internal bool Trigger => A.Trigger || B.Trigger;
    }
    readonly record struct ContactKey3d(string A, string B, bool Trigger);
    List<ContactKey3d> contacts3d = new();

    static GfxComponent NormalizeMesh3d(RawObject source, string type)
    {
        RejectUnknown(source, new[] { "mesh", "enabled" }, type);
        var stored = new GfxComponent { Type = type, Enabled = true };
        if (source.Has("mesh")) stored.MeshPath = ReadTextValue(source.Get("mesh"), "mesh");
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return stored;
    }

    static GfxComponent NormalizePhysics3d(RawObject source, string type)
    {
        if (type is "body3d" or "material3d")
        {
            string[] keys = type == "body3d"
                ? new[] { "motion", "mass", "gravityScale", "freezeRotation", "enabled" }
                : new[] { "friction", "bounce", "enabled" };
            RejectUnknown(source, keys, type);
            var stored = new GfxComponent { Type = type };
            if (source.Has("motion"))
            {
                string motion = ReadTextValue(source.Get("motion"), "motion");
                if (motion is not ("static" or "kinematic" or "dynamic")) throw Fail("motion is invalid.");
                stored.PhysicsMotion = motion;
            }
            if (source.Has("mass")) stored.PhysicsMass = Positive(Finite(source.Get("mass"), "mass"), "mass");
            if (source.Has("gravityScale")) stored.PhysicsGravityScale = Finite(source.Get("gravityScale"), "gravityScale");
            if (source.Has("freezeRotation")) stored.PhysicsFreezeRotation = ReadBool(source.Get("freezeRotation"), "freezeRotation");
            if (source.Has("friction")) stored.PhysicsFriction = Finite(source.Get("friction"), "friction");
            if (source.Has("bounce")) stored.PhysicsBounce = Finite(source.Get("bounce"), "bounce");
            if (stored.PhysicsFriction < 0 || stored.PhysicsFriction > 1) throw Fail("friction must be from 0 through 1.");
            if (stored.PhysicsBounce < 0 || stored.PhysicsBounce > 1) throw Fail("bounce must be from 0 through 1.");
            if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
            return stored;
        }
        string[] fields = type switch
        {
            "box3d" => new[] { "width", "height", "depth", "trigger", "enabled" },
            "sphere3d" => new[] { "radius", "trigger", "enabled" },
            "capsule3d" => new[] { "radius", "height", "trigger", "enabled" },
            _ => new[] { "radius", "height", "step", "slope", "gravity", "enabled" },
        };
        RejectUnknown(source, fields, type);
        var result = new GfxComponent { Type = type };
        if (type == "box3d") { result.PhysicsWidth = 1; result.PhysicsHeight = 1; result.PhysicsDepth = 1; }
        else if (type == "sphere3d") result.PhysicsRadius = 0.5;
        else { result.PhysicsRadius = 0.4; result.PhysicsHeight = 2; }
        if (source.Has("width")) result.PhysicsWidth = Positive(Finite(source.Get("width"), "width"), "width");
        if (source.Has("height")) result.PhysicsHeight = Positive(Finite(source.Get("height"), "height"), "height");
        if (source.Has("depth")) result.PhysicsDepth = Positive(Finite(source.Get("depth"), "depth"), "depth");
        if (source.Has("radius")) result.PhysicsRadius = Positive(Finite(source.Get("radius"), "radius"), "radius");
        if (source.Has("trigger")) result.PhysicsTrigger = ReadBool(source.Get("trigger"), "trigger");
        if (source.Has("step")) result.PhysicsStep = Finite(source.Get("step"), "step");
        if (source.Has("slope")) result.PhysicsSlope = Finite(source.Get("slope"), "slope");
        if (source.Has("gravity")) result.PhysicsGravity = ReadBool(source.Get("gravity"), "gravity");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

    List<Body3d> CollectBodies3d()
    {
        var result = new List<Body3d>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? body = node.Components.FirstOrDefault(part => part.Type == "body3d" && part.Enabled);
            if (body == null) continue;
            GfxComponent? box = node.Components.FirstOrDefault(part => part.Type == "box3d" && part.Enabled);
            GfxComponent? sphere = node.Components.FirstOrDefault(part => part.Type == "sphere3d" && part.Enabled);
            GfxComponent? capsule = node.Components.FirstOrDefault(part => part.Type == "capsule3d" && part.Enabled);
            GfxComponent? mesh3 = node.Components.FirstOrDefault(part => part.Type == "mesh3d" && part.Enabled);
            GfxComponent? terrain = node.Components.FirstOrDefault(part => part.Type == "terrain" && part.Enabled);
            if (box == null && sphere == null && capsule == null && mesh3 == null && terrain == null) continue;
            GfxComponent? material = node.Components.FirstOrDefault(part => part.Type == "material3d" && part.Enabled);
            Pose pose = WorldPose(node);
            double radius = sphere?.PhysicsRadius ?? capsule?.PhysicsRadius ?? 0;
            float[]? mesh = null;
            if (mesh3 != null || terrain != null)
            {
                string meshPath = (mesh3 ?? terrain)!.MeshPath;
                mesh = MeshAsset(meshPath).Vertices;
            }
            result.Add(new Body3d
            {
                Node = node, Component = body, Motion = body.PhysicsMotion,
                Shape = sphere != null ? "sphere" : box != null ? "box" : capsule != null ? "capsule" : "mesh",
                Position = new Point3(pose.X, pose.Y, pose.Z),
                Velocity = new Point3(body.PhysicsVx, body.PhysicsVy, body.PhysicsVz),
                Radius = radius,
                Width = box?.PhysicsWidth ?? radius * 2,
                Height = box?.PhysicsHeight ?? capsule?.PhysicsHeight ?? radius * 2,
                Depth = box?.PhysicsDepth ?? radius * 2,
                Trigger = box?.PhysicsTrigger == true || sphere?.PhysicsTrigger == true || capsule?.PhysicsTrigger == true,
                Friction = material?.PhysicsFriction ?? 0.2, Bounce = material?.PhysicsBounce ?? 0,
                Mesh = mesh,
            });
        }
        return result;
    }

    static Bounds3d BoundsOf3d(Body3d body)
    {
        if (body.Shape == "mesh" && body.Mesh is { Length: >= 3 } mesh)
        {
            double minX = mesh[0], maxX = mesh[0], minY = mesh[1], maxY = mesh[1], minZ = mesh[2], maxZ = mesh[2];
            for (int i = 3; i + 2 < mesh.Length; i += 6)
            {
                minX = Math.Min(minX, mesh[i]); maxX = Math.Max(maxX, mesh[i]);
                minY = Math.Min(minY, mesh[i + 1]); maxY = Math.Max(maxY, mesh[i + 1]);
                minZ = Math.Min(minZ, mesh[i + 2]); maxZ = Math.Max(maxZ, mesh[i + 2]);
            }
            return new Bounds3d(minX, maxX, minY, maxY, minZ, maxZ);
        }
        Point3 p = body.Position;
        return new Bounds3d(p.X - body.Width / 2, p.X + body.Width / 2, p.Y - body.Height / 2, p.Y + body.Height / 2,
            p.Z - body.Depth / 2, p.Z + body.Depth / 2);
    }

    static (double Distance, Point3 Normal)? RayTriangle3d(Point3 origin, Point3 dir, Point3 a, Point3 b, Point3 c)
    {
        Point3 ab = b - a, ac = c - a;
        Point3 p = new(dir.Y * ac.Z - dir.Z * ac.Y, dir.Z * ac.X - dir.X * ac.Z, dir.X * ac.Y - dir.Y * ac.X);
        double det = ab.Dot(p);
        if (Math.Abs(det) < 1e-8) return null;
        double inv = 1 / det;
        Point3 t = origin - a;
        double u = t.Dot(p) * inv;
        if (u < 0 || u > 1) return null;
        Point3 q = new(t.Y * ab.Z - t.Z * ab.Y, t.Z * ab.X - t.X * ab.Z, t.X * ab.Y - t.Y * ab.X);
        double v = dir.Dot(q) * inv;
        if (v < 0 || u + v > 1) return null;
        double distance = ac.Dot(q) * inv;
        if (distance < 0) return null;
        Point3 normal = new(ab.Y * ac.Z - ab.Z * ac.Y, ab.Z * ac.X - ab.X * ac.Z, ab.X * ac.Y - ab.Y * ac.X);
        double length = normal.Length;
        if (length > 0) normal *= 1 / length;
        return (distance, normal);
    }

    static (double Distance, Point3 Normal)? RayMesh3d(Point3 origin, Point3 dir, float[] mesh)
    {
        (double Distance, Point3 Normal)? best = null;
        for (int i = 0; i + 17 < mesh.Length; i += 18)
        {
            var hit = RayTriangle3d(origin, dir,
                new Point3(mesh[i], mesh[i + 1], mesh[i + 2]),
                new Point3(mesh[i + 6], mesh[i + 7], mesh[i + 8]),
                new Point3(mesh[i + 12], mesh[i + 13], mesh[i + 14]));
            if (hit == null || best != null && hit.Value.Distance >= best.Value.Distance) continue;
            best = hit;
        }
        return best;
    }

    static bool OverlapRange3d(double minA, double maxA, double minB, double maxB) => minA < maxB && maxA > minB;

    static MoveResult3d MoveCharacter3d(Pose pose, GfxComponent character, double dx, double dy, double dz, List<Body3d> solids)
    {
        double x = pose.X, y = pose.Y, z = pose.Z, radius = character.PhysicsRadius, half = character.PhysicsHeight / 2;
        double Slide(int axis, double delta)
        {
            double current = axis == 0 ? x : axis == 1 ? y : z;
            if (delta == 0) return current;
            double value = current + delta;
            foreach (Body3d solid in solids)
            {
                Bounds3d b = BoundsOf3d(solid);
                bool overlap = axis == 0
                    ? OverlapRange3d(y - half, y + half, b.MinY, b.MaxY) && OverlapRange3d(z - radius, z + radius, b.MinZ, b.MaxZ)
                    : axis == 1
                        ? OverlapRange3d(x - radius, x + radius, b.MinX, b.MaxX) && OverlapRange3d(z - radius, z + radius, b.MinZ, b.MaxZ)
                        : OverlapRange3d(y - half, y + half, b.MinY, b.MaxY) && OverlapRange3d(x - radius, x + radius, b.MinX, b.MaxX);
                if (!overlap) continue;
                double min = axis == 0 ? b.MinX : axis == 1 ? b.MinY : b.MinZ;
                double max = axis == 0 ? b.MaxX : axis == 1 ? b.MaxY : b.MaxZ;
                double extent = axis == 1 ? half : radius;
                if (delta > 0 && current + extent <= max + 1e-6) value = Math.Min(value, min - extent);
                if (delta < 0 && current - extent >= min - 1e-6) value = Math.Max(value, max + extent);
            }
            return value;
        }
        double SlideHorizontal(int axis, double delta)
        {
            double current = axis == 0 ? x : z;
            double limited = Slide(axis, delta);
            if (delta == 0 || Math.Abs(limited - (current + delta)) < 1e-8 ||
                character.PhysicsStep <= 0 || character.PhysicsSlope < 0) return limited;
            double rise = 0;
            foreach (Body3d solid in solids)
            {
                Bounds3d b = BoundsOf3d(solid);
                bool cross = axis == 0
                    ? OverlapRange3d(z - radius, z + radius, b.MinZ, b.MaxZ)
                    : OverlapRange3d(x - radius, x + radius, b.MinX, b.MaxX);
                if (!cross || !OverlapRange3d(y - half, y + half, b.MinY, b.MaxY)) continue;
                double face = axis == 0 ? (delta > 0 ? b.MinX : b.MaxX) : (delta > 0 ? b.MinZ : b.MaxZ);
                double hit = face + (delta > 0 ? -radius : radius);
                if (Math.Abs(hit - limited) > 1e-7) continue;
                double climb = b.MaxY - (y - half);
                if (climb > 0) rise = Math.Max(rise, climb);
            }
            if (!(rise > 0) || rise > character.PhysicsStep + 1e-6) return limited;
            foreach (Body3d solid in solids)
            {
                Bounds3d b = BoundsOf3d(solid);
                if (OverlapRange3d(x - radius, x + radius, b.MinX, b.MaxX) &&
                    OverlapRange3d(z - radius, z + radius, b.MinZ, b.MaxZ) &&
                    y + half <= b.MinY && y + half + rise > b.MinY) return limited;
            }
            y += rise;
            double stepped = Slide(axis, delta);
            if (Math.Abs(stepped - current) > Math.Abs(limited - current) + 1e-8) return stepped;
            y -= rise;
            return limited;
        }
        x = SlideHorizontal(0, dx);
        z = SlideHorizontal(2, dz);
        double nextY = Slide(1, dy);
        bool grounded = dy < 0 && nextY > y + dy - 1e-6 && nextY != y + dy;
        return new MoveResult3d(x, nextY, z, grounded);
    }

    internal MoveResult3d Move3d(string id, double dx, double dy, double dz)
    {
        WorldNode node = NodeOrThrow(id, "move3d");
        GfxComponent? character = node.Components.FirstOrDefault(part => part.Type == "character3d" && part.Enabled);
        if (character == null) throw Fail($"Graphics object '{id}' has no character3d.");
        FiniteNumber(dx, "dx"); FiniteNumber(dy, "dy"); FiniteNumber(dz, "dz");
        var solids = CollectBodies3d().Where(body => body.Node.Id != id && body.Motion != "dynamic" && !body.Trigger).ToList();
        MoveResult3d result = MoveCharacter3d(WorldPose(node), character, dx, dy, dz, solids);
        if (node.ParentId.Length == 0) { node.Pose.X = result.X; node.Pose.Y = result.Y; node.Pose.Z = result.Z; }
        return result;
    }

    internal void SetVelocity3d(string id, double vx, double vy, double vz)
    {
        WorldNode node = NodeOrThrow(id, "velocity3d");
        GfxComponent? body = node.Components.FirstOrDefault(part => part.Type == "body3d");
        if (body == null) throw Fail($"Graphics object '{id}' has no body3d.");
        FiniteNumber(vx, "vx"); FiniteNumber(vy, "vy"); FiniteNumber(vz, "vz");
        body.PhysicsVx = vx; body.PhysicsVy = vy; body.PhysicsVz = vz;
    }

    internal (double X, double Y, double Z, double Vx, double Vy, double Vz) BodyState3d(string id)
    {
        WorldNode node = NodeOrThrow(id, "body3d");
        GfxComponent? body = node.Components.FirstOrDefault(part => part.Type == "body3d");
        if (body == null) throw Fail($"Graphics object '{id}' has no body3d.");
        return (node.Pose.X, node.Pose.Y, node.Pose.Z, body.PhysicsVx, body.PhysicsVy, body.PhysicsVz);
    }

    void StepCharacters3d(double dt)
    {
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node) || node.ParentId.Length != 0) continue;
            GfxComponent? character = node.Components.FirstOrDefault(part => part.Type == "character3d" && part.Enabled && part.PhysicsGravity);
            if (character == null) continue;
            character.PhysicsFall -= 9.81 * dt;
            var solids = CollectBodies3d().Where(body => body.Node.Id != id && body.Motion != "dynamic" && !body.Trigger).ToList();
            MoveResult3d moved = MoveCharacter3d(WorldPose(node), character, 0, character.PhysicsFall * dt, 0, solids);
            node.Pose.X = moved.X; node.Pose.Y = moved.Y; node.Pose.Z = moved.Z;
            if (moved.Grounded) character.PhysicsFall = 0;
        }
    }

    static (double Distance, Point3 Normal)? RaySphere3d(Point3 origin, Point3 direction, Point3 center, double radius)
    {
        Point3 offset = origin - center;
        double b = offset.Dot(direction), c = offset.Dot(offset) - radius * radius, disc = b * b - c;
        if (disc < 0) return null;
        double root = Math.Sqrt(disc), distance = -b - root >= 0 ? -b - root : -b + root;
        if (distance < 0) return null;
        return (distance, (origin + direction * distance - center) * (1 / radius));
    }

    static (double Distance, Point3 Normal)? RayBounds3d(Point3 origin, Point3 direction, Bounds3d bounds)
    {
        double near = 0, far = double.PositiveInfinity;
        Point3 normal = new(0, 0, 0);
        for (int axis = 0; axis < 3; axis++)
        {
            double o = axis == 0 ? origin.X : axis == 1 ? origin.Y : origin.Z;
            double d = axis == 0 ? direction.X : axis == 1 ? direction.Y : direction.Z;
            double min = axis == 0 ? bounds.MinX : axis == 1 ? bounds.MinY : bounds.MinZ;
            double max = axis == 0 ? bounds.MaxX : axis == 1 ? bounds.MaxY : bounds.MaxZ;
            if (Math.Abs(d) < 1e-12) { if (o < min || o > max) return null; continue; }
            double t1 = (min - o) / d, t2 = (max - o) / d, sign = d > 0 ? -1 : 1;
            if (t1 > t2) (t1, t2) = (t2, t1);
            if (t1 > near)
            {
                near = t1;
                normal = axis == 0 ? new Point3(sign, 0, 0) : axis == 1 ? new Point3(0, sign, 0) : new Point3(0, 0, sign);
            }
            far = Math.Min(far, t2);
            if (near > far) return null;
        }
        return far < 0 ? null : (near, normal);
    }

    static (double Distance, Point3 Normal)? RayCapsule3d(Point3 origin, Point3 direction, Body3d body)
    {
        Point3 center = body.Position;
        double half = body.HalfSegment, radius = body.Radius;
        if (half == 0) return RaySphere3d(origin, direction, center, radius);
        (double Distance, Point3 Normal)? best = null;
        void Keep((double Distance, Point3 Normal)? hit)
        {
            if (hit != null && (best == null || hit.Value.Distance < best.Value.Distance)) best = hit;
        }
        double ox = origin.X - center.X, oz = origin.Z - center.Z;
        double a = direction.X * direction.X + direction.Z * direction.Z;
        if (a > 1e-16)
        {
            double b = ox * direction.X + oz * direction.Z, c = ox * ox + oz * oz - radius * radius;
            double disc = b * b - a * c;
            if (disc >= 0)
            {
                double root = Math.Sqrt(disc);
                foreach (double t in new[] { (-b - root) / a, (-b + root) / a })
                {
                    if (t < 0) continue;
                    double y = origin.Y + direction.Y * t;
                    if (y < center.Y - half || y > center.Y + half) continue;
                    Keep((t, new Point3((ox + direction.X * t) / radius, 0, (oz + direction.Z * t) / radius)));
                }
            }
        }
        foreach (double sign in new[] { -1d, 1d })
        {
            Point3 cap = center + new Point3(0, sign * half, 0);
            Point3 offset = origin - cap;
            double b = offset.Dot(direction), c = offset.Dot(offset) - radius * radius, disc = b * b - c;
            if (disc < 0) continue;
            double root = Math.Sqrt(disc);
            foreach (double distance in new[] { -b - root, -b + root })
            {
                if (distance < 0 || (origin.Y + direction.Y * distance - cap.Y) * sign < 0) continue;
                Keep((distance, (origin + direction * distance - cap) * (1 / radius)));
            }
        }
        return best;
    }

    internal RayHit3d? Raycast3d(double x, double y, double z, double dx, double dy, double dz, uint mask)
    {
        FiniteNumber(x, "origin.x"); FiniteNumber(y, "origin.y"); FiniteNumber(z, "origin.z");
        FiniteNumber(dx, "direction.x"); FiniteNumber(dy, "direction.y"); FiniteNumber(dz, "direction.z");
        double scale = Math.Max(Math.Abs(dx), Math.Max(Math.Abs(dy), Math.Abs(dz)));
        if (!(scale > 0)) return null;
        Point3 dir = new(dx / scale, dy / scale, dz / scale);
        dir *= 1 / dir.Length;
        Point3 origin = new(x, y, z);
        RayHit3d? best = null;
        foreach (Body3d body in CollectBodies3d())
        {
            if ((mask & (1u << body.Node.Layer)) == 0) continue;
            var hit = body.Shape == "sphere" ? RaySphere3d(origin, dir, body.Position, body.Radius)
                : body.Shape == "capsule" ? RayCapsule3d(origin, dir, body)
                : body.Shape == "mesh" ? (body.Mesh != null ? RayMesh3d(origin, dir, body.Mesh) : null)
                : RayBounds3d(origin, dir, BoundsOf3d(body));
            if (hit == null || best != null && hit.Value.Distance >= best.Value.Distance) continue;
            Point3 point = origin + dir * hit.Value.Distance, normal = hit.Value.Normal;
            best = new RayHit3d(body.Node.Id, point.X, point.Y, point.Z, normal.X, normal.Y, normal.Z, hit.Value.Distance);
        }
        return best;
    }

    static Contact3d? ContactOf3d(Body3d a, Body3d b)
    {
        if (a.Shape == "box" && b.Shape == "box")
        {
            double dx = b.Position.X - a.Position.X, dy = b.Position.Y - a.Position.Y, dz = b.Position.Z - a.Position.Z;
            double ox = (a.Width + b.Width) / 2 - Math.Abs(dx);
            double oy = (a.Height + b.Height) / 2 - Math.Abs(dy);
            double oz = (a.Depth + b.Depth) / 2 - Math.Abs(dz);
            if (ox <= 0 || oy <= 0 || oz <= 0) return null;
            double penetration = Math.Min(ox, Math.Min(oy, oz));
            Point3 normal = penetration == ox ? new Point3(dx >= 0 ? 1 : -1, 0, 0)
                : penetration == oy ? new Point3(0, dy >= 0 ? 1 : -1, 0) : new Point3(0, 0, dz >= 0 ? 1 : -1);
            return new Contact3d(a, b, normal, penetration);
        }
        if (a.Shape != "box" && b.Shape != "box")
        {
            double aMin = a.Position.Y - a.HalfSegment, aMax = a.Position.Y + a.HalfSegment;
            double bMin = b.Position.Y - b.HalfSegment, bMax = b.Position.Y + b.HalfSegment;
            double ay, by;
            if (aMax < bMin) { ay = aMax; by = bMin; }
            else if (bMax < aMin) { ay = aMin; by = bMax; }
            else { ay = by = (Math.Max(aMin, bMin) + Math.Min(aMax, bMax)) / 2; }
            Point3 delta = new(b.Position.X - a.Position.X, by - ay, b.Position.Z - a.Position.Z);
            double distance = delta.Length, radius = a.Radius + b.Radius;
            if (distance >= radius) return null;
            return new Contact3d(a, b, distance < 1e-8 ? new Point3(1, 0, 0) : delta * (1 / distance), radius - distance);
        }
        Body3d rounded = a.Shape == "box" ? b : a, box = a.Shape == "box" ? a : b;
        Bounds3d bounds = BoundsOf3d(box);
        double low = rounded.Position.Y - rounded.HalfSegment, high = rounded.Position.Y + rounded.HalfSegment;
        double segmentY, boxY;
        if (high < bounds.MinY) { segmentY = high; boxY = bounds.MinY; }
        else if (low > bounds.MaxY) { segmentY = low; boxY = bounds.MaxY; }
        else
        {
            segmentY = boxY = Math.Clamp(rounded.Position.Y, Math.Max(low, bounds.MinY), Math.Min(high, bounds.MaxY));
        }
        Point3 segment = new(rounded.Position.X, segmentY, rounded.Position.Z);
        Point3 closest = new(Math.Clamp(segment.X, bounds.MinX, bounds.MaxX), boxY, Math.Clamp(segment.Z, bounds.MinZ, bounds.MaxZ));
        Point3 toward = closest - segment;
        double length = toward.Length, penetration2;
        Point3 normal2;
        if (length > 1e-8)
        {
            if (length >= rounded.Radius) return null;
            normal2 = toward * (1 / length);
            penetration2 = rounded.Radius - length;
        }
        else
        {
            double[] distances = {
                rounded.Position.X - bounds.MinX + rounded.Radius, bounds.MaxX - rounded.Position.X + rounded.Radius,
                high - bounds.MinY + rounded.Radius, bounds.MaxY - low + rounded.Radius,
                rounded.Position.Z - bounds.MinZ + rounded.Radius, bounds.MaxZ - rounded.Position.Z + rounded.Radius,
            };
            int face = 0;
            for (int i = 1; i < distances.Length; i++) if (distances[i] < distances[face]) face = i;
            penetration2 = distances[face];
            normal2 = face switch
            {
                0 => new Point3(1, 0, 0), 1 => new Point3(-1, 0, 0),
                2 => new Point3(0, 1, 0), 3 => new Point3(0, -1, 0),
                4 => new Point3(0, 0, 1), _ => new Point3(0, 0, -1),
            };
        }
        return new Contact3d(a, b, a == rounded ? normal2 : normal2 * -1, penetration2);
    }

    static List<Contact3d> ContactsOf3d(List<Body3d> bodies)
    {
        var sorted = bodies.OrderBy(body => body.Node.Id, StringComparer.Ordinal).ToList();
        var result = new List<Contact3d>();
        for (int i = 0; i < sorted.Count; i++)
        for (int j = i + 1; j < sorted.Count; j++)
        {
            Body3d a = sorted[i], b = sorted[j];
            if (a.Motion != "dynamic" && b.Motion != "dynamic" && !a.Trigger && !b.Trigger) continue;
            Contact3d? hit = ContactOf3d(a, b);
            if (hit != null) result.Add(hit.Value);
        }
        return result;
    }

    static void ResolveVelocity3d(Contact3d contact)
    {
        if (contact.Trigger) return;
        Body3d a = contact.A, b = contact.B;
        double total = a.InvMass + b.InvMass;
        if (!(total > 0)) return;
        Point3 relative = b.Velocity - a.Velocity;
        double speed = relative.Dot(contact.Normal);
        if (speed >= 0) return;
        double impulse = -(1 + Math.Max(a.Bounce, b.Bounce)) * speed / total;
        Point3 normalImpulse = contact.Normal * impulse;
        a.Velocity -= normalImpulse * a.InvMass;
        b.Velocity += normalImpulse * b.InvMass;
        Point3 tangent = relative - contact.Normal * speed;
        double length = tangent.Length;
        if (length <= 1e-8) return;
        double friction = Math.Min(length / total, (a.Friction + b.Friction) / 2 * impulse);
        Point3 frictionImpulse = tangent * (-friction / length);
        a.Velocity -= frictionImpulse * a.InvMass;
        b.Velocity += frictionImpulse * b.InvMass;
    }

    void StepPhysics3d(double dt)
    {
        List<Body3d> bodies = CollectBodies3d();
        foreach (Body3d body in bodies)
        {
            if (body.Motion != "dynamic") continue;
            body.Velocity += new Point3(0, -9.81 * body.Component.PhysicsGravityScale * dt, 0);
            body.Position += body.Velocity * dt;
        }
        var observed = new HashSet<ContactKey3d>();
        void Observe(IEnumerable<Contact3d> contacts)
        {
            foreach (Contact3d contact in contacts)
                observed.Add(new ContactKey3d(contact.A.Node.Id, contact.B.Node.Id, contact.Trigger));
        }
        Observe(ContactsOf3d(bodies));
        for (int i = 0; i < 8; i++) foreach (Contact3d contact in ContactsOf3d(bodies)) ResolveVelocity3d(contact);
        for (int i = 0; i < 3; i++)
        foreach (Contact3d contact in ContactsOf3d(bodies))
        {
            if (contact.Trigger) continue;
            double total = contact.A.InvMass + contact.B.InvMass;
            if (!(total > 0)) continue;
            Point3 correction = contact.Normal * (contact.Penetration / total);
            contact.A.Position -= correction * contact.A.InvMass;
            contact.B.Position += correction * contact.B.InvMass;
        }
        Observe(ContactsOf3d(bodies));
        foreach (Body3d body in bodies)
        {
            if (body.Node.ParentId.Length != 0) continue;
            body.Node.Pose.X = body.Position.X; body.Node.Pose.Y = body.Position.Y; body.Node.Pose.Z = body.Position.Z;
            body.Component.PhysicsVx = body.Velocity.X; body.Component.PhysicsVy = body.Velocity.Y; body.Component.PhysicsVz = body.Velocity.Z;
        }
        var next = observed.OrderBy(key => key.A, StringComparer.Ordinal).ThenBy(key => key.B, StringComparer.Ordinal).ToList();
        foreach (ContactKey3d key in next)
        {
            if (contacts3d.Contains(key)) continue;
            string type = key.Trigger ? "onTriggerEnter" : "onCollisionEnter";
            QueueContact2d(key.A, key.B, type, dt); QueueContact2d(key.B, key.A, type, dt);
        }
        foreach (ContactKey3d key in contacts3d)
        {
            if (observed.Contains(key)) continue;
            string type = key.Trigger ? "onTriggerExit" : "onCollisionExit";
            QueueContact2d(key.A, key.B, type, dt); QueueContact2d(key.B, key.A, type, dt);
        }
        contacts3d = next;
    }
}
