namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    static GfxComponent NormalizePhysics2d(RawObject source, string type)
    {
        string[] fields = type switch
        {
            "body2d" => new[] { "motion", "mass", "gravityScale", "freezeRotation", "enabled" },
            "box2d" => new[] { "width", "height", "trigger", "enabled" },
            "circle2d" => new[] { "radius", "trigger", "enabled" },
            "material2d" => new[] { "friction", "bounce", "enabled" },
            "distance2d" => new[] { "other", "min", "max", "enabled" },
            "hinge2d" => new[] { "other", "anchorX", "anchorY", "lower", "upper", "enabled" },
            _ => new[] { "radius", "height", "step", "slope", "enabled" },
        };
        RejectUnknown(source, fields, type);
        var result = new GfxComponent { Type = type };
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        if (type == "body2d")
        {
            if (source.Has("motion"))
            {
                string motion = ReadTextValue(source.Get("motion"), "motion");
                if (motion is not ("static" or "kinematic" or "dynamic")) throw Fail("motion is invalid.");
                result.PhysicsMotion = motion;
            }
            if (source.Has("mass")) result.PhysicsMass = Positive(Finite(source.Get("mass"), "mass"), "mass");
            if (source.Has("gravityScale")) result.PhysicsGravityScale = Finite(source.Get("gravityScale"), "gravityScale");
            if (source.Has("freezeRotation")) result.PhysicsFreezeRotation = ReadBool(source.Get("freezeRotation"), "freezeRotation");
        }
        else if (type == "material2d")
        {
            if (source.Has("friction")) result.PhysicsFriction = Finite(source.Get("friction"), "friction");
            if (source.Has("bounce")) result.PhysicsBounce = Finite(source.Get("bounce"), "bounce");
            if (result.PhysicsFriction < 0 || result.PhysicsFriction > 1) throw Fail("friction must be from 0 through 1.");
            if (result.PhysicsBounce < 0 || result.PhysicsBounce > 1) throw Fail("bounce must be from 0 through 1.");
        }
        else if (type is "distance2d" or "hinge2d")
        {
            if (source.Has("other")) result.JointOther = ReadTextValue(source.Get("other"), "other");
            if (source.Has("min")) result.JointMin = Finite(source.Get("min"), "min");
            if (source.Has("max")) result.JointMax = Finite(source.Get("max"), "max");
            if (source.Has("anchorX")) result.JointAnchorX = Finite(source.Get("anchorX"), "anchorX");
            if (source.Has("anchorY")) result.JointAnchorY = Finite(source.Get("anchorY"), "anchorY");
            if (source.Has("lower")) result.JointLower = Finite(source.Get("lower"), "lower");
            if (source.Has("upper")) result.JointUpper = Finite(source.Get("upper"), "upper");
        }
        else
        {
            if (type == "character2d")
            {
                result.PhysicsRadius = 0.5;
                result.PhysicsHeight = 1;
            }
            if (source.Has("width")) result.PhysicsWidth = Positive(Finite(source.Get("width"), "width"), "width");
            if (source.Has("height")) result.PhysicsHeight = Positive(Finite(source.Get("height"), "height"), "height");
            if (source.Has("radius")) result.PhysicsRadius = Positive(Finite(source.Get("radius"), "radius"), "radius");
            if (source.Has("trigger")) result.PhysicsTrigger = ReadBool(source.Get("trigger"), "trigger");
            if (source.Has("step")) result.PhysicsStep = Finite(source.Get("step"), "step");
            if (source.Has("slope")) result.PhysicsSlope = Finite(source.Get("slope"), "slope");
        }
        return result;
    }

    static void FillPhysicsShapes(WorldNode node)
    {
        if (node.Components.Any(component => component.Type == "body2d") &&
            node.Components.Any(component => component.Type == "body3d"))
            throw Fail($"Node '{node.Id}' has both body2d and body3d.");
        if (!node.Components.Any(component => component.Type == "body2d")) return;
        GfxComponent? box = node.Components.FirstOrDefault(component => component.Type == "box2d");
        GfxComponent? circle = node.Components.FirstOrDefault(component => component.Type == "circle2d");
        if (box == null && circle == null) throw Fail($"body2d '{node.Id}' requires a box2d or circle2d.");
        GfxComponent? sprite = node.Components.FirstOrDefault(component => component.Type == "sprite");
        if (box != null)
        {
            if (double.IsNaN(box.PhysicsWidth)) box.PhysicsWidth = sprite?.Width ?? 1;
            if (double.IsNaN(box.PhysicsHeight)) box.PhysicsHeight = sprite?.Height ?? 1;
        }
        if (circle != null && double.IsNaN(circle.PhysicsRadius))
        {
            circle.PhysicsRadius = sprite == null ? 0.5 : Math.Max(sprite.Width, sprite.Height) / 2;
        }
    }

    readonly record struct Solid2d(double MinX, double MaxX, double MinY, double MaxY);
    internal readonly record struct CharacterMove2d(double X, double Y, bool Grounded);
    internal readonly record struct RayHit2d(string Id, double X, double Y, double Nx, double Ny, double Distance);
    readonly record struct QueryBody2d(string Id, int Layer, double X, double Y, double Radius, double Width, double Height, bool Circle);

    IEnumerable<QueryBody2d> QueryBodies2d(uint mask)
    {
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node) || (mask & (1u << node.Layer)) == 0) continue;
            if (!node.Components.Any(part => part.Type == "body2d" && part.Enabled)) continue;
            GfxComponent? circle = node.Components.FirstOrDefault(part => part.Type == "circle2d" && part.Enabled);
            GfxComponent? box = node.Components.FirstOrDefault(part => part.Type == "box2d" && part.Enabled);
            if (circle == null && box == null) continue;
            Pose pose = WorldPose(node);
            yield return new QueryBody2d(id, node.Layer, pose.X, pose.Y, circle?.PhysicsRadius ?? 0,
                box?.PhysicsWidth ?? 0, box?.PhysicsHeight ?? 0, circle != null);
        }
    }

    internal RayHit2d? Raycast2d(double x, double y, double dx, double dy, uint mask)
    {
        FiniteNumber(x, "x");
        FiniteNumber(y, "y");
        FiniteNumber(dx, "dx");
        FiniteNumber(dy, "dy");
        double scale = Math.Max(Math.Abs(dx), Math.Abs(dy));
        if (!(scale > 0)) return null;
        dx /= scale;
        dy /= scale;
        double length = Math.Sqrt(dx * dx + dy * dy);
        dx /= length;
        dy /= length;
        RayHit2d? best = null;
        foreach (QueryBody2d body in QueryBodies2d(mask))
        {
            double distance, nx, ny;
            if (body.Circle)
            {
                double fx = body.X - x, fy = body.Y - y;
                double closest = fx * dx + fy * dy;
                double distanceSquared = fx * fx + fy * fy - closest * closest;
                double radiusSquared = body.Radius * body.Radius;
                if (distanceSquared > radiusSquared) continue;
                double offset = Math.Sqrt(radiusSquared - distanceSquared);
                distance = closest - offset >= 0 ? closest - offset : closest + offset;
                if (!(distance >= 0)) continue;
                nx = (x + dx * distance - body.X) / body.Radius;
                ny = (y + dy * distance - body.Y) / body.Radius;
            }
            else
            {
                double tMin = 0, tMax = double.PositiveInfinity;
                nx = 0;
                ny = 0;
                bool missed = false;
                for (int axis = 0; axis < 2; axis++)
                {
                    double origin = axis == 0 ? x : y, direction = axis == 0 ? dx : dy;
                    double center = axis == 0 ? body.X : body.Y;
                    double half = (axis == 0 ? body.Width : body.Height) / 2;
                    double min = center - half, max = center + half;
                    if (Math.Abs(direction) < 1e-12)
                    {
                        if (origin < min || origin > max) { missed = true; break; }
                        continue;
                    }
                    double t1 = (min - origin) / direction, t2 = (max - origin) / direction;
                    double normal = direction > 0 ? -1 : 1;
                    if (t1 > t2) (t1, t2) = (t2, t1);
                    if (t1 > tMin) { tMin = t1; nx = axis == 0 ? normal : 0; ny = axis == 1 ? normal : 0; }
                    tMax = Math.Min(tMax, t2);
                    if (tMin > tMax) { missed = true; break; }
                }
                if (missed || !double.IsFinite(tMin)) continue;
                distance = tMin;
            }
            if (best == null || distance < best.Value.Distance)
                best = new RayHit2d(body.Id, x + dx * distance, y + dy * distance, nx, ny, distance);
        }
        return best;
    }

    internal List<string> Overlap2d(double x, double y, double radius, uint mask)
    {
        FiniteNumber(x, "x");
        FiniteNumber(y, "y");
        FiniteNumber(radius, "radius");
        var result = new List<string>();
        foreach (QueryBody2d body in QueryBodies2d(mask))
        {
            bool overlaps;
            if (body.Circle)
                overlaps = Math.Sqrt(Math.Pow(x - body.X, 2) + Math.Pow(y - body.Y, 2)) < radius + body.Radius;
            else
            {
                double minX = body.X - body.Width / 2, maxX = body.X + body.Width / 2;
                double minY = body.Y - body.Height / 2, maxY = body.Y + body.Height / 2;
                bool inside = x > minX && x < maxX && y > minY && y < maxY;
                double px = Math.Max(minX, Math.Min(x, maxX)), py = Math.Max(minY, Math.Min(y, maxY));
                overlaps = inside || Math.Sqrt(Math.Pow(x - px, 2) + Math.Pow(y - py, 2)) < radius;
            }
            if (overlaps) result.Add(body.Id);
        }
        result.Sort(StringComparer.Ordinal);
        return result;
    }

    internal CharacterMove2d Move2d(string id, double dx, double dy)
    {
        WorldNode node = NodeOrThrow(id, "move2d");
        GfxComponent? character = node.Components.FirstOrDefault(part => part.Type == "character2d" && part.Enabled);
        if (character == null) throw Fail($"Graphics object '{id}' has no character2d.");
        FiniteNumber(dx, "dx");
        FiniteNumber(dy, "dy");
        var solids = new List<Solid2d>();
        foreach (string otherId in order)
        {
            WorldNode other = nodes[otherId];
            if (other.Id == id || other.Removing || !Active(other)) continue;
            GfxComponent? body = other.Components.FirstOrDefault(part => part.Type == "body2d" && part.Enabled);
            if (body == null) continue;
            bool isCharacter = other.Components.Any(part => part.Type == "character2d" && part.Enabled);
            if (!isCharacter && body.PhysicsMotion == "dynamic") continue;
            GfxComponent? box = other.Components.FirstOrDefault(part => part.Type == "box2d" && part.Enabled);
            GfxComponent? circle = other.Components.FirstOrDefault(part => part.Type == "circle2d" && part.Enabled);
            if (box == null && circle == null || box?.PhysicsTrigger == true || circle?.PhysicsTrigger == true) continue;
            Pose pose = WorldPose(other);
            double halfWidth = circle != null ? circle.PhysicsRadius : box!.PhysicsWidth / 2;
            double halfHeight = circle != null ? circle.PhysicsRadius : box!.PhysicsHeight / 2;
            solids.Add(new Solid2d(pose.X - halfWidth, pose.X + halfWidth, pose.Y - halfHeight, pose.Y + halfHeight));
        }
        foreach (TileBox tile in CollectTileBoxes())
        {
            if (tile.Node.Id == id) continue;
            solids.Add(new Solid2d(tile.X - tile.Width / 2, tile.X + tile.Width / 2,
                tile.Y - tile.Height / 2, tile.Y + tile.Height / 2));
        }

        Pose start = WorldPose(node);
        double x = start.X, y = start.Y;
        double radius = character.PhysicsRadius, height = character.PhysicsHeight;
        if (dx != 0)
        {
            double limit = x + dx, rise = 0;
            foreach (Solid2d solid in solids)
            {
                double feet = y - height / 2, top = y + height / 2;
                if (!(feet < solid.MaxY && top > solid.MinY)) continue;
                bool right = dx > 0 && x + radius <= solid.MaxX + 1e-6 && x < solid.MinX;
                bool left = dx < 0 && x - radius >= solid.MinX - 1e-6 && x > solid.MaxX;
                if (!right && !left) continue;
                double hit = right ? solid.MinX - radius : solid.MaxX + radius;
                double climb = solid.MaxY - feet;
                if (climb > 0 && climb <= character.PhysicsStep + 1e-6 && solid.MaxY < top && character.PhysicsSlope >= 0)
                {
                    if (right ? hit < x + dx : hit > x + dx) rise = Math.Max(rise, climb);
                }
                else if (right ? hit < limit : hit > limit) limit = hit;
            }
            if (rise > 0 && Math.Abs(limit - (x + dx)) < 1e-8) y += rise;
            x = limit;
        }
        if (dy != 0)
        {
            double limit = y + dy;
            foreach (Solid2d solid in solids)
            {
                if (!(x - radius < solid.MaxX && x + radius > solid.MinX)) continue;
                double feet = y - height / 2;
                if (dy > 0 && feet + height <= solid.MaxY && y < solid.MinY)
                    limit = Math.Min(limit, solid.MinY - height / 2);
                else if (dy < 0 && feet >= solid.MinY && y > solid.MaxY)
                    limit = Math.Max(limit, solid.MaxY + height / 2);
            }
            y = limit;
        }
        bool grounded = solids.Any(solid => x - radius < solid.MaxX && x + radius > solid.MinX
            && y - height / 2 - solid.MaxY >= -1e-4 && y - height / 2 - solid.MaxY <= 0.05);
        if (node.ParentId.Length == 0)
        {
            node.Pose.X = x;
            node.Pose.Y = y;
        }
        return new CharacterMove2d(x, y, grounded);
    }
}
