using System.Globalization;
using System.Text;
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
    internal string MeshPath = "";
    internal string MaterialPath = "";
    internal List<string> Bones = new();
    internal double TargetX;
    internal double TargetY;
    internal double TargetZ;
    internal double Fov = 45;
    internal double CameraNear = 0.1, CameraFar = 100;
    internal double CameraMask = uint.MaxValue;
    internal string? Awake;
    internal string? Start;
    internal string? Update;
    internal string? FixedUpdate;
    internal string? LateUpdate;
    internal string? OnEnable;
    internal string? OnDisable;
    internal string? OnDestroy;
    internal Dictionary<string, string>? Actions;
    internal double Order;
    internal int SortingLayer;
    internal bool Enabled = true;
    internal bool Started;
    internal string AudioClip = "", AudioGroup = "sfx";
    internal bool AudioLoop, AudioPlayOnAwake, AudioAwakeProcessed;
    internal double AudioVolume = 1, AudioPitch = 1, AudioSpatial, AudioReference = 5;
    internal string CanvasMode = "overlay", CanvasCamera = "";
    internal bool CanvasSafe, CanvasHasSize;
    internal double CanvasWidth, CanvasHeight;
    internal double RectMinX, RectMinY, RectMaxX, RectMaxY, RectPivotX = 0.5, RectPivotY = 0.5;
    internal double RectLeft, RectRight, RectTop, RectBottom, RectWidth = 100, RectHeight = 100;
    internal string WidgetText = "", WidgetFont = "", WidgetBackground = "#3d4856";
    internal string? WidgetAction;
    internal bool WidgetBlocks = true, WidgetChecked;
    internal double WidgetMin, WidgetMax = 1, WidgetValue;
    internal string TextFont = "", TextValue = "", TextAlign = "left";
    internal double TextSize = double.NaN, TextAnchorX = double.NaN, TextAnchorY = double.NaN;
    internal Dictionary<string, object>? Fields;
    internal string Frame = "";
    internal string Space = "screen";
    internal bool FlipX;
    internal bool FlipY;
    internal bool Tile;
    internal bool HasSlice;
    internal double SliceLeft;
    internal double SliceRight;
    internal double SliceTop;
    internal double SliceBottom;
    internal string ActionName = "";
    internal double Radius = 64;
    internal string BaseColor = "#ffffff";
    internal string KnobColor = "#222222";
    internal bool HasDrive;
    internal double DriveX;
    internal double DriveY;
    internal string AnimDefault = "";
    internal Dictionary<string, string> AnimClips = new();
    internal List<AnimState> AnimStates = new();
    internal List<AnimTransition> AnimTransitions = new();
    internal Dictionary<string, AnimParameter> AnimParameters = new();
    internal string AnimStateName = "";
    internal double AnimTime;
    internal bool AnimPlaying;
    internal string Projection = "perspective";
    internal double CameraSize = 5;
    internal string PhysicsMotion = "dynamic";
    internal double PhysicsMass = 1;
    internal double PhysicsGravityScale = 1;
    internal bool PhysicsFreezeRotation;
    internal double PhysicsVx;
    internal double PhysicsVy;
    internal double PhysicsVz;
    internal double PhysicsAngularVelocity;
    internal double PhysicsFriction = 0.2;
    internal double PhysicsBounce;
    internal string JointOther = "";
    internal double JointMin;
    internal double JointMax = 1;
    internal double JointAnchorX;
    internal double JointAnchorY;
    internal double JointLower = double.NaN;
    internal double JointUpper = double.NaN;
    internal string FollowTarget = "";
    internal double FollowSmooth = 0.15;
    internal double FollowDeadX, FollowDeadY, FollowDeadZ;
    internal double FollowVx, FollowVy, FollowVz;
    internal string IkUpper = "", IkLower = "", IkEnd = "", IkTarget = "";
    internal bool IkTargetIsPoint;
    internal double IkTargetX, IkTargetY, IkTargetZ;
    internal double ParallaxFactorX = 1, ParallaxFactorY = 1, ParallaxFactorZ = 1;
    internal double ParallaxPreviousX, ParallaxPreviousY, ParallaxPreviousZ;
    internal bool ParallaxHasPrevious;
    internal string TimelineSource = "";
    internal bool TimelinePlayOnAwake = true;
    internal bool? TimelinePlaying;
    internal double TimelineClock;
    internal string TileSet = "", TileDataFile = "";
    internal double TileCell = 32;
    internal int TileColumns = 1, TileRows = 1;
    internal bool TileCollision;
    internal List<double> TileData = new();
    internal double PhysicsWidth = double.NaN;
    internal double PhysicsHeight = double.NaN;
    internal double PhysicsDepth = double.NaN;
    internal double PhysicsRadius = double.NaN;
    internal bool PhysicsTrigger;
    internal double PhysicsStep = 0.4;
    internal double PhysicsSlope = 50;
    internal bool PhysicsGravity;
    internal double PhysicsFall;
    internal double ParticleRate;
    internal double ParticleLife = 1;
    internal double ParticleSpeed;
    internal double ParticleAngle;
    internal double ParticleSpread;
    internal double ParticleSize = 8;
    internal double ParticleSizeEnd = 8;
    internal string ParticleColorEnd = "#ffffff";
    internal int ParticleMax = 128;
    internal double ParticleCredit;
    internal List<Particle2d> Particles = new();
    internal int RibbonLength = 16;
    internal double RibbonWidth, RibbonTime = 0.5;
    internal List<RibbonPoint> RibbonPoints = new(), RibbonSamples = new();
    internal Dictionary<string, object?>? Stored;

    internal GfxComponent Clone()
    {
        var copy = (GfxComponent)MemberwiseClone();
        copy.Fields = CopyFields(Fields);
        if (Actions != null) copy.Actions = new Dictionary<string, string>(Actions);
        copy.AnimClips = new Dictionary<string, string>(AnimClips);
        copy.AnimStates = AnimStates.Select(item => item.Clone()).ToList();
        copy.AnimTransitions = AnimTransitions.Select(item => item.Clone()).ToList();
        copy.AnimParameters = AnimParameters.ToDictionary(pair => pair.Key, pair => pair.Value.Clone());
        copy.Particles = Particles.Select(particle => particle.Clone()).ToList();
        copy.RibbonPoints = new List<RibbonPoint>(RibbonPoints);
        copy.RibbonSamples = new List<RibbonPoint>(RibbonSamples);
        copy.TileData = new List<double>(TileData);
        copy.Stored = CopyStored(Stored);
        return copy;
    }

    internal static Dictionary<string, object>? CopyFields(Dictionary<string, object>? fields)
    {
        if (fields == null) return null;
        var copy = new Dictionary<string, object>();
        foreach (KeyValuePair<string, object> pair in fields)
        {
            copy[pair.Key] = pair.Value is List<object> list ? new List<object>(list) : pair.Value;
        }
        return copy;
    }

    internal static Dictionary<string, object?> CopyFieldsRecord(Dictionary<string, object> fields)
    {
        var copy = new Dictionary<string, object?>();
        foreach (KeyValuePair<string, object> pair in fields)
        {
            copy[pair.Key] = pair.Value is List<object> list
                ? list.Select(item => (object?)item).ToList()
                : pair.Value;
        }
        return copy;
    }

    internal static Dictionary<string, object?>? CopyStored(Dictionary<string, object?>? stored)
    {
        if (stored == null) return null;
        var copy = new Dictionary<string, object?>();
        foreach (KeyValuePair<string, object?> pair in stored) copy[pair.Key] = CopyStoredValue(pair.Value);
        return copy;
    }

    static object? CopyStoredValue(object? value)
    {
        if (value is Dictionary<string, object?> map)
        {
            var copy = new Dictionary<string, object?>();
            foreach (KeyValuePair<string, object?> pair in map) copy[pair.Key] = CopyStoredValue(pair.Value);
            return copy;
        }
        if (value is List<object?> list)
        {
            var copy = new List<object?>();
            foreach (object? item in list) copy.Add(CopyStoredValue(item));
            return copy;
        }
        return value;
    }

    internal string? Lifecycle(string name) => name switch
    {
        "awake" => Awake,
        "start" => Start,
        "update" => Update,
        "fixedUpdate" => FixedUpdate,
        "lateUpdate" => LateUpdate,
        "onEnable" => OnEnable,
        "onDisable" => OnDisable,
        "onDestroy" => OnDestroy,
        _ => null,
    };

    internal string? Action(string name)
    {
        string? named = Lifecycle(name);
        if (named != null) return named;
        if (Actions != null && Actions.TryGetValue(name, out string? action)) return action;
        return null;
    }
}

sealed class Placement
{
    internal string Id = "";
    internal bool Inline;
    internal string ComponentPath = "";
    internal List<RawValue> InlineComponents = new();
    internal string Parent = "";
    internal bool Enabled = true;
    internal string Tag = "";
    internal int Layer;
    internal bool Persist;
    internal HashSet<string> Removed = new();
    internal Dictionary<string, double> Pose = new();
    internal Dictionary<string, object> Look = new();
    internal List<Placement> Children = new();
}

sealed class Realized
{
    internal string Id = "";
    internal string Parent = "";
    internal bool Enabled = true;
    internal string Tag = "";
    internal int Layer;
    internal string Scene = "";
    internal bool Persist;
    internal bool Base = true;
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
    internal Dictionary<string, object> Fields = new();
    internal string Text = "";
    internal object? Value;
    internal bool? Checked;
    internal double From = -1;
    internal double Index = -1;
    internal string Place = "";
    internal int TimerId;
}

sealed class BroadcastPayload
{
    internal string Text = "";
    internal bool HasText;
    internal object? Value;
    internal bool HasValue;
    internal bool? Checked;
    internal bool HasChecked;
    internal double From;
    internal bool HasFrom;
    internal double Index;
    internal bool HasIndex;
    internal string Place = "";
    internal bool HasPlace;
}

sealed class WorldTimer
{
    internal int Id;
    internal string Kind = "";
    internal string Source = "";
    internal double Remaining;
    internal double Interval;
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
    internal double Near = 0.1, Far = 100;
    internal double Mask = uint.MaxValue;
    internal string Projection = "perspective";
    internal double Size = 5;
    internal WorldNode? Owner;
    internal GfxComponent? Component;
    internal Pose? LocalPose;

    internal CameraState Clone() => (CameraState)MemberwiseClone();
}

sealed class SceneFog
{
    internal string Color = "#101418";
    internal string Mode = "linear";
    internal double Start;
    internal double End;
    internal double Density;
}

sealed class SceneSky
{
    internal string? Color;
    internal List<string>? Faces;
}

sealed class LoadedScene
{
    internal Dictionary<string, double>? Camera;
    internal string? CameraProjection;
    internal List<Realized> Placements = new();
    internal SceneFog? Fog;
    internal SceneSky? Sky;
}

sealed class WorldNode
{
    internal string Id = "";
    internal string ParentId = "";
    internal Pose Pose = new();
    internal List<GfxComponent> Components = new();
    internal bool Enabled = true;
    internal string Tag = "";
    internal int Layer;
    internal bool Started;
    internal bool Removing;
    internal string Scene = "";
    internal bool Persist;
    internal bool Base = true;
}

sealed class NodeSnapshot
{
    internal string Id = "";
    internal string Parent = "";
    internal List<string> Children = new();
    internal Pose Local = new();
    internal Pose World = new();
    internal bool Enabled = true;
    internal bool Active = true;
    internal string Tag = "";
    internal int Layer;
    internal string Scene = "";
    internal List<GfxComponent> Components = new();
}

sealed class GraphicsMaterial
{
    internal string Shader = "lit";
    internal string Color = "#ffffff";
    internal string Albedo = "";
    internal string Blend = "opaque";
    internal double Cutoff;
}

sealed class VisualSnapshot
{
    internal string Id = "";
    internal bool Mesh;
    internal bool Plane;
    internal double RightX, RightY, RightZ, DownX, DownY, DownZ;
    internal bool HasEndDown;
    internal double EndDownX, EndDownY, EndDownZ;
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
    internal string Frame = "";
    internal bool HasUv;
    internal float U0, V0, U1 = 1, V1 = 1;
    internal bool FlipX;
    internal bool FlipY;
    internal bool Tile;
    internal bool HasSlice;
    internal double SliceLeft;
    internal double SliceRight;
    internal double SliceTop;
    internal double SliceBottom;
    internal string Shape = "box";
    internal string MeshPath = "";
    internal float[]? MeshVertices;
    internal float[]? MeshUvs;
    internal bool Skinned;
    internal string MaterialPath = "";
    internal GraphicsMaterial? Material;
    internal string Space = "screen";
}


sealed class Particle2d
{
    internal double X;
    internal double Y;
    internal double Z;
    internal double Vx;
    internal double Vy;
    internal double Age;
    internal double Life;
    internal double Size;

    internal Particle2d Clone() => (Particle2d)MemberwiseClone();
}

readonly record struct RibbonPoint(double X, double Y, double Z, double Age = 0);

sealed partial class GraphicsWorld
{

    readonly record struct TileBox(string Id, WorldNode Node, double X, double Y, double Width, double Height);
    internal readonly record struct TilePoint(int Column, int Row);
    internal readonly record struct NavPoint(double X, double Y, double Z);

#if !MARINO_CAP_GRAPHICS_TILEMAP
    IEnumerable<TileBox> CollectTileBoxes()
    {
        yield break;
    }

    internal double Tile(string id, double column, double row)
    {
        throw Fail("Tilemaps are not in this build.");
    }

    internal void SetTile(string id, double column, double row, double tile)
    {
        throw Fail("Tilemaps are not in this build.");
    }

    internal List<TilePoint>? Path(string id, double fromColumn, double fromRow, double toColumn, double toRow)
    {
        throw Fail("Tilemaps are not in this build.");
    }

    internal List<NavPoint>? NavPath(string path, NavPoint from, NavPoint to)
    {
        throw Fail("Tilemaps are not in this build.");
    }

    internal void NavBlock(string path, double x, double z, double radius)
    {
        throw Fail("Tilemaps are not in this build.");
    }

    internal void NavClear(string path)
    {
        throw Fail("Tilemaps are not in this build.");
    }
#endif

#if !MARINO_CAP_GRAPHICS_FX
    internal void Emit(string id, double count)
    {
        throw Fail("Effects are not in this build.");
    }
#endif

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
        "width", "height", "depth", "anchorX", "anchorY", "color", "circle", "image", "shape", "mesh", "material",
        "sortingLayer", "order", "frame", "space", "flipX", "flipY", "tile", "slice",
    };
    // Field names and defaults match framework/graphics-components.json.
    static readonly string[] SpriteKeys =
    {
        "width", "height", "anchorX", "anchorY", "circle", "color", "image",
        "sortingLayer", "order", "enabled", "frame", "space", "flipX", "flipY", "tile", "slice",
        "camera", "lit",
    };
    static readonly string[] MeshKeys = { "shape", "width", "height", "depth", "color", "mesh", "material", "enabled" };
    static readonly string[] CameraKeys = { "x", "y", "z", "targetX", "targetY", "targetZ", "fov", "size", "near", "far", "mask" };
    static readonly string[] CameraComponentKeys = {
        "targetX", "targetY", "targetZ", "fov", "enabled", "projection", "size", "near", "far", "mask",
        "rect", "clear", "depth",
    };
    static readonly string[] LifecycleNames = {
        "awake", "start", "update", "fixedUpdate", "lateUpdate", "onEnable", "onDisable", "onDestroy",
    };

    readonly Dictionary<string, WorldNode> nodes = new();
    readonly List<string> order = new();
    readonly List<ScriptCall> calls = new();
    readonly List<WorldTimer> timers = new();
    CameraState? cameraOverride;
    bool draining;
    int serial;
    int timerSerial;

    internal GraphicsWorld(string viewId)
    {
        ViewId = viewId ?? "";
    }

    internal string ViewId { get; }
    internal bool Paused { get; private set; }
    internal bool Shadows { get; private set; } = true;
    internal SceneFog? Fog;
    internal SceneSky? Sky;
    bool lightNote;
    internal readonly List<string> Logs = new();
    internal double Time { get; private set; }
    internal double FrameDt { get; private set; }
    internal double TimeScale { get; private set; } = 1;
    internal double FixedStep { get; private set; } = 0.02;
    internal double Accumulator { get; private set; }
    internal double Alpha { get; private set; }

    internal List<string> OrderIds() => new(order);

    internal Realized FromCall(string kind, JsObject source)
    {
        RawObject raw = FromJsObject(source, keepUndefined: false);
        if (kind == "sprite" && raw.Has("image")) ReadImage(raw.Get("image"));
        var fields = new RawObject();
        fields.Props["type"] = new RawString { Value = kind };
        foreach (string name in kind == "sprite" ? SpriteKeys : MeshKeys)
        {
            if (name == "enabled" || !raw.Has(name)) continue;
            fields.Props[name] = raw.Get(name);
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
        bool enabled = true;
        if (raw.Has("enabled")) enabled = ReadBool(raw.Get("enabled"), "enabled");
        string tag = "";
        if (raw.Has("tag")) tag = ReadTag(raw.Get("tag"));
        int layer = 0;
        if (raw.Has("layer")) layer = ReadLayer(raw.Get("layer"));
        return new Realized
        {
            Id = id,
            Parent = parent,
            Enabled = enabled,
            Tag = tag,
            Layer = layer,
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
        ValidateMaterialChange(node, look);
        if (Present(source, "enabled"))
        {
            JsValue enabledValue = source.Get("enabled");
            if (!enabledValue.IsBoolean()) throw Fail("enabled must be a boolean.");
            ApplyEnabled(node, enabledValue.AsBoolean());
        }
        if (Present(source, "tag"))
        {
            JsValue tagValue = source.Get("tag");
            if (!tagValue.IsString()) throw Fail("tag must be a string.");
            node.Tag = tagValue.AsString();
        }
        if (Present(source, "layer"))
        {
            JsValue layerValue = source.Get("layer");
            node.Layer = ReadLayerValue(layerValue);
        }
        bool keepWorld = false;
        if (Present(source, "keepWorld"))
        {
            JsValue keep = source.Get("keepWorld");
            if (!keep.IsBoolean()) throw Fail("keepWorld must be a boolean.");
            keepWorld = keep.AsBoolean();
        }
        if (keepWorld && !hasParent) throw Fail("keepWorld requires parent.");
        Pose held = keepWorld ? WorldPose(node) : node.Pose;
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
        if (keepWorld) ApplyKeep(node, held);
        foreach (string name in PoseKeys)
        {
            if (pose.TryGetValue(name, out double value)) AssignPose(node.Pose, name, value);
        }
        GfxComponent? text = node.Components.FirstOrDefault(part => part.Type == "text");
        if (text != null && Present(source, "text"))
        {
            JsValue value = source.Get("text");
            if (!value.IsString()) throw Fail("text must be a string.");
            text.TextValue = value.AsString();
        }
        if (look.Count > 0) ApplyLook(node.Components, look, strict: false);
    }

    internal void ApplyRaw(string id, RawObject source)
    {
        WorldNode node = NodeOrThrow(id, "set");
        bool hasParent = false;
        string parent = "";
        if (source.Has("parent"))
        {
            if (source.Get("parent") is not RawString parentText)
            {
                throw Fail("parent must be a string.");
            }
            hasParent = true;
            parent = parentText.Value;
        }
        var pose = new Dictionary<string, double>();
        foreach (string name in PoseKeys)
        {
            if (!source.Has(name)) continue;
            pose[name] = ReadPoseValue(name, Finite(source.Get(name), name));
        }
        Dictionary<string, object> look = ReadLookMap(source);
        ValidateMaterialChange(node, look);
        if (source.Has("enabled")) ApplyEnabled(node, ReadBool(source.Get("enabled"), "enabled"));
        if (source.Has("tag")) node.Tag = ReadTag(source.Get("tag"));
        if (source.Has("layer")) node.Layer = ReadLayer(source.Get("layer"));
        bool keepWorld = source.Has("keepWorld") && ReadBool(source.Get("keepWorld"), "keepWorld");
        if (keepWorld && !hasParent) throw Fail("keepWorld requires parent.");
        Pose held = keepWorld ? WorldPose(node) : node.Pose;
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
        if (keepWorld) ApplyKeep(node, held);
        foreach (string name in PoseKeys)
        {
            if (pose.TryGetValue(name, out double value)) AssignPose(node.Pose, name, value);
        }
        GfxComponent? text = node.Components.FirstOrDefault(part => part.Type == "text");
        if (text != null && source.Has("text")) text.TextValue = ReadTextValue(source.Get("text"), "text");
        if (look.Count > 0) ApplyLook(node.Components, look, strict: false);
    }

    internal void SetComponentEnabled(string id, int index, bool enabled)
    {
        WorldNode node = NodeOrThrow(id, "setComponentEnabled");
        if (index < 0 || index >= node.Components.Count)
        {
            throw Fail($"Component index {index} is out of range.");
        }
        GfxComponent component = node.Components[index];
        bool was = component.Enabled;
        component.Enabled = enabled;
        if (component.Stored != null) component.Stored["enabled"] = enabled;
        if (was == enabled || component.Type != "script" || !Active(node)) return;
        if (was && component.OnDisable != null)
        {
            calls.Add(MakeCall(component.OnDisable, "onDisable", node.Id, false, component.Fields));
        }
        if (!was && component.OnEnable != null)
        {
            calls.Add(MakeCall(component.OnEnable, "onEnable", node.Id, false, component.Fields));
        }
    }

    internal int AddJson(string id, string json)
    {
        return AddStored(id, Normalize(ParseDocument(json, "Component", id)));
    }

    internal int AddFromJs(string id, JsObject source)
    {
        return AddStored(id, Normalize(FromJsObject(source, keepUndefined: false)));
    }

    internal int AddStored(string id, GfxComponent component)
    {
        WorldNode node = NodeOrThrow(id, "addComponent");
        if (component.Type == "mesh" && component.MaterialPath.Length > 0) MaterialAsset(component.MaterialPath);
        component.Started = false;
        node.Components.Add(component);
        try { FillPhysicsShapes(node); }
        catch { node.Components.RemoveAt(node.Components.Count - 1); throw; }
        if (component.Type == "script" && component.Enabled && component.Awake != null)
        {
            calls.Add(MakeCall(component.Awake, "awake", node.Id, false, component.Fields));
        }
        if (component.Type == "script" && component.Enabled && component.OnEnable != null && Active(node))
        {
            calls.Add(MakeCall(component.OnEnable, "onEnable", node.Id, false, component.Fields));
        }
        return node.Components.Count - 1;
    }

    internal void RemoveComponent(string id, int index)
    {
        WorldNode node = NodeOrThrow(id, "removeComponent");
        if (index < 0 || index >= node.Components.Count)
        {
            throw Fail($"Component index {index} is out of range.");
        }
        GfxComponent component = node.Components[index];
        string? disable = component.Type == "script" && component.Enabled && Active(node) ? component.OnDisable : null;
        string? destroy = component.Type == "script" && component.Enabled ? component.OnDestroy : null;
        Dictionary<string, object>? fields = component.Fields;
        node.Components.RemoveAt(index);
        if (disable != null) calls.Add(MakeCall(disable, "onDisable", node.Id, false, fields));
        if (destroy != null) calls.Add(MakeCall(destroy, "onDestroy", node.Id, false, fields));
    }

    internal List<(GfxComponent Component, int Index)> ComponentsOf(string id, string type)
    {
        WorldNode node = NodeOrThrow(id, "components");
        if (!SchemaKnown(type)) throw Fail($"Unknown component type '{type}'.");
        var found = new List<(GfxComponent Component, int Index)>();
        for (int index = 0; index < node.Components.Count; index++)
        {
            GfxComponent component = node.Components[index];
            if (component.Type == type) found.Add((component.Clone(), index));
        }
        return found;
    }

    internal void ApplyJson(string id, string json)
    {
        ApplyRaw(id, ParseDocument(json, "Fields", id));
    }

    internal Dictionary<string, double> ReadCameraFields(JsObject source)
    {
        var fields = new Dictionary<string, double>();
        foreach (string name in CameraKeys)
        {
            if (!Present(source, name)) continue;
            fields[name] = FiniteJs(source.Get(name), name);
            if (name == "size") Positive(fields[name], name);
        }
        return fields;
    }

    internal string? ReadCameraProjection(JsObject source)
    {
        if (!Present(source, "projection")) return null;
        JsValue value = source.Get("projection");
        if (!value.IsString() || value.AsString() is not ("perspective" or "orthographic"))
            throw Fail("projection must be perspective or orthographic.");
        return value.AsString();
    }

    internal CameraState PeekCamera(Dictionary<string, double> fields, bool replace = false, string? projection = null)
    {
        var first = FirstCamera();
        CameraState next;
        if (first is { } camera)
        {
            next = CameraFor(camera.Node, camera.Component);
            Pose local = camera.Node.Pose.Clone();
            foreach (string axis in new[] { "x", "y", "z" })
                if (fields.TryGetValue(axis, out double value)) AssignPose(local, axis, value);
            Pose world = WorldPose(camera.Node, local);
            next.X = world.X; next.Y = world.Y; next.Z = world.Z;
            next.Owner = camera.Node;
            next.Component = camera.Component;
            next.LocalPose = local;
        }
        else next = replace || cameraOverride == null ? new CameraState() : cameraOverride.Clone();
        foreach (var pair in fields)
        {
            if (first != null && pair.Key is ("x" or "y" or "z")) continue;
            AssignCamera(next, pair.Key, pair.Value);
        }
        if (projection != null) next.Projection = projection;
        if (!(next.Fov > 0 && next.Fov < 180))
        {
            throw Fail("fov must be between 0 and 180 degrees.");
        }
        ValidateCameraClip(next.Near, next.Far);
        ValidateCameraMask(next.Mask);
        return next;
    }

    internal void CommitCamera(CameraState next)
    {
        if (next.Owner is WorldNode node && next.Component is GfxComponent camera && next.LocalPose is Pose local)
        {
            node.Pose.X = local.X; node.Pose.Y = local.Y; node.Pose.Z = local.Z;
            camera.TargetX = next.TargetX; camera.TargetY = next.TargetY; camera.TargetZ = next.TargetZ;
            camera.Fov = next.Fov; camera.Projection = next.Projection; camera.CameraSize = next.Size;
            camera.CameraNear = next.Near; camera.CameraFar = next.Far; camera.CameraMask = next.Mask;
            cameraOverride = null;
        }
        else cameraOverride = next;
    }

    internal Realized Instantiate(JsObject source, string basePath)
    {
        RawObject raw = FromJsObject(source, keepUndefined: true);
        bool fill = !raw.Has("id") || raw.Get("id") is RawUndefined ||
            raw.Get("id") is RawString text && text.Value.Length == 0;
        if (fill) raw.Props["id"] = new RawString { Value = UniqueId() };
        Placement placement = ParsePlacement(raw, nested: false);
        return Realize(placement, basePath, new List<string>(), new HashSet<string>(), basePath);
    }

    internal static Func<string, string>? ResourceText;

    internal static LoadedScene LoadFile(string scenePath)
    {
        RawObject document = ParseDocument(ReadText(scenePath), "Scene", scenePath);
        return LoadDocument(document, scenePath);
    }

    internal static LoadedScene LoadText(string text, string scenePath)
    {
        return LoadDocument(ParseDocument(text, "Scene", scenePath), scenePath);
    }

    internal string Place(Realized spec, string parentId = "")
    {
        if (parentId.Length == 0) ValidateMaterials(spec);
        if (string.IsNullOrEmpty(spec.Id)) throw Fail("A graphics object requires a non-empty id.");
        if (nodes.ContainsKey(spec.Id))
        {
            throw Fail($"A graphics object with id '{spec.Id}' already exists.");
        }
        var node = new WorldNode
        {
            Id = spec.Id,
            Enabled = spec.Enabled,
            Tag = spec.Tag,
            Layer = spec.Layer,
            Scene = spec.Scene,
            Persist = spec.Persist,
            Base = spec.Base,
            Pose = spec.Pose.Clone(),
            Components = spec.Components.Select(item => item.Clone()).ToList(),
        };
        nodes[node.Id] = node;
        try
        {
            Link(node, parentId.Length > 0 ? parentId : spec.Parent);
            FillPhysicsShapes(node);
        }
        catch
        {
            nodes.Remove(node.Id);
            throw;
        }
        InsertOrder(node.Id, node.ParentId);
        Queue(node, "awake");
        if (Active(node)) Queue(node, "onEnable");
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
            bool live = Active(node);
            var scripts = OrderedScripts(node).Where(entry => entry.Enabled).ToList();
            if (live)
            {
                foreach (GfxComponent script in scripts)
                {
                    if (script.OnDisable != null)
                    {
                        calls.Add(MakeCall(script.OnDisable, "onDisable", node.Id, false, script.Fields));
                    }
                }
            }
            var destroying = scripts.Where(entry => entry.OnDestroy != null).ToList();
            if (destroying.Count == 0)
            {
                calls.Add(MakeCall("", "onDestroy", node.Id, true, null));
            }
            else
            {
                for (int index = 0; index < destroying.Count; index++)
                {
                    calls.Add(MakeCall(destroying[index].OnDestroy!, "onDestroy", node.Id,
                        index == destroying.Count - 1, destroying[index].Fields));
                }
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
            Enabled = node.Enabled,
            Active = Active(node),
            Tag = node.Tag,
            Layer = node.Layer,
            Scene = node.Scene,
            Components = node.Components.Select(item => item.Clone()).ToList(),
        };
    }

    internal VisualSnapshot Visual(string id)
    {
        WorldNode node = NodeOrThrow(id, "get");
        GfxComponent? component = node.Components.FirstOrDefault(item => item.Type is "sprite" or "mesh" or "skin");
        if (component == null) throw Fail($"Graphics object '{id}' has no sprite or mesh.");
        VisualSnapshot visual = MakeVisual(component, WorldPose(node));
        if (component.Type is "mesh" or "skin") AttachMeshAssets(visual, component);
        if (component.Type == "skin")
        {
            visual.Skinned = true;
            DeformSkin(visual, component);
        }
        visual.Id = id;
        return visual;
    }

    sealed class Pp13Light
    {
        internal int Kind;
        internal double R = 1, G = 1, B = 1;
        internal double Intensity = 1, Range = 10, Angle = 30;
        internal double X, Y, Z, Dx, Dy, Dz;
        internal bool Shadow;
    }

    static bool StoredBool(GfxComponent component, string name, bool fallback)
    {
        return component.Stored != null && component.Stored.TryGetValue(name, out object? value) && value is bool flag
            ? flag : fallback;
    }

    static double StoredNumber(GfxComponent component, string name, double fallback)
    {
        return component.Stored != null && component.Stored.TryGetValue(name, out object? value) && value is double number
            ? number : fallback;
    }

    static string StoredText(GfxComponent component, string name, string fallback)
    {
        return component.Stored != null && component.Stored.TryGetValue(name, out object? value) && value is string text
            ? text : fallback;
    }

    static float[] Pp13Rgb(string hex)
    {
        if (string.IsNullOrEmpty(hex) || hex.Length < 7 || hex[0] != '#') return new[] { 1f, 1f, 1f };
        try { return ToColor(hex); }
        catch { return new[] { 1f, 1f, 1f }; }
    }

    List<Pp13Light> Pp13Lights()
    {
        var found = new List<Pp13Light>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            foreach (GfxComponent component in node.Components)
            {
                if (component.Type != "light" || !component.Enabled) continue;
                string kind = StoredText(component, "kind", "directional");
                float[] rgb = Pp13Rgb(StoredText(component, "color", "#ffffff"));
                Pose pose = WorldPose(node);
                double rx = pose.RotationX * Math.PI / 180.0;
                double ry = pose.RotationY * Math.PI / 180.0;
                double rz = pose.RotationZ * Math.PI / 180.0;
                double x = 0, y = 0, z = 1;
                double c = Math.Cos(rx), s = Math.Sin(rx);
                double ny = y * c - z * s, nz = y * s + z * c;
                y = ny; z = nz;
                c = Math.Cos(ry); s = Math.Sin(ry);
                double nx = x * c + z * s;
                nz = -x * s + z * c;
                x = nx; z = nz;
                c = Math.Cos(rz); s = Math.Sin(rz);
                nx = x * c - y * s;
                ny = x * s + y * c;
                found.Add(new Pp13Light
                {
                    Kind = kind == "point" ? 1 : kind == "spot" ? 2 : 0,
                    R = rgb[0], G = rgb[1], B = rgb[2],
                    Intensity = StoredNumber(component, "intensity", 1),
                    Range = StoredNumber(component, "range", 10),
                    Angle = StoredNumber(component, "angle", 30),
                    X = pose.X, Y = pose.Y, Z = pose.Z,
                    Dx = -nx, Dy = -ny, Dz = -z,
                    Shadow = StoredBool(component, "shadow", false),
                });
            }
        }
        return found;
    }

    void Pp13NoteLights()
    {
        if (lightNote) return;
        if (Pp13Lights().Count > 4)
        {
            lightNote = true;
            Logs.Add("Light limit is 4.");
        }
    }

    string Pp13Tint(string hex, double x, double y, double z)
    {
        float[] baseRgb = Pp13Rgb(hex);
        double[] sum = { 0, 0, 0 };
        int points = 0;
        foreach (Pp13Light light in Pp13Lights())
        {
            if (light.Kind == 0)
            {
                sum[0] += light.R * light.Intensity;
                sum[1] += light.G * light.Intensity;
                sum[2] += light.B * light.Intensity;
                continue;
            }
            if (points >= 4) continue;
            points += 1;
            double dx = x - light.X, dy = y - light.Y, dz = z - light.Z;
            double distance = Math.Sqrt(dx * dx + dy * dy + dz * dz);
            double span = light.Range > 0 ? light.Range : 10;
            double gain = 1.0 / (1.0 + (distance * distance) / (span * span));
            if (light.Kind == 2)
            {
                double ldy = light.Dy != 0 ? light.Dy : -1;
                double reach = Math.Sqrt(light.Dx * light.Dx + ldy * ldy + light.Dz * light.Dz);
                if (reach == 0) reach = 1;
                double dot = distance == 0 ? 1 : -(dx * light.Dx + dy * ldy + dz * light.Dz) / (distance * reach);
                double limit = Math.Cos(light.Angle * Math.PI / 180.0);
                if (dot <= limit) gain = 0;
            }
            sum[0] += light.R * light.Intensity * gain;
            sum[1] += light.G * light.Intensity * gain;
            sum[2] += light.B * light.Intensity * gain;
        }
        string Channel(double value, double weight)
        {
            double c = Math.Clamp(value * weight, 0, 1);
            int byteValue = (int)Math.Floor(c * 255.0 + 0.5);
            return byteValue.ToString("x2", CultureInfo.InvariantCulture);
        }
        string color = "#" + Channel(baseRgb[0], sum[0]) + Channel(baseRgb[1], sum[1]) + Channel(baseRgb[2], sum[2]);
        if (hex.Length == 9) color += hex.Substring(7).ToLowerInvariant();
        return color;
    }

    internal void SetQuality(bool shadows)
    {
        Shadows = shadows;
    }

    internal string ShadowPassesJson()
    {
        bool depth = false;
        if (Shadows)
        {
            List<Pp13Light> lights = Pp13Lights();
            for (int index = 0; index < lights.Count && index < 4; index++)
            {
                if (lights[index].Kind == 0 && lights[index].Shadow)
                {
                    depth = true;
                    break;
                }
            }
        }
        return depth
            ? "[{\"pass\":\"depth\",\"size\":1024,\"bias\":0.005,\"clamp\":50},{\"pass\":\"color\",\"samples\":true}]"
            : "[{\"pass\":\"color\"}]";
    }

    internal double FogFactor(double distance)
    {
        if (Fog == null) return 0;
        if (Fog.Mode == "exp") return 1.0 - Math.Exp(-Fog.Density * distance);
        if (Fog.End == Fog.Start) return distance >= Fog.End ? 1 : 0;
        double t = (distance - Fog.Start) / (Fog.End - Fog.Start);
        return t < 0 ? 0 : t > 1 ? 1 : t;
    }

    static string Pp13Number(double value)
    {
        if (value == 0) return "0";
        if (double.IsFinite(value) && value == Math.Floor(value) && Math.Abs(value) < 1e15)
            return ((long)value).ToString(CultureInfo.InvariantCulture);
        return value.ToString("R", CultureInfo.InvariantCulture);
    }

    static string Pp13Text(string value)
    {
        return "\"" + value.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
    }

    internal string RenderInfoJson()
    {
        var text = new System.Text.StringBuilder();
        text.Append("{\"fog\":");
        if (Fog == null) text.Append("null");
        else
        {
            text.Append("{\"color\":").Append(Pp13Text(Fog.Color));
            text.Append(",\"mode\":").Append(Pp13Text(Fog.Mode));
            text.Append(",\"start\":").Append(Pp13Number(Fog.Start));
            text.Append(",\"end\":").Append(Pp13Number(Fog.End));
            text.Append(",\"density\":").Append(Pp13Number(Fog.Density));
            text.Append('}');
        }
        text.Append(",\"sky\":");
        if (Sky == null) text.Append("null");
        else if (Sky.Faces != null)
        {
            text.Append("{\"faces\":[");
            for (int index = 0; index < Sky.Faces.Count; index++)
            {
                if (index > 0) text.Append(',');
                text.Append(Pp13Text(Sky.Faces[index]));
            }
            text.Append("]}");
        }
        else text.Append(Pp13Text(Sky.Color ?? ""));
        text.Append(",\"quality\":{\"shadows\":").Append(Shadows ? "true" : "false").Append("}}");
        return text.ToString();
    }

    internal string LogsJson()
    {
        var text = new System.Text.StringBuilder("[");
        for (int index = 0; index < Logs.Count; index++)
        {
            if (index > 0) text.Append(',');
            text.Append(Pp13Text(Logs[index]));
        }
        return text.Append(']').ToString();
    }

    internal List<VisualSnapshot> Visuals()
    {
        Pp13NoteLights();
        var meshes = new List<VisualSnapshot>();
        var sprites = new List<(VisualSnapshot Visual, int Layer, double Order, int Scene)>();
        var controls = new List<VisualSnapshot>();
        CameraState activeCamera = Cameras().FirstOrDefault() ?? new CameraState();
        double cameraMask = activeCamera.Mask;
        int scene = 0;
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            Pose pose = WorldPose(node);
            var canvasLayout = CanvasLayout(node);
            bool worldCanvas = canvasLayout != null && canvasLayout.Value.Canvas.CanvasMode == "world";
            bool layerVisible = CameraLayerVisible(cameraMask, node.Layer);
            CanvasFrame? canvasFrame = worldCanvas
                ? WorldCanvasFrame(node, canvasLayout!.Value.Owner, canvasLayout.Value.Canvas) : null;
            Pose uiPose = worldCanvas ? new Pose() : pose;
            CanvasRect? uiRect = canvasLayout == null ? null : worldCanvas
                ? ScreenRect(canvasLayout.Value.Rect) : canvasLayout.Value.Rect;
            var pictures = node.Components.Where(item => item.Type is "sprite" or "mesh" or "skin").ToList();
            for (int index = 0; index < pictures.Count; index++)
            {
                if (!pictures[index].Enabled) continue;
                if (!layerVisible && (pictures[index].Type is "mesh" or "skin" ||
                    worldCanvas || pictures[index].Space == "world")) continue;
                VisualSnapshot visual = MakeVisual(pictures[index], worldCanvas && pictures[index].Type == "sprite" ? uiPose : pose);
                if (pictures[index].Type is "mesh" or "skin") AttachMeshAssets(visual, pictures[index]);
                if (pictures[index].Type == "skin")
                {
                    visual.Skinned = true;
                    DeformSkin(visual, pictures[index]);
                }
                if (pictures[index].Type == "sprite" && uiRect is CanvasRect rect)
                {
                    visual.X = rect.X; visual.Y = rect.Y;
                    visual.Width = rect.Width * uiPose.ScaleX; visual.Height = rect.Height * uiPose.ScaleY;
                    visual.AnchorX = 0; visual.AnchorY = 0;
                    if (canvasFrame is CanvasFrame spriteFrame)
                    {
                        visual.Rotation = uiPose.Rotation;
                        ProjectCanvasVisual(visual, spriteFrame);
                    }
                }
                visual.Id = pictures.Count == 1 ? id : $"{id}#{index}";
                if (pictures[index].Type == "sprite" && StoredBool(pictures[index], "lit", false) &&
                    pictures[index].Space != "screen")
                {
                    visual.Color = Pp13Tint(visual.Color, visual.X, visual.Y, visual.Z);
                }
                if (pictures[index].Type == "sprite")
                {
                    sprites.Add((visual, pictures[index].SortingLayer, pictures[index].Order, scene));
                }
                else meshes.Add(visual);
                scene += 1;
            }
            GfxComponent? widget = node.Components.FirstOrDefault(part =>
                part.Enabled && part.Type is "button" or "slider" or "toggle");
            if (widget != null && uiRect is CanvasRect bounds && (!worldCanvas || layerVisible))
                foreach (VisualSnapshot visual in WidgetVisuals(node, widget, uiPose, bounds))
                {
                    if (canvasFrame is CanvasFrame widgetFrame) ProjectCanvasVisual(visual, widgetFrame);
                    sprites.Add((visual, 0, 0, scene++));
                }
            GfxComponent? text = node.Components.FirstOrDefault(part => part.Type == "text" && part.Enabled);
            if (text != null && (layerVisible || !worldCanvas && text.Space != "world"))
            {
                GfxComponent renderText = text;
                if (worldCanvas)
                {
                    renderText = text.Clone();
                    renderText.Space = "screen";
                }
                foreach (VisualSnapshot glyph in TextVisuals(node, renderText, uiPose, uiRect))
                {
                    if (canvasFrame is CanvasFrame textFrame) ProjectCanvasVisual(glyph, textFrame);
                    sprites.Add((glyph, text.SortingLayer, text.Order, scene++));
                }
            }
            GfxComponent? lod = node.Components.FirstOrDefault(item => item.Type == "lod" && item.Enabled);
            if (lod != null && lod.Stored != null && lod.Stored.TryGetValue("levels", out object? levelsValue) &&
                levelsValue is List<object?> levels && levels.Count > 0)
            {
                double distance = Math.Sqrt(
                    (pose.X - activeCamera.X) * (pose.X - activeCamera.X) +
                    (pose.Y - activeCamera.Y) * (pose.Y - activeCamera.Y) +
                    (pose.Z - activeCamera.Z) * (pose.Z - activeCamera.Z));
                var sorted = levels.OfType<Dictionary<string, object?>>()
                    .OrderBy(level => level.TryGetValue("distance", out object? value) && value is double number ? number : 0)
                    .ToList();
                string chosen = sorted.Count == 0 ? "" : GetStoredString(sorted[^1], "mesh");
                foreach (Dictionary<string, object?> level in sorted)
                {
                    double levelDistance = level.TryGetValue("distance", out object? number) && number is double d ? d : 0;
                    if (levelDistance > distance)
                    {
                        chosen = GetStoredString(level, "mesh");
                        break;
                    }
                }
                if (chosen.Length > 0)
                {
                    VisualSnapshot lodVisual = new()
                    {
                        Mesh = true, Shape = "box", Id = $"{id}#lod",
                        X = pose.X, Y = pose.Y, Z = pose.Z,
                        Width = pose.ScaleX, Height = pose.ScaleY, Depth = pose.ScaleZ,
                        RotationX = pose.RotationX, RotationY = pose.RotationY, RotationZ = pose.RotationZ,
                        Color = "#ffffff",
                    };
                    var asset = MeshAsset(chosen);
                    lodVisual.MeshPath = chosen;
                    lodVisual.MeshVertices = asset.Vertices;
                    lodVisual.MeshUvs = asset.Uvs;
                    meshes.Add(lodVisual);
                }
            }
#if MARINO_CAP_GRAPHICS_TILEMAP
            GfxComponent? tilemap = node.Components.FirstOrDefault(item => item.Type == "tilemap" && item.Enabled);
            if (tilemap != null && layerVisible)
            {
                TilesetAsset set = Tileset(tilemap.TileSet);
                string image = set.Atlas.Length == 0 ? "" : ReadImage(new RawString { Value = set.Atlas });
                for (int row = 0; row < tilemap.TileRows; row++)
                for (int column = 0; column < tilemap.TileColumns; column++)
                {
                    double tile = TileAt(tilemap, column, row);
                    if (tile == 0) continue;
                    set.Frames.TryGetValue(tile, out string? frame);
                    sprites.Add((new VisualSnapshot
                    {
                        Id = $"{id}#{column},{row}",
                        X = pose.X + column * tilemap.TileCell, Y = pose.Y + row * tilemap.TileCell, Z = pose.Z,
                        Width = tilemap.TileCell, Height = tilemap.TileCell, AnchorX = 0, AnchorY = 0,
                        Color = "#ffffff", Image = image, Frame = image.Length == 0 ? "" : frame ?? "", Space = "world",
                    }, tilemap.SortingLayer, tilemap.Order, scene++));
                }
            }
#endif
#if MARINO_CAP_GRAPHICS_FX
            GfxComponent? emitter = node.Components.FirstOrDefault(item => item.Type == "particles" && item.Enabled);
            if (emitter != null && (layerVisible || emitter.Space != "world"))
            {
                for (int index = 0; index < emitter.Particles.Count; index++)
                {
                    Particle2d particle = emitter.Particles[index];
                    double progress = Math.Clamp(particle.Age / particle.Life, 0, 1);
                    double size = particle.Size + (emitter.ParticleSizeEnd - particle.Size) * progress;
                    sprites.Add((new VisualSnapshot
                    {
                        Id = $"{id}#particle{index}",
                        X = particle.X, Y = particle.Y, Z = particle.Z,
                        Width = size, Height = size,
                        AnchorX = 0.5, AnchorY = 0.5,
                        Color = ParticleColor(emitter.Color, emitter.ParticleColorEnd, progress),
                        Image = emitter.Image, Frame = emitter.Frame,
                        Space = emitter.Space,
                    }, emitter.SortingLayer, emitter.Order, scene++));
                }
            }
            if (layerVisible)
            {
                foreach (string kind in new[] { "line", "trail" })
                {
                    GfxComponent? ribbon = node.Components.FirstOrDefault(item => item.Type == kind && item.Enabled);
                    if (ribbon == null) continue;
                    foreach (VisualSnapshot visual in RibbonVisuals(id, ribbon, pose, activeCamera))
                        sprites.Add((visual, 0, 0, scene++));
                }
            }
#endif
            for (int index = 0; index < node.Components.Count; index++)
            {
                GfxComponent component = node.Components[index];
                if (!component.Enabled || component.Type is not ("stick" or "touchButton")) continue;
                if (!layerVisible && component.Space == "world") continue;
                double radius = component.Radius;
                bool driven = component.Type == "stick" && component.HasDrive;
                VisualSnapshot Control(string suffix, double x, double y, double size, string color) => new()
                {
                    Id = $"{id}#control{index}-{suffix}", X = x, Y = y, Z = pose.Z,
                    Width = size, Height = size, AnchorX = 0.5, AnchorY = 0.5, Circle = true,
                    Color = color, Space = component.Space,
                    Rotation = component.Space == "world" ? pose.RotationZ : pose.Rotation,
                };
                controls.Add(Control("base", pose.X, pose.Y, radius * 2, component.BaseColor));
                controls.Add(Control("knob", pose.X + (driven ? component.DriveX * radius : 0),
                    pose.Y - (driven ? component.DriveY * radius : 0), radius, component.KnobColor));
            }
        }
        sprites.Sort((left, right) =>
        {
            int layer = left.Layer.CompareTo(right.Layer);
            if (layer != 0) return layer;
            int drawOrder = left.Order.CompareTo(right.Order);
            if (drawOrder != 0) return drawOrder;
            return left.Scene.CompareTo(right.Scene);
        });
        var list = new List<VisualSnapshot>(meshes);
        foreach (var sprite in sprites) list.Add(sprite.Visual);
        list.AddRange(controls);
        return list;
    }

    sealed class MeshSkinData
    {
        internal List<float[]> InverseBinds = new();
        internal List<int[]> Joints = new();
        internal List<float[]> Weights = new();
    }

    readonly Dictionary<string, MeshSkinData?> meshSkins = new();

    MeshSkinData? MeshSkin(string meshPath)
    {
        if (meshSkins.TryGetValue(meshPath, out MeshSkinData? cached)) return cached;
        MeshSkinData? skin = null;
        string sidecar = meshPath.EndsWith(".mesh", StringComparison.Ordinal)
            ? meshPath[..^5] + ".json" : meshPath + ".json";
        string json;
        try { json = ReadText(sidecar); }
        catch (Exception) { meshSkins[meshPath] = null; return null; }
        using JsonDocument document = JsonDocument.Parse(json);
        if (document.RootElement.ValueKind == JsonValueKind.Object &&
            document.RootElement.TryGetProperty("skin", out JsonElement skinElement) &&
            skinElement.ValueKind == JsonValueKind.Object)
        {
            skin = new MeshSkinData();
            if (skinElement.TryGetProperty("bones", out JsonElement bones) && bones.ValueKind == JsonValueKind.Array)
            {
                if (bones.GetArrayLength() > 64) throw Fail($"Skin '{meshPath}' exceeds 64 bones.");
                foreach (JsonElement bone in bones.EnumerateArray())
                {
                    float[] inverse = new float[16];
                    for (int i = 0; i < 16; i++) inverse[i] = i % 5 == 0 ? 1 : 0;
                    if (bone.ValueKind == JsonValueKind.Object &&
                        bone.TryGetProperty("inverseBind", out JsonElement values) &&
                        values.ValueKind == JsonValueKind.Array)
                    {
                        int i = 0;
                        foreach (JsonElement value in values.EnumerateArray())
                        {
                            if (i < 16) inverse[i++] = value.GetSingle();
                        }
                    }
                    skin.InverseBinds.Add(inverse);
                }
            }
            if (skinElement.TryGetProperty("joints", out JsonElement joints) && joints.ValueKind == JsonValueKind.Array)
            {
                foreach (JsonElement row in joints.EnumerateArray())
                {
                    int[] four = new int[4];
                    if (row.ValueKind == JsonValueKind.Array)
                    {
                        int i = 0;
                        foreach (JsonElement value in row.EnumerateArray())
                            if (i < 4) four[i++] = value.GetInt32();
                    }
                    skin.Joints.Add(four);
                }
            }
            if (skinElement.TryGetProperty("weights", out JsonElement weights) && weights.ValueKind == JsonValueKind.Array)
            {
                foreach (JsonElement row in weights.EnumerateArray())
                {
                    float[] four = { 1, 0, 0, 0 };
                    if (row.ValueKind == JsonValueKind.Array)
                    {
                        int i = 0;
                        foreach (JsonElement value in row.EnumerateArray())
                            if (i < 4) four[i++] = value.GetSingle();
                    }
                    skin.Weights.Add(four);
                }
            }
        }
        meshSkins[meshPath] = skin;
        return skin;
    }

    static double[] SkinPoseMatrix(Pose pose)
    {
        const double rad = Math.PI / 180.0;
        double cx = Math.Cos(pose.RotationX * rad), sx = Math.Sin(pose.RotationX * rad);
        double cy = Math.Cos(pose.RotationY * rad), sy = Math.Sin(pose.RotationY * rad);
        double cz = Math.Cos(pose.RotationZ * rad), sz = Math.Sin(pose.RotationZ * rad);
        double r00 = cz * cy, r01 = cz * sy * sx - sz * cx, r02 = cz * sy * cx + sz * sx;
        double r10 = sz * cy, r11 = sz * sy * sx + cz * cx, r12 = sz * sy * cx - cz * sx;
        double r20 = -sy, r21 = cy * sx, r22 = cy * cx;
        return new[] {
            r00 * pose.ScaleX, r01 * pose.ScaleY, r02 * pose.ScaleZ, pose.X,
            r10 * pose.ScaleX, r11 * pose.ScaleY, r12 * pose.ScaleZ, pose.Y,
            r20 * pose.ScaleX, r21 * pose.ScaleY, r22 * pose.ScaleZ, pose.Z,
            0.0, 0.0, 0.0, 1.0,
        };
    }

    static double[] SkinMultiply(double[] left, float[] right)
    {
        double[] output = new double[16];
        for (int row = 0; row < 4; row++)
            for (int col = 0; col < 4; col++)
            {
                double sum = 0;
                for (int k = 0; k < 4; k++) sum += left[row * 4 + k] * right[k * 4 + col];
                output[row * 4 + col] = sum;
            }
        return output;
    }

    void DeformSkin(VisualSnapshot visual, GfxComponent component)
    {
        if (component.MeshPath.Length == 0 || visual.MeshVertices == null) return;
        MeshSkinData? skin = MeshSkin(component.MeshPath);
        if (skin == null) return;
        var asset = MeshAsset(component.MeshPath);
        double[][] palette = new double[skin.InverseBinds.Count][];
        bool[] valid = new bool[skin.InverseBinds.Count];
        for (int bone = 0; bone < skin.InverseBinds.Count && bone < 64; bone++)
        {
            if (bone >= component.Bones.Count) continue;
            string id = component.Bones[bone];
            if (id.Length == 0 || !nodes.TryGetValue(id, out WorldNode? boneNode) || boneNode.Removing) continue;
            palette[bone] = SkinMultiply(SkinPoseMatrix(WorldPose(boneNode)), skin.InverseBinds[bone]);
            valid[bone] = true;
        }
        float[] vertices = (float[])visual.MeshVertices.Clone();
        int count = vertices.Length / 6;
        for (int item = 0; item < count; item++)
        {
            int source = asset.Indices.Length > item ? asset.Indices[item] : item;
            double px = vertices[item * 6], py = vertices[item * 6 + 1], pz = vertices[item * 6 + 2];
            double rx = 0, ry = 0, rz = 0;
            for (int channel = 0; channel < 4; channel++)
            {
                int joint = source < skin.Joints.Count ? skin.Joints[source][channel] : 0;
                double weight = source < skin.Weights.Count ? skin.Weights[source][channel] : (channel == 0 ? 1 : 0);
                if (joint < 0 || joint >= 64 || !valid[joint]) continue;
                double[] matrix = palette[joint];
                rx += weight * (matrix[0] * px + matrix[1] * py + matrix[2] * pz + matrix[3]);
                ry += weight * (matrix[4] * px + matrix[5] * py + matrix[6] * pz + matrix[7]);
                rz += weight * (matrix[8] * px + matrix[9] * py + matrix[10] * pz + matrix[11]);
            }
            vertices[item * 6] = (float)rx;
            vertices[item * 6 + 1] = (float)ry;
            vertices[item * 6 + 2] = (float)rz;
        }
        visual.MeshVertices = vertices;
    }

    static string GetStoredString(Dictionary<string, object?> level, string name)
    {
        return level.TryGetValue(name, out object? value) && value is string text ? text : "";
    }

    internal string MeshCallsJson()
    {
        var calls = new List<Dictionary<string, object?>>();
        foreach (VisualSnapshot visual in Visuals())
        {
            if (!visual.Mesh) continue;
            string blend = visual.Material?.Blend ?? "opaque";
            bool transparent = blend == "alpha" && !(visual.Material != null && visual.Material.Cutoff > 0);
            bool shared = !transparent && !visual.Skinned;
            string materialKey = visual.Material == null ? "" :
                string.Join("\0", visual.Material.Shader, visual.Material.Albedo, visual.Material.Blend, visual.Material.Color);
            string meshKey = visual.MeshPath.Length > 0 ? visual.MeshPath : visual.Shape;
            string key = shared ? meshKey + "\0" + materialKey : "";
            var instance = new Dictionary<string, object?>
            {
                ["x"] = visual.X, ["y"] = visual.Y, ["z"] = visual.Z,
                ["rotationX"] = visual.RotationX, ["rotationY"] = visual.RotationY, ["rotationZ"] = visual.RotationZ,
                ["width"] = visual.Width, ["height"] = visual.Height, ["depth"] = visual.Depth,
                ["color"] = visual.Color,
            };
            if (shared && calls.Count > 0 && (string?)calls[^1]["key"] == key && key.Length > 0)
            {
                ((List<Dictionary<string, object?>>)calls[^1]["instances"]!).Add(instance);
            }
            else
            {
                calls.Add(new Dictionary<string, object?>
                {
                    ["key"] = key,
                    ["mesh"] = meshKey,
                    ["material"] = materialKey,
                    ["blend"] = transparent ? "alpha" : "opaque",
                    ["instances"] = new List<Dictionary<string, object?>> { instance },
                });
            }
        }
        return System.Text.Json.JsonSerializer.Serialize(calls);
    }

    internal VisualSnapshot? VisualById(string id)
    {
        return Visuals().FirstOrDefault(item => item.Id == id);
    }

    (WorldNode Node, GfxComponent Component)? FirstCamera()
    {
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? camera = node.Components.FirstOrDefault(item => item.Type == "camera" && item.Enabled);
            if (camera == null) continue;
            return (node, camera);
        }
        return null;
    }

    CameraState CameraFor(WorldNode node, GfxComponent camera)
    {
        Pose pose = WorldPose(node);
        return new CameraState
        {
            X = pose.X, Y = pose.Y, Z = pose.Z,
            TargetX = camera.TargetX, TargetY = camera.TargetY, TargetZ = camera.TargetZ,
            Fov = camera.Fov, Near = camera.CameraNear, Far = camera.CameraFar, Mask = camera.CameraMask,
            Projection = camera.Projection, Size = camera.CameraSize,
        };
    }

    internal List<CameraState> Cameras()
    {
        var first = FirstCamera();
        if (first is { } camera) return new List<CameraState> { CameraFor(camera.Node, camera.Component) };
        if (cameraOverride != null) return new List<CameraState> { cameraOverride.Clone() };
        return new List<CameraState>();
    }

    internal void SetPause(bool paused) => Paused = paused;

    internal void SetTimeScale(double scale)
    {
        double number = FiniteNumber(scale, "timeScale");
        if (number < 0) throw Fail("timeScale must be a finite number of 0 or more.");
        TimeScale = number;
    }

    internal void SetFixedStep(double step)
    {
        double number = FiniteNumber(step, "fixed step");
        if (!(number > 0) || number > 0.1) throw Fail("fixed step must be greater than 0 and at most 0.1.");
        FixedStep = number;
    }

    internal void StepFixed(Action<ScriptCall> invoke)
    {
        if (Paused || TimeScale == 0) return;
        double slice = FixedStep * TimeScale;
        if (!(slice > 0)) return;
        Accumulator += FrameDt;
        double savedTime = Time;
        double savedDt = FrameDt;
        double basis = savedTime - savedDt;
        int count = 0;
        while (Accumulator + 1e-12 >= slice && count < 4)
        {
            Accumulator -= slice;
            if (Accumulator < 1e-12) Accumulator = 0;
            count += 1;
            Time = basis + count * slice;
            QueuePhase("fixedUpdate");
            Drain(invoke);
#if MARINO_CAP_GRAPHICS_PHYSICS2D
            StepPhysics2d(slice);
#endif
#if MARINO_CAP_GRAPHICS_PHYSICS3D
            StepCharacters3d(slice);
            StepPhysics3d(slice);
#endif
#if MARINO_CAP_GRAPHICS_FX
            StepParticles(slice);
#endif
            Drain(invoke);
        }
        Time = savedTime;
        FrameDt = savedDt;
        Alpha = Accumulator / slice;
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
            if (node.Removing || !Active(node)) continue;
            Queue(node, "start");
            foreach (GfxComponent script in node.Components)
            {
                if (script.Type == "script") script.Started = true;
            }
            node.Started = true;
        }
    }

    internal void QueuePhase(string type)
    {
        if (Paused) return;
        if (type != "update" && type != "lateUpdate" && type != "fixedUpdate")
        {
            throw Fail($"Unknown world phase '{type}'.");
        }
        foreach (string id in OrderIds())
        {
            WorldNode node = nodes[id];
            if (!node.Removing && node.Started && Active(node)) Queue(node, type);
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
        StartAwakeAudio();
    }

    internal bool HasMotion()
    {
        if (timers.Count > 0) return true;
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing) continue;
            foreach (GfxComponent script in node.Components)
            {
                if (script.Type != "script") continue;
                if (!script.Started || script.Update != null || script.LateUpdate != null || script.FixedUpdate != null) return true;
            }
            foreach (GfxComponent component in node.Components)
            {
                if (component.Type == "animator" && component.Enabled) return true;
                if (component.Type == "follow" && component.Enabled && Active(node)) return true;
                if (component.Type == "ik2" && component.Enabled && Active(node)) return true;
                if (component.Type == "parallax" && component.Enabled && Active(node)) return true;
                if (component.Type == "timeline" && component.Enabled && Active(node) &&
                    (component.TimelinePlaying ?? component.TimelinePlayOnAwake)) return true;
                if (component.Type == "particles" && component.Enabled && Active(node) &&
                    (component.ParticleRate > 0 || component.Particles.Count > 0)) return true;
                if (component.Type == "trail" && component.Enabled && Active(node)) return true;
                if (component.Type == "body2d" && component.Enabled && component.PhysicsMotion == "dynamic" &&
                    !node.Components.Any(part => part.Type == "character2d" && part.Enabled) && Active(node)) return true;
                if (component.Type is "box2d" or "circle2d" && component.Enabled && component.PhysicsTrigger &&
                    Active(node) && node.Components.Any(part => part.Type == "body2d" && part.Enabled)) return true;
                if (component.Type == "body3d" && component.Enabled && component.PhysicsMotion == "dynamic" && Active(node)) return true;
                if (component.Type == "character3d" && component.Enabled && component.PhysicsGravity && Active(node)) return true;
                if (component.Type is "box3d" or "sphere3d" or "capsule3d" && component.Enabled && component.PhysicsTrigger &&
                    Active(node) && node.Components.Any(part => part.Type == "body3d" && part.Enabled)) return true;
            }
        }
        return false;
    }

    internal string Find(string id)
    {
        if (id.Length == 0) return "";
        if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing) return "";
        return id;
    }

    internal List<string> FindTag(string tag)
    {
        var found = new List<string>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || node.Tag != tag) continue;
            found.Add(id);
        }
        return found;
    }

    internal List<string> FindLayer(int layer)
    {
        var found = new List<string>();
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || node.Layer != layer) continue;
            found.Add(id);
        }
        return found;
    }

    internal string RequireTag(JsValue value)
    {
        if (!value.IsString()) throw Fail("tag must be a string.");
        return value.AsString();
    }

    internal int RequireLayer(JsValue value) => ReadLayerValue(value);

    internal void BroadcastJs(JsValue name, JsValue extra)
    {
        if (!name.IsString()) throw Fail($"Unknown broadcast '{DescribeJs(name)}'.");
        RawValue? raw = extra.IsUndefined() || extra.IsNull() ? null : FromJs(extra);
        Broadcast(name.AsString(), raw);
    }

    internal void Broadcast(string name, RawValue? extra)
    {
        if (name != "update" && name != "lateUpdate" && name != "fixedUpdate" && !IsOnActionName(name))
        {
            throw Fail($"Unknown broadcast '{name}'.");
        }
        BroadcastPayload payload = ReadBroadcast(extra);
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            foreach (GfxComponent script in OrderedScripts(node))
            {
                if (!script.Enabled) continue;
                string? source = script.Action(name);
                if (source == null) continue;
                if ((name == "update" || name == "lateUpdate" || name == "fixedUpdate") && !script.Started) continue;
                if (calls.Count >= CallLimit) throw Fail("Too many script calls.");
                ScriptCall call = MakeCall(source, name, node.Id, false, script.Fields);
                ApplyPayload(call, payload);
                calls.Add(call);
            }
        }
    }

    internal int ScheduleJs(string kind, JsValue seconds, JsValue source)
    {
        if (!seconds.IsNumber()) throw Fail("seconds must be a finite number.");
        if (!source.IsString()) throw Fail("source must be a non-empty string.");
        return Schedule(kind, seconds.AsNumber(), source.AsString());
    }

    internal int ScheduleRaw(string kind, RawValue secondsValue, RawValue sourceValue)
    {
        if (secondsValue is not RawNumber number) throw Fail("seconds must be a finite number.");
        if (sourceValue is not RawString text) throw Fail("source must be a non-empty string.");
        return Schedule(kind, number.Value, text.Value);
    }

    internal int Schedule(string kind, double seconds, string source)
    {
        double delay = FiniteNumber(seconds, "seconds");
        if (!(delay > 0)) throw Fail("seconds must be greater than 0.");
        if (source.Trim().Length == 0) throw Fail("source must be a non-empty string.");
        timerSerial += 1;
        timers.Add(new WorldTimer
        {
            Id = timerSerial,
            Kind = kind,
            Source = source,
            Remaining = delay,
            Interval = kind == "every" ? delay : 0,
        });
        return timerSerial;
    }

    internal void CancelJs(JsValue id)
    {
        if (!id.IsNumber()) return;
        Cancel(id.AsNumber());
    }

    internal void Cancel(double id)
    {
        if (!double.IsFinite(id) || id != Math.Floor(id)) return;
        timers.RemoveAll(timer => timer.Id == id);
    }

    internal void CancelTimers() => timers.Clear();

    internal void StepTimers(Action<ScriptCall> invoke)
    {
        if (Paused) return;
        var fired = new List<int>();
        foreach (WorldTimer timer in timers)
        {
            timer.Remaining -= FrameDt;
            int fires = 0;
            while (timer.Remaining <= 1e-12 && fires < 4)
            {
                fires += 1;
                if (calls.Count >= CallLimit) throw Fail("Too many script calls.");
                ScriptCall call = MakeCall(timer.Source, timer.Kind, "", false, null);
                call.Dt = FrameDt;
                call.TimerId = timer.Id;
                calls.Add(call);
                if (timer.Kind == "after")
                {
                    fired.Add(timer.Id);
                    break;
                }
                timer.Remaining += timer.Interval;
            }
        }
        if (fired.Count > 0) timers.RemoveAll(timer => fired.Contains(timer.Id));
        Drain(invoke);
    }

    internal void LoadScene(LoadedScene loaded, string path, Action<ScriptCall> invoke)
    {
        if (string.IsNullOrEmpty(path)) throw Fail("load requires a scene path.");
        List<string> live = LiveIds();
        var staying = new HashSet<string>();
        foreach (string id in live)
        {
            if (nodes[id].Persist) staying.Add(id);
        }
        foreach (string id in live)
        {
            if (!staying.Contains(id)) continue;
            WorldNode node = nodes[id];
            if (node.ParentId.Length > 0 && !staying.Contains(node.ParentId))
            {
                var fields = new RawObject();
                fields.Props["parent"] = new RawString { Value = "" };
                ApplyRaw(id, fields);
            }
        }
        foreach (string id in LiveIds())
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Persist) continue;
            if (!node.Removing && node.ParentId.Length == 0) Remove(id);
        }
        foreach (string id in LiveIds())
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing || node.Persist) continue;
            Remove(id);
        }
        Drain(invoke);
        CancelTimers();
        pools.Clear();
        PlaceLoaded(loaded, path, true);
        Drain(invoke);
    }

    internal void AddScene(LoadedScene loaded, string path)
    {
        if (string.IsNullOrEmpty(path)) throw Fail("loadAdditive requires a scene path.");
        PlaceLoaded(loaded, path, false);
    }

    internal void Unload(string path)
    {
        if (string.IsNullOrEmpty(path)) throw Fail("unload requires a scene path.");
        var victims = new List<string>();
        foreach (string id in LiveIds())
        {
            WorldNode node = nodes[id];
            if (node.Scene != path || (node.Persist && node.Base)) continue;
            victims.Add(id);
        }
        var victimSet = new HashSet<string>(victims);
        foreach (string id in victims)
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing) continue;
            if (node.ParentId.Length > 0 && victimSet.Contains(node.ParentId)) continue;
            Remove(id);
        }
    }

    void PlaceLoaded(LoadedScene loaded, string path, bool baseScene)
    {
        var before = new HashSet<string>(LiveIds());
        bool cameraBefore = HasCamera();
        try
        {
            foreach (Realized placement in loaded.Placements)
            {
                Stamp(placement, path, baseScene);
                Place(placement);
            }
            if (loaded.Camera != null && (baseScene || !cameraBefore))
            {
                CommitCamera(PeekCamera(loaded.Camera, true, loaded.CameraProjection));
            }
            if (baseScene || Fog == null) Fog = loaded.Fog;
            if (baseScene || Sky == null) Sky = loaded.Sky;
        }
        catch
        {
            RollbackAdded(before);
            throw;
        }
    }

    static void Stamp(Realized spec, string scene, bool baseScene)
    {
        spec.Scene = scene;
        spec.Base = baseScene;
        foreach (Realized child in spec.Children) Stamp(child, scene, baseScene);
    }

    void RollbackAdded(HashSet<string> before)
    {
        foreach (string id in OrderIds())
        {
            if (!before.Contains(id)) Discard(id);
        }
    }

    bool HasCamera()
    {
        if (cameraOverride != null) return true;
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            if (node.Components.Any(item => item.Type == "camera" && item.Enabled)) return true;
        }
        return false;
    }

    List<string> LiveIds()
    {
        var found = new List<string>();
        foreach (string id in order)
        {
            if (nodes.TryGetValue(id, out WorldNode? node) && !node.Removing) found.Add(id);
        }
        return found;
    }

    static void ApplyPayload(ScriptCall call, BroadcastPayload payload)
    {
        if (payload.HasText) call.Text = payload.Text;
        if (payload.HasValue) call.Value = payload.Value;
        if (payload.HasChecked) call.Checked = payload.Checked;
        if (payload.HasFrom) call.From = payload.From;
        if (payload.HasIndex) call.Index = payload.Index;
        if (payload.HasPlace) call.Place = payload.Place;
    }

    static BroadcastPayload ReadBroadcast(RawValue? extra)
    {
        var payload = new BroadcastPayload();
        if (extra == null || extra is RawNull) return payload;
        if (extra is not RawObject source) throw Fail("broadcast extra must be an object.");
        foreach (KeyValuePair<string, RawValue> pair in source.Props)
        {
            switch (pair.Key)
            {
                case "text":
                    if (pair.Value is not RawString text) throw Fail("text must be a string.");
                    payload.Text = text.Value;
                    payload.HasText = true;
                    break;
                case "place":
                    if (pair.Value is not RawString place) throw Fail("place must be a string.");
                    payload.Place = place.Value;
                    payload.HasPlace = true;
                    break;
                case "checked":
                    if (pair.Value is RawNull)
                    {
                        payload.HasChecked = true;
                        payload.Checked = null;
                        break;
                    }
                    if (pair.Value is not RawBool flag) throw Fail("checked must be a boolean.");
                    payload.HasChecked = true;
                    payload.Checked = flag.Value;
                    break;
                case "from":
                    payload.From = ReadInteger(pair.Value, "from");
                    payload.HasFrom = true;
                    break;
                case "index":
                    payload.Index = ReadInteger(pair.Value, "index");
                    payload.HasIndex = true;
                    break;
                case "value":
                    payload.Value = ReadEventValue(pair.Value);
                    payload.HasValue = true;
                    break;
                default:
                    throw Fail($"broadcast field '{pair.Key}' is not an event field.");
            }
        }
        return payload;
    }

    static double ReadInteger(RawValue value, string name)
    {
        if (value is not RawNumber number || !double.IsFinite(number.Value) || number.Value != Math.Floor(number.Value))
        {
            throw Fail($"{name} must be an integer.");
        }
        return number.Value;
    }

    static object? ReadEventValue(RawValue value)
    {
        if (value is RawNull) return null;
        if (value is RawString text) return text.Value;
        if (value is RawBool flag) return flag.Value;
        if (value is RawNumber number && double.IsFinite(number.Value)) return number.Value;
        throw Fail("value must be a number, string, boolean, or null.");
    }

    static string DescribeJs(JsValue value)
    {
        if (value.IsUndefined()) return "undefined";
        if (value.IsNull()) return "null";
        if (value.IsBoolean()) return value.AsBoolean() ? "true" : "false";
        if (value.IsNumber())
        {
            double number = value.AsNumber();
            if (double.IsNaN(number)) return "NaN";
            if (double.IsPositiveInfinity(number)) return "Infinity";
            if (double.IsNegativeInfinity(number)) return "-Infinity";
            return number.ToString("R", CultureInfo.InvariantCulture);
        }
        if (value.IsString()) return value.AsString();
        return "[object Object]";
    }

    static bool IsOnActionName(string key)
    {
        if (key.Length < 3 || key[0] != 'o' || key[1] != 'n' || !IsAsciiLetter(key[2])) return false;
        for (int index = 3; index < key.Length; index++)
        {
            if (!IsAsciiLetter(key[index]) && !IsAsciiDigit(key[index])) return false;
        }
        return true;
    }

    static bool IsAsciiLetter(char character) =>
        character is >= 'A' and <= 'Z' or >= 'a' and <= 'z';

    static bool IsAsciiDigit(char character) => character is >= '0' and <= '9';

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
        string? cameraProjection = null;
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
                if (name == "size") Positive(Finite(cameraObject.Get(name), name), name);
                camera[name] = Finite(cameraObject.Get(name), name);
            }
            if (cameraObject.Has("projection"))
            {
                cameraProjection = ReadEnum(cameraObject.Get("projection"), "projection", "perspective", "orthographic");
            }
            if (camera.TryGetValue("fov", out double fov) && !(fov > 0 && fov < 180))
            {
                throw Fail("fov must be between 0 and 180 degrees.");
            }
            ValidateCameraClip(camera.TryGetValue("near", out double near) ? near : 0.1,
                camera.TryGetValue("far", out double far) ? far : 100);
            if (camera.TryGetValue("mask", out double mask)) ValidateCameraMask(mask);
        }
        SceneFog? fog = null;
        if (document.Has("fog"))
        {
            if (document.Get("fog") is not RawObject fogObject) throw Fail("fog must be an object.");
            fog = new SceneFog();
            if (fogObject.Has("mode"))
            {
                if (fogObject.Get("mode") is not RawString modeText ||
                    (modeText.Value != "linear" && modeText.Value != "exp"))
                {
                    throw Fail("fog mode must be \"linear\" or \"exp\".");
                }
                fog.Mode = modeText.Value;
            }
            if (fogObject.Has("color")) fog.Color = HexColor(fogObject.Get("color"));
            if (fogObject.Has("start")) fog.Start = Finite(fogObject.Get("start"), "start");
            if (fogObject.Has("end")) fog.End = Finite(fogObject.Get("end"), "end");
            if (fogObject.Has("density")) fog.Density = Finite(fogObject.Get("density"), "density");
        }
        SceneSky? sky = null;
        if (document.Has("sky"))
        {
            RawValue skyValue = document.Get("sky");
            if (skyValue is RawString skyText)
            {
                sky = new SceneSky { Color = HexColor(skyText) };
            }
            else if (skyValue is RawObject skyObject)
            {
                if (!skyObject.Has("faces") || skyObject.Get("faces") is not RawArray faces || faces.Items.Count != 6)
                {
                    throw Fail("sky faces need six paths.");
                }
                var stored = new List<string>();
                foreach (RawValue face in faces.Items)
                {
                    if (face is not RawString faceText || faceText.Value.Length == 0)
                    {
                        throw Fail("sky faces need six paths.");
                    }
                    stored.Add(faceText.Value);
                }
                sky = new SceneSky { Faces = stored };
            }
            else
            {
                throw Fail("sky must be a color or an object.");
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
            placements.Add(Realize(placement, scenePath, stack, seen, scenePath));
        }
        return new LoadedScene
        {
            Camera = camera, CameraProjection = cameraProjection, Placements = placements,
            Fog = fog, Sky = sky,
        };
    }

    static Realized Realize(Placement placement, string basePath, List<string> stack, HashSet<string> seen, string scenePath)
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
            if (placement.Removed.Contains(child.Id)) continue;
            children.Add(Realize(child, childBase, nestedStack, seen, scenePath));
        }
        foreach (Placement child in placement.Children)
        {
            children.Add(Realize(child, basePath, stack, seen, scenePath));
        }
        foreach (Realized child in children) child.Parent = "";
        return new Realized
        {
            Id = placement.Id,
            Parent = placement.Parent,
            Enabled = placement.Enabled,
            Tag = placement.Tag,
            Layer = placement.Layer,
            Scene = scenePath,
            Persist = placement.Persist,
            Base = true,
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

    static GfxComponent StorePhysicsComponent(RawObject source, string type)
    {
        bool enabled = true;
        if (source.Has("enabled")) enabled = ReadBool(source.Get("enabled"), "enabled");
        return new GfxComponent { Type = type, Enabled = enabled };
    }

    static void FillPhysicsShapes(WorldNode node)
    {
        if (node.Components.Any(component => component.Type == "body2d") &&
            node.Components.Any(component => component.Type == "body3d"))
            throw Fail($"Node '{node.Id}' has both body2d and body3d.");
        GfxComponent? body3 = node.Components.FirstOrDefault(component => component.Type == "body3d");
        GfxComponent? mesh3 = node.Components.FirstOrDefault(component => component.Type == "mesh3d");
        if (mesh3 != null && (body3 == null || body3.PhysicsMotion != "static"))
            throw Fail("mesh3d requires a static body.");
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

    static GfxComponent Normalize(RawObject source)
    {
        Dictionary<string, object?> record = SchemaStore(source);
        string type = record["type"] as string ?? "";
        GfxComponent component = type switch
        {
            "sprite" => NormalizeSprite(source),
            "mesh" => NormalizeMesh(source),
            "skin" => NormalizeSkin(source),
            "camera" => NormalizeCamera(source),
            "script" => NormalizeScript(source),
            "stick" => NormalizeStick(source, false),
            "touchButton" => NormalizeStick(source, true),
#if MARINO_CAP_GRAPHICS_MOTION
            "animator" => NormalizeAnimator(source),
            "follow" => NormalizeFollow(source),
            "parallax" => NormalizeParallax(source),
            "timeline" => NormalizeTimeline(source),
#else
            "animator" or "follow" or "parallax" or "timeline" => StorePhysicsComponent(source, type),
#endif
            "ik2" => NormalizeIk2(source),
            "audio" or "listener" => NormalizeAudio(source, type),
            "canvas" or "rect" => NormalizeCanvas(source, type),
            "button" or "slider" or "toggle" => NormalizeWidget(source, type),
            "text" => NormalizeText(source),
#if MARINO_CAP_GRAPHICS_TILEMAP
            "tilemap" => NormalizeTilemap(source),
#else
            "tilemap" => StorePhysicsComponent(source, type),
#endif
#if MARINO_CAP_GRAPHICS_PHYSICS2D
            "body2d" or "box2d" or "circle2d" or "character2d" or "material2d" or "distance2d" or "hinge2d" => NormalizePhysics2d(source, type),
#else
            "body2d" or "box2d" or "circle2d" or "character2d" or "material2d" or "distance2d" or "hinge2d" => StorePhysicsComponent(source, type),
#endif
#if MARINO_CAP_GRAPHICS_PHYSICS3D
            "body3d" or "box3d" or "sphere3d" or "capsule3d" or "material3d" or "character3d" => NormalizePhysics3d(source, type),
            "mesh3d" or "terrain" => NormalizeMesh3d(source, type),
#else
            "body3d" or "box3d" or "sphere3d" or "capsule3d" or "material3d" or "character3d" or "mesh3d" or "terrain" => StorePhysicsComponent(source, type),
#endif
#if MARINO_CAP_GRAPHICS_FX
            "particles" => NormalizeParticles(source),
            "line" or "trail" => NormalizeRibbon(source, type),
#else
            "particles" or "line" or "trail" => StorePhysicsComponent(source, type),
#endif
            "light" or "skin" or "lod" => new GfxComponent
            {
                Type = type,
                Enabled = record.TryGetValue("enabled", out object? enabled) && enabled is bool flag ? flag : true,
            },
            _ => throw Fail($"Unknown component type '{type}'."),
        };
        component.Stored = record;
        return component;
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
            Enabled = true,
        };
        if (source.Has("width")) stored.Width = Positive(Finite(source.Get("width"), "width"), "width");
        if (source.Has("height")) stored.Height = Positive(Finite(source.Get("height"), "height"), "height");
        if (source.Has("anchorX")) stored.AnchorX = Finite(source.Get("anchorX"), "anchorX");
        if (source.Has("anchorY")) stored.AnchorY = Finite(source.Get("anchorY"), "anchorY");
        if (source.Has("circle")) stored.Circle = ReadBool(source.Get("circle"), "circle");
        if (source.Has("color")) stored.Color = HexColor(source.Get("color"));
        if (source.Has("image")) stored.Image = ReadImage(source.Get("image"));
        if (source.Has("sortingLayer")) stored.SortingLayer = ReadWhole(source.Get("sortingLayer"), "sortingLayer");
        if (source.Has("order")) stored.Order = ReadWhole(source.Get("order"), "order");
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        ApplySpriteExtras(stored, source);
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
            Enabled = true,
        };
        if (source.Has("shape")) stored.Shape = ReadShape(source.Get("shape"));
        if (source.Has("width")) stored.Width = Positive(Finite(source.Get("width"), "width"), "width");
        if (source.Has("height")) stored.Height = Positive(Finite(source.Get("height"), "height"), "height");
        if (source.Has("depth")) stored.Depth = Positive(Finite(source.Get("depth"), "depth"), "depth");
        if (source.Has("color")) stored.Color = HexColor(source.Get("color"));
        if (source.Has("mesh")) stored.MeshPath = ReadTextValue(source.Get("mesh"), "mesh");
        if (source.Has("material")) stored.MaterialPath = ReadTextValue(source.Get("material"), "material");
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return stored;
    }

    static GfxComponent NormalizeSkin(RawObject source)
    {
        var stored = new GfxComponent
        {
            Type = "skin",
            Shape = "box",
            Width = 1,
            Height = 1,
            Depth = 1,
            Color = "#ffffff",
            Enabled = true,
        };
        if (source.Has("mesh")) stored.MeshPath = ReadTextValue(source.Get("mesh"), "mesh");
        if (source.Has("material")) stored.MaterialPath = ReadTextValue(source.Get("material"), "material");
        if (source.Has("bones") && source.Get("bones") is RawArray bones)
        {
            foreach (RawValue bone in bones.Items)
            {
                if (bone is RawString text) stored.Bones.Add(text.Value);
                else throw Fail("bones must be a list of node ids.");
            }
        }
        else if (source.Has("bones") && source.Get("bones") is not RawNull)
        {
            throw Fail("bones must be a list of node ids.");
        }
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return stored;
    }

    static GfxComponent NormalizeCamera(RawObject source)
    {
        RejectUnknown(source, CameraComponentKeys, "camera");
        var stored = new GfxComponent { Type = "camera", Fov = 45, Enabled = true };
        if (source.Has("targetX")) stored.TargetX = Finite(source.Get("targetX"), "targetX");
        if (source.Has("targetY")) stored.TargetY = Finite(source.Get("targetY"), "targetY");
        if (source.Has("targetZ")) stored.TargetZ = Finite(source.Get("targetZ"), "targetZ");
        if (source.Has("fov")) stored.Fov = Finite(source.Get("fov"), "fov");
        if (!(stored.Fov > 0 && stored.Fov < 180))
        {
            throw Fail("fov must be between 0 and 180 degrees.");
        }
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        ApplyCameraExtras(stored, source);
        if (source.Has("near")) stored.CameraNear = Finite(source.Get("near"), "near");
        if (source.Has("far")) stored.CameraFar = Finite(source.Get("far"), "far");
        if (source.Has("mask")) stored.CameraMask = ValidateCameraMask(Finite(source.Get("mask"), "mask"));
        ValidateCameraClip(stored.CameraNear, stored.CameraFar);
        return stored;
    }

    static void ValidateCameraClip(double near, double far)
    {
        if (!(near > 0) || !(near < far)) throw Fail("near must be greater than 0 and less than far.");
    }

    static double ValidateCameraMask(double mask)
    {
        if (!double.IsFinite(mask) || mask != Math.Truncate(mask)) throw Fail("mask must be an integer.");
        return mask;
    }

    static bool CameraLayerVisible(double mask, int layer)
    {
        double wrapped = mask % 4294967296d;
        if (wrapped < 0) wrapped += 4294967296d;
        return ((uint)wrapped & (1u << layer)) != 0;
    }

    static GfxComponent NormalizeScript(RawObject source)
    {
        var stored = new GfxComponent { Type = "script", Enabled = true };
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
                case "fixedUpdate": stored.FixedUpdate = sourceText; break;
                case "lateUpdate": stored.LateUpdate = sourceText; break;
                case "onEnable": stored.OnEnable = sourceText; break;
                case "onDisable": stored.OnDisable = sourceText; break;
                case "onDestroy": stored.OnDestroy = sourceText; break;
            }
            found = true;
        }
        foreach (string key in source.Props.Keys)
        {
            if (key == "type" || key == "enabled" || key == "fields" || key == "order" || LifecycleNames.Contains(key)) continue;
            if (IsOnActionName(key))
            {
                stored.Actions ??= new Dictionary<string, string>();
                stored.Actions[key] = ActionSource(source.Get(key), $"script {key}");
                found = true;
                continue;
            }
            throw Fail($"script does not support '{key}'.");
        }
        if (source.Has("fields")) stored.Fields = ReadFields(source.Get("fields"));
        if (source.Has("order")) stored.Order = Finite(source.Get("order"), "order");
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        if (!found) throw Fail("script requires a lifecycle function.");
        return stored;
    }

    static string FieldMessage(string name)
    {
        return $"script field '{name}' must be a number, string, boolean, or an array of those.";
    }

    static object ReadFieldValue(RawValue value, string name)
    {
        if (value is RawNumber number)
        {
            if (!double.IsFinite(number.Value)) throw Fail(FieldMessage(name));
            return number.Value;
        }
        if (value is RawString text) return text.Value;
        if (value is RawBool flag) return flag.Value;
        if (value is RawArray array)
        {
            var list = new List<object>();
            foreach (RawValue item in array.Items)
            {
                object stored = ReadFieldValue(item, name);
                if (stored is List<object>) throw Fail(FieldMessage(name));
                list.Add(stored);
            }
            return list;
        }
        throw Fail(FieldMessage(name));
    }

    static Dictionary<string, object> ReadFields(RawValue value)
    {
        if (value is not RawObject source) throw Fail("fields must be an object.");
        var stored = new Dictionary<string, object>();
        foreach (KeyValuePair<string, RawValue> pair in source.Props)
        {
            if (pair.Key.Length == 0) throw Fail("script field name must be a non-empty string.");
            stored[pair.Key] = ReadFieldValue(pair.Value, pair.Key);
        }
        return stored;
    }

    static void RequireFieldName(string name)
    {
        if (name.Length == 0) throw Fail("script field name must be a non-empty string.");
    }

    GfxComponent ScriptAt(string id, int index, string label)
    {
        WorldNode node = NodeOrThrow(id, label);
        if (index < 0 || index >= node.Components.Count)
        {
            throw Fail($"Component index {index} is out of range.");
        }
        GfxComponent component = node.Components[index];
        if (component.Type != "script") throw Fail("component is not a script.");
        return component;
    }

    internal object FieldValue(string id, int index, string name)
    {
        GfxComponent script = ScriptAt(id, index, "field");
        RequireFieldName(name);
        if (script.Fields == null || !script.Fields.TryGetValue(name, out object? stored))
        {
            throw Fail($"script has no field '{name}'.");
        }
        return stored is List<object> list ? new List<object>(list) : stored;
    }

    internal void SetFieldRaw(string id, int index, string name, RawValue value)
    {
        GfxComponent script = ScriptAt(id, index, "setField");
        RequireFieldName(name);
        if (script.Fields == null || !script.Fields.ContainsKey(name))
        {
            throw Fail($"script has no field '{name}'.");
        }
        script.Fields[name] = ReadFieldValue(value, name);
        if (script.Stored != null && script.Fields != null) script.Stored["fields"] = GfxComponent.CopyFieldsRecord(script.Fields);
    }

    internal void SetFieldJs(string id, int index, string name, JsValue value)
    {
        SetFieldRaw(id, index, name, FromJs(value));
    }

    internal void SetFieldJson(string id, int index, string name, string json)
    {
        using JsonDocument document = JsonDocument.Parse(json);
        SetFieldRaw(id, index, name, FromJson(document.RootElement));
    }

    internal static string[] NormalizeLayerNames(RawValue? layers)
    {
        if (layers == null) return DefaultLayerNames();
        if (layers is not RawArray array) throw Fail("layers must be an array.");
        if (array.Items.Count > 32) throw Fail("layers accepts at most 32 names.");
        var names = new string[32];
        for (int index = 0; index < 32; index++)
        {
            if (index < array.Items.Count)
            {
                if (array.Items[index] is not RawString text)
                {
                    throw Fail($"layers[{index}] must be a string.");
                }
                names[index] = text.Value;
            }
            else
            {
                names[index] = $"Layer{index}";
            }
        }
        return names;
    }

    static string[] DefaultLayerNames()
    {
        var names = new string[32];
        for (int index = 0; index < 32; index++) names[index] = $"Layer{index}";
        return names;
    }

    static string ReadTag(RawValue value)
    {
        if (value is not RawString text) throw Fail("tag must be a string.");
        return text.Value;
    }

    static int ReadLayer(RawValue value)
    {
        if (value is not RawNumber number) throw Fail("layer must be an integer from 0 through 31.");
        return LayerFromNumber(number.Value);
    }

    static int ReadLayerValue(JsValue value)
    {
        if (!value.IsNumber()) throw Fail("layer must be an integer from 0 through 31.");
        return LayerFromNumber(value.AsNumber());
    }

    static int LayerFromNumber(double number)
    {
        if (!double.IsFinite(number) || number != Math.Floor(number) || number < 0 || number > 31)
        {
            throw Fail("layer must be an integer from 0 through 31.");
        }
        return (int)number;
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
        if (source.Has("enabled")) placement.Enabled = ReadBool(source.Get("enabled"), "enabled");
        if (source.Has("tag")) placement.Tag = ReadTag(source.Get("tag"));
        if (source.Has("layer")) placement.Layer = ReadLayer(source.Get("layer"));
        if (source.Has("persist")) placement.Persist = ReadBool(source.Get("persist"), "persist");
        if (source.Has("removed"))
        {
            if (source.Get("removed") is not RawArray removed) throw Fail("removed must be an array of ids.");
            foreach (RawValue value in removed.Items)
            {
                if (value is not RawString name) throw Fail("removed must be an array of ids.");
                placement.Removed.Add(name.Value);
            }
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
        if (name is "mesh" or "material") return ReadTextValue(value, name);
        if (name == "frame") return ReadTextValue(value, name);
        if (name == "space") return ReadEnum(value, name, "screen", "world");
        if (name is "flipX" or "flipY" or "tile") return ReadBool(value, name);
        if (name == "slice") return ReadSlice(value);
        if (name is "sortingLayer" or "order") return ReadWhole(value, name);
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
        if (sprite != null && sprite.Tile && sprite.HasSlice)
        {
            throw Fail("sprite does not support tile and slice together.");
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
            case "mesh": component.MeshPath = (string)value; break;
            case "material": component.MaterialPath = (string)value; break;
            case "sortingLayer": component.SortingLayer = Convert.ToInt32(value); break;
            case "order": component.Order = Convert.ToDouble(value); break;
            case "frame": component.Frame = (string)value; break;
            case "space": component.Space = (string)value; break;
            case "flipX": component.FlipX = (bool)value; break;
            case "flipY": component.FlipY = (bool)value; break;
            case "tile": component.Tile = (bool)value; break;
            case "slice":
                double[] slice = (double[])value;
                component.HasSlice = true;
                component.SliceLeft = slice[0];
                component.SliceRight = slice[1];
                component.SliceTop = slice[2];
                component.SliceBottom = slice[3];
                break;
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
            case "size": camera.Size = value; break;
            case "near": camera.Near = value; break;
            case "far": camera.Far = value; break;
            case "mask": camera.Mask = value; break;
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

    List<GfxComponent> OrderedScripts(WorldNode node)
    {
        return node.Components
            .Select((script, index) => (script, index))
            .Where(item => item.script.Type == "script")
            .OrderBy(item => item.script.Order)
            .ThenBy(item => item.index)
            .Select(item => item.script)
            .ToList();
    }

    List<string> SubtreeIds(string id)
    {
        var ids = new List<string> { id };
        ids.AddRange(DescendantIds(id).Where(item => nodes.ContainsKey(item) && !nodes[item].Removing));
        return ids;
    }

    void ApplyEnabled(WorldNode node, bool next)
    {
        bool was = node.Enabled;
        if (was == next)
        {
            node.Enabled = next;
            return;
        }
        if (was && !next)
        {
            var ids = SubtreeIds(node.Id).Where(item => Active(nodes[item])).ToList();
            node.Enabled = false;
            foreach (string item in ids) Queue(nodes[item], "onDisable");
            return;
        }
        node.Enabled = true;
        foreach (string item in SubtreeIds(node.Id))
        {
            WorldNode current = nodes[item];
            if (Active(current)) Queue(current, "onEnable");
        }
    }

    void Queue(WorldNode node, string type)
    {
        foreach (GfxComponent script in OrderedScripts(node))
        {
            if (!script.Enabled) continue;
            if (type == "start" && script.Started) continue;
            if ((type == "update" || type == "lateUpdate" || type == "fixedUpdate") && !script.Started) continue;
            string? source = script.Action(type);
            if (source == null) continue;
            calls.Add(MakeCall(source, type, node.Id, false, script.Fields));
        }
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

    ScriptCall MakeCall(string source, string type, string targetId, bool drops, Dictionary<string, object>? fields)
    {
        Dictionary<string, object>? copy = GfxComponent.CopyFields(fields);
        return new ScriptCall
        {
            Source = source,
            Drops = drops,
            Type = type,
            TargetId = targetId,
            Time = Time,
            Dt = type == "fixedUpdate" ? FixedStep * TimeScale : type is "update" or "lateUpdate" ? FrameDt : 0,
            Fields = copy ?? new Dictionary<string, object>(),
        };
    }

    internal static string FormatFields(Dictionary<string, object>? fields)
    {
        if (fields == null || fields.Count == 0) return "";
        var builder = new StringBuilder("{");
        bool first = true;
        foreach (KeyValuePair<string, object> pair in fields)
        {
            if (!first) builder.Append(',');
            first = false;
            builder.Append(JsonString(pair.Key));
            builder.Append(':');
            builder.Append(JsonAny(pair.Value));
        }
        builder.Append('}');
        return builder.ToString();
    }

    internal static string FormatExtra(ScriptCall call)
    {
        var builder = new StringBuilder();
        bool first = true;
        void Add(string key, object value)
        {
            if (!first) builder.Append(',');
            first = false;
            builder.Append(JsonString(key));
            builder.Append(':');
            builder.Append(JsonAny(value));
        }
        if (call.Text.Length > 0) Add("text", call.Text);
        if (call.Value != null) Add("value", call.Value);
        if (call.Checked is bool checkedValue) Add("checked", checkedValue);
        if (call.From != -1) Add("from", call.From);
        if (call.Index != -1) Add("index", call.Index);
        if (call.Place.Length > 0) Add("place", call.Place);
        if (first) return "";
        return "{" + builder + "}";
    }

    static string JsonAny(object value)
    {
        if (value is double number) return JsonNumber(number);
        if (value is string text) return JsonString(text);
        if (value is bool flag) return flag ? "true" : "false";
        if (value is List<object> list)
        {
            var builder = new StringBuilder("[");
            for (int index = 0; index < list.Count; index++)
            {
                if (index > 0) builder.Append(',');
                builder.Append(JsonAny(list[index]));
            }
            builder.Append(']');
            return builder.ToString();
        }
        return "null";
    }

    static string JsonNumber(double value)
    {
        if (value == 0) return "0";
        if (double.IsFinite(value) && value == Math.Floor(value) && Math.Abs(value) < 1e15)
        {
            return ((long)value).ToString(CultureInfo.InvariantCulture);
        }
        return value.ToString("R", CultureInfo.InvariantCulture);
    }

    static string JsonString(string text)
    {
        var builder = new StringBuilder("\"");
        foreach (char character in text)
        {
            if (character == '"' || character == '\\')
            {
                builder.Append('\\');
                builder.Append(character);
            }
            else if (character == '\b') builder.Append("\\b");
            else if (character == '\f') builder.Append("\\f");
            else if (character == '\n') builder.Append("\\n");
            else if (character == '\r') builder.Append("\\r");
            else if (character == '\t') builder.Append("\\t");
            else if (character < 0x20) builder.Append("\\u").Append(((int)character).ToString("x4"));
            else builder.Append(character);
        }
        builder.Append('"');
        return builder.ToString();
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

    bool Active(WorldNode node)
    {
        WorldNode? current = node;
        while (current != null)
        {
            if (!current.Enabled) return false;
            current = current.ParentId.Length == 0 || !nodes.TryGetValue(current.ParentId, out WorldNode? parent)
                ? null
                : parent;
        }
        return true;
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

    Pose WorldPose(WorldNode node, Pose? localOverride = null)
    {
        Pose local = localOverride ?? node.Pose;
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

    void ApplyKeep(WorldNode node, Pose held)
    {
        if (node.ParentId.Length == 0 || !nodes.TryGetValue(node.ParentId, out WorldNode? parent))
        {
            node.Pose = held.Clone();
            return;
        }
        Pose parentPose = WorldPose(parent);
        double scaleX = held.ScaleX / parentPose.ScaleX;
        double scaleY = held.ScaleY / parentPose.ScaleY;
        double scaleZ = held.ScaleZ / parentPose.ScaleZ;
        if (!(scaleX > 0)) throw Fail("scaleX must be greater than 0.");
        if (!(scaleY > 0)) throw Fail("scaleY must be greater than 0.");
        if (!(scaleZ > 0)) throw Fail("scaleZ must be greater than 0.");
        double undoneX;
        double undoneY;
        double undoneZ;
        if (IsSpace3d(parent))
        {
            (undoneX, undoneY, undoneZ) = InverseEuler(
                held.X - parentPose.X, held.Y - parentPose.Y, held.Z - parentPose.Z,
                parentPose.RotationX, parentPose.RotationY, parentPose.RotationZ);
        }
        else
        {
            (undoneX, undoneY) = InverseRotate2(held.X - parentPose.X, held.Y - parentPose.Y, parentPose.Rotation);
            undoneZ = held.Z - parentPose.Z;
        }
        node.Pose = new Pose
        {
            X = undoneX / parentPose.ScaleX,
            Y = undoneY / parentPose.ScaleY,
            Z = undoneZ / parentPose.ScaleZ,
            Rotation = held.Rotation - parentPose.Rotation,
            RotationX = held.RotationX - parentPose.RotationX,
            RotationY = held.RotationY - parentPose.RotationY,
            RotationZ = held.RotationZ - parentPose.RotationZ,
            ScaleX = scaleX,
            ScaleY = scaleY,
            ScaleZ = scaleZ,
        };
    }

    static (double X, double Y) InverseRotate2(double x, double y, double degrees)
    {
        double angle = degrees * Math.PI / 180.0;
        double c = Math.Cos(angle);
        double s = Math.Sin(angle);
        return (c * x + s * y, -s * x + c * y);
    }

    static (double X, double Y, double Z) InverseEuler(
        double x, double y, double z, double rx, double ry, double rz)
    {
        if (rx != 0)
        {
            double angle = -rx * Math.PI / 180.0;
            double c = Math.Cos(angle);
            double s = Math.Sin(angle);
            double nextY = y * c - z * s;
            double nextZ = y * s + z * c;
            y = nextY;
            z = nextZ;
        }
        if (ry != 0)
        {
            double angle = -ry * Math.PI / 180.0;
            double c = Math.Cos(angle);
            double s = Math.Sin(angle);
            double nextX = x * c + z * s;
            double nextZ = -x * s + z * c;
            x = nextX;
            z = nextZ;
        }
        if (rz != 0)
        {
            double angle = -rz * Math.PI / 180.0;
            double c = Math.Cos(angle);
            double s = Math.Sin(angle);
            double nextX = x * c - y * s;
            double nextY = x * s + y * c;
            x = nextX;
            y = nextY;
        }
        return (x, y, z);
    }

    static (double X, double Y) Rotate2(double x, double y, double degrees)
    {
        double angle = degrees * Math.PI / 180.0;
        double c = Math.Cos(angle);
        double s = Math.Sin(angle);
        return (x * c - y * s, x * s + y * c);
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
                Rotation = component.Space == "world" ? pose.RotationZ : pose.Rotation,
                AnchorX = component.AnchorX,
                AnchorY = component.AnchorY,
                Circle = component.Circle,
                Color = component.Color,
                Image = component.Image,
                Frame = component.Frame,
                FlipX = component.FlipX,
                FlipY = component.FlipY,
                Tile = component.Tile,
                HasSlice = component.HasSlice,
                SliceLeft = component.SliceLeft,
                SliceRight = component.SliceRight,
                SliceTop = component.SliceTop,
                SliceBottom = component.SliceBottom,
                Space = component.Space,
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

    static int ReadWhole(RawValue value, string name)
    {
        double number = Finite(value, name);
        if (number != Math.Truncate(number)) throw Fail($"{name} must be an integer.");
        return (int)number;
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
        if (text != "box" && text != "sphere" && text != "plane" && text != "quad" && text != "capsule" && text != "cylinder")
            throw Fail("shape must be box, sphere, plane, quad, capsule, or cylinder.");
        return text;
    }

    static string ActionSource(RawValue value, string name)
    {
        if (value is RawString action)
        {
            if (action.Value.Trim().Length == 0) throw Fail($"{name}.function must be a non-empty string.");
            return action.Value;
        }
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

    internal static RawValue JsonToRaw(JsonElement element) => FromJson(element);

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
        if (ResourceText != null)
        {
            try
            {
                return ResourceText(path);
            }
            catch (Exception error) when (error is FileNotFoundException or InvalidDataException)
            {
                throw Fail(error.Message);
            }
        }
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

    sealed class PoolState
    {
        internal Realized Template = new();
        internal List<string> Members = new();
        internal int Limit;
    }

    readonly Dictionary<string, PoolState> pools = new();
    readonly Dictionary<string, Realized> poolTemplates = new();
    int poolSerial;

#if !MARINO_CAP_GRAPHICS_ASSETS
    (string Path, float[] Vertices, float[] Uvs, int[] Indices) MeshAsset(string path)
    {
        throw Fail("Mesh assets are not in this build.");
    }

    GraphicsMaterial MaterialAsset(string path)
    {
        throw Fail("Mesh assets are not in this build.");
    }

    void AttachMeshAssets(VisualSnapshot visual, GfxComponent component)
    {
    }

    void ValidateMaterialChange(WorldNode node, Dictionary<string, object> look)
    {
    }

    void ValidateMaterials(Realized placement)
    {
    }
#endif

#if !MARINO_CAP_GRAPHICS_SNAPSHOT
    internal string Pool(string path, int count)
    {
        throw Fail("Pools are not in this build.");
    }

    internal string Acquire(string poolId, double x, double y, double z)
    {
        throw Fail("Pools are not in this build.");
    }

    internal void Release(string id)
    {
        throw Fail("Pools are not in this build.");
    }

    internal string Capture()
    {
        throw Fail("Snapshots are not in this build.");
    }

    internal void ApplyCaptureJs(JsValue value)
    {
        throw Fail("Snapshots are not in this build.");
    }

    internal void ApplyCaptureJson(string json)
    {
        throw Fail("Snapshots are not in this build.");
    }
#endif
}
