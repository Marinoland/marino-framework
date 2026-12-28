using System.Text.Json;
using Jint;
using Jint.Native;

namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    static Dictionary<string, object?> SnapshotFields(GfxComponent part)
    {
        var fields = new Dictionary<string, object?> { ["enabled"] = part.Enabled };
        void Set(string key, object? value) => fields[key] = value;
        switch (part.Type)
        {
            case "sprite":
                Set("width", part.Width); Set("height", part.Height); Set("anchorX", part.AnchorX); Set("anchorY", part.AnchorY);
                Set("circle", part.Circle); Set("color", part.Color); Set("image", part.Image); Set("frame", part.Frame);
                Set("space", part.Space); Set("flipX", part.FlipX); Set("flipY", part.FlipY); Set("tile", part.Tile);
                Set("sortingLayer", part.SortingLayer); Set("order", part.Order);
                if (part.HasSlice) Set("slice", new { left = part.SliceLeft, right = part.SliceRight, top = part.SliceTop, bottom = part.SliceBottom });
                break;
            case "mesh":
                Set("shape", part.Shape); Set("width", part.Width); Set("height", part.Height);
                Set("depth", part.Depth); Set("color", part.Color); Set("mesh", part.MeshPath); Set("material", part.MaterialPath);
                break;
            case "camera":
                Set("targetX", part.TargetX); Set("targetY", part.TargetY); Set("targetZ", part.TargetZ);
                Set("fov", part.Fov); Set("projection", part.Projection); Set("size", part.CameraSize);
                Set("near", part.CameraNear); Set("far", part.CameraFar); Set("mask", part.CameraMask);
                break;
            case "script":
                foreach (string name in LifecycleNames)
                {
                    string? action = part.Lifecycle(name);
                    if (action != null) Set(name, action);
                }
                if (part.Actions != null) foreach (var action in part.Actions) Set(action.Key, action.Value);
                Set("order", part.Order); Set("fields", GfxComponent.CopyFields(part.Fields) ?? new Dictionary<string, object>());
                break;
            case "stick":
            case "touchButton":
                Set("action", part.ActionName); Set("radius", part.Radius);
                Set("base", part.BaseColor); Set("knob", part.KnobColor);
                if (part.Type == "stick") Set("space", part.Space);
                break;
            case "animator":
                Set("clips", part.AnimClips);
                Set("default", part.AnimDefault);
                Set("states", part.AnimStates.Select(state =>
                {
                    var item = new Dictionary<string, object> { ["name"] = state.Name, ["clip"] = state.Clip,
                        ["speed"] = state.Speed, ["loop"] = state.Loop };
                    if (state.Blend != null) item["blend"] = new { parameter = state.Blend.Parameter,
                        clips = state.Blend.Clips.Select(clip => new { clip = clip.Clip, at = clip.At }).ToArray() };
                    return item;
                }).ToArray());
                Set("transitions", part.AnimTransitions.Select(transition => new
                {
                    from = transition.From, to = transition.To, parameter = transition.Parameter, op = transition.Op,
                    value = transition.Numeric ? (object)transition.Number : transition.Flag, duration = transition.Duration,
                }).ToArray());
                Set("parameters", part.AnimParameters.ToDictionary(pair => pair.Key, pair => new
                {
                    kind = pair.Value.Kind == 0 ? "number" : pair.Value.Kind == 1 ? "boolean" : "trigger",
                    value = pair.Value.Kind == 0 ? (object)pair.Value.Number : pair.Value.Flag,
                }));
                break;
            case "follow":
                Set("target", part.FollowTarget); Set("smooth", part.FollowSmooth);
                Set("deadX", part.FollowDeadX); Set("deadY", part.FollowDeadY); Set("deadZ", part.FollowDeadZ);
                break;
            case "ik2":
                Set("upper", part.IkUpper); Set("lower", part.IkLower); Set("end", part.IkEnd);
                Set("target", part.IkTargetIsPoint
                    ? new { x = part.IkTargetX, y = part.IkTargetY, z = part.IkTargetZ }
                    : part.IkTarget);
                break;
            case "parallax":
                Set("factorX", part.ParallaxFactorX); Set("factorY", part.ParallaxFactorY); Set("factorZ", part.ParallaxFactorZ);
                break;
            case "timeline":
                Set("source", part.TimelineSource); Set("playOnAwake", part.TimelinePlayOnAwake);
                break;
            case "audio":
                Set("clip", part.AudioClip); Set("loop", part.AudioLoop); Set("volume", part.AudioVolume);
                Set("pitch", part.AudioPitch); Set("playOnAwake", part.AudioPlayOnAwake); Set("group", part.AudioGroup);
                Set("spatial", part.AudioSpatial); Set("reference", part.AudioReference);
                break;
            case "listener":
                break;
            case "canvas":
                Set("mode", part.CanvasMode); Set("camera", part.CanvasCamera); Set("safe", part.CanvasSafe);
                if (part.CanvasHasSize) Set("size", new { width = part.CanvasWidth, height = part.CanvasHeight });
                break;
            case "rect":
                Set("anchorMin", new { x = part.RectMinX, y = part.RectMinY });
                Set("anchorMax", new { x = part.RectMaxX, y = part.RectMaxY });
                Set("pivot", new { x = part.RectPivotX, y = part.RectPivotY });
                Set("left", part.RectLeft); Set("right", part.RectRight);
                Set("top", part.RectTop); Set("bottom", part.RectBottom);
                Set("width", part.RectWidth); Set("height", part.RectHeight);
                break;
            case "button":
                Set("text", part.WidgetText); Set("font", part.WidgetFont);
                Set("color", part.Color); Set("background", part.WidgetBackground);
                if (part.WidgetAction != null) Set("click", part.WidgetAction);
                Set("blocks", part.WidgetBlocks);
                break;
            case "slider":
                Set("min", part.WidgetMin); Set("max", part.WidgetMax); Set("value", part.WidgetValue);
                if (part.WidgetAction != null) Set("change", part.WidgetAction);
                Set("blocks", part.WidgetBlocks);
                break;
            case "toggle":
                Set("checked", part.WidgetChecked);
                if (part.WidgetAction != null) Set("change", part.WidgetAction);
                Set("blocks", part.WidgetBlocks);
                break;
            case "text":
                Set("font", part.TextFont); Set("text", part.TextValue);
                if (!double.IsNaN(part.TextSize)) Set("size", part.TextSize);
                Set("color", part.Color); Set("align", part.TextAlign); Set("space", part.Space);
                Set("sortingLayer", part.SortingLayer); Set("order", part.Order);
                if (!double.IsNaN(part.TextAnchorX)) Set("anchorX", part.TextAnchorX);
                if (!double.IsNaN(part.TextAnchorY)) Set("anchorY", part.TextAnchorY);
                break;
            case "tilemap":
                Set("tileset", part.TileSet); Set("cell", part.TileCell); Set("columns", part.TileColumns); Set("rows", part.TileRows);
                Set("data", part.TileData.ToArray()); Set("dataFile", part.TileDataFile); Set("collision", part.TileCollision);
                Set("sortingLayer", part.SortingLayer); Set("order", part.Order);
                break;
            case "body2d":
            case "body3d":
                Set("motion", part.PhysicsMotion); Set("mass", part.PhysicsMass);
                Set("gravityScale", part.PhysicsGravityScale); Set("freezeRotation", part.PhysicsFreezeRotation);
                break;
            case "box2d":
            case "box3d":
                if (!double.IsNaN(part.PhysicsWidth)) Set("width", part.PhysicsWidth);
                if (!double.IsNaN(part.PhysicsHeight)) Set("height", part.PhysicsHeight);
                if (part.Type == "box3d") Set("depth", part.PhysicsDepth);
                Set("trigger", part.PhysicsTrigger);
                break;
            case "circle2d":
            case "sphere3d":
            case "capsule3d":
                if (!double.IsNaN(part.PhysicsRadius)) Set("radius", part.PhysicsRadius);
                if (part.Type == "capsule3d") Set("height", part.PhysicsHeight);
                Set("trigger", part.PhysicsTrigger);
                break;
            case "character2d":
            case "character3d":
                Set("radius", part.PhysicsRadius); Set("height", part.PhysicsHeight);
                Set("step", part.PhysicsStep); Set("slope", part.PhysicsSlope);
                if (part.Type == "character3d") Set("gravity", part.PhysicsGravity);
                break;
            case "material2d":
            case "material3d":
                Set("friction", part.PhysicsFriction); Set("bounce", part.PhysicsBounce);
                break;
            case "distance2d":
                Set("other", part.JointOther); Set("min", part.JointMin); Set("max", part.JointMax);
                break;
            case "hinge2d":
                Set("other", part.JointOther); Set("anchorX", part.JointAnchorX); Set("anchorY", part.JointAnchorY);
                if (!double.IsNaN(part.JointLower)) Set("lower", part.JointLower);
                if (!double.IsNaN(part.JointUpper)) Set("upper", part.JointUpper);
                break;
            case "particles":
                Set("image", part.Image); Set("frame", part.Frame); Set("rate", part.ParticleRate); Set("life", part.ParticleLife);
                Set("speed", part.ParticleSpeed); Set("angle", part.ParticleAngle); Set("spread", part.ParticleSpread);
                Set("size", part.ParticleSize); Set("sizeEnd", part.ParticleSizeEnd); Set("color", part.Color);
                Set("colorEnd", part.ParticleColorEnd); Set("max", part.ParticleMax); Set("space", part.Space);
                Set("sortingLayer", part.SortingLayer); Set("order", part.Order);
                break;
            case "line":
                Set("points", part.RibbonPoints.Select(point => new { x = point.X, y = point.Y, z = point.Z }).ToArray());
                Set("width", part.RibbonWidth); Set("color", part.Color);
                break;
            case "trail":
                Set("length", part.RibbonLength); Set("width", part.RibbonWidth);
                Set("color", part.Color); Set("time", part.RibbonTime);
                break;
            default:
                throw Fail($"Unknown component type '{part.Type}'.");
        }
        return fields;
    }

    internal string Capture()
    {
        var saved = new List<object>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing) continue;
            Pose pose = node.Pose;
            saved.Add(new
            {
                id = node.Id, scene = node.Scene, x = pose.X, y = pose.Y, z = pose.Z,
                rotation = pose.Rotation, rotationX = pose.RotationX, rotationY = pose.RotationY, rotationZ = pose.RotationZ,
                components = node.Components.Select((part, index) => new { index, fields = SnapshotFields(part) }).ToArray(),
            });
        }
        return JsonSerializer.Serialize(new { nodes = saved });
    }

    static void PreserveTransientState(GfxComponent previous, GfxComponent next)
    {
        next.Started = previous.Started;
        next.AudioAwakeProcessed = previous.AudioAwakeProcessed;
        next.HasDrive = previous.HasDrive; next.DriveX = previous.DriveX; next.DriveY = previous.DriveY;
        next.PhysicsVx = previous.PhysicsVx; next.PhysicsVy = previous.PhysicsVy; next.PhysicsVz = previous.PhysicsVz;
        next.PhysicsAngularVelocity = previous.PhysicsAngularVelocity; next.PhysicsFall = previous.PhysicsFall;
        next.FollowVx = previous.FollowVx; next.FollowVy = previous.FollowVy; next.FollowVz = previous.FollowVz;
        next.ParallaxHasPrevious = previous.ParallaxHasPrevious;
        next.ParallaxPreviousX = previous.ParallaxPreviousX; next.ParallaxPreviousY = previous.ParallaxPreviousY;
        next.ParallaxPreviousZ = previous.ParallaxPreviousZ;
        next.TimelinePlaying = previous.TimelinePlaying; next.TimelineClock = previous.TimelineClock;
        next.ParticleCredit = previous.ParticleCredit; next.Particles = previous.Particles;
        next.RibbonSamples = previous.RibbonSamples;
        if (previous.AnimPlaying && FindState(next, previous.AnimStateName) != null)
        {
            next.AnimPlaying = true; next.AnimStateName = previous.AnimStateName; next.AnimTime = previous.AnimTime;
        }
    }

    internal void ApplyCaptureJs(JsValue value)
    {
        if (value.IsString()) ApplyCaptureJson(value.AsString());
        else ApplyCapture(FromJs(value));
    }

    internal void ApplyCaptureJson(string json)
    {
        try
        {
            using JsonDocument document = JsonDocument.Parse(json);
            ApplyCapture(FromJson(document.RootElement));
        }
        catch (JsonException)
        {
            throw Fail("capture is not valid JSON.");
        }
    }

    static void OmitUnsupportedDefaults(RawObject fields, string type)
    {
        void Text(string key, string expected)
        {
            if (fields.TryGet(key, out RawValue value) && value is RawString text && text.Value == expected) fields.Props.Remove(key);
        }
        void Number(string key, double expected)
        {
            if (fields.TryGet(key, out RawValue value) && value is RawNumber number && number.Value == expected) fields.Props.Remove(key);
        }
        if (type == "sprite") Text("camera", "");
        if (type != "camera") return;
        Number("depth", 0); Text("clear", "sky");
        if (fields.TryGet("rect", out RawValue value) && value is RawObject rect && rect.Props.Count == 4 &&
            rect.TryGet("x", out RawValue x) && x is RawNumber nx && nx.Value == 0 &&
            rect.TryGet("y", out RawValue y) && y is RawNumber ny && ny.Value == 0 &&
            rect.TryGet("width", out RawValue width) && width is RawNumber nw && nw.Value == 1 &&
            rect.TryGet("height", out RawValue height) && height is RawNumber nh && nh.Value == 1)
            fields.Props.Remove("rect");
    }

    void ApplyCapture(RawValue value)
    {
        if (value is not RawObject document || !document.TryGet("nodes", out RawValue rawNodes) || rawNodes is not RawArray saved)
            throw Fail("capture must be an object.");
        var planned = new Dictionary<string, WorldNode>();
        foreach (RawValue raw in saved.Items)
        {
            if (raw is not RawObject item || !item.TryGet("id", out RawValue rawId) || rawId is not RawString id ||
                !nodes.TryGetValue(id.Value, out WorldNode? live) || live.Removing) continue;
            if (!planned.TryGetValue(id.Value, out WorldNode? next))
            {
                next = new WorldNode { Id = live.Id, Pose = live.Pose.Clone(), Components = live.Components.Select(part => part.Clone()).ToList() };
                planned[id.Value] = next;
            }
            double Number(string name) => Finite(item.Has(name) ? item.Get(name) : new RawUndefined(), name);
            next.Pose.X = Number("x"); next.Pose.Y = Number("y"); next.Pose.Z = Number("z");
            next.Pose.Rotation = Number("rotation"); next.Pose.RotationX = Number("rotationX");
            next.Pose.RotationY = Number("rotationY"); next.Pose.RotationZ = Number("rotationZ");
            if (!item.TryGet("components", out RawValue components) || components is RawNull or RawUndefined) continue;
            if (components is not RawArray entries) throw Fail("capture components must be an array.");
            foreach (RawValue rawEntry in entries.Items)
            {
                if (rawEntry is not RawObject entry || !entry.TryGet("index", out RawValue rawIndex) ||
                    rawIndex is not RawNumber number || !double.IsFinite(number.Value) || number.Value != Math.Truncate(number.Value) ||
                    number.Value < 0 || number.Value >= next.Components.Count) continue;
                int index = (int)number.Value;
                RawObject fields = new();
                if (entry.TryGet("fields", out RawValue rawFields) && rawFields is not (RawNull or RawUndefined))
                {
                    if (rawFields is not RawObject objectFields) throw Fail("capture fields must be an object.");
                    fields = objectFields;
                }
                var input = new RawObject();
                foreach (var pair in fields.Props) input.Props[pair.Key] = pair.Value;
                string type = next.Components[index].Type;
                OmitUnsupportedDefaults(input, type);
                string? tileDataFile = null;
                if (type == "tilemap" && input.Has("data") && input.TryGet("dataFile", out RawValue file))
                {
                    tileDataFile = ReadTextValue(file, "dataFile");
                    input.Props.Remove("dataFile");
                }
                string? animatorState = null;
                double? animatorTime = null;
                if (type == "animator")
                {
                    if (input.TryGet("state", out RawValue state))
                    {
                        animatorState = ReadTextValue(state, "state");
                        input.Props.Remove("state");
                    }
                    if (input.TryGet("time", out RawValue time))
                    {
                        animatorTime = Finite(time, "time");
                        input.Props.Remove("time");
                    }
                }
                input.Props["type"] = new RawString { Value = type };
                GfxComponent component = Normalize(input);
                if (component.Type == "mesh" && component.MaterialPath.Length > 0) MaterialAsset(component.MaterialPath);
                if (tileDataFile != null) component.TileDataFile = tileDataFile;
                PreserveTransientState(next.Components[index], component);
                if (animatorState != null)
                {
                    if (animatorState.Length > 0 && FindState(component, animatorState) == null)
                        throw Fail($"Unknown animator state '{animatorState}'.");
                    component.AnimStateName = animatorState;
                    component.AnimTime = animatorTime ?? 0;
                    component.AnimPlaying = animatorState.Length > 0;
                }
                next.Components[index] = component;
            }
        }
        foreach (WorldNode next in planned.Values) FillPhysicsShapes(next);
        foreach (var change in planned)
        {
            WorldNode live = nodes[change.Key], next = change.Value;
            live.Pose = next.Pose;
            live.Components = next.Components;
        }
    }
}
