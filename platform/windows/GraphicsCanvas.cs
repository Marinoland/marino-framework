namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    internal readonly record struct CanvasRect(double X, double Y, double Width, double Height);
    double viewportWidth, viewportHeight;

    internal void SetViewport(double width, double height)
    {
        viewportWidth = Math.Max(0, width);
        viewportHeight = Math.Max(0, height);
    }

    static (double X, double Y) CanvasPoint(RawValue value, string name, bool unit)
    {
        if (value is not RawObject point) throw Fail($"{name} must be an object.");
        double x = point.Has("x") ? Finite(point.Get("x"), $"{name}.x") : 0;
        double y = point.Has("y") ? Finite(point.Get("y"), $"{name}.y") : 0;
        if (unit && (x < 0 || x > 1 || y < 0 || y > 1)) throw Fail($"{name} must be from 0 through 1.");
        return (x, y);
    }

    static GfxComponent NormalizeCanvas(RawObject source, string type)
    {
        var result = new GfxComponent { Type = type };
        if (type == "canvas")
        {
            RejectUnknown(source, new[] { "mode", "camera", "size", "safe", "enabled" }, type);
            if (source.Has("mode"))
            {
                result.CanvasMode = ReadTextValue(source.Get("mode"), "mode");
                if (result.CanvasMode is not ("overlay" or "camera" or "world")) throw Fail("mode must be overlay, camera, or world.");
            }
            if (source.Has("camera")) result.CanvasCamera = ReadTextValue(source.Get("camera"), "camera");
            if (source.Has("safe")) result.CanvasSafe = ReadBool(source.Get("safe"), "safe");
            if (source.Has("size"))
            {
                if (source.Get("size") is not RawObject size) throw Fail("size must be an object.");
                result.CanvasWidth = Positive(Finite(size.Has("width") ? size.Get("width") : new RawUndefined(), "size.width"), "size.width");
                result.CanvasHeight = Positive(Finite(size.Has("height") ? size.Get("height") : new RawUndefined(), "size.height"), "size.height");
                result.CanvasHasSize = true;
            }
        }
        else
        {
            RejectUnknown(source, new[] { "anchorMin", "anchorMax", "pivot", "left", "right", "top", "bottom", "width", "height", "enabled" }, type);
            if (source.Has("anchorMin")) (result.RectMinX, result.RectMinY) = CanvasPoint(source.Get("anchorMin"), "anchorMin", true);
            if (source.Has("anchorMax")) (result.RectMaxX, result.RectMaxY) = CanvasPoint(source.Get("anchorMax"), "anchorMax", true);
            if (source.Has("pivot")) (result.RectPivotX, result.RectPivotY) = CanvasPoint(source.Get("pivot"), "pivot", false);
            if (source.Has("left")) result.RectLeft = Finite(source.Get("left"), "left");
            if (source.Has("right")) result.RectRight = Finite(source.Get("right"), "right");
            if (source.Has("top")) result.RectTop = Finite(source.Get("top"), "top");
            if (source.Has("bottom")) result.RectBottom = Finite(source.Get("bottom"), "bottom");
            if (source.Has("width")) result.RectWidth = Positive(Finite(source.Get("width"), "width"), "width");
            if (source.Has("height")) result.RectHeight = Positive(Finite(source.Get("height"), "height"), "height");
        }
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

    static CanvasRect LayoutRect(CanvasRect parent, GfxComponent rect, bool yDown)
    {
        if (rect.RectMinX == rect.RectMaxX && rect.RectMinY == rect.RectMaxY)
        {
            double x = parent.X + rect.RectMinX * parent.Width + rect.RectLeft;
            double y = parent.Y + rect.RectMinY * parent.Height + (yDown ? -rect.RectBottom : rect.RectBottom);
            return new CanvasRect(x - rect.RectPivotX * rect.RectWidth,
                y - (yDown ? rect.RectPivotY : 1 - rect.RectPivotY) * rect.RectHeight, rect.RectWidth, rect.RectHeight);
        }
        double x0 = parent.X + rect.RectMinX * parent.Width + rect.RectLeft;
        double x1 = parent.X + rect.RectMaxX * parent.Width - rect.RectRight;
        double y0 = parent.Y + rect.RectMinY * parent.Height + (yDown ? rect.RectTop : rect.RectBottom);
        double y1 = parent.Y + rect.RectMaxY * parent.Height - (yDown ? rect.RectBottom : rect.RectTop);
        return new CanvasRect(x0, y0, x1 - x0, y1 - y0);
    }

    (CanvasRect Rect, WorldNode Owner, GfxComponent Canvas)? CanvasLayout(WorldNode node)
    {
        var chain = new List<WorldNode>();
        WorldNode? current = node;
        GfxComponent? canvas = null;
        while (current != null)
        {
            chain.Add(current);
            canvas = current.Components.FirstOrDefault(part => part.Type == "canvas" && part.Enabled);
            if (canvas != null) break;
            current = current.ParentId.Length > 0 && nodes.TryGetValue(current.ParentId, out WorldNode? parent) ? parent : null;
        }
        if (canvas == null) return null;
        chain.Reverse();
        bool yDown = canvas.CanvasMode != "world";
        var bounds = new CanvasRect(0, 0, canvas.CanvasHasSize ? canvas.CanvasWidth : viewportWidth,
            canvas.CanvasHasSize ? canvas.CanvasHeight : viewportHeight);
        CanvasRect? result = null;
        foreach (WorldNode item in chain)
        {
            GfxComponent? rect = item.Components.FirstOrDefault(part => part.Type == "rect" && part.Enabled);
            if (rect == null) continue;
            result = LayoutRect(bounds, rect, yDown);
            bounds = result.Value;
        }
        return result is CanvasRect rectResult ? (rectResult, chain[0], canvas) : null;
    }

    internal CanvasRect? Layout(WorldNode node) => CanvasLayout(node)?.Rect;

    internal CanvasRect? LayoutOf(string id) => Layout(NodeOrThrow(id, "layout"));

    static CanvasRect ScreenRect(CanvasRect rect) =>
        new(rect.X, -rect.Y - rect.Height, rect.Width, rect.Height);

    readonly record struct CanvasVector(double X, double Y, double Z)
    {
        public static CanvasVector operator +(CanvasVector a, CanvasVector b) =>
            new(a.X + b.X, a.Y + b.Y, a.Z + b.Z);
        public static CanvasVector operator -(CanvasVector a, CanvasVector b) =>
            new(a.X - b.X, a.Y - b.Y, a.Z - b.Z);
        public static CanvasVector operator *(CanvasVector value, double scale) =>
            new(value.X * scale, value.Y * scale, value.Z * scale);
    }

    readonly record struct CanvasFrame(CanvasVector Origin, CanvasVector Right, CanvasVector Down, CanvasVector Depth)
    {
        internal CanvasVector Vector(double x, double y, double z) => Right * x + Down * y + Depth * z;
        internal CanvasVector Point(double x, double y, double z) => Origin + Vector(x, y, z);
    }

    CanvasFrame WorldCanvasFrame(WorldNode node, WorldNode owner, GfxComponent canvas)
    {
        Pose ownerPose = WorldPose(owner);
        CanvasVector WorldVector(double x, double y, double z)
        {
            var turned = RotateEuler(x * ownerPose.ScaleX, -y * ownerPose.ScaleY, z * ownerPose.ScaleZ,
                ownerPose.RotationX, ownerPose.RotationY, ownerPose.RotationZ + ownerPose.Rotation);
            return new CanvasVector(turned.X, turned.Y, turned.Z);
        }
        var frame = new CanvasFrame(new CanvasVector(ownerPose.X, ownerPose.Y, ownerPose.Z),
            WorldVector(1, 0, 0), WorldVector(0, 1, 0), WorldVector(0, 0, 1));
        var chain = new List<WorldNode>();
        WorldNode current = node;
        while (current != owner)
        {
            chain.Add(current);
            current = nodes[current.ParentId];
        }
        chain.Reverse();
        var bounds = new CanvasRect(0, 0, canvas.CanvasHasSize ? canvas.CanvasWidth : viewportWidth,
            canvas.CanvasHasSize ? canvas.CanvasHeight : viewportHeight);
        GfxComponent? ownerRect = owner.Components.FirstOrDefault(part => part.Type == "rect" && part.Enabled);
        if (ownerRect != null) bounds = LayoutRect(bounds, ownerRect, false);
        foreach (WorldNode item in chain)
        {
            GfxComponent? rect = item.Components.FirstOrDefault(part => part.Type == "rect" && part.Enabled);
            if (rect != null) bounds = LayoutRect(bounds, rect, false);
            CanvasRect pivot = ScreenRect(bounds);
            Pose local = item.Pose;
            CanvasVector LocalVector(double x, double y, double z)
            {
                var turned = RotateEuler(x * local.ScaleX, -y * local.ScaleY, z * local.ScaleZ,
                    local.RotationX, local.RotationY, local.RotationZ + local.Rotation);
                return frame.Vector(turned.X, -turned.Y, turned.Z);
            }
            CanvasVector right = LocalVector(1, 0, 0);
            CanvasVector down = LocalVector(0, 1, 0);
            CanvasVector depth = LocalVector(0, 0, 1);
            // Compose the node transform around its laid-out rectangle origin.
            CanvasVector origin = frame.Point(pivot.X, pivot.Y, local.Z) - right * pivot.X - down * pivot.Y;
            frame = new CanvasFrame(origin, right, down, depth);
        }
        return frame;
    }

    static void ProjectCanvasVisual(VisualSnapshot visual, CanvasFrame frame)
    {
        double radians = visual.Rotation * Math.PI / 180;
        double c = Math.Cos(radians), s = Math.Sin(radians);
        CanvasVector origin = frame.Point(visual.X, visual.Y, 0);
        CanvasVector right = frame.Vector(c * visual.Width, s * visual.Width, 0);
        CanvasVector down = frame.Vector(-s * visual.Height, c * visual.Height, 0);
        visual.X = origin.X;
        visual.Y = origin.Y;
        visual.Z = origin.Z;
        visual.Plane = true;
        visual.RightX = right.X; visual.RightY = right.Y; visual.RightZ = right.Z;
        visual.DownX = down.X; visual.DownY = down.Y; visual.DownZ = down.Z;
    }

    bool CanvasWidgetPoint(WorldNode node, CanvasRect rect, double x, double y, bool checkOcclusion,
        out double localX, out double localY)
    {
        localX = localY = 0;
        var layout = CanvasLayout(node);
        if (layout == null || layout.Value.Canvas.CanvasMode != "world")
        {
            (localX, localY) = WidgetPoint(rect, WorldPose(node), x, y);
            return double.IsFinite(localX) && double.IsFinite(localY);
        }
        if (viewportWidth <= 0 || viewportHeight <= 0 || rect.Width <= 0 || rect.Height <= 0) return false;
        CanvasRect screen = ScreenRect(rect);
        var plane = new VisualSnapshot
        {
            X = screen.X, Y = screen.Y, Width = screen.Width, Height = screen.Height,
        };
        ProjectCanvasVisual(plane, WorldCanvasFrame(node, layout.Value.Owner, layout.Value.Canvas));
        CameraState camera = Cameras().FirstOrDefault() ?? new CameraState();
        if (checkOcclusion && !CameraLayerVisible(camera.Mask, node.Layer)) return false;
        float[] view = new float[16];
        if (GraphicsProjection.LookAt(camera.X, camera.Y, camera.Z,
            camera.TargetX, camera.TargetY, camera.TargetZ, view) != null) return false;
        double ndcX = x / viewportWidth * 2 - 1, ndcY = 1 - y / viewportHeight * 2;
        double aspect = viewportWidth / viewportHeight;
        double ox = camera.X, oy = camera.Y, oz = camera.Z;
        double dx = -view[2], dy = -view[6], dz = -view[10];
        if (camera.Projection == "orthographic")
        {
            double size = camera.Size > 0 ? camera.Size : 5;
            ox += view[0] * ndcX * size * aspect + view[1] * ndcY * size;
            oy += view[4] * ndcX * size * aspect + view[5] * ndcY * size;
            oz += view[8] * ndcX * size * aspect + view[9] * ndcY * size;
        }
        else
        {
            double focal = 1 / Math.Tan((camera.Fov > 0 ? camera.Fov : 45) * Math.PI / 360);
            dx += view[0] * ndcX * aspect / focal + view[1] * ndcY / focal;
            dy += view[4] * ndcX * aspect / focal + view[5] * ndcY / focal;
            dz += view[8] * ndcX * aspect / focal + view[9] * ndcY / focal;
        }
        double nx = plane.RightY * plane.DownZ - plane.RightZ * plane.DownY;
        double ny = plane.RightZ * plane.DownX - plane.RightX * plane.DownZ;
        double nz = plane.RightX * plane.DownY - plane.RightY * plane.DownX;
        double denominator = nx * dx + ny * dy + nz * dz;
        if (Math.Abs(denominator) < 1e-12) return false;
        double distance = (nx * (plane.X - ox) + ny * (plane.Y - oy) + nz * (plane.Z - oz)) / denominator;
        if (distance < camera.Near || distance > camera.Far) return false;
        double px = ox + distance * dx - plane.X, py = oy + distance * dy - plane.Y, pz = oz + distance * dz - plane.Z;
        double rr = plane.RightX * plane.RightX + plane.RightY * plane.RightY + plane.RightZ * plane.RightZ;
        double dd = plane.DownX * plane.DownX + plane.DownY * plane.DownY + plane.DownZ * plane.DownZ;
        double rd = plane.RightX * plane.DownX + plane.RightY * plane.DownY + plane.RightZ * plane.DownZ;
        double pr = px * plane.RightX + py * plane.RightY + pz * plane.RightZ;
        double pd = px * plane.DownX + py * plane.DownY + pz * plane.DownZ;
        double determinant = rr * dd - rd * rd;
        if (determinant <= 1e-20) return false;
        double u = (pr * dd - pd * rd) / determinant, v = (pd * rr - pr * rd) / determinant;
        localX = rect.X + u * rect.Width;
        localY = rect.Y + (1 - v) * rect.Height;
        if (!double.IsFinite(localX) || !double.IsFinite(localY)) return false;
        return !checkOcclusion || !Contains(rect, localX, localY) ||
            !MeshOccludes(ox, oy, oz, dx, dy, dz, camera.Near, distance, camera.Mask);
    }

    bool MeshOccludes(double ox, double oy, double oz, double dx, double dy, double dz, double near, double canvasDistance, double mask)
    {
        double limit = canvasDistance - Math.Max(1e-8, canvasDistance * 1e-7);
        if (limit <= near) return false;
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node) || !CameraLayerVisible(mask, node.Layer)) continue;
            if (!node.Components.Any(component => component.Enabled && component.Type == "mesh")) continue;
            Pose pose = WorldPose(node);
            foreach (GfxComponent component in node.Components)
            {
                if (!component.Enabled || component.Type != "mesh") continue;
                VisualSnapshot mesh = MakeVisual(component, pose);
                var origin = RotateEuler(ox - mesh.X, oy - mesh.Y, oz - mesh.Z,
                    -mesh.RotationX, -mesh.RotationY, -mesh.RotationZ);
                var direction = RotateEuler(dx, dy, dz, -mesh.RotationX, -mesh.RotationY, -mesh.RotationZ);
                double x = origin.X / mesh.Width, y = origin.Y / mesh.Height, z = origin.Z / mesh.Depth;
                double vx = direction.X / mesh.Width, vy = direction.Y / mesh.Height, vz = direction.Z / mesh.Depth;
                double min = near, max = limit;
                bool Slab(double position, double velocity, double extent)
                {
                    if (velocity == 0) return position >= -extent && position <= extent;
                    double first = (-extent - position) / velocity, last = (extent - position) / velocity;
                    if (first > last) (first, last) = (last, first);
                    min = Math.Max(min, first);
                    max = Math.Min(max, last);
                    return min <= max;
                }
                if (component.MeshPath.Length == 0 &&
                    (!Slab(x, vx, 0.5) || !Slab(y, vy, mesh.Shape == "capsule" ? 1 : 0.5) ||
                    !Slab(z, vz, 0.5))) continue;
                double rayScale = Math.Max(Math.Abs(vx), Math.Max(Math.Abs(vy), Math.Abs(vz)));
                float[] vertices = component.MeshPath.Length > 0
                    ? MeshAsset(component.MeshPath).Vertices : GraphicsPrimitives.Get(mesh.Shape);
                GraphicsMaterial? material = component.MaterialPath.Length > 0 ? MaterialAsset(component.MaterialPath) : null;
                bool blended = material?.Blend == "alpha" && material.Cutoff == 0;
                float[]? uvs = material != null && (material.Cutoff > 0 || blended)
                    ? component.MeshPath.Length > 0 ? MeshAsset(component.MeshPath).Uvs : GraphicsPrimitives.GetUvs(mesh.Shape)
                    : null;
                double materialAlpha = uvs == null ? 1 : ToColor(component.Color)[3] * ToColor(material!.Color)[3];
                for (int i = 0; i < vertices.Length; i += 18)
                {
                    double ax = vertices[i], ay = vertices[i + 1], az = vertices[i + 2];
                    double e1x = vertices[i + 6] - ax, e1y = vertices[i + 7] - ay, e1z = vertices[i + 8] - az;
                    double e2x = vertices[i + 12] - ax, e2y = vertices[i + 13] - ay, e2z = vertices[i + 14] - az;
                    double px = vy * e2z - vz * e2y, py = vz * e2x - vx * e2z, pz = vx * e2y - vy * e2x;
                    double det = e1x * px + e1y * py + e1z * pz;
                    if (det <= rayScale * 1e-12) continue;
                    double tx = x - ax, ty = y - ay, tz = z - az;
                    double u = (tx * px + ty * py + tz * pz) / det;
                    if (u < -1e-10 || u > 1 + 1e-10) continue;
                    double qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x;
                    double v = (vx * qx + vy * qy + vz * qz) / det;
                    if (v < -1e-10 || u + v > 1 + 1e-10) continue;
                    double hit = (e2x * qx + e2y * qy + e2z * qz) / det;
                    if (hit >= near && hit < limit)
                    {
                        if (material != null && uvs != null)
                        {
                            int uv = i / 3;
                            double textureU = uvs[uv] * (1 - u - v) + uvs[uv + 2] * u + uvs[uv + 4] * v;
                            double textureV = uvs[uv + 1] * (1 - u - v) + uvs[uv + 3] * u + uvs[uv + 5] * v;
                            double alpha = materialAlpha * SpriteImages.AlphaAt(material.Albedo, textureU, textureV);
                            if (blended ? alpha <= 0 : alpha < material.Cutoff) continue;
                        }
                        return true;
                    }
                }
            }
        }
        return false;
    }

    readonly Dictionary<int, (string NodeId, GfxComponent Widget, bool Blocks)> widgetGrabs = new();

    static GfxComponent NormalizeWidget(RawObject source, string type)
    {
        string[] fields = type switch
        {
            "button" => new[] { "text", "font", "color", "background", "click", "blocks", "enabled" },
            "slider" => new[] { "min", "max", "value", "change", "blocks", "enabled" },
            _ => new[] { "checked", "change", "blocks", "enabled" },
        };
        RejectUnknown(source, fields, type);
        var result = new GfxComponent { Type = type };
        if (source.Has("text")) result.WidgetText = ReadTextValue(source.Get("text"), "text");
        if (source.Has("font")) result.WidgetFont = ReadTextValue(source.Get("font"), "font");
        if (source.Has("color")) result.Color = HexColor(source.Get("color"));
        if (source.Has("background")) result.WidgetBackground = HexColor(source.Get("background"));
        string action = type == "button" ? "click" : "change";
        if (source.Has(action)) result.WidgetAction = ActionSource(source.Get(action), action);
        if (source.Has("blocks")) result.WidgetBlocks = ReadBool(source.Get("blocks"), "blocks");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        if (source.Has("checked")) result.WidgetChecked = ReadBool(source.Get("checked"), "checked");
        if (source.Has("min")) result.WidgetMin = Finite(source.Get("min"), "min");
        if (source.Has("max")) result.WidgetMax = Finite(source.Get("max"), "max");
        if (source.Has("value")) result.WidgetValue = Finite(source.Get("value"), "value");
        return result;
    }

    static bool Contains(CanvasRect rect, double x, double y) =>
        x >= rect.X && x <= rect.X + rect.Width && y >= rect.Y && y <= rect.Y + rect.Height;

    static (double X, double Y) WidgetPoint(CanvasRect rect, Pose pose, double x, double y)
    {
        double radians = pose.Rotation * Math.PI / 180;
        double cosine = Math.Cos(radians), sine = Math.Sin(radians);
        double dx = x - rect.X, dy = y - rect.Y;
        return (rect.X + (cosine * dx + sine * dy) / pose.ScaleX,
            rect.Y + (-sine * dx + cosine * dy) / pose.ScaleY);
    }

    IEnumerable<VisualSnapshot> WidgetVisuals(WorldNode node, GfxComponent widget, Pose pose, CanvasRect rect)
    {
        if (rect.Width <= 0 || rect.Height <= 0 ||
            node.Components.Any(part => part.Enabled && part.Type == "sprite")) yield break;
        double radians = pose.Rotation * Math.PI / 180;
        double cosine = Math.Cos(radians), sine = Math.Sin(radians);
        VisualSnapshot Box(string suffix, double x, double y, double width, double height, string color) => new()
        {
            Id = $"{node.Id}#widget-{suffix}",
            X = rect.X + cosine * x * pose.ScaleX - sine * y * pose.ScaleY,
            Y = rect.Y + sine * x * pose.ScaleX + cosine * y * pose.ScaleY,
            Z = pose.Z, Width = width * pose.ScaleX, Height = height * pose.ScaleY,
            Rotation = pose.Rotation, Color = color, Space = "screen",
        };
        if (widget.Type == "button")
        {
            yield return Box("background", 0, 0, rect.Width, rect.Height, widget.WidgetBackground);
            if (widget.WidgetText.Length > 0 && widget.WidgetFont.Length > 0 &&
                !node.Components.Any(part => part.Enabled && part.Type == "text"))
            {
                var label = new GfxComponent
                {
                    Type = "text", TextFont = widget.WidgetFont, TextValue = widget.WidgetText,
                    TextAlign = "center", TextAnchorY = 0.5, Color = widget.Color,
                };
                foreach (VisualSnapshot glyph in TextVisuals(node, label, pose, rect))
                {
                    glyph.Id = node.Id + "#widget-label" + glyph.Id.Substring(node.Id.Length);
                    yield return glyph;
                }
            }
        }
        else if (widget.Type == "slider")
        {
            double trackHeight = Math.Min(8, rect.Height * 0.25);
            double trackY = (rect.Height - trackHeight) / 2;
            double span = widget.WidgetMax - widget.WidgetMin;
            double value = Math.Clamp(widget.WidgetValue, Math.Min(widget.WidgetMin, widget.WidgetMax),
                Math.Max(widget.WidgetMin, widget.WidgetMax));
            double fraction = span == 0 ? 0 : double.IsFinite(span)
                ? (value - widget.WidgetMin) / span
                : (value * 0.5 - widget.WidgetMin * 0.5) / (widget.WidgetMax * 0.5 - widget.WidgetMin * 0.5);
            fraction = Math.Clamp(fraction, 0, 1);
            yield return Box("track", 0, trackY, rect.Width, trackHeight, "#3d4856");
            if (fraction > 0) yield return Box("fill", 0, trackY, rect.Width * fraction, trackHeight, "#3ddc97");
            double thumbWidth = Math.Min(rect.Width, Math.Max(1, Math.Min(rect.Height * 0.35, 12)));
            double thumbX = Math.Clamp(rect.Width * fraction - thumbWidth / 2, 0, rect.Width - thumbWidth);
            yield return Box("thumb", thumbX, 0, thumbWidth, rect.Height, "#ffffff");
        }
        else
        {
            yield return Box("background", 0, 0, rect.Width, rect.Height, "#3d4856");
            if (widget.WidgetChecked)
                yield return Box("check", rect.Width * 0.2, rect.Height * 0.2, rect.Width * 0.6, rect.Height * 0.6, "#3ddc97");
        }
    }

    void WidgetCall(WorldNode node, GfxComponent widget, string type, object? value = null)
    {
        if (widget.WidgetAction == null) return;
        ScriptCall call = MakeCall(widget.WidgetAction, type, node.Id, false, null);
        call.Value = value;
        calls.Add(call);
    }

    void WriteSlider(WorldNode node, GfxComponent widget, CanvasRect rect, double x)
    {
        double ratio = rect.Width == 0 ? 0 : Math.Clamp((x - rect.X) / rect.Width, 0, 1);
        widget.WidgetValue = widget.WidgetMin * (1 - ratio) + widget.WidgetMax * ratio;
        WidgetCall(node, widget, "change", widget.WidgetValue);
    }

    bool OfferWidget(string type, double x, double y, int pointerId)
    {
        if (type == "down")
        {
            widgetGrabs.Remove(pointerId);
            WorldNode? found = null;
            GfxComponent? widget = null;
            CanvasRect rect = default;
            int bestLayer = int.MinValue;
            double bestOrder = double.NegativeInfinity;
            foreach (string id in order)
            {
                WorldNode node = nodes[id];
                if (node.Removing || !Active(node)) continue;
                GfxComponent? candidate = node.Components.FirstOrDefault(part =>
                    part.Enabled && part.Type is "button" or "slider" or "toggle");
                if (candidate == null || Layout(node) is not CanvasRect bounds) continue;
                if (!CanvasWidgetPoint(node, bounds, x, y, true, out double localX, out double localY)) continue;
                if (!Contains(bounds, localX, localY)) continue;
                GfxComponent? sprite = node.Components.Where(part => part.Enabled && part.Type == "sprite")
                    .OrderBy(part => part.SortingLayer).ThenBy(part => part.Order).LastOrDefault();
                int layer = sprite?.SortingLayer ?? 0;
                double drawOrder = sprite?.Order ?? 0;
                if (layer < bestLayer || layer == bestLayer && drawOrder < bestOrder) continue;
                found = node; widget = candidate; rect = bounds; bestLayer = layer; bestOrder = drawOrder;
            }
            if (found == null || widget == null) return false;
            widgetGrabs[pointerId] = (found.Id, widget, widget.WidgetBlocks);
            if (widget.Type == "button") WidgetCall(found, widget, "click");
            else if (widget.Type == "slider" && CanvasWidgetPoint(found, rect, x, y, false, out double sliderX, out _))
                WriteSlider(found, widget, rect, sliderX);
            return widget.WidgetBlocks;
        }
        if (!widgetGrabs.TryGetValue(pointerId, out var grab)) return false;
        if (!nodes.TryGetValue(grab.NodeId, out WorldNode? tracked) || tracked.Removing || !Active(tracked) ||
            !tracked.Components.Contains(grab.Widget) || !grab.Widget.Enabled || Layout(tracked) is not CanvasRect current)
        {
            widgetGrabs.Remove(pointerId);
            return grab.Blocks;
        }
        bool intersects = CanvasWidgetPoint(tracked, current, x, y, type == "up" && grab.Widget.Type == "toggle",
            out double trackedX, out double trackedY);
        if (intersects && type == "move" && grab.Widget.Type == "slider") WriteSlider(tracked, grab.Widget, current, trackedX);
        if (intersects && type == "up" && grab.Widget.Type == "toggle" && Contains(current, trackedX, trackedY))
        {
            grab.Widget.WidgetChecked = !grab.Widget.WidgetChecked;
            WidgetCall(tracked, grab.Widget, "change", grab.Widget.WidgetChecked);
        }
        if (type is "up" or "cancel") widgetGrabs.Remove(pointerId);
        return grab.Blocks;
    }
}
