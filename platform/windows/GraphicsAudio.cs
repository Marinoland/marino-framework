namespace Marino.Windows;

sealed partial class GraphicsWorld
{
    internal Action<object, string, string, VoiceSettings>? AudioPlay = null;
    internal Action<object, string?>? AudioStop = null;
    internal Action<object, string, VoiceSettings>? AudioUpdate = null;
    internal Action<string, double>? AudioMix = null;
    readonly HashSet<string> audioNodes = new();

    static GfxComponent NormalizeAudio(RawObject source, string type)
    {
        if (type == "listener")
        {
            RejectUnknown(source, new[] { "enabled" }, type);
            return new GfxComponent { Type = type, Enabled = !source.Has("enabled") || ReadBool(source.Get("enabled"), "enabled") };
        }
        RejectUnknown(source, new[] { "clip", "loop", "volume", "pitch", "playOnAwake", "group", "spatial", "reference", "enabled" }, type);
        var result = new GfxComponent { Type = type };
        if (source.Has("clip")) result.AudioClip = ReadTextValue(source.Get("clip"), "clip");
        if (source.Has("loop")) result.AudioLoop = ReadBool(source.Get("loop"), "loop");
        if (source.Has("volume")) result.AudioVolume = Finite(source.Get("volume"), "volume");
        if (source.Has("pitch")) result.AudioPitch = Positive(Finite(source.Get("pitch"), "pitch"), "pitch");
        if (source.Has("playOnAwake")) result.AudioPlayOnAwake = ReadBool(source.Get("playOnAwake"), "playOnAwake");
        if (source.Has("group"))
        {
            result.AudioGroup = ReadTextValue(source.Get("group"), "group");
            if (result.AudioGroup is not ("master" or "music" or "sfx")) throw Fail("group must be master, music, or sfx.");
        }
        if (source.Has("spatial")) result.AudioSpatial = Finite(source.Get("spatial"), "spatial");
        if (source.Has("reference")) result.AudioReference = Positive(Finite(source.Get("reference"), "reference"), "reference");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        if (result.AudioVolume < 0 || result.AudioVolume > 1) throw Fail("volume must be from 0 through 1.");
        if (result.AudioSpatial < 0 || result.AudioSpatial > 1) throw Fail("spatial must be from 0 through 1.");
        return result;
    }

    VoiceSettings AudioSettings(WorldNode node, GfxComponent part)
    {
        Pose source = WorldPose(node);
        double x = 0, y = 0, z = 0;
        bool found = false;
        foreach (string id in order)
        {
            WorldNode candidate = nodes[id];
            if (candidate.Removing || !Active(candidate) || !candidate.Components.Any(item => item.Type == "listener" && item.Enabled)) continue;
            Pose listener = WorldPose(candidate);
            x = listener.X; y = listener.Y; z = listener.Z; found = true; break;
        }
        if (!found && Cameras().FirstOrDefault() is CameraState camera)
        {
            x = camera.X; y = camera.Y; z = camera.Z;
        }
        double dx = source.X - x, dy = source.Y - y, dz = source.Z - z;
        return new VoiceSettings(part.AudioVolume, part.AudioPitch, part.AudioLoop, part.AudioGroup,
            part.AudioSpatial, part.AudioReference, Math.Sqrt(dx * dx + dy * dy + dz * dz), dx);
    }

    void StartAudio(WorldNode node, GfxComponent part)
    {
        if (AudioPlay == null) throw Fail("Audio requires the sound capability.");
        AudioPlay(this, node.Id, part.AudioClip, AudioSettings(node, part));
        audioNodes.Add(node.Id);
    }

    void StartAwakeAudio()
    {
        foreach (string id in OrderIds())
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing) continue;
            foreach (GfxComponent part in node.Components)
            {
                if (part.Type != "audio" || part.AudioAwakeProcessed) continue;
                part.AudioAwakeProcessed = true;
                if (AudioPlay != null && part.Enabled && part.AudioPlayOnAwake && Active(node)) StartAudio(node, part);
            }
        }
    }

    internal void Audio(string id, string action)
    {
        WorldNode node = NodeOrThrow(id, "audio");
        GfxComponent part = node.Components.FirstOrDefault(item => item.Type == "audio")
            ?? throw Fail($"Graphics object '{id}' has no audio.");
        if (action == "play") { StartAudio(node, part); return; }
        if (action == "stop") { StopAudio(id); return; }
        throw Fail($"Unknown audio action '{action}'.");
    }

    internal void Mix(string group, double volume)
    {
        if (group is not ("master" or "music" or "sfx")) throw Fail($"Unknown mix group '{group}'.");
        if (!double.IsFinite(volume) || volume < 0 || volume > 1) throw Fail("volume must be from 0 through 1.");
        if (AudioMix == null) throw Fail("Audio requires the sound capability.");
        AudioMix(group, volume);
    }

    internal void StopAudio(string? id = null)
    {
        AudioStop?.Invoke(this, id);
        if (id == null) audioNodes.Clear(); else audioNodes.Remove(id);
    }

    internal void UpdateAudio()
    {
        foreach (string id in audioNodes.ToArray())
        {
            if (!nodes.TryGetValue(id, out WorldNode? node) || node.Removing ||
                node.Components.FirstOrDefault(item => item.Type == "audio") is not GfxComponent part)
            {
                StopAudio(id);
                continue;
            }
            AudioUpdate?.Invoke(this, id, AudioSettings(node, part));
        }
    }
}
