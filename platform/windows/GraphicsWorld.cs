using System.Text.Json;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

abstract class RawValue
{
}

sealed class RawObject : RawValue
{
    internal Dictionary<string, RawValue> Props { get; } = new();

    internal bool Has(string name) => Props.ContainsKey(name);

    internal RawValue Get(string name) => Props[name];

    internal bool TryGet(string name, out RawValue value) => Props.TryGetValue(name, out value!);
}

sealed class RawArray : RawValue
{
    internal List<RawValue> Items { get; } = new();
}

sealed class RawNumber : RawValue
{
    internal double Value;
}

sealed class RawBool : RawValue
{
    internal bool Value;
}

sealed class RawString : RawValue
{
    internal string Value = "";
}

sealed class RawNull : RawValue
{
}

sealed class RawUndefined : RawValue
{
}

sealed class Pose
{
    internal double X;
    internal double Y;
    internal double Z;
    internal double Rotation;
    internal double RotationX;
    internal double RotationY;
    internal double RotationZ;
    internal double ScaleX = 1;
    internal double ScaleY = 1;
    internal double ScaleZ = 1;

    internal Pose Clone() => (Pose)MemberwiseClone();
}

sealed class GfxComponent
{
    internal string Type = "";
    internal double Width;
    internal double Height;
    internal double Depth = 1;
    internal double AnchorX = 0.5;
    internal double AnchorY = 0.5;
    internal bool Circle;
    internal string Color = "#ffffff";
    internal string Image = "";
    internal string Shape = "box";
    internal double TargetX;
    internal double TargetY;
    internal double TargetZ;
    internal double Fov = 45;
    internal string? Awake;
    internal string? Start;
    internal string? Update;
    internal string? LateUpdate;
    internal string? OnDestroy;

    internal GfxComponent Clone() => (GfxComponent)MemberwiseClone();

    internal string? Lifecycle(string name) => name switch
    {
        "awake" => Awake,
        "start" => Start,
        "update" => Update,
        "lateUpdate" => LateUpdate,
        "onDestroy" => OnDestroy,
        _ => null,
    };
}

sealed class Placement
{
    internal string Id = "";
    internal bool Inline;
    internal string ComponentPath = "";
    internal List<RawValue> InlineComponents = new();
    internal string Parent = "";
    internal Dictionary<string, double> Pose = new();
    internal Dictionary<string, object> Look = new();
    internal List<Placement> Children = new();
}

sealed class Realized
{
    internal string Id = "";
    internal string Parent = "";
    internal Pose Pose = new();
    internal List<GfxComponent> Components = new();
    internal List<Realized> Children = new();
}

sealed class ComponentDoc
{
    internal Dictionary<string, double> Pose = new();
    internal List<GfxComponent> Components = new();
    internal List<Placement> Children = new();
}

sealed class ScriptCall
{
    internal string Source = "";
    internal bool Drops;
    internal string Type = "";
    internal string TargetId = "";
    internal double Time;
    internal double Dt;
}

sealed class CameraState
{
    internal double X;
    internal double Y = 1.2;
    internal double Z = 3.4;
    internal double TargetX;
    internal double TargetY;
    internal double TargetZ;
    internal double Fov = 45;

    internal CameraState Clone() => (CameraState)MemberwiseClone();
}

sealed class LoadedScene
{
    internal Dictionary<string, double>? Camera;
    internal List<Realized> Placements = new();
}

sealed class WorldNode
{
    internal string Id = "";
    internal string ParentId = "";
    internal Pose Pose = new();
    internal List<GfxComponent> Components = new();
    internal bool Started;
    internal bool Removing;
}

sealed class NodeSnapshot
{
    internal string Id = "";
    internal string Parent = "";
    internal List<string> Children = new();
    internal Pose Local = new();
    internal Pose World = new();
    internal List<GfxComponent> Components = new();
}

sealed class VisualSnapshot
{
    internal string Id = "";
    internal bool Mesh;
    internal double X;
    internal double Y;
    internal double Z;
    internal double Width;
    internal double Height;
    internal double Depth;
    internal double Rotation;
    internal double RotationX;
    internal double RotationY;
    internal double RotationZ;
    internal double AnchorX;
    internal double AnchorY;
    internal bool Circle;
    internal string Color = "#ffffff";
    internal string Image = "";
    internal string Shape = "box";
}

sealed class GraphicsWorld
{
    internal const double MaxFrameDt = 0.1;
    const int CallLimit = 10000;

    static readonly string[] PoseKeys =
    {
        "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
        "scaleX", "scaleY", "scaleZ",
    };
    static readonly string[] ScaleKeys = { "scaleX", "scaleY", "scaleZ" };
    static readonly string[] LookKeys =
    {
        "width", "height", "depth", "anchorX", "anchorY", "color", "circle", "image", "shape",
    };
    static readonly string[] SpriteKeys =
    {
        "width", "height", "anchorX", "anchorY", "circle", "color", "image",
    };
    static readonly string[] MeshKeys = { "shape", "width", "height", "depth", "color" };
    static readonly string[] CameraKeys = { "x", "y", "z", "targetX", "targetY", "targetZ", "fov" };
    static readonly string[] CameraComponentKeys = { "targetX", "targetY", "targetZ", "fov" };
    static readonly string[] LifecycleNames = { "awake", "start", "update", "lateUpdate", "onDestroy" };

    readonly Dictionary<string, WorldNode> nodes = new();
    readonly List<string> order = new();
    readonly List<ScriptCall> calls = new();
    CameraState? cameraOverride;
    bool draining;
    int serial;

    internal GraphicsWorld(string viewId)
    {
        ViewId = viewId ?? "";
    }

    internal string ViewId { get; }
    internal bool Paused { get; private set; }
    internal double Time { get; private set; }
    internal double FrameDt { get; private set; }
    internal double TimeScale { get; private set; } = 1;

    internal List<string> OrderIds() => new(order);

    internal Realized FromCall(string kind, JsObject source)
    {
        RawObject raw = FromJsObject(source, keepUndefined: false);
        if (kind == "sprite" && raw.Has("image")) ReadImage(raw.Get("image"));
        var fields = new RawObject();
        fields.Props["type"] = new RawString { Value = kind };
        foreach (string name in kind == "sprite" ? SpriteKeys : MeshKeys)
        {
            if (raw.Has(name)) fields.Props[name] = raw.Get(name);
        }
        string id = RequireId(raw);
        var pose = ReadPoseMap(raw);
        GfxComponent component = Normalize(fields);
        string parent = "";
        if (raw.Has("parent"))
        {
            if (raw.Get("parent") is not RawString parentText)
            {
                throw Fail("parent must be a string.");
            }
            parent = parentText.Value;
        }
        return new Realized
        {
            Id = id,
            Parent = parent,
            Pose = MergePose(pose, new Dictionary<string, double>()),
            Components = new List<GfxComponent> { component },
        };
    }

    internal void SetFromJs(string id, JsObject source)
    {
        WorldNode node = NodeOrThrow(id, "set");
        bool hasParent = false;
        string parent = "";
        if (Present(source, "parent"))
        {
            JsValue value = source.Get("parent");
            if (!value.IsString()) throw Fail("parent must be a string.");
            hasParent = true;
            parent = value.AsString();
        }
        var pose = new Dictionary<string, double>();
        foreach (string name in PoseKeys)
        {
            if (!Present(source, name)) continue;
            pose[name] = ReadPoseValue(name, FiniteJs(source.Get(name), name));
        }
        var look = new Dictionary<string, object>();
        foreach (string name in LookKeys)
        {
            if (!Present(source, name)) continue;
            look[name] = ReadLookObject(name, FromJs(source.Get(name)));
        }
        if (hasParent && parent != node.ParentId)
        {
            var moving = new List<string> { node.Id };
            moving.AddRange(DescendantIds(node.Id));
            EnsureParent(node.Id, parent);
            var movingSet = new HashSet<string>(moving);
            order.RemoveAll(item => movingSet.Contains(item));
            node.ParentId = parent;
            foreach (string item in moving) InsertOrder(item, nodes[item].ParentId);
        }
        foreach (string name in PoseKeys)
        {
            if (pose.TryGetValue(name, out double value)) AssignPose(node.Pose, name, value);
        }
        if (look.Count > 0) ApplyLook(node.Components, look, strict: false);
    }

    internal Dictionary<string, double> ReadCameraFields(JsObject source)
    {
        var fields = new Dictionary<string, double>();
        foreach (string name in CameraKeys)
        {
            if (!Present(source, name)) continue;
            fields[name] = FiniteJs(source.Get(name), name);
        }
        return fields;
    }

    internal CameraState PeekCamera(Dictionary<string, double> fields)
    {
        CameraState next = cameraOverride?.Clone() ?? new CameraState();
        foreach (var pair in fields) AssignCamera(next, pair.Key, pair.Value);
        if (!(next.Fov > 0 && next.Fov < 180))
        {
            throw Fail("fov must be between 0 and 180 degrees.");
        }
        return next;
    }

    internal void CommitCamera(CameraState next) => cameraOverride = next;

    internal Realized Instantiate(JsObject source, string basePath)
    {
        RawObject raw = FromJsObject(source, keepUndefined: true);
        bool fill = !raw.Has("id") || raw.Get("id") is RawUndefined ||
            raw.Get("id") is RawString text && text.Value.Length == 0;
        if (fill) raw.Props["id"] = new RawString { Value = UniqueId() };
        Placement placement = ParsePlacement(raw, nested: false);
        return Realize(placement, basePath, new List<string>(), new HashSet<string>());
    }

    internal static LoadedScene LoadFile(string scenePath)
    {
        RawObject document = ParseDocument(ReadText(scenePath), "Scene", scenePath);
        return LoadDocument(document, scenePath);
    }

    internal string Place(Realized spec, string parentId = "")
    {
        if (string.IsNullOrEmpty(spec.Id)) throw Fail("A graphics object requires a non-empty id.");
        if (nodes.ContainsKey(spec.Id))
        {
            throw Fail($"A graphics object with id '{spec.Id}' already exists.");
        }
        var node = new WorldNode
        {
            Id = spec.Id,
            Pose = spec.Pose.Clone(),
            Components = spec.Components.Select(item => item.Clone()).ToList(),
        };
        nodes[node.Id] = node;
        try
        {
            Link(node, parentId.Length > 0 ? parentId : spec.Parent);
        }
        catch
        {
            nodes.Remove(node.Id);
            throw;
        }
        InsertOrder(node.Id, node.ParentId);
        Queue(node, "awake");
        foreach (Realized child in spec.Children) Place(child, node.Id);
        return node.Id;
    }

    internal string UniqueId()
    {
        string id;
        do
        {
            serial += 1;
            id = $"node-{serial}";
        } while (nodes.ContainsKey(id));
        return id;
    }

    internal void Remove(string id)
    {
        NodeOrThrow(id, "remove");
        foreach (string item in Postorder(id))
        {
            WorldNode node = nodes[item];
            if (node.Removing) continue;
            node.Removing = true;
            var sources = node.Components
                .Where(entry => entry.Type == "script" && entry.OnDestroy != null)
                .Select(entry => entry.OnDestroy!)
                .ToList();
            if (sources.Count == 0) sources.Add("");
            for (int index = 0; index < sources.Count; index++)
            {
                calls.Add(MakeCall(sources[index], "onDestroy", node.Id, index == sources.Count - 1));
            }
        }
    }

    internal void Discard(string id)
    {
        if (!nodes.ContainsKey(id)) return;
        var ids = new HashSet<string>(Postorder(id));
        calls.RemoveAll(call => ids.Contains(call.TargetId));
        foreach (string item in ids) Forget(item);
    }

    internal void DiscardFresh(List<string> before)
    {
        var known = new HashSet<string>(before);
        foreach (string id in OrderIds())
        {
            if (!known.Contains(id)) Discard(id);
        }
    }

    internal NodeSnapshot Describe(string id)
    {
        WorldNode node = NodeOrThrow(id, "node");
        Pose world = WorldPose(node);
        var children = new List<string>();
        foreach (string item in order)
        {
            WorldNode candidate = nodes[item];
            if (candidate.ParentId == id && !candidate.Removing) children.Add(item);
        }
        return new NodeSnapshot
        {
            Id = node.Id,
            Parent = node.ParentId,
            Children = children,
            Local = node.Pose.Clone(),
            World = world,
            Components = node.Components.Select(item => item.Clone()).ToList(),
        };
    }

    internal VisualSnapshot Visual(string id)
    {
        WorldNode node = NodeOrThrow(id, "get");
        GfxComponent? component = node.Components.FirstOrDefault(item => item.Type is "sprite" or "mesh");
        if (component == null) throw Fail($"Graphics object '{id}' has no sprite or mesh.");
        VisualSnapshot visual = MakeVisual(component, WorldPose(node));
        visual.Id = id;
        return visual;
    }

    internal List<VisualSnapshot> Visuals()
    {
        var list = new List<VisualSnapshot>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing) continue;
            Pose pose = WorldPose(node);
            var pictures = node.Components.Where(item => item.Type is "sprite" or "mesh").ToList();
            for (int index = 0; index < pictures.Count; index++)
            {
                VisualSnapshot visual = MakeVisual(pictures[index], pose);
                visual.Id = pictures.Count == 1 ? id : $"{id}#{index}";
                list.Add(visual);
            }
        }
        return list;
    }

    internal List<CameraState> Cameras()
    {
        if (cameraOverride != null) return new List<CameraState> { cameraOverride.Clone() };
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing) continue;
            GfxComponent? camera = node.Components.FirstOrDefault(item => item.Type == "camera");
            if (camera == null) continue;
            Pose pose = WorldPose(node);
            return new List<CameraState>
            {
                new()
                {
                    X = pose.X,
                    Y = pose.Y,
                    Z = pose.Z,
                    TargetX = camera.TargetX,
                    TargetY = camera.TargetY,
                    TargetZ = camera.TargetZ,
                    Fov = camera.Fov,
                },
            };
        }
        return new List<CameraState>();
    }

    internal void SetPause(bool paused) => Paused = paused;

    internal void SetTimeScale(double scale)
    {
        double number = FiniteNumber(scale, "timeScale");
        if (number < 0) throw Fail("timeScale must be a finite number of 0 or more.");
        TimeScale = number;
    }

    internal void BeginFrame(double dt)
    {
        double step = FiniteNumber(dt, "dt");
        if (step < 0) throw Fail("dt must be a finite number of 0 or more.");
        if (Paused) return;
        double scaled = Math.Min(step, MaxFrameDt) * TimeScale;
        Time += scaled;
        FrameDt = scaled;
        foreach (string id in OrderIds())
        {
            WorldNode node = nodes[id];
            if (node.Removing || node.Started) continue;
            Queue(node, "start");
            node.Started = true;
        }
    }

    internal void QueuePhase(string type)
    {
        if (Paused) return;
        if (type != "update" && type != "lateUpdate") throw Fail($"Unknown world phase '{type}'.");
        foreach (string id in OrderIds())
        {
            WorldNode node = nodes[id];
            if (!node.Removing && node.Started) Queue(node, type);
        }
    }

    internal void Drain(Action<ScriptCall> invoke)
    {
        if (draining) return;
        draining = true;
        int count = 0;
        try
        {
            while (calls.Count > 0)
            {
                count += 1;
                if (count > CallLimit) throw Fail("A world script is still creating objects.");
                ScriptCall call = calls[0];
                calls.RemoveAt(0);
                try
                {
                    if (call.Source.Length > 0) invoke(call);
                }
                finally
                {
                    if (call.Drops) Forget(call.TargetId);
                }
            }
        }
        finally
        {
            draining = false;
        }
    }

    internal bool HasMotion()
    {
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing) continue;
            foreach (GfxComponent script in node.Components)
            {
                if (script.Type != "script") continue;
                if (!node.Started || script.Update != null || script.LateUpdate != null) return true;
            }
        }
        return false;
    }

    internal static float[] ToColor(string text)
    {
        int red = Convert.ToInt32(text.Substring(1, 2), 16);
        int green = Convert.ToInt32(text.Substring(3, 2), 16);
        int blue = Convert.ToInt32(text.Substring(5, 2), 16);
        int alpha = text.Length == 9 ? Convert.ToInt32(text.Substring(7, 2), 16) : 255;
        return new[] { red / 255f, green / 255f, blue / 255f, alpha / 255f };
    }

    static LoadedScene LoadDocument(RawObject document, string scenePath)
    {
        Dictionary<string, double>? camera = null;
        if (document.Has("camera"))
        {
            if (document.Get("camera") is not RawObject cameraObject)
            {
                throw Fail("Scene camera must be an object.");
            }
            camera = new Dictionary<string, double>();
            foreach (string name in CameraKeys)
            {
                if (!cameraObject.Has(name)) continue;
                camera[name] = Finite(cameraObject.Get(name), name);
            }
            if (camera.TryGetValue("fov", out double fov) && !(fov > 0 && fov < 180))
            {
                throw Fail("fov must be between 0 and 180 degrees.");
            }
        }
        var objects = new List<Placement>();
        if (document.Has("objects"))
        {
            if (document.Get("objects") is not RawArray list)
            {
                throw Fail("Scene objects must be an array.");
            }
            foreach (RawValue item in list.Items)
            {
                if (item is not RawObject source) throw Fail("A scene object must be an object.");
                objects.Add(ParsePlacement(source, nested: false));
            }
        }
        var seen = new HashSet<string>();
        var stack = new List<string>();
        var placements = new List<Realized>();
        foreach (Placement placement in objects)
        {
            placements.Add(Realize(placement, scenePath, stack, seen));
        }
        return new LoadedScene { Camera = camera, Placements = placements };
    }

    static Realized Realize(Placement placement, string basePath, List<string> stack, HashSet<string> seen)
    {
        if (!seen.Add(placement.Id))
        {
            throw Fail($"A graphics object with id '{placement.Id}' already exists.");
        }
        ComponentDoc defined;
        string childBase = basePath;
        List<string> nestedStack;
        if (placement.Inline)
        {
            defined = DefineInline(placement.InlineComponents);
            nestedStack = stack;
        }
        else
        {
            string componentPath = Resolve(basePath, placement.ComponentPath);
            if (stack.Contains(componentPath)) throw Fail($"Component '{componentPath}' includes itself.");
            RawObject document = ParseDocument(ReadText(componentPath), "Component", componentPath);
            defined = DefineFile(document, componentPath);
            childBase = componentPath;
            nestedStack = new List<string>(stack) { componentPath };
        }
        var components = defined.Components.Select(item => item.Clone()).ToList();
        ApplyLook(components, placement.Look, strict: true);
        var children = new List<Realized>();
        foreach (Placement child in defined.Children)
        {
            children.Add(Realize(child, childBase, nestedStack, seen));
        }
        foreach (Placement child in placement.Children)
        {
            children.Add(Realize(child, basePath, stack, seen));
        }
        foreach (Realized child in children) child.Parent = "";
        return new Realized
        {
            Id = placement.Id,
            Parent = placement.Parent,
            Pose = MergePose(defined.Pose, placement.Pose),
            Components = components,
            Children = children,
        };
    }

    static ComponentDoc DefineInline(List<RawValue> components)
    {
        var defined = new ComponentDoc();
        foreach (RawValue item in components)
        {
            if (item is not RawObject source) throw Fail("A component must be an object.");
            defined.Components.Add(Normalize(source));
        }
        return defined;
    }

    static ComponentDoc DefineFile(RawObject document, string path)
    {
        bool hasKind = document.Has("kind");
        bool hasList = document.Has("components");
        if (hasKind && hasList) throw Fail("A component file cannot set kind and components.");
        if (!hasKind && !hasList)
        {
            throw Fail($"Component '{path}' kind must be \"sprite\" or \"mesh\".");
        }
        if (hasKind)
        {
            string kind = document.Get("kind") is RawString text ? text.Value : "";
            if (kind != "sprite" && kind != "mesh")
            {
                throw Fail($"Component '{path}' kind must be \"sprite\" or \"mesh\".");
            }
            var fields = new RawObject();
            fields.Props["type"] = new RawString { Value = kind };
            foreach (string name in kind == "sprite" ? SpriteKeys : MeshKeys)
            {
                if (document.Has(name)) fields.Props[name] = document.Get(name);
            }
            return new ComponentDoc
            {
                Pose = ReadPoseMap(document),
                Components = new List<GfxComponent> { Normalize(fields) },
                Children = ReadChildren(document),
            };
        }
        if (document.Get("components") is not RawArray list) throw Fail("components must be an array.");
        var components = new List<GfxComponent>();
        foreach (RawValue item in list.Items)
        {
            if (item is not RawObject source) throw Fail("A component must be an object.");
            components.Add(Normalize(source));
        }
        return new ComponentDoc
        {
            Pose = ReadPoseMap(document),
            Components = components,
            Children = ReadChildren(document),
        };
    }

    static GfxComponent Normalize(RawObject source)
    {
        if (!source.TryGet("type", out RawValue? typeValue) || typeValue is not RawString typeText ||
            typeText.Value.Trim().Length == 0)
        {
            throw Fail("component.type must be a non-empty string.");
        }
        string type = typeText.Value;
        return type switch
        {
            "sprite" => NormalizeSprite(source),
            "mesh" => NormalizeMesh(source),
            "camera" => NormalizeCamera(source),
            "script" => NormalizeScript(source),
            _ => throw Fail($"Unknown component type '{type}'."),
        };
    }

    static GfxComponent NormalizeSprite(RawObject source)
    {
        RejectUnknown(source, SpriteKeys, "sprite");
        var stored = new GfxComponent
        {
            Type = "sprite",
            Width = 32,
            Height = 32,
            AnchorX = 0.5,
            AnchorY = 0.5,
            Color = "#ffffff",
        };
        if (source.Has("width")) stored.Width = Positive(Finite(source.Get("width"), "width"), "width");
        if (source.Has("height")) stored.Height = Positive(Finite(source.Get("height"), "height"), "height");
        if (source.Has("anchorX")) stored.AnchorX = Finite(source.Get("anchorX"), "anchorX");
        if (source.Has("anchorY")) stored.AnchorY = Finite(source.Get("anchorY"), "anchorY");
        if (source.Has("circle")) stored.Circle = ReadBool(source.Get("circle"), "circle");
        if (source.Has("color")) stored.Color = HexColor(source.Get("color"));
        if (source.Has("image")) stored.Image = ReadImage(source.Get("image"));
        return stored;
    }

    static GfxComponent NormalizeMesh(RawObject source)
    {
        RejectUnknown(source, MeshKeys, "mesh");
        var stored = new GfxComponent
        {
            Type = "mesh",
            Shape = "box",
            Width = 1,
            Height = 1,
            Depth = 1,
            Color = "#ffffff",
        };
        if (source.Has("shape")) stored.Shape = ReadShape(source.Get("shape"));
        if (source.Has("width")) stored.Width = Positive(Finite(source.Get("width"), "width"), "width");
        if (source.Has("height")) stored.Height = Positive(Finite(source.Get("height"), "height"), "height");
        if (source.Has("depth")) stored.Depth = Positive(Finite(source.Get("depth"), "depth"), "depth");
        if (source.Has("color")) stored.Color = HexColor(source.Get("color"));
        return stored;
    }

    static GfxComponent NormalizeCamera(RawObject source)
    {
        RejectUnknown(source, CameraComponentKeys, "camera");
        var stored = new GfxComponent { Type = "camera", Fov = 45 };
        if (source.Has("targetX")) stored.TargetX = Finite(source.Get("targetX"), "targetX");
        if (source.Has("targetY")) stored.TargetY = Finite(source.Get("targetY"), "targetY");
        if (source.Has("targetZ")) stored.TargetZ = Finite(source.Get("targetZ"), "targetZ");
        if (source.Has("fov")) stored.Fov = Finite(source.Get("fov"), "fov");
        if (!(stored.Fov > 0 && stored.Fov < 180))
        {
            throw Fail("fov must be between 0 and 180 degrees.");
        }
        return stored;
    }

    static GfxComponent NormalizeScript(RawObject source)
    {
        var stored = new GfxComponent { Type = "script" };
        bool found = false;
        foreach (string name in LifecycleNames)
        {
            if (!source.Has(name)) continue;
            string sourceText = ActionSource(source.Get(name), $"script {name}");
            switch (name)
            {
                case "awake": stored.Awake = sourceText; break;
                case "start": stored.Start = sourceText; break;
                case "update": stored.Update = sourceText; break;
                case "lateUpdate": stored.LateUpdate = sourceText; break;
                case "onDestroy": stored.OnDestroy = sourceText; break;
            }
            found = true;
        }
        foreach (string key in source.Props.Keys)
        {
            if (key == "type" || LifecycleNames.Contains(key)) continue;
            throw Fail($"script does not support '{key}'.");
        }
        if (!found) throw Fail("script requires a lifecycle function.");
        return stored;
    }

    static void RejectUnknown(RawObject source, string[] allowed, string type)
    {
        foreach (string key in source.Props.Keys)
        {
            if (key == "type" || allowed.Contains(key)) continue;
            throw Fail($"{type} does not support '{key}'.");
        }
    }

    static Placement ParsePlacement(RawObject source, bool nested)
    {
        string idMessage = nested
            ? "A child object requires a non-empty id."
            : "A scene object requires a non-empty id.";
        if (!source.TryGet("id", out RawValue? idValue) || idValue is not RawString idText || idText.Value.Length == 0)
        {
            throw Fail(idMessage);
        }
        string id = idText.Value;
        bool hasPath = source.Has("component");
        bool hasInline = source.Has("components");
        if (hasPath && hasInline)
        {
            throw Fail($"Scene object '{id}' cannot set component and components.");
        }
        if (!hasPath && !hasInline) throw Fail($"Scene object '{id}' requires a component.");
        var placement = new Placement { Id = id };
        if (hasPath)
        {
            if (source.Get("component") is not RawString path || path.Value.Length == 0)
            {
                throw Fail($"Scene object '{id}' requires a component.");
            }
            placement.ComponentPath = path.Value;
        }
        else
        {
            if (source.Get("components") is not RawArray inline) throw Fail("components must be an array.");
            placement.Inline = true;
            placement.InlineComponents = inline.Items;
        }
        if (source.Has("parent"))
        {
            if (source.Get("parent") is not RawString parent) throw Fail("parent must be a string.");
            placement.Parent = parent.Value;
        }
        placement.Pose = ReadPoseMap(source);
        placement.Look = ReadLookMap(source);
        placement.Children = ReadChildren(source);
        return placement;
    }

    static List<Placement> ReadChildren(RawObject source)
    {
        if (!source.Has("children")) return new List<Placement>();
        if (source.Get("children") is not RawArray array) throw Fail("children must be an array.");
        var children = new List<Placement>();
        foreach (RawValue item in array.Items)
        {
            if (item is not RawObject child) throw Fail("A child object must be an object.");
            children.Add(ParsePlacement(child, nested: true));
        }
        return children;
    }

    static Dictionary<string, double> ReadPoseMap(RawObject source)
    {
        var pose = new Dictionary<string, double>();
        foreach (string name in PoseKeys)
        {
            if (!source.Has(name)) continue;
            pose[name] = ReadPoseValue(name, Finite(source.Get(name), name));
        }
        return pose;
    }

    static Dictionary<string, object> ReadLookMap(RawObject source)
    {
        var look = new Dictionary<string, object>();
        foreach (string name in LookKeys)
        {
            if (!source.Has(name)) continue;
            look[name] = ReadLookObject(name, source.Get(name));
        }
        return look;
    }

    static object ReadLookObject(string name, RawValue value)
    {
        if (name == "color") return HexColor(value);
        if (name == "circle") return ReadBool(value, name);
        if (name == "image") return ReadImage(value);
        if (name == "shape") return ReadShape(value);
        double number = Finite(value, name);
        if (name is "width" or "height" or "depth") Positive(number, name);
        return number;
    }

    static void ApplyLook(List<GfxComponent> components, Dictionary<string, object> look, bool strict)
    {
        if (look.Count == 0) return;
        GfxComponent? sprite = components.FirstOrDefault(item => item.Type == "sprite");
        GfxComponent? mesh = components.FirstOrDefault(item => item.Type == "mesh");
        foreach (var pair in look)
        {
            bool spriteField = sprite != null && SpriteKeys.Contains(pair.Key);
            bool meshField = mesh != null && MeshKeys.Contains(pair.Key);
            if (!spriteField && !meshField)
            {
                if (!strict) continue;
                string target = "mesh";
                if (SpriteKeys.Contains(pair.Key) && MeshKeys.Contains(pair.Key)) target = "sprite or mesh";
                else if (SpriteKeys.Contains(pair.Key)) target = "sprite";
                throw Fail($"Component has no {target} to receive '{pair.Key}'.");
            }
            if (spriteField) AssignLook(sprite!, pair.Key, pair.Value);
            if (meshField) AssignLook(mesh!, pair.Key, pair.Value);
        }
    }

    static void AssignLook(GfxComponent component, string name, object value)
    {
        switch (name)
        {
            case "width": component.Width = (double)value; break;
            case "height": component.Height = (double)value; break;
            case "depth": component.Depth = (double)value; break;
            case "anchorX": component.AnchorX = (double)value; break;
            case "anchorY": component.AnchorY = (double)value; break;
            case "circle": component.Circle = (bool)value; break;
            case "color": component.Color = (string)value; break;
            case "image": component.Image = (string)value; break;
            case "shape": component.Shape = (string)value; break;
        }
    }

    static Pose MergePose(Dictionary<string, double> basePose, Dictionary<string, double> extra)
    {
        var pose = new Pose();
        foreach (var pair in basePose) AssignPose(pose, pair.Key, pair.Value);
        foreach (var pair in extra) AssignPose(pose, pair.Key, pair.Value);
        return pose;
    }

    static void AssignPose(Pose pose, string name, double value)
    {
        switch (name)
        {
            case "x": pose.X = value; break;
            case "y": pose.Y = value; break;
            case "z": pose.Z = value; break;
            case "rotation": pose.Rotation = value; break;
            case "rotationX": pose.RotationX = value; break;
            case "rotationY": pose.RotationY = value; break;
            case "rotationZ": pose.RotationZ = value; break;
            case "scaleX": pose.ScaleX = value; break;
            case "scaleY": pose.ScaleY = value; break;
            case "scaleZ": pose.ScaleZ = value; break;
        }
    }

    static void AssignCamera(CameraState camera, string name, double value)
    {
        switch (name)
        {
            case "x": camera.X = value; break;
            case "y": camera.Y = value; break;
            case "z": camera.Z = value; break;
            case "targetX": camera.TargetX = value; break;
            case "targetY": camera.TargetY = value; break;
            case "targetZ": camera.TargetZ = value; break;
            case "fov": camera.Fov = value; break;
        }
    }

    static string RequireId(RawObject source)
    {
        if (!source.TryGet("id", out RawValue? value) || value is not RawString text || text.Value.Length == 0)
        {
            throw Fail("A graphics object requires a non-empty id.");
        }
        return text.Value;
    }

    WorldNode NodeOrThrow(string id, string label)
    {
        if (string.IsNullOrEmpty(id)) throw Fail($"{label} requires a graphics object id.");
        if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing)
        {
            throw Fail($"No graphics object with id '{id}'.");
        }
        return node;
    }

    void EnsureParent(string nodeId, string parentId)
    {
        if (parentId.Length == 0) return;
        WorldNode parent = NodeOrThrow(parentId, "parent");
        if (parent.Id == nodeId || DescendantIds(nodeId).Contains(parent.Id))
        {
            throw Fail(parent.Id == nodeId
                ? "A graphics object cannot parent itself."
                : "A graphics object cannot parent one of its descendants.");
        }
    }

    void Link(WorldNode node, string parentId)
    {
        EnsureParent(node.Id, parentId);
        node.ParentId = parentId.Length == 0 ? "" : nodes[parentId].Id;
    }

    List<string> DescendantIds(string id)
    {
        var found = new List<string>();
        foreach (string candidate in order)
        {
            string parent = nodes[candidate].ParentId;
            while (parent.Length > 0)
            {
                if (parent == id)
                {
                    found.Add(candidate);
                    break;
                }
                parent = nodes[parent].ParentId;
            }
        }
        return found;
    }

    void InsertOrder(string id, string parentId)
    {
        if (parentId.Length == 0)
        {
            order.Add(id);
            return;
        }
        List<string> descendants = DescendantIds(parentId);
        string after = descendants.Count > 0 ? descendants[descendants.Count - 1] : parentId;
        order.Insert(order.IndexOf(after) + 1, id);
    }

    void Queue(WorldNode node, string type)
    {
        foreach (GfxComponent script in node.Components)
        {
            if (script.Type != "script") continue;
            string? source = script.Lifecycle(type);
            if (source == null) continue;
            calls.Add(MakeCall(source, type, node.Id, false));
        }
    }

    ScriptCall MakeCall(string source, string type, string targetId, bool drops)
    {
        return new ScriptCall
        {
            Source = source,
            Drops = drops,
            Type = type,
            TargetId = targetId,
            Time = Time,
            Dt = type is "update" or "lateUpdate" ? FrameDt : 0,
        };
    }

    void Forget(string id)
    {
        if (!nodes.ContainsKey(id)) return;
        order.Remove(id);
        foreach (WorldNode candidate in nodes.Values)
        {
            if (candidate.ParentId == id) candidate.ParentId = "";
        }
        nodes.Remove(id);
    }

    List<string> Postorder(string id)
    {
        var ids = new List<string>();
        foreach (string child in order.Where(item => nodes[item].ParentId == id).ToList())
        {
            ids.AddRange(Postorder(child));
        }
        ids.Add(id);
        return ids;
    }

    bool IsSpace3d(WorldNode node)
    {
        WorldNode? current = node;
        while (current != null)
        {
            if (current.Components.Any(item => item.Type == "mesh")) return true;
            current = current.ParentId.Length == 0 || !nodes.TryGetValue(current.ParentId, out WorldNode? parent)
                ? null
                : parent;
        }
        return false;
    }

    Pose WorldPose(WorldNode node)
    {
        Pose local = node.Pose;
        if (node.ParentId.Length == 0 || !nodes.TryGetValue(node.ParentId, out WorldNode? parent))
        {
            return local.Clone();
        }
        Pose pose = WorldPose(parent);
        double scaledX = local.X * pose.ScaleX;
        double scaledY = local.Y * pose.ScaleY;
        double scaledZ = local.Z * pose.ScaleZ;
        double turnedX;
        double turnedY;
        double turnedZ;
        if (IsSpace3d(parent))
        {
            (turnedX, turnedY, turnedZ) = RotateEuler(scaledX, scaledY, scaledZ, pose.RotationX, pose.RotationY, pose.RotationZ);
        }
        else
        {
            (turnedX, turnedY) = Rotate2(scaledX, scaledY, pose.Rotation);
            turnedZ = scaledZ;
        }
        return new Pose
        {
            X = pose.X + turnedX,
            Y = pose.Y + turnedY,
            Z = pose.Z + turnedZ,
            Rotation = pose.Rotation + local.Rotation,
            RotationX = pose.RotationX + local.RotationX,
            RotationY = pose.RotationY + local.RotationY,
            RotationZ = pose.RotationZ + local.RotationZ,
            ScaleX = pose.ScaleX * local.ScaleX,
            ScaleY = pose.ScaleY * local.ScaleY,
            ScaleZ = pose.ScaleZ * local.ScaleZ,
        };
    }

    static (double X, double Y) Rotate2(double x, double y, double degrees)
    {
        double angle = degrees * Math.PI / 180.0;
        double c = Math.Cos(angle);
        double s = Math.Sin(angle);
        return (x * c + y * s, x * s + y * c);
    }

    static (double X, double Y, double Z) RotateEuler(
        double x, double y, double z, double rx, double ry, double rz)
    {
        if (rz != 0)
        {
            double angle = rz * Math.PI / 180.0;
            double c = Math.Cos(angle);
            double s = Math.Sin(angle);
            double nextX = x * c - y * s;
            double nextY = x * s + y * c;
            x = nextX;
            y = nextY;
        }
        if (ry != 0)
        {
            double angle = ry * Math.PI / 180.0;
            double c = Math.Cos(angle);
            double s = Math.Sin(angle);
            double nextX = x * c + z * s;
            double nextZ = -x * s + z * c;
            x = nextX;
            z = nextZ;
        }
        if (rx != 0)
        {
            double angle = rx * Math.PI / 180.0;
            double c = Math.Cos(angle);
            double s = Math.Sin(angle);
            double nextY = y * c - z * s;
            double nextZ = y * s + z * c;
            y = nextY;
            z = nextZ;
        }
        return (x, y, z);
    }

    static VisualSnapshot MakeVisual(GfxComponent component, Pose pose)
    {
        if (component.Type == "sprite")
        {
            return new VisualSnapshot
            {
                X = pose.X,
                Y = pose.Y,
                Z = pose.Z,
                Width = component.Width * pose.ScaleX,
                Height = component.Height * pose.ScaleY,
                Rotation = pose.Rotation,
                AnchorX = component.AnchorX,
                AnchorY = component.AnchorY,
                Circle = component.Circle,
                Color = component.Color,
                Image = component.Image,
            };
        }
        return new VisualSnapshot
        {
            Mesh = true,
            Shape = component.Shape,
            X = pose.X,
            Y = pose.Y,
            Z = pose.Z,
            Width = component.Width * pose.ScaleX,
            Height = component.Height * pose.ScaleY,
            Depth = component.Depth * pose.ScaleZ,
            RotationX = pose.RotationX,
            RotationY = pose.RotationY,
            RotationZ = pose.RotationZ,
            Color = component.Color,
        };
    }

    static double ReadPoseValue(string name, double number)
    {
        if (ScaleKeys.Contains(name)) Positive(number, name);
        return number;
    }

    static double Finite(RawValue value, string name)
    {
        if (value is not RawNumber number) throw Fail($"{name} must be a finite number.");
        return FiniteNumber(number.Value, name);
    }

    static double FiniteJs(JsValue value, string name)
    {
        if (!value.IsNumber()) throw Fail($"{name} must be a finite number.");
        return FiniteNumber(value.AsNumber(), name);
    }

    static double FiniteNumber(double number, string name)
    {
        if (!double.IsFinite(number)) throw Fail($"{name} must be a finite number.");
        return number;
    }

    static double Positive(double number, string name)
    {
        if (!(number > 0)) throw Fail($"{name} must be greater than 0.");
        return number;
    }

    static bool ReadBool(RawValue value, string name)
    {
        if (value is not RawBool flag) throw Fail($"{name} must be a boolean.");
        return flag.Value;
    }

    static string ReadTextValue(RawValue value, string name)
    {
        if (value is not RawString text) throw Fail($"{name} must be a string.");
        return text.Value;
    }

    static string HexColor(RawValue value)
    {
        string text = value is RawString raw ? raw.Value : "";
        if (!IsHex(text)) throw Fail("color must be #RRGGBB or #RRGGBBAA.");
        return text.ToLowerInvariant();
    }

    static bool IsHex(string text)
    {
        if (text.Length != 7 && text.Length != 9 || text.Length == 0 || text[0] != '#') return false;
        for (int index = 1; index < text.Length; index++)
        {
            if (!Uri.IsHexDigit(text[index])) return false;
        }
        return true;
    }

    static string ReadImage(RawValue value)
    {
        string text = ReadTextValue(value, "image");
        if (text.Length == 0) return "";
        try
        {
            return SpriteImages.Load(text);
        }
        catch (JavaScriptException)
        {
            throw;
        }
        catch (FileNotFoundException error)
        {
            throw Fail(error.Message);
        }
        catch (InvalidDataException error)
        {
            throw Fail(error.Message);
        }
        catch (Exception)
        {
            throw Fail("image must be a JPEG, PNG, or GIF file.");
        }
    }

    static string ReadShape(RawValue value)
    {
        string text = ReadTextValue(value, "shape");
        if (text != "box") throw Fail("shape must be \"box\".");
        return text;
    }

    static string ActionSource(RawValue value, string name)
    {
        if (value is not RawObject source) throw Fail($"{name} must specify a function.");
        if (!source.TryGet("function", out RawValue? function) || function is not RawString text ||
            text.Value.Trim().Length == 0)
        {
            throw Fail($"{name}.function must be a non-empty string.");
        }
        return text.Value;
    }

    static bool Present(JsObject source, string name)
    {
        return source.HasProperty(name) && !source.Get(name).IsUndefined();
    }

    static RawObject FromJsObject(JsObject source, bool keepUndefined)
    {
        var raw = new RawObject();
        foreach (var pair in source.GetOwnProperties())
        {
            if (!pair.Key.IsString()) continue;
            JsValue value = source.Get(pair.Key);
            if (!keepUndefined && value.IsUndefined()) continue;
            raw.Props[pair.Key.AsString()] = FromJs(value);
        }
        return raw;
    }

    static RawValue FromJs(JsValue value)
    {
        if (value.IsUndefined()) return new RawUndefined();
        if (value.IsNull()) return new RawNull();
        if (value.IsBoolean()) return new RawBool { Value = value.AsBoolean() };
        if (value.IsNumber()) return new RawNumber { Value = value.AsNumber() };
        if (value.IsString()) return new RawString { Value = value.AsString() };
        if (JsValueExtensions.IsArray(value))
        {
            JsArray array = JsValueExtensions.AsArray(value);
            var raw = new RawArray();
            for (uint index = 0; index < array.Length; index++) raw.Items.Add(FromJs(array[index]));
            return raw;
        }
        if (value.IsObject() && value.AsObject() is JsObject source) return FromJsObject(source, keepUndefined: true);
        return new RawUndefined();
    }

    static RawObject ParseDocument(string text, string label, string path)
    {
        JsonDocument document;
        try
        {
            document = JsonDocument.Parse(text);
        }
        catch (JsonException)
        {
            throw Fail($"{label} file '{path}' is not valid JSON.");
        }
        using (document)
        {
            if (document.RootElement.ValueKind != JsonValueKind.Object)
            {
                throw Fail($"{label} file '{path}' must be an object.");
            }
            return FromJsonObject(document.RootElement);
        }
    }

    static RawObject FromJsonObject(JsonElement element)
    {
        var raw = new RawObject();
        foreach (JsonProperty property in element.EnumerateObject())
        {
            raw.Props[property.Name] = FromJson(property.Value);
        }
        return raw;
    }

    static RawValue FromJson(JsonElement element)
    {
        switch (element.ValueKind)
        {
            case JsonValueKind.Object:
                return FromJsonObject(element);
            case JsonValueKind.Array:
                var array = new RawArray();
                foreach (JsonElement item in element.EnumerateArray()) array.Items.Add(FromJson(item));
                return array;
            case JsonValueKind.String:
                return new RawString { Value = element.GetString() ?? "" };
            case JsonValueKind.Number:
                return new RawNumber { Value = element.TryGetDouble(out double number) ? number : double.NaN };
            case JsonValueKind.True:
                return new RawBool { Value = true };
            case JsonValueKind.False:
                return new RawBool { Value = false };
            case JsonValueKind.Null:
                return new RawNull();
            default:
                return new RawUndefined();
        }
    }

    static string ReadText(string path)
    {
        try
        {
            return EmbeddedResources.ReadText(path);
        }
        catch (Exception error) when (error is FileNotFoundException or InvalidDataException)
        {
            throw Fail(error.Message);
        }
    }

    static string Resolve(string scenePath, string component)
    {
        try
        {
            return EmbeddedResources.Resolve(scenePath, component);
        }
        catch (InvalidDataException error)
        {
            throw Fail(error.Message);
        }
    }

    static JavaScriptException Fail(string message) => new(new JsString(message));
}
