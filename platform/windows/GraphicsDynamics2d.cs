namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    sealed class Body2d
    {
        internal WorldNode Node = null!;
        internal GfxComponent Component = null!;
        internal string Motion = "";
        internal bool Circle;
        internal bool Trigger;
        internal bool Synthetic;
        internal double X, Y, Rotation, Vx, Vy, Angular;
        internal double Radius, Width, Height, Friction, Bounce;
        internal double InvMass => Motion == "dynamic" ? 1 / Component.PhysicsMass : 0;
        internal double Inertia => Motion != "dynamic" || Component.PhysicsFreezeRotation ? 0
            : Circle ? Component.PhysicsMass * Radius * Radius * 0.5
            : Component.PhysicsMass * (Width * Width + Height * Height) / 12;
    }

    readonly record struct Contact2d(Body2d A, Body2d B, double Nx, double Ny, double Overlap, double Px, double Py)
    {
        internal bool Trigger => A.Trigger || B.Trigger;
    }

    readonly record struct ContactKey2d(string A, string B, bool Trigger);
    readonly record struct Joint2d(string Id, GfxComponent Component);
    List<ContactKey2d> contacts2d = new();
    double gravityX2d;
    double gravityY2d = 980;
    string[]? physicsMatrix2d;

    internal void SetGravity2d(double x, double y)
    {
        gravityX2d = FiniteNumber(x, "gravity.x");
        gravityY2d = FiniteNumber(y, "gravity.y");
    }

    internal void SetPhysicsMatrix2d(RawValue value)
    {
        if (value is not RawArray array || array.Items.Count != 32 ||
            array.Items.Any(item => item is not RawString row || row.Value.Length != 32))
            throw Fail("physics matrix must be 32 strings.");
        physicsMatrix2d = array.Items.Cast<RawString>().Select(row => row.Value).ToArray();
    }

    internal void SetPhysicsMatrixFromJs(Jint.Native.JsValue value) => SetPhysicsMatrix2d(FromJs(value));

    internal void SetVelocity2d(string id, double vx, double vy)
    {
        WorldNode node = NodeOrThrow(id, "velocity");
        GfxComponent? body = node.Components.FirstOrDefault(part => part.Type == "body2d");
        if (body == null) throw Fail($"Graphics object '{id}' has no body2d.");
        body.PhysicsVx = FiniteNumber(vx, "vx");
        body.PhysicsVy = FiniteNumber(vy, "vy");
    }

    internal (double X, double Y, double Vx, double Vy, double Rotation) BodyState2d(string id)
    {
        WorldNode node = NodeOrThrow(id, "body");
        GfxComponent? body = node.Components.FirstOrDefault(part => part.Type == "body2d");
        if (body == null) throw Fail($"Graphics object '{id}' has no body2d.");
        return (node.Pose.X, node.Pose.Y, body.PhysicsVx, body.PhysicsVy, node.Pose.Rotation);
    }

    List<Body2d> CollectBodies2d()
    {
        var bodies = new List<Body2d>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? body = node.Components.FirstOrDefault(part => part.Type == "body2d" && part.Enabled);
            if (body == null) continue;
            GfxComponent? box = node.Components.FirstOrDefault(part => part.Type == "box2d" && part.Enabled);
            GfxComponent? circle = node.Components.FirstOrDefault(part => part.Type == "circle2d" && part.Enabled);
            if (box == null && circle == null) continue;
            GfxComponent? material = node.Components.FirstOrDefault(part => part.Type == "material2d" && part.Enabled);
            Pose pose = WorldPose(node);
            bodies.Add(new Body2d
            {
                Node = node, Component = body,
                Motion = node.Components.Any(part => part.Type == "character2d" && part.Enabled) ? "kinematic" : body.PhysicsMotion,
                Circle = circle != null, Trigger = circle?.PhysicsTrigger == true || box?.PhysicsTrigger == true,
                X = pose.X, Y = pose.Y, Rotation = node.Pose.Rotation,
                Vx = body.PhysicsVx, Vy = body.PhysicsVy, Angular = body.PhysicsAngularVelocity,
                Radius = circle?.PhysicsRadius ?? 0, Width = box?.PhysicsWidth ?? 0, Height = box?.PhysicsHeight ?? 0,
                Friction = material?.PhysicsFriction ?? 0.2, Bounce = material?.PhysicsBounce ?? 0,
            });
        }
        return bodies;
    }

    List<Joint2d> CollectJoints2d()
    {
        var joints = new List<Joint2d>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            foreach (GfxComponent joint in node.Components)
            {
                if (!joint.Enabled || joint.Type is not ("distance2d" or "hinge2d")) continue;
                if (!nodes.TryGetValue(joint.JointOther, out WorldNode? other) || other.Removing)
                    throw Fail($"Joint '{id}' is missing '{joint.JointOther}'.");
                joints.Add(new Joint2d(id, joint));
            }
        }
        return joints;
    }

    static void CorrectJoint2d(Joint2d joint, List<Body2d> bodies)
    {
        Body2d? a = bodies.FirstOrDefault(body => body.Node.Id == joint.Id);
        Body2d? b = bodies.FirstOrDefault(body => body.Node.Id == joint.Component.JointOther);
        if (a == null || b == null) return;
        GfxComponent part = joint.Component;
        double total = a.InvMass + b.InvMass;
        if (total == 0) return;
        if (part.Type == "distance2d")
        {
            double dx = b.X - a.X, dy = b.Y - a.Y;
            double distance = Math.Sqrt(dx * dx + dy * dy);
            if (!(distance > 1e-8)) return;
            double error = distance > part.JointMax ? distance - part.JointMax :
                distance < part.JointMin ? distance - part.JointMin : 0;
            if (Math.Abs(error) <= 1e-8) return;
            double share = error / total;
            a.X += dx / distance * share * a.InvMass;
            a.Y += dy / distance * share * a.InvMass;
            b.X -= dx / distance * share * b.InvMass;
            b.Y -= dy / distance * share * b.InvMass;
            return;
        }
        double angle = a.Rotation * Math.PI / 180;
        double ax = a.X + part.JointAnchorX * Math.Cos(angle) - part.JointAnchorY * Math.Sin(angle);
        double ay = a.Y + part.JointAnchorX * Math.Sin(angle) + part.JointAnchorY * Math.Cos(angle);
        double offsetX = b.X - ax, offsetY = b.Y - ay;
        a.X += offsetX * a.InvMass / total;
        a.Y += offsetY * a.InvMass / total;
        b.X -= offsetX * b.InvMass / total;
        b.Y -= offsetY * b.InvMass / total;
        if (double.IsNaN(part.JointLower) || double.IsNaN(part.JointUpper)) return;
        double relative = (b.Rotation - a.Rotation) % 360;
        if (relative > 180) relative -= 360;
        if (relative < -180) relative += 360;
        double fix = relative < part.JointLower ? part.JointLower - relative :
            relative > part.JointUpper ? part.JointUpper - relative : 0;
        if (fix == 0) return;
        double inertiaA = a.Inertia, inertiaB = b.Inertia;
        double inverse = (inertiaA > 0 ? 1 / inertiaA : 0) + (inertiaB > 0 ? 1 / inertiaB : 0);
        if (!(inverse > 0)) return;
        double rotationShare = (fix * Math.PI / 180) / inverse;
        if (inertiaA > 0) a.Rotation -= rotationShare / inertiaA * 180 / Math.PI;
        if (inertiaB > 0) b.Rotation += rotationShare / inertiaB * 180 / Math.PI;
    }

    static void DampJoint2d(Joint2d joint, List<Body2d> bodies)
    {
        if (joint.Component.Type != "distance2d") return;
        Body2d? a = bodies.FirstOrDefault(body => body.Node.Id == joint.Id);
        Body2d? b = bodies.FirstOrDefault(body => body.Node.Id == joint.Component.JointOther);
        if (a == null || b == null) return;
        double dx = b.X - a.X, dy = b.Y - a.Y, distance = Math.Sqrt(dx * dx + dy * dy);
        if (!(distance > 1e-8)) return;
        double nx = dx / distance, ny = dy / distance;
        double closing = (b.Vx - a.Vx) * nx + (b.Vy - a.Vy) * ny;
        bool stretched = distance > joint.Component.JointMax - 1e-4 && closing > 0;
        bool crushed = distance < joint.Component.JointMin + 1e-4 && closing < 0;
        double total = a.InvMass + b.InvMass;
        if ((!stretched && !crushed) || total == 0) return;
        double impulse = closing / total;
        a.Vx += nx * impulse * a.InvMass; a.Vy += ny * impulse * a.InvMass;
        b.Vx -= nx * impulse * b.InvMass; b.Vy -= ny * impulse * b.InvMass;
    }

    static Contact2d? Collision2d(Body2d a, Body2d b)
    {
        if (a.Circle && b.Circle)
        {
            double dx = b.X - a.X, dy = b.Y - a.Y;
            double distance = Math.Sqrt(dx * dx + dy * dy), limit = a.Radius + b.Radius;
            if (distance >= limit) return null;
            double nx = distance < 1e-8 ? 1 : dx / distance, ny = distance < 1e-8 ? 0 : dy / distance;
            return new Contact2d(a, b, nx, ny, limit - distance, a.X + nx * a.Radius, a.Y + ny * a.Radius);
        }
        if (!a.Circle && !b.Circle)
        {
            double dx = b.X - a.X, dy = b.Y - a.Y;
            double ox = (a.Width + b.Width) / 2 - Math.Abs(dx), oy = (a.Height + b.Height) / 2 - Math.Abs(dy);
            if (ox <= 0 || oy <= 0) return null;
            double nx = ox < oy ? (dx >= 0 ? 1 : -1) : 0, ny = ox < oy ? 0 : (dy >= 0 ? 1 : -1);
            double px = (Math.Max(a.X - a.Width / 2, b.X - b.Width / 2) + Math.Min(a.X + a.Width / 2, b.X + b.Width / 2)) / 2;
            double py = (Math.Max(a.Y - a.Height / 2, b.Y - b.Height / 2) + Math.Min(a.Y + a.Height / 2, b.Y + b.Height / 2)) / 2;
            return new Contact2d(a, b, nx, ny, Math.Min(ox, oy), px, py);
        }
        Body2d circle = a.Circle ? a : b, box = a.Circle ? b : a;
        double minX = box.X - box.Width / 2, maxX = box.X + box.Width / 2;
        double minY = box.Y - box.Height / 2, maxY = box.Y + box.Height / 2;
        double px2 = Math.Max(minX, Math.Min(circle.X, maxX)), py2 = Math.Max(minY, Math.Min(circle.Y, maxY));
        double cx = circle.X - px2, cy = circle.Y - py2, normalX, normalY, overlap;
        bool inside = circle.X > minX && circle.X < maxX && circle.Y > minY && circle.Y < maxY;
        if (!inside)
        {
            double distance = Math.Sqrt(cx * cx + cy * cy);
            if (distance >= circle.Radius) return null;
            normalX = distance < 1e-8 ? 0 : cx / distance;
            normalY = distance < 1e-8 ? 1 : cy / distance;
            overlap = circle.Radius - distance;
        }
        else
        {
            double left = circle.X - minX, right = maxX - circle.X, bottom = circle.Y - minY, top = maxY - circle.Y;
            double min = Math.Min(Math.Min(left, right), Math.Min(bottom, top));
            normalX = min == left ? -1 : min == right ? 1 : 0;
            normalY = min == left || min == right ? 0 : min == bottom ? -1 : 1;
            px2 = normalX < 0 ? minX : normalX > 0 ? maxX : circle.X;
            py2 = normalY < 0 ? minY : normalY > 0 ? maxY : circle.Y;
            overlap = circle.Radius + min;
        }
        if (a.Circle) { normalX = -normalX; normalY = -normalY; }
        return new Contact2d(a, b, normalX, normalY, overlap, px2, py2);
    }

    List<Contact2d> Contacts2d(List<Body2d> bodies)
    {
        var ordered = bodies.OrderBy(body => body.Node.Id, StringComparer.Ordinal).ToList();
        var found = new List<Contact2d>();
        for (int i = 0; i < ordered.Count; i++)
        for (int j = i + 1; j < ordered.Count; j++)
        {
            Body2d a = ordered[i], b = ordered[j];
            if (!LayersCollide2d(a, b)) continue;
            if (a.Motion != "dynamic" && b.Motion != "dynamic" && !a.Trigger && !b.Trigger) continue;
            Contact2d? contact = Collision2d(a, b);
            if (contact != null) found.Add(contact.Value);
        }
        return found;
    }

    bool LayersCollide2d(Body2d a, Body2d b) => physicsMatrix2d == null ||
        physicsMatrix2d[a.Node.Layer][b.Node.Layer] == '1' && physicsMatrix2d[b.Node.Layer][a.Node.Layer] == '1';

    static void Impulse2d(Body2d body, double jx, double jy, double px, double py)
    {
        if (body.InvMass == 0) return;
        body.Vx += jx * body.InvMass;
        body.Vy += jy * body.InvMass;
        double inertia = body.Inertia;
        if (inertia > 0) body.Angular += ((px - body.X) * jy - (py - body.Y) * jx) / inertia;
    }

    static void ResolveVelocity2d(Contact2d contact)
    {
        if (contact.Trigger) return;
        Body2d a = contact.A, b = contact.B;
        double rax = contact.Px - a.X, ray = contact.Py - a.Y, rbx = contact.Px - b.X, rby = contact.Py - b.Y;
        double rvx = (b.Vx - b.Angular * rby) - (a.Vx - a.Angular * ray);
        double rvy = (b.Vy + b.Angular * rbx) - (a.Vy + a.Angular * rax);
        double closing = -(rvx * contact.Nx + rvy * contact.Ny);
        if (closing <= 0) return;
        double crossA = rax * contact.Ny - ray * contact.Nx, crossB = rbx * contact.Ny - rby * contact.Nx;
        double denom = a.InvMass + b.InvMass + (a.Inertia > 0 ? crossA * crossA / a.Inertia : 0)
            + (b.Inertia > 0 ? crossB * crossB / b.Inertia : 0);
        if (!(denom > 0)) return;
        double impulse = (1 + (closing > 1 ? Math.Max(a.Bounce, b.Bounce) : 0)) * closing / denom;
        double jx = contact.Nx * impulse, jy = contact.Ny * impulse;
        Impulse2d(a, -jx, -jy, contact.Px, contact.Py);
        Impulse2d(b, jx, jy, contact.Px, contact.Py);
        double along = rvx * contact.Nx + rvy * contact.Ny;
        double tx = rvx - contact.Nx * along, ty = rvy - contact.Ny * along;
        double tangent = Math.Sqrt(tx * tx + ty * ty);
        if (tangent <= 1e-8) return;
        double friction = Math.Min(tangent / denom, (a.Friction + b.Friction) / 2 * impulse);
        double fx = -tx / tangent * friction, fy = -ty / tangent * friction;
        Impulse2d(a, -fx, -fy, contact.Px, contact.Py);
        Impulse2d(b, fx, fy, contact.Px, contact.Py);
    }

    static (double Distance, double Nx, double Ny)? Sweep2d(double x, double y, double dx, double dy, double radius, Body2d obstacle)
    {
        if (obstacle.Circle)
        {
            double fx = obstacle.X - x, fy = obstacle.Y - y, limit = radius + obstacle.Radius;
            double a = dx * dx + dy * dy, b = -2 * (fx * dx + fy * dy), c = fx * fx + fy * fy - limit * limit;
            double disc = b * b - 4 * a * c;
            if (disc < 0 || a == 0) return null;
            double root = Math.Sqrt(disc), t0 = (-b - root) / (2 * a), t1 = (-b + root) / (2 * a);
            double t = t0 >= 0 ? t0 : t1;
            if (!(t >= 0)) return null;
            return (t, (x + dx * t - obstacle.X) / limit, (y + dy * t - obstacle.Y) / limit);
        }
        double minDistance = 0, maxDistance = double.PositiveInfinity, nx = 0, ny = 0;
        for (int axis = 0; axis < 2; axis++)
        {
            double origin = axis == 0 ? x : y, direction = axis == 0 ? dx : dy;
            double center = axis == 0 ? obstacle.X : obstacle.Y;
            double half = (axis == 0 ? obstacle.Width : obstacle.Height) / 2 + radius;
            double min = center - half, max = center + half;
            if (Math.Abs(direction) < 1e-12)
            {
                if (origin < min || origin > max) return null;
                continue;
            }
            double t1 = (min - origin) / direction, t2 = (max - origin) / direction;
            double normal = direction > 0 ? -1 : 1;
            if (t1 > t2) (t1, t2) = (t2, t1);
            if (t1 > minDistance) { minDistance = t1; nx = axis == 0 ? normal : 0; ny = axis == 1 ? normal : 0; }
            maxDistance = Math.Min(maxDistance, t2);
            if (minDistance > maxDistance) return null;
        }
        return double.IsFinite(minDistance) ? (minDistance, nx, ny) : null;
    }

    Body2d? MoveFastCircle2d(Body2d body, double dx, double dy, List<Body2d> bodies)
    {
        double length = Math.Sqrt(dx * dx + dy * dy);
        if (!(length > 0)) return null;
        double dirX = dx / length, dirY = dy / length;
        (double Distance, double Nx, double Ny)? best = null;
        Body2d? hitBody = null;
        foreach (Body2d obstacle in bodies)
        {
            if (obstacle == body || obstacle.Motion == "dynamic" || obstacle.Trigger || !LayersCollide2d(body, obstacle)) continue;
            var hit = Sweep2d(body.X, body.Y, dirX, dirY, body.Radius, obstacle);
            if (hit != null && hit.Value.Distance <= length && (best == null || hit.Value.Distance < best.Value.Distance))
            {
                best = hit;
                hitBody = obstacle;
            }
        }
        if (best == null) { body.X += dx; body.Y += dy; return null; }
        double travel = Math.Max(0, best.Value.Distance - 1e-4);
        body.X += dirX * travel; body.Y += dirY * travel;
        double dot = dirX * best.Value.Nx + dirY * best.Value.Ny;
        double tx = dirX - best.Value.Nx * dot, ty = dirY - best.Value.Ny * dot;
        double tangent = Math.Sqrt(tx * tx + ty * ty);
        if (tangent > 1e-8) { body.X += tx / tangent * (length - travel); body.Y += ty / tangent * (length - travel); }
        double into = body.Vx * best.Value.Nx + body.Vy * best.Value.Ny;
        if (into < 0) { body.Vx -= into * best.Value.Nx; body.Vy -= into * best.Value.Ny; }
        return hitBody;
    }

    void QueueContact2d(string id, string other, string type, double dt)
    {
        if (!nodes.TryGetValue(id, out WorldNode? node)) return;
        foreach (GfxComponent script in node.Components)
        {
            if (script.Type != "script" || !script.Enabled) continue;
            string? source = script.Action(type);
            if (source == null) continue;
            ScriptCall call = MakeCall(source, type, id, false, script.Fields);
            call.Value = other;
            call.Dt = dt;
            calls.Add(call);
        }
    }

    void StepPhysics2d(double dt)
    {
        List<Body2d> bodies = CollectBodies2d();
        foreach (TileBox tile in CollectTileBoxes())
        {
            bodies.Add(new Body2d
            {
                Node = new WorldNode { Id = tile.Id, Layer = tile.Node.Layer },
                Component = new GfxComponent { Type = "body2d", PhysicsMotion = "static" },
                Motion = "static", Synthetic = true, X = tile.X, Y = tile.Y,
                Width = tile.Width, Height = tile.Height, Friction = 0.2,
            });
        }
        List<Joint2d> joints = bodies.Count == 0 ? new List<Joint2d>() : CollectJoints2d();
        var observed = new HashSet<ContactKey2d>();
        foreach (Body2d body in bodies)
        {
            if (body.Motion != "dynamic") continue;
            body.Vx += gravityX2d * body.Component.PhysicsGravityScale * dt;
            body.Vy += gravityY2d * body.Component.PhysicsGravityScale * dt;
            double dx = body.Vx * dt, dy = body.Vy * dt;
            if (body.Circle && !body.Trigger && Math.Sqrt(dx * dx + dy * dy) > body.Radius)
            {
                Body2d? obstacle = MoveFastCircle2d(body, dx, dy, bodies);
                if (obstacle != null) observed.Add(MakeContactKey2d(body, obstacle, false));
            }
            else { body.X += dx; body.Y += dy; }
            if (!body.Component.PhysicsFreezeRotation) body.Rotation += body.Angular * dt * 180 / Math.PI;
        }
        foreach (Contact2d contact in Contacts2d(bodies))
            observed.Add(MakeContactKey2d(contact.A, contact.B, contact.Trigger));
        for (int iteration = 0; iteration < 8; iteration++)
        {
            foreach (Contact2d contact in Contacts2d(bodies)) ResolveVelocity2d(contact);
            foreach (Joint2d joint in joints) DampJoint2d(joint, bodies);
        }
        for (int iteration = 0; iteration < 3; iteration++)
        {
            foreach (Contact2d contact in Contacts2d(bodies))
            {
                if (contact.Trigger || contact.Overlap <= 0) continue;
                double total = contact.A.InvMass + contact.B.InvMass;
                if (total == 0) continue;
                double share = contact.Overlap / total;
                contact.A.X -= contact.Nx * share * contact.A.InvMass;
                contact.A.Y -= contact.Ny * share * contact.A.InvMass;
                contact.B.X += contact.Nx * share * contact.B.InvMass;
                contact.B.Y += contact.Ny * share * contact.B.InvMass;
            }
            foreach (Joint2d joint in joints) CorrectJoint2d(joint, bodies);
        }
        foreach (Body2d body in bodies)
        {
            if (body.Synthetic || body.Node.ParentId.Length != 0) continue;
            body.Node.Pose.X = body.X; body.Node.Pose.Y = body.Y; body.Node.Pose.Rotation = body.Rotation;
            body.Component.PhysicsVx = body.Vx; body.Component.PhysicsVy = body.Vy;
            body.Component.PhysicsAngularVelocity = body.Angular;
        }
        var next = new List<ContactKey2d>();
        foreach (Contact2d contact in Contacts2d(bodies))
            observed.Add(MakeContactKey2d(contact.A, contact.B, contact.Trigger));
        foreach (ContactKey2d key in observed.OrderBy(key => key.A, StringComparer.Ordinal).ThenBy(key => key.B, StringComparer.Ordinal))
        {
            next.Add(key);
            if (contacts2d.Contains(key)) continue;
            string type = key.Trigger ? "onTriggerEnter" : "onCollisionEnter";
            QueueContact2d(key.A, key.B, type, dt); QueueContact2d(key.B, key.A, type, dt);
        }
        foreach (ContactKey2d key in contacts2d)
        {
            if (next.Contains(key)) continue;
            string type = key.Trigger ? "onTriggerExit" : "onCollisionExit";
            QueueContact2d(key.A, key.B, type, dt); QueueContact2d(key.B, key.A, type, dt);
        }
        contacts2d = next;
    }

    static ContactKey2d MakeContactKey2d(Body2d a, Body2d b, bool trigger) =>
        string.CompareOrdinal(a.Node.Id, b.Node.Id) <= 0
            ? new ContactKey2d(a.Node.Id, b.Node.Id, trigger)
            : new ContactKey2d(b.Node.Id, a.Node.Id, trigger);
}
