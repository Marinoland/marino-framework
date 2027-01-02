using System.Globalization;
using System.Text.Json;

namespace Marino.Windows;

internal sealed class AnimState
{
    internal string Name = "";
    internal string Clip = "";
    internal double Speed = 1;
    internal bool Loop = true;
    internal AnimBlend? Blend;

    internal AnimState Clone()
    {
        var copy = (AnimState)MemberwiseClone();
        copy.Blend = Blend?.Clone();
        return copy;
    }
}

internal sealed class AnimBlend
{
    internal string Parameter = "";
    internal List<AnimBlendClip> Clips = new();
    internal AnimBlend Clone() => new() { Parameter = Parameter, Clips = Clips.Select(clip => clip.Clone()).ToList() };
}

internal sealed class AnimBlendClip
{
    internal string Clip = "";
    internal double At;
    internal AnimBlendClip Clone() => (AnimBlendClip)MemberwiseClone();
}

internal sealed class AnimTransition
{
    internal string From = "";
    internal string To = "";
    internal string Parameter = "";
    internal string Op = "";
    internal double Number;
    internal bool Flag;
    internal bool Numeric;
    internal double Duration;

    internal AnimTransition Clone() => (AnimTransition)MemberwiseClone();
}

internal sealed class AnimParameter
{
    internal string Name = "";
    internal int Kind;
    internal double Number;
    internal bool Flag;

    internal AnimParameter Clone() => (AnimParameter)MemberwiseClone();
}

sealed class ClipAsset
{
    internal double Length;
    internal List<ClipTrack> Tracks = new();
    internal List<ClipEventMark> Events = new();
}

sealed class ClipTrack
{
    internal string Path = "";
    internal List<ClipKey> Keys = new();
}

sealed class ClipKey
{
    internal double Time;
    internal object? Value;
}

sealed class ClipEventMark
{
    internal double Time;
    internal string Function = "";
}

sealed class TimelineTrack
{
    internal string Kind = "", Id = "", State = "", Path = "", Scene = "";
    internal double Time;
}

sealed class SpriteSample
{
    internal double U0;
    internal double V0;
    internal double U1;
    internal double V1;
    internal double TexWidth;
    internal double TexHeight;
    internal bool HasSize;
}

sealed partial class GraphicsWorld
{
    readonly Dictionary<string, List<TimelineTrack>> timelines = new();
    internal Action<string>? TimelineAudio = null;
    internal Action<string>? TimelineScene;
    internal Action<string>? TimelineLog;

#if MARINO_CAP_GRAPHICS_MOTION
    static GfxComponent NormalizeTimeline(RawObject source)
    {
        RejectUnknown(source, new[] { "source", "playOnAwake", "enabled" }, "timeline");
        var result = new GfxComponent { Type = "timeline" };
        if (source.Has("source")) result.TimelineSource = ReadTextValue(source.Get("source"), "source");
        if (source.Has("playOnAwake")) result.TimelinePlayOnAwake = ReadBool(source.Get("playOnAwake"), "playOnAwake");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

    internal void DefineTimeline(string path, string json)
    {
        RawObject source;
        try
        {
            using JsonDocument document = JsonDocument.Parse(json);
            source = FromJson(document.RootElement) as RawObject ?? throw Fail("a timeline must be an object.");
        }
        catch (JsonException)
        {
            throw Fail($"Timeline '{path}' is not valid JSON.");
        }
        if (source.Has("length")) Finite(source.Get("length"), "length");
        var tracks = new List<TimelineTrack>();
        if (source.TryGet("tracks", out RawValue value) && value is RawArray items)
        {
            foreach (RawValue item in items.Items)
            {
                if (item is not RawObject track) throw Fail("a timeline track must be an object.");
                string Text(string name) => track.TryGet(name, out RawValue field) && field is RawString text ? text.Value : "";
                tracks.Add(new TimelineTrack
                {
                    Kind = track.Has("kind") ? Text("kind") : "undefined", Id = Text("id"), State = Text("state"),
                    Path = Text("path"), Scene = Text("scene"),
                    Time = Finite(track.Has("time") ? track.Get("time") : new RawUndefined(), "time"),
                });
            }
        }
        timelines[path] = tracks;
    }

    internal void Timeline(string id, string action)
    {
        WorldNode node = NodeOrThrow(id, "timeline");
        GfxComponent? part = node.Components.FirstOrDefault(item => item.Type == "timeline");
        if (part == null) throw Fail($"Graphics object '{id}' has no timeline.");
        switch (action)
        {
            case "play": part.TimelinePlaying = true; break;
            case "pause": part.TimelinePlaying = false; break;
            case "stop": part.TimelinePlaying = false; part.TimelineClock = 0; break;
            default: throw Fail($"Unknown timeline action '{action}'.");
        }
    }

    void StepTimelines()
    {
        foreach (string id in OrderIds())
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing || !Active(node)) continue;
            GfxComponent? part = node.Components.FirstOrDefault(item => item.Type == "timeline" && item.Enabled);
            if (part == null) continue;
            part.TimelinePlaying ??= part.TimelinePlayOnAwake;
            if (part.TimelinePlaying != true) continue;
            if (!timelines.TryGetValue(part.TimelineSource, out List<TimelineTrack>? tracks))
            {
                string? json = null;
                if (part.TimelineSource.Length > 0)
                {
                    try { json = ReadText(part.TimelineSource); }
                    catch (Jint.Runtime.JavaScriptException) { }
                }
                if (json == null)
                {
                    TimelineLog?.Invoke("Timeline track 'animator' is unavailable.");
                    continue;
                }
                DefineTimeline(part.TimelineSource, json);
                tracks = timelines[part.TimelineSource];
            }
            double previous = part.TimelineClock;
            double next = previous + FrameDt;
            part.TimelineClock = next;
            foreach (TimelineTrack track in tracks)
            {
                if (!(previous < track.Time && next >= track.Time)) continue;
                if (track.Kind == "animator")
                {
                    GfxComponent? animator = nodes.TryGetValue(track.Id, out WorldNode? actor)
                        ? actor.Components.FirstOrDefault(item => item.Type == "animator") : null;
                    if (animator == null || FindState(animator, track.State) == null)
                        TimelineLog?.Invoke("Timeline track 'animator' is unavailable.");
                    else EnterState(animator, track.State);
                }
                else if (track.Kind == "audio" && TimelineAudio != null) TimelineAudio(track.Path);
                else if (track.Kind == "load" && TimelineScene != null) TimelineScene(track.Scene);
                else TimelineLog?.Invoke($"Timeline track '{track.Kind}' is unavailable.");
            }
        }
    }

#else
    internal void DefineTimeline(string path, string json)
    {
        throw Fail("Motion is not in this build.");
    }

    internal void Timeline(string id, string action)
    {
        throw Fail("Motion is not in this build.");
    }
#endif

#if MARINO_CAP_GRAPHICS_MOTION
    static GfxComponent NormalizeParallax(RawObject source)
    {
        RejectUnknown(source, new[] { "factorX", "factorY", "factorZ", "enabled" }, "parallax");
        var result = new GfxComponent { Type = "parallax" };
        if (source.Has("factorX")) result.ParallaxFactorX = Finite(source.Get("factorX"), "factorX");
        if (source.Has("factorY")) result.ParallaxFactorY = Finite(source.Get("factorY"), "factorY");
        if (source.Has("factorZ")) result.ParallaxFactorZ = Finite(source.Get("factorZ"), "factorZ");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

    void ApplyParallax()
    {
        double x = 0, y = 1.2, z = 3.4;
        bool found = false;
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node) || !node.Components.Any(part => part.Type == "camera" && part.Enabled)) continue;
            Pose camera = WorldPose(node);
            x = camera.X; y = camera.Y; z = camera.Z;
            found = true;
            break;
        }
        if (!found && cameraOverride != null)
        {
            x = cameraOverride.X; y = cameraOverride.Y; z = cameraOverride.Z;
        }
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? part = node.Components.FirstOrDefault(item => item.Type == "parallax" && item.Enabled);
            if (part == null) continue;
            if (part.ParallaxHasPrevious)
            {
                node.Pose.X += (x - part.ParallaxPreviousX) * (1 - part.ParallaxFactorX);
                node.Pose.Y += (y - part.ParallaxPreviousY) * (1 - part.ParallaxFactorY);
                node.Pose.Z += (z - part.ParallaxPreviousZ) * (1 - part.ParallaxFactorZ);
            }
            part.ParallaxPreviousX = x; part.ParallaxPreviousY = y; part.ParallaxPreviousZ = z;
            part.ParallaxHasPrevious = true;
        }
    }

#endif

#if MARINO_CAP_GRAPHICS_MOTION
    static GfxComponent NormalizeFollow(RawObject source)
    {
        RejectUnknown(source, new[] { "target", "smooth", "deadX", "deadY", "deadZ", "enabled" }, "follow");
        var result = new GfxComponent { Type = "follow" };
        if (source.Has("target")) result.FollowTarget = ReadTextValue(source.Get("target"), "target");
        if (source.Has("smooth")) result.FollowSmooth = Finite(source.Get("smooth"), "smooth");
        if (source.Has("deadX")) result.FollowDeadX = Finite(source.Get("deadX"), "deadX");
        if (source.Has("deadY")) result.FollowDeadY = Finite(source.Get("deadY"), "deadY");
        if (source.Has("deadZ")) result.FollowDeadZ = Finite(source.Get("deadZ"), "deadZ");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

#endif

    static GfxComponent NormalizeIk2(RawObject source)
    {
        RejectUnknown(source, new[] { "upper", "lower", "end", "target", "enabled" }, "ik2");
        var result = new GfxComponent { Type = "ik2" };
        if (source.Has("upper")) result.IkUpper = ReadTextValue(source.Get("upper"), "upper");
        if (source.Has("lower")) result.IkLower = ReadTextValue(source.Get("lower"), "lower");
        if (source.Has("end")) result.IkEnd = ReadTextValue(source.Get("end"), "end");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        if (source.Has("target"))
        {
            RawValue target = source.Get("target");
            if (target is RawString text) result.IkTarget = text.Value;
            else if (target is RawObject point)
            {
                result.IkTargetIsPoint = true;
                if (point.Has("x")) result.IkTargetX = Finite(point.Get("x"), "x");
                if (point.Has("y")) result.IkTargetY = Finite(point.Get("y"), "y");
                if (point.Has("z")) result.IkTargetZ = Finite(point.Get("z"), "z");
            }
            else if (target is not RawNull and not RawUndefined) throw Fail("target must be an id or a point.");
        }
        return result;
    }

    readonly struct IkVector
    {
        internal readonly double X, Y, Z;
        internal IkVector(double x, double y, double z) { X = x; Y = y; Z = z; }
        internal IkVector(Pose pose) : this(pose.X, pose.Y, pose.Z) { }
        internal bool IsFinite => double.IsFinite(X) && double.IsFinite(Y) && double.IsFinite(Z);
        internal double Length
        {
            get
            {
                double scale = Math.Max(Math.Abs(X), Math.Max(Math.Abs(Y), Math.Abs(Z)));
                if (scale == 0 || !double.IsFinite(scale)) return scale;
                double x = X / scale, y = Y / scale, z = Z / scale;
                return scale * Math.Sqrt(x * x + y * y + z * z);
            }
        }
        internal double Dot(IkVector other) => X * other.X + Y * other.Y + Z * other.Z;
        public static IkVector operator +(IkVector a, IkVector b) => new(a.X + b.X, a.Y + b.Y, a.Z + b.Z);
        public static IkVector operator -(IkVector a, IkVector b) => new(a.X - b.X, a.Y - b.Y, a.Z - b.Z);
        public static IkVector operator *(IkVector a, double b) => new(a.X * b, a.Y * b, a.Z * b);
        public static IkVector operator /(IkVector a, double b) => new(a.X / b, a.Y / b, a.Z / b);
    }

    IkVector IkLocalOffset(WorldNode parent, Pose pose, IkVector offset)
    {
        double x, y, z;
        if (IsSpace3d(parent))
            (x, y, z) = InverseEuler(offset.X, offset.Y, offset.Z, pose.RotationX, pose.RotationY, pose.RotationZ);
        else
        {
            (x, y) = InverseRotate2(offset.X, offset.Y, pose.Rotation);
            z = offset.Z;
        }
        return new IkVector(x / pose.ScaleX, y / pose.ScaleY, z / pose.ScaleZ);
    }

    void SolveIk()
    {
        foreach (string id in OrderIds())
        {
            if (!nodes.TryGetValue(id, out WorldNode? owner) || owner.Removing || !Active(owner)) continue;
            GfxComponent? ik = owner.Components.FirstOrDefault(part => part.Type == "ik2" && part.Enabled);
            if (ik == null || !nodes.TryGetValue(ik.IkUpper, out WorldNode? upper) ||
                !nodes.TryGetValue(ik.IkLower, out WorldNode? lower) ||
                !nodes.TryGetValue(ik.IkEnd, out WorldNode? end) ||
                upper.Removing || lower.Removing || end.Removing ||
                lower.ParentId != upper.Id || end.ParentId != lower.Id) continue;

            Pose upperPose = WorldPose(upper), lowerPose = WorldPose(lower), endPose = WorldPose(end);
            IkVector origin = new(upperPose), hint = new IkVector(lowerPose) - origin;
            double upperLength = hint.Length, lowerLength = (new IkVector(endPose) - new IkVector(lowerPose)).Length;
            double reach = upperLength + lowerLength;
            if (!(upperLength > 0) || !(lowerLength > 0) || !double.IsFinite(reach)) continue;
            IkVector target;
            if (ik.IkTargetIsPoint) target = new IkVector(ik.IkTargetX, ik.IkTargetY, ik.IkTargetZ);
            else
            {
                if (ik.IkTarget.Length == 0 || !nodes.TryGetValue(ik.IkTarget, out WorldNode? goal) || goal.Removing) continue;
                target = new IkVector(WorldPose(goal)) - origin;
            }
            double distance = target.Length;
            if (!double.IsFinite(distance)) continue;
            IkVector direction = distance > 0 ? target / distance : new IkVector(1, 0, 0);
            IkVector elbow, solvedEnd;
            if (distance == 0 && upperLength == lowerLength)
            {
                elbow = hint;
                solvedEnd = new IkVector(0, 0, 0);
            }
            else if (distance >= reach)
            {
                elbow = direction * upperLength;
                solvedEnd = direction * reach;
            }
            else
            {
                IkVector pole = hint / upperLength;
                pole -= direction * pole.Dot(direction);
                double span = pole.Length;
                if (span < 1e-8)
                {
                    IkVector alternative = Math.Abs(direction.Y) < 0.9 ? new IkVector(0, 1, 0) : new IkVector(1, 0, 0);
                    pole = alternative - direction * alternative.Dot(direction);
                    span = pole.Length;
                }
                pole /= span;
                double used = Math.Max(distance, Math.Abs(upperLength - lowerLength));
                double scale = Math.Max(upperLength, Math.Max(lowerLength, used));
                double a = upperLength / scale, b = lowerLength / scale, d = used / scale;
                if (a == 0) continue;
                double cosine = d == 0 ? 0 : Math.Clamp(((a - b) * (a + b) / d + d) / (2 * a), -1, 1);
                elbow = direction * (cosine * upperLength) +
                    pole * (Math.Sqrt(Math.Max(0, 1 - cosine * cosine)) * upperLength);
                solvedEnd = direction * used;
            }
            IkVector lowerLocal = IkLocalOffset(upper, upperPose, elbow);
            IkVector endLocal = IkLocalOffset(lower, lowerPose, solvedEnd - elbow);
            if (!lowerLocal.IsFinite || !endLocal.IsFinite) continue;
            lower.Pose.X = lowerLocal.X; lower.Pose.Y = lowerLocal.Y; lower.Pose.Z = lowerLocal.Z;
            end.Pose.X = endLocal.X; end.Pose.Y = endLocal.Y; end.Pose.Z = endLocal.Z;
        }
    }

#if MARINO_CAP_GRAPHICS_MOTION
    static (double Position, double Velocity) FollowAxis(double current, double target, double dead,
        double velocity, double smooth, double dt)
    {
        double delta = target - current;
        double error = delta > dead ? delta - dead : delta < -dead ? delta + dead : 0;
        double goal = current + error;
        double omega = 2 / Math.Max(0.0001, smooth);
        double x = omega * dt;
        double decay = 1 / (1 + x + 0.48 * x * x + 0.235 * x * x * x);
        double change = current - goal;
        double temp = (velocity + omega * change) * dt;
        return (goal + (change + temp) * decay, (velocity - omega * temp) * decay);
    }

#endif

    internal void FinishFrame()
    {
        if (Paused) return;
#if MARINO_CAP_GRAPHICS_FX
        StepTrails();
#endif
#if MARINO_CAP_GRAPHICS_MOTION
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? follow = node.Components.FirstOrDefault(part => part.Type == "follow" && part.Enabled);
            if (follow == null || !nodes.TryGetValue(follow.FollowTarget, out WorldNode? target) || target.Removing) continue;
            Pose pose = WorldPose(node), goal = WorldPose(target);
            var x = FollowAxis(pose.X, goal.X, follow.FollowDeadX, follow.FollowVx, follow.FollowSmooth, FrameDt);
            var y = FollowAxis(pose.Y, goal.Y, follow.FollowDeadY, follow.FollowVy, follow.FollowSmooth, FrameDt);
            var z = FollowAxis(pose.Z, goal.Z, follow.FollowDeadZ, follow.FollowVz, follow.FollowSmooth, FrameDt);
            if (node.ParentId.Length == 0) { node.Pose.X = x.Position; node.Pose.Y = y.Position; node.Pose.Z = z.Position; }
            follow.FollowVx = x.Velocity; follow.FollowVy = y.Velocity; follow.FollowVz = z.Velocity;
        }
#endif
        UpdateAudio();
    }

    readonly Dictionary<string, SpriteSample> spriteRects = new();
    readonly Dictionary<string, ClipAsset> clipAssets = new();
    readonly Dictionary<int, (string NodeId, int Index)> pointerGrabs = new();

    static readonly string[] StickKeys = { "action", "radius", "space", "base", "knob", "enabled" };
    static readonly string[] TouchKeys = { "action", "radius", "base", "knob", "enabled" };
    static readonly string[] AnimatorKeys = {
        "clips", "states", "default", "transitions", "parameters", "enabled",
    };

    internal void DefineSprite(string key, double u0, double v0, double u1, double v1,
        bool hasSize, double texWidth, double texHeight)
    {
        spriteRects[key] = new SpriteSample
        {
            U0 = u0,
            V0 = v0,
            U1 = u1,
            V1 = v1,
            HasSize = hasSize,
            TexWidth = texWidth,
            TexHeight = texHeight,
        };
    }

#if MARINO_CAP_GRAPHICS_MOTION
    internal void DefineClip(string path, string json)
    {
        if (string.IsNullOrEmpty(path)) throw Fail("Clip '' was not found.");
        clipAssets[path] = LoadClip(ParseClipObject(json, path));
    }

    internal void ApplyClipJson(string id, string json, double time)
    {
        ClipAsset clip = LoadClip(ParseClipObject(json, ""));
        if (!double.IsFinite(time)) throw Fail("time must be a finite number.");
        double at = time;
        if (at < 0) at = 0;
        if (at > clip.Length) at = clip.Length;
        ApplyTracks(NodeOrThrow(id, "sample"), clip, at);
    }

    internal void SetParameter(string id, int index, string name, bool isBoolean, bool flag, double number)
    {
        if (name == null) name = "";
        GfxComponent animator = AnimatorAt(id, index, "setParameter");
        if (!animator.AnimParameters.TryGetValue(name, out AnimParameter? parameter))
        {
            throw Fail($"Unknown parameter '{name}'.");
        }
        if (parameter.Kind == 2) throw Fail($"trigger '{name}' is set with setTrigger.");
        if (parameter.Kind == 1)
        {
            if (!isBoolean) throw Fail($"{name} must be a boolean.");
            parameter.Flag = flag;
            return;
        }
        if (!double.IsFinite(number)) throw Fail($"{name} must be a finite number.");
        parameter.Number = number;
    }

    internal void SetTrigger(string id, int index, string name)
    {
        if (name == null) name = "";
        GfxComponent animator = AnimatorAt(id, index, "setTrigger");
        if (!animator.AnimParameters.TryGetValue(name, out AnimParameter? parameter))
        {
            throw Fail($"Unknown parameter '{name}'.");
        }
        if (parameter.Kind != 2) throw Fail($"parameter '{name}' is not a trigger.");
        parameter.Flag = true;
    }

#else
    internal void DefineClip(string path, string json)
    {
        throw Fail("Motion is not in this build.");
    }

    internal void ApplyClipJson(string id, string json, double time)
    {
        throw Fail("Motion is not in this build.");
    }

    internal void SetParameter(string id, int index, string name, bool isBoolean, bool flag, double number)
    {
        throw Fail("Motion is not in this build.");
    }

    internal void SetTrigger(string id, int index, string name)
    {
        throw Fail("Motion is not in this build.");
    }
#endif

    internal void SampleAnimation()
    {
        if (Paused) return;
#if MARINO_CAP_GRAPHICS_MOTION
        foreach (string id in OrderIds())
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing || !Active(node)) continue;
            foreach (GfxComponent animator in node.Components)
            {
                if (animator.Type != "animator" || !animator.Enabled) continue;
                if (!animator.AnimPlaying)
                {
                    string start = animator.AnimDefault ?? "";
                    if (start.Length == 0 && animator.AnimStates.Count > 0) start = animator.AnimStates[0].Name;
                    if (start.Length == 0) continue;
                    EnterState(animator, start);
                }
                AnimTransition? matched = null;
                foreach (AnimTransition transition in animator.AnimTransitions)
                {
                    if (TransitionMatches(animator, transition))
                    {
                        matched = transition;
                        break;
                    }
                }
                if (matched != null)
                {
                    animator.AnimParameters.TryGetValue(matched.Parameter, out AnimParameter? parameter);
                    EnterState(animator, matched.To);
                    if (parameter != null && parameter.Kind == 2) parameter.Flag = false;
                }
                AnimState? state = FindState(animator, animator.AnimStateName);
                if (state == null) continue;
                PlayClip(node, animator, state, FrameDt);
            }
        }
#endif
        SolveIk();
#if MARINO_CAP_GRAPHICS_MOTION
        ApplyParallax();
        StepTimelines();
#endif
    }

    internal bool OfferPointer(string type, double x, double y, int pointerId)
    {
        if (OfferWidget(type, x, y, pointerId)) return true;
        if (type == "down")
        {
            if (!HitControl(x, y, out WorldNode? node, out GfxComponent? part, out int index, out Pose? pose)) return false;
            pointerGrabs[pointerId] = (node!.Id, index);
            DriveControl(part!, pose!, x, y);
            return true;
        }
        if (!pointerGrabs.TryGetValue(pointerId, out var grab)) return false;
        if (!nodes.TryGetValue(grab.NodeId, out WorldNode? tracked) || tracked.Removing ||
            grab.Index < 0 || grab.Index >= tracked.Components.Count)
        {
            pointerGrabs.Remove(pointerId);
            return true;
        }
        GfxComponent component = tracked.Components[grab.Index];
        if (type is "up" or "cancel")
        {
            component.HasDrive = false;
            component.DriveX = 0;
            component.DriveY = 0;
            pointerGrabs.Remove(pointerId);
            return true;
        }
        if (type == "move") DriveControl(component, WorldPose(tracked), x, y);
        return true;
    }

    internal List<string> ActionNames()
    {
        var names = new List<string>();
        foreach (string id in order)
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing) continue;
            foreach (GfxComponent part in node.Components)
            {
                if (part.Type is not ("stick" or "touchButton")) continue;
                if (part.ActionName.Length == 0 || names.Contains(part.ActionName)) continue;
                names.Add(part.ActionName);
            }
        }
        return names;
    }

    internal string? PointerButtonAction(int pointerId)
    {
        if (!pointerGrabs.TryGetValue(pointerId, out var grab) ||
            !nodes.TryGetValue(grab.NodeId, out WorldNode? node) ||
            grab.Index < 0 || grab.Index >= node.Components.Count) return null;
        GfxComponent component = node.Components[grab.Index];
        return component.Type == "touchButton" ? component.ActionName : null;
    }

    internal bool TryActionReading(string name, out bool button, out bool active, out double x, out double y, out double value)
    {
        button = false;
        active = false;
        x = 0;
        y = 0;
        value = 0;
        GfxComponent? idle = null;
        GfxComponent? driven = null;
        foreach (string id in order)
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing || !Active(node)) continue;
            foreach (GfxComponent part in node.Components)
            {
                if (part.ActionName != name) continue;
                if (!part.Enabled) continue;
                if (part.Type is not ("stick" or "touchButton")) continue;
                idle = part;
                if (part.HasDrive) driven = part;
            }
        }
        GfxComponent? chosen = driven ?? idle;
        if (chosen == null) return false;
        active = driven != null;
        if (chosen.Type == "touchButton")
        {
            button = true;
            value = driven != null ? chosen.DriveX : 0;
            return true;
        }
        x = driven != null ? chosen.DriveX : 0;
        y = driven != null ? chosen.DriveY : 0;
        return true;
    }

    internal void CheckSprites()
    {
        foreach (string id in OrderIds())
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing || !Active(node)) continue;
            foreach (GfxComponent part in node.Components)
            {
                if (part.Type != "sprite" || !part.Enabled) continue;
                CheckSprite(part);
            }
        }
    }

    static void ApplySpriteExtras(GfxComponent stored, RawObject source)
    {
        if (source.Has("frame")) stored.Frame = ReadTextValue(source.Get("frame"), "frame");
        if (source.Has("space")) stored.Space = ReadEnum(source.Get("space"), "space", "screen", "world");
        if (source.Has("flipX")) stored.FlipX = ReadBool(source.Get("flipX"), "flipX");
        if (source.Has("flipY")) stored.FlipY = ReadBool(source.Get("flipY"), "flipY");
        if (source.Has("tile")) stored.Tile = ReadBool(source.Get("tile"), "tile");
        if (source.Has("slice"))
        {
            double[] slice = ReadSlice(source.Get("slice"));
            stored.HasSlice = true;
            stored.SliceLeft = slice[0];
            stored.SliceRight = slice[1];
            stored.SliceTop = slice[2];
            stored.SliceBottom = slice[3];
        }
        if (stored.Tile && stored.HasSlice) throw Fail("sprite does not support tile and slice together.");
    }

    static void ApplyCameraExtras(GfxComponent stored, RawObject source)
    {
        if (source.Has("size")) stored.CameraSize = Positive(Finite(source.Get("size"), "size"), "size");
        if (source.Has("projection"))
        {
            stored.Projection = ReadEnum(source.Get("projection"), "projection", "perspective", "orthographic");
        }
    }

    static GfxComponent NormalizeStick(RawObject source, bool touch)
    {
        RejectUnknown(source, touch ? TouchKeys : StickKeys, touch ? "touchButton" : "stick");
        var stored = new GfxComponent
        {
            Type = touch ? "touchButton" : "stick",
            ActionName = "",
            Radius = touch ? 48 : 64,
            Space = "screen",
            BaseColor = "#ffffff",
            KnobColor = "#222222",
            Enabled = true,
        };
        if (source.Has("action")) stored.ActionName = ReadTextValue(source.Get("action"), "action");
        if (source.Has("radius")) stored.Radius = Positive(Finite(source.Get("radius"), "radius"), "radius");
        if (!touch && source.Has("space")) stored.Space = ReadEnum(source.Get("space"), "space", "screen", "world");
        if (source.Has("base")) stored.BaseColor = HexColor(source.Get("base"));
        if (source.Has("knob")) stored.KnobColor = HexColor(source.Get("knob"));
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return stored;
    }

#if MARINO_CAP_GRAPHICS_MOTION
    static GfxComponent NormalizeAnimator(RawObject source)
    {
        RejectUnknown(source, AnimatorKeys, "animator");
        var stored = new GfxComponent
        {
            Type = "animator",
            Enabled = true,
            AnimDefault = "",
            AnimStateName = "",
        };
        if (source.Has("clips")) stored.AnimClips = ReadClipMap(source.Get("clips"));
        if (source.Has("states")) stored.AnimStates = ReadAnimStates(source.Get("states"));
        if (source.Has("default")) stored.AnimDefault = ReadTextValue(source.Get("default"), "default");
        if (source.Has("transitions")) stored.AnimTransitions = ReadAnimTransitions(source.Get("transitions"));
        if (source.Has("parameters")) stored.AnimParameters = ReadAnimParameters(source.Get("parameters"));
        if (source.Has("enabled")) stored.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return stored;
    }

    static Dictionary<string, string> ReadClipMap(RawValue value)
    {
        if (value is not RawObject source) throw Fail("clips must be an object.");
        var stored = new Dictionary<string, string>();
        foreach (KeyValuePair<string, RawValue> pair in source.Props)
        {
            if (pair.Value is not RawString text || text.Value.Length == 0)
            {
                throw Fail("a clip path must be a string.");
            }
            stored[pair.Key] = text.Value;
        }
        return stored;
    }

    static List<AnimState> ReadAnimStates(RawValue value)
    {
        if (value is not RawArray array) throw Fail("states must be an array.");
        var stored = new List<AnimState>();
        foreach (RawValue item in array.Items)
        {
            if (item is not RawObject source) throw Fail("a state must be an object.");
            string name = source.Has("name") ? ReadTextValue(source.Get("name"), "name") : "";
            string clip = source.TryGet("clip", out RawValue rawClip) && rawClip is RawString text ? text.Value : "";
            if (name.Length == 0) throw Fail("a state needs a name.");
            bool hasBlend = source.Has("blend") && source.Get("blend") is not (RawNull or RawUndefined);
            if (clip.Length > 0 && hasBlend) throw Fail("a state cannot set clip and blend together.");
            if (clip.Length == 0 && !hasBlend) throw Fail("a state needs a clip.");
            double speed = 1;
            if (source.Has("speed")) speed = Finite(source.Get("speed"), "speed");
            bool loop = true;
            if (source.Has("loop")) loop = ReadBool(source.Get("loop"), "loop");
            stored.Add(new AnimState { Name = name, Clip = clip, Speed = speed, Loop = loop,
                Blend = hasBlend ? ReadAnimBlend(source.Get("blend")) : null });
        }
        return stored;
    }

    static AnimBlend ReadAnimBlend(RawValue value)
    {
        if (value is not RawObject source) throw Fail("blend must be an object.");
        if (!source.TryGet("parameter", out RawValue parameter) || parameter is not RawString name || name.Value.Length == 0)
            throw Fail("blend needs a parameter.");
        if (!source.TryGet("clips", out RawValue rawClips) || rawClips is not RawArray clips || clips.Items.Count == 0)
            throw Fail("blend needs clips.");
        var result = new AnimBlend { Parameter = name.Value };
        foreach (RawValue valueClip in clips.Items)
        {
            if (valueClip is not RawObject item) throw Fail("a blend clip must be an object.");
            if (!item.TryGet("clip", out RawValue rawName) || rawName is not RawString clip || clip.Value.Length == 0)
                throw Fail("a blend clip needs a clip.");
            result.Clips.Add(new AnimBlendClip { Clip = clip.Value,
                At = Finite(item.Has("at") ? item.Get("at") : new RawUndefined(), "at") });
        }
        result.Clips.Sort((a, b) => a.At.CompareTo(b.At));
        for (int i = 1; i < result.Clips.Count; i++)
            if (result.Clips[i].At == result.Clips[i - 1].At) throw Fail("blend thresholds must be unique.");
        return result;
    }

    static List<AnimTransition> ReadAnimTransitions(RawValue value)
    {
        if (value is not RawArray array) throw Fail("transitions must be an array.");
        var stored = new List<AnimTransition>();
        foreach (RawValue item in array.Items)
        {
            if (item is not RawObject source) throw Fail("a transition must be an object.");
            string from = RequiredText(source, "from");
            string to = RequiredText(source, "to");
            string parameter = RequiredText(source, "parameter");
            string op = source.Has("op") ? ReadTextValue(source.Get("op"), "op") : "";
            if (op is not ("true" or "false" or "greater" or "less"))
            {
                throw Fail("a transition op must be \"true\", \"false\", \"greater\", or \"less\".");
            }
            double duration = 0;
            if (source.Has("duration"))
            {
                duration = Finite(source.Get("duration"), "duration");
                if (duration < 0) throw Fail("duration must be 0 or more.");
            }
            bool numeric = op is "greater" or "less";
            double number = 0;
            bool flag = false;
            if (numeric)
            {
                number = Finite(source.Has("value") ? source.Get("value") : new RawUndefined(), "value");
            }
            else if (source.Has("value") && source.Get("value") is RawBool rawFlag)
            {
                flag = rawFlag.Value;
            }
            stored.Add(new AnimTransition
            {
                From = from,
                To = to,
                Parameter = parameter,
                Op = op,
                Number = number,
                Flag = flag,
                Numeric = numeric,
                Duration = duration,
            });
        }
        return stored;
    }

    static string RequiredText(RawObject source, string name)
    {
        if (!source.Has(name)) throw Fail($"a transition needs {name}.");
        string text = ReadTextValue(source.Get(name), name);
        if (text.Length == 0) throw Fail($"a transition needs {name}.");
        return text;
    }

    static Dictionary<string, AnimParameter> ReadAnimParameters(RawValue value)
    {
        if (value is not RawObject source) throw Fail("parameters must be an object.");
        var stored = new Dictionary<string, AnimParameter>();
        foreach (KeyValuePair<string, RawValue> pair in source.Props)
        {
            if (pair.Value is not RawObject item) throw Fail("a parameter must be an object.");
            string kind = item.Has("kind") ? ReadTextValue(item.Get("kind"), "kind") : "";
            int code = kind switch
            {
                "number" => 0,
                "boolean" => 1,
                "trigger" => 2,
                _ => throw Fail("a parameter kind must be boolean, number, or trigger."),
            };
            var parameter = new AnimParameter { Name = pair.Key, Kind = code };
            if (code == 0)
            {
                parameter.Number = Finite(item.Has("value") ? item.Get("value") : new RawNumber { Value = 0 }, pair.Key);
            }
            else if (item.Has("value") && item.Get("value") is RawBool flag)
            {
                parameter.Flag = flag.Value;
            }
            stored[pair.Key] = parameter;
        }
        return stored;
    }

#endif

    static string ReadEnum(RawValue value, string name, string first, string second)
    {
        string text = ReadTextValue(value, name);
        if (text != first && text != second)
        {
            throw Fail($"{name} must be \"{first}\" or \"{second}\".");
        }
        return text;
    }

    static double[] ReadSlice(RawValue value)
    {
        if (value is not RawObject source) throw Fail("slice must be an object.");
        var stored = new double[4];
        string[] names = { "left", "right", "top", "bottom" };
        for (int index = 0; index < names.Length; index++)
        {
            string label = "slice." + names[index];
            if (!source.Has(names[index])) throw Fail($"slice needs {names[index]}.");
            double number = Finite(source.Get(names[index]), label);
            if (number < 0) throw Fail($"{label} must be 0 or more.");
            stored[index] = number;
        }
        return stored;
    }

    static RawObject ParseClipObject(string json, string path)
    {
        try
        {
            using JsonDocument document = JsonDocument.Parse(json);
            if (FromJson(document.RootElement) is RawObject source) return source;
        }
        catch (JsonException)
        {
            if (path.Length > 0) throw Fail($"Clip '{path}' is not valid JSON.");
        }
        throw Fail("a clip must be an object.");
    }

    static ClipAsset LoadClip(RawObject source)
    {
        if (!source.Has("length")) throw Fail("length must be a finite number.");
        double length = Finite(source.Get("length"), "length");
        if (!(length > 0)) throw Fail("clip length must be greater than 0.");
        if (!source.Has("tracks") || source.Get("tracks") is not RawArray tracks)
        {
            throw Fail("clip tracks must be an array.");
        }
        var clip = new ClipAsset { Length = length };
        foreach (RawValue item in tracks.Items)
        {
            if (item is not RawObject track) throw Fail("a clip track must be an object.");
            if (!track.Has("path")) throw Fail("a clip track needs a path.");
            string trackPath = ReadTextValue(track.Get("path"), "path");
            if (trackPath.Length == 0) throw Fail("a clip track needs a path.");
            if (!track.Has("keys") || track.Get("keys") is not RawArray keys) throw Fail("clip keys must be an array.");
            var storedKeys = new List<ClipKey>();
            foreach (RawValue keyValue in keys.Items)
            {
                if (keyValue is not RawObject key) throw Fail("a clip key must be an object.");
                if (!key.Has("time")) throw Fail("time must be a finite number.");
                double time = Finite(key.Get("time"), "time");
                if (time < 0 || time > length) throw Fail("a clip key is outside 0 through the length.");
                if (!key.Has("value")) throw Fail("a clip key needs a value.");
                storedKeys.Add(new ClipKey { Time = time, Value = ClipValue(key.Get("value")) });
            }
            storedKeys.Sort((left, right) => left.Time.CompareTo(right.Time));
            clip.Tracks.Add(new ClipTrack { Path = trackPath, Keys = storedKeys });
        }
        if (source.Has("events"))
        {
            if (source.Get("events") is not RawArray events) throw Fail("clip events must be an array.");
            foreach (RawValue item in events.Items)
            {
                if (item is not RawObject mark) throw Fail("a clip event must be an object.");
                if (!mark.Has("time")) throw Fail("time must be a finite number.");
                double time = Finite(mark.Get("time"), "time");
                if (time < 0 || time > length) throw Fail("a clip key is outside 0 through the length.");
                string function = mark.Has("function") ? ReadTextValue(mark.Get("function"), "function") : "";
                if (function.Trim().Length == 0) throw Fail("a clip event needs a function.");
                clip.Events.Add(new ClipEventMark { Time = time, Function = function });
            }
            clip.Events.Sort((left, right) => left.Time.CompareTo(right.Time));
        }
        return clip;
    }

    static object ClipValue(RawValue value)
    {
        if (value is RawBool flag) return flag.Value;
        if (value is RawString text) return text.Value;
        if (value is RawNumber number)
        {
            if (!double.IsFinite(number.Value)) throw Fail("a clip key needs a value.");
            return number.Value;
        }
        throw Fail("a clip key needs a value.");
    }

#if MARINO_CAP_GRAPHICS_MOTION
    void ApplyTracks(WorldNode node, ClipAsset clip, double time)
    {
        foreach (ClipTrack track in clip.Tracks)
        {
            if (!SampleTrack(track, time, out object? sampled)) continue;
            ApplySampled(node, track.Path, sampled);
        }
    }

    static bool SampleTrack(ClipTrack track, double time, out object? sampled)
    {
        sampled = null;
        if (track.Keys.Count == 0) return false;
        if (time <= track.Keys[0].Time)
        {
            sampled = track.Keys[0].Value;
            return true;
        }
        int index = 0;
        while (index + 1 < track.Keys.Count && track.Keys[index + 1].Time <= time) index += 1;
        ClipKey left = track.Keys[index];
        if (index + 1 >= track.Keys.Count)
        {
            sampled = left.Value;
            return true;
        }
        ClipKey right = track.Keys[index + 1];
        bool stepped = left.Value is bool || (left.Value is string text && ColorChannels(text) == null);
        if (stepped)
        {
            sampled = time < right.Time ? left.Value : right.Value;
            return true;
        }
        double span = right.Time - left.Time;
        double blend = span == 0 ? 1 : (time - left.Time) / span;
        int[]? from = left.Value is string fromText ? ColorChannels(fromText) : null;
        int[]? to = right.Value is string toText ? ColorChannels(toText) : null;
        if (from != null && to != null)
        {
            var channels = new int[4];
            for (int channel = 0; channel < 4; channel++)
            {
                channels[channel] = (int)Math.Round(Math.Min(255, Math.Max(0, from[channel] + (to[channel] - from[channel]) * blend)));
            }
            sampled = FormatChannels(channels);
            return true;
        }
        if (left.Value is double leftNumber && right.Value is double rightNumber)
        {
            sampled = leftNumber + (rightNumber - leftNumber) * blend;
            return true;
        }
        sampled = time < right.Time ? left.Value : right.Value;
        return true;
    }

    static int[]? ColorChannels(string value)
    {
        if (value.Length != 7 && value.Length != 9 || value[0] != '#') return null;
        for (int index = 1; index < value.Length; index++)
        {
            if (!Uri.IsHexDigit(value[index])) return null;
        }
        int alpha = value.Length == 9 ? Convert.ToInt32(value.Substring(7, 2), 16) : 255;
        return new[]
        {
            Convert.ToInt32(value.Substring(1, 2), 16),
            Convert.ToInt32(value.Substring(3, 2), 16),
            Convert.ToInt32(value.Substring(5, 2), 16),
            alpha,
        };
    }

    static string FormatChannels(int[] channels)
    {
        string body = string.Concat(channels.Take(3).Select(channel => channel.ToString("x2", CultureInfo.InvariantCulture)));
        if (channels[3] == 255) return "#" + body;
        return "#" + body + channels[3].ToString("x2", CultureInfo.InvariantCulture);
    }

    void ApplySampled(WorldNode node, string path, object? value)
    {
        if (path.StartsWith("bone:", StringComparison.Ordinal))
        {
            string bonePath = path.Substring("bone:".Length);
            int boneDot = bonePath.LastIndexOf('.');
            if (boneDot <= 0 || !nodes.TryGetValue(bonePath.Substring(0, boneDot), out WorldNode? bone) ||
                !PoseKeys.Contains(bonePath.Substring(boneDot + 1)))
                throw Fail($"clip path '{path}' is not a pose or component field.");
            string field = bonePath.Substring(boneDot + 1);
            if (value is not double number || !double.IsFinite(number)) throw Fail($"{field} must be a finite number.");
            AssignPose(bone.Pose, field, ReadPoseValue(field, number));
            return;
        }
        if (PoseKeys.Contains(path))
        {
            if (value is not double number || !double.IsFinite(number)) throw Fail($"{path} must be a finite number.");
            AssignPose(node.Pose, path, ReadPoseValue(path, number));
            return;
        }
        int dot = path.IndexOf('.');
        if (dot <= 0) throw Fail($"clip path '{path}' is not a pose or component field.");
        string head = path.Substring(0, dot);
        string rest = path.Substring(dot + 1);
        if (!StrictIndex(head, out int index))
        {
            throw Fail($"clip path '{path}' is not a pose or component field.");
        }
        if (index < 0 || index >= node.Components.Count)
        {
            throw Fail($"clip path '{path}' is not a component.");
        }
        GfxComponent part = node.Components[index];
        if (rest.StartsWith("fields.", StringComparison.Ordinal))
        {
            string name = rest.Substring("fields.".Length);
            if (name.Length == 0 || part.Type != "script" || part.Fields == null || !part.Fields.ContainsKey(name))
            {
                throw Fail($"script has no field '{name}'.");
            }
            part.Fields[name] = value ?? "";
            return;
        }
        if (rest == "frame")
        {
            part.Frame = value as string ?? "";
            return;
        }
        if (value is double numberValue)
        {
            if (rest == "width") part.Width = numberValue;
            else if (rest == "height") part.Height = numberValue;
            else if (rest == "order") part.Order = numberValue;
            else if (rest == "radius") part.Radius = numberValue;
        }
        else if (value is bool flag)
        {
            if (rest == "flipX") part.FlipX = flag;
            else if (rest == "flipY") part.FlipY = flag;
            else if (rest == "tile") part.Tile = flag;
            else if (rest == "enabled") part.Enabled = flag;
        }
        else if (value is string text && (rest == "color" || rest == "image"))
        {
            if (rest == "color") part.Color = text;
            else part.Image = text;
        }
    }

    static bool StrictIndex(string text, out int index)
    {
        index = 0;
        if (text.Length == 0 || text[0] < '0' || text[0] > '9') return false;
        if (text[0] == '0' && text.Length != 1) return false;
        for (int cursor = 0; cursor < text.Length; cursor++)
        {
            if (text[cursor] < '0' || text[cursor] > '9') return false;
        }
        return int.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out index) && index >= 0;
    }

    GfxComponent AnimatorAt(string id, int index, string label)
    {
        WorldNode node = NodeOrThrow(id, label);
        if (index < 0 || index >= node.Components.Count)
        {
            throw Fail($"Component index {index} is out of range.");
        }
        GfxComponent part = node.Components[index];
        if (part.Type != "animator") throw Fail("component is not an animator.");
        return part;
    }

    static void EnterState(GfxComponent animator, string name)
    {
        if (FindState(animator, name) == null) throw Fail($"Unknown animator state '{name}'.");
        animator.AnimStateName = name;
        animator.AnimTime = 0;
        animator.AnimPlaying = true;
    }

    static bool TransitionMatches(GfxComponent animator, AnimTransition transition)
    {
        if (transition.From != animator.AnimStateName) return false;
        if (!animator.AnimParameters.TryGetValue(transition.Parameter, out AnimParameter? parameter)) return false;
        if (transition.Op == "true") return parameter.Kind != 0 && parameter.Flag;
        if (transition.Op == "false") return parameter.Kind != 0 && !parameter.Flag;
        if (transition.Op == "greater") return parameter.Kind == 0 && parameter.Number > transition.Number;
        if (transition.Op == "less") return parameter.Kind == 0 && parameter.Number < transition.Number;
        return false;
    }

    ClipAsset AnimatorClip(GfxComponent animator, string name)
    {
        if (!animator.AnimClips.TryGetValue(name, out string? path) || path.Length == 0)
        {
            throw Fail($"Unknown clip '{name}'.");
        }
        if (!clipAssets.TryGetValue(path, out ClipAsset? clip))
        {
            DefineClip(path, ReadText(path));
            clip = clipAssets[path];
        }
        return clip;
    }

    static double BlendValue(GfxComponent animator, AnimBlend blend) =>
        animator.AnimParameters.TryGetValue(blend.Parameter, out AnimParameter? parameter) && parameter.Kind == 0
            ? parameter.Number : 0;

    void ApplyBlend(WorldNode node, GfxComponent animator, AnimBlend blend, double time)
    {
        double value = BlendValue(animator, blend);
        AnimBlendClip left = blend.Clips[0], right = blend.Clips[blend.Clips.Count - 1];
        if (value <= left.At) right = left;
        else if (value >= right.At) left = right;
        else
        {
            for (int i = 0; i + 1 < blend.Clips.Count; i++)
            {
                if (value >= blend.Clips[i].At && value <= blend.Clips[i + 1].At)
                {
                    left = blend.Clips[i]; right = blend.Clips[i + 1];
                    break;
                }
            }
        }
        double weight = left.At == right.At ? 0 : (value - left.At) / (right.At - left.At);
        ClipAsset leftClip = AnimatorClip(animator, left.Clip);
        ClipAsset rightClip = AnimatorClip(animator, right.Clip);
        double leftTime = Math.Clamp(time, 0, leftClip.Length), rightTime = Math.Clamp(time, 0, rightClip.Length);
        var rightWrites = new Dictionary<string, object?>();
        foreach (ClipTrack track in rightClip.Tracks)
            if (SampleTrack(track, rightTime, out object? sampled)) rightWrites[track.Path] = sampled;
        foreach (ClipTrack track in leftClip.Tracks)
        {
            if (!SampleTrack(track, leftTime, out object? sampled)) continue;
            if (sampled is double a && rightWrites.TryGetValue(track.Path, out object? other) && other is double b)
                sampled = a + (b - a) * weight;
            ApplySampled(node, track.Path, sampled);
        }
    }

    void PlayClip(WorldNode node, GfxComponent animator, AnimState state, double dt)
    {
        string timing = state.Clip;
        if (state.Blend is AnimBlend blend)
        {
            double value = BlendValue(animator, blend);
            timing = blend.Clips[0].Clip;
            foreach (AnimBlendClip candidate in blend.Clips)
                if (candidate.At <= value) timing = candidate.Clip;
        }
        ClipAsset clip = AnimatorClip(animator, timing);
        bool loop = state.Loop;
        double time = animator.AnimTime;
        double left = dt * state.Speed;
        bool forward = left >= 0;
        if (left < 0) left = -left;
        int guard = 0;
        while (left > 1e-12 && guard < 8)
        {
            guard += 1;
            if (forward)
            {
                double end = time + left;
                if (!loop || end < clip.Length)
                {
                    double stop = end < clip.Length ? end : clip.Length;
                    FireEvents(node, clip, time, stop, true);
                    time = loop ? end : stop;
                    if (loop && time >= clip.Length)
                    {
                        time -= clip.Length;
                        FireTimeZero(node, clip);
                    }
                    left = 0;
                }
                else
                {
                    FireEvents(node, clip, time, clip.Length, true);
                    left -= clip.Length - time;
                    time = 0;
                    FireTimeZero(node, clip);
                }
            }
            else
            {
                double end = time - left;
                if (!loop || end > 0)
                {
                    double stop = end > 0 ? end : 0;
                    FireEvents(node, clip, time, stop, false);
                    time = loop ? end : stop;
                    if (loop && time <= 0)
                    {
                        time += clip.Length;
                        FireTimeZero(node, clip);
                    }
                    left = 0;
                }
                else
                {
                    FireEvents(node, clip, time, 0, false);
                    left -= time;
                    time = clip.Length;
                }
            }
        }
        if (loop)
        {
            if (time < 0) time = 0;
            if (time >= clip.Length) time -= clip.Length;
        }
        animator.AnimTime = time;
        if (state.Blend != null) ApplyBlend(node, animator, state.Blend, time);
        else ApplyTracks(node, clip, time);
    }

    void FireEvents(WorldNode node, ClipAsset clip, double from, double to, bool forward)
    {
        var found = new List<ClipEventMark>();
        foreach (ClipEventMark mark in clip.Events)
        {
            if (forward)
            {
                if (mark.Time > from && mark.Time <= to) found.Add(mark);
            }
            else if (mark.Time >= to && mark.Time < from)
            {
                found.Add(mark);
            }
        }
        found.Sort((left, right) => forward ? left.Time.CompareTo(right.Time) : right.Time.CompareTo(left.Time));
        foreach (ClipEventMark mark in found) PushClip(node, mark.Function, mark.Time);
    }

    void FireTimeZero(WorldNode node, ClipAsset clip)
    {
        foreach (ClipEventMark mark in clip.Events)
        {
            if (mark.Time == 0) PushClip(node, mark.Function, 0);
        }
    }

    void PushClip(WorldNode node, string source, double time)
    {
        if (calls.Count >= CallLimit) throw Fail("Too many script calls.");
        ScriptCall call = MakeCall(source, "clip", node.Id, false, null);
        call.Value = time;
        calls.Add(call);
    }

#endif

    static AnimState? FindState(GfxComponent animator, string name)
    {
        foreach (AnimState state in animator.AnimStates)
        {
            if (state.Name == name) return state;
        }
        return null;
    }

    bool HitControl(double x, double y, out WorldNode? node, out GfxComponent? part, out int index, out Pose? pose)
    {
        node = null;
        part = null;
        index = 0;
        pose = null;
        bool found = false;
        double cameraMask = (Cameras().FirstOrDefault() ?? new CameraState()).Mask;
        foreach (string id in order)
        {
            if (!nodes.TryGetValue(id, out WorldNode? current) || current.Removing || !Active(current)) continue;
            Pose currentPose = WorldPose(current);
            for (int partIndex = 0; partIndex < current.Components.Count; partIndex++)
            {
                GfxComponent component = current.Components[partIndex];
                if (!component.Enabled) continue;
                if (component.Type is not ("stick" or "touchButton")) continue;
                if (component.Space == "world" && !CameraLayerVisible(cameraMask, current.Layer)) continue;
                if (component.Type == "stick" && component.Space == "world") continue;
                double dx = x - currentPose.X;
                double dy = y - currentPose.Y;
                if (dx * dx + dy * dy <= component.Radius * component.Radius)
                {
                    node = current;
                    part = component;
                    index = partIndex;
                    pose = currentPose;
                    found = true;
                }
            }
        }
        return found;
    }

    static void DriveControl(GfxComponent part, Pose pose, double x, double y)
    {
        part.HasDrive = true;
        if (part.Type == "touchButton")
        {
            part.DriveX = 1;
            part.DriveY = 0;
            return;
        }
        double axisX = part.Radius != 0 ? (x - pose.X) / part.Radius : 0;
        double axisY = part.Radius != 0 ? (pose.Y - y) / part.Radius : 0;
        double length = Math.Sqrt(axisX * axisX + axisY * axisY);
        if (length > 1)
        {
            axisX /= length;
            axisY /= length;
        }
        part.DriveX = axisX;
        part.DriveY = axisY;
    }

    void CheckSprite(GfxComponent part)
    {
        string image = part.Image ?? "";
        int hash = image.IndexOf('#');
        if (part.HasSlice)
        {
            string bare = hash >= 0 ? image.Substring(0, hash) : image;
            if (!SizedSprite(bare) && !SizedSprite(image))
            {
                throw Fail("sprite slice needs a texture size.");
            }
        }
        string named = part.Frame.Length > 0 ? part.Frame : hash >= 0 ? image.Substring(hash + 1) : "";
        if (named.Length == 0) return;
        string path = hash >= 0 ? image.Substring(0, hash) : image;
        string key = path + "#" + named;
        if (!spriteRects.ContainsKey(key) && !spriteRects.ContainsKey(image))
        {
            throw Fail($"Sprite '{named}' was not found in '{path}'.");
        }
    }

    bool SizedSprite(string key)
    {
        return spriteRects.TryGetValue(key, out SpriteSample? rect) && rect.HasSize &&
            rect.TexWidth > 0 && rect.TexHeight > 0;
    }
}
