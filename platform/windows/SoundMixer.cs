using System.Buffers.Binary;

namespace Marino.Windows;

sealed class SoundClip
{
    internal readonly float[] Samples;
    internal readonly int Rate, Channels;
    internal int Frames => Samples.Length / Channels;

    internal SoundClip(float[] samples, int rate, int channels)
    {
        if (rate <= 0 || channels is not (1 or 2) || samples.Length % channels != 0)
            throw new InvalidDataException("Invalid PCM audio.");
        Samples = samples;
        Rate = rate;
        Channels = channels;
    }

    internal static SoundClip FromWav(byte[] data)
    {
        if (data.Length < 12 || !data.AsSpan(0, 4).SequenceEqual("RIFF"u8) ||
            !data.AsSpan(8, 4).SequenceEqual("WAVE"u8)) throw new InvalidDataException("Audio must be PCM WAV.");
        int rate = 0, channels = 0, bits = 0;
        ReadOnlySpan<byte> samples = default;
        bool haveFormat = false, haveSamples = false;
        for (int offset = 12; offset <= data.Length - 8;)
        {
            ReadOnlySpan<byte> header = data.AsSpan(offset, 8);
            uint size = BinaryPrimitives.ReadUInt32LittleEndian(header[4..]);
            if (size > data.Length - offset - 8) throw new InvalidDataException("Audio must be PCM WAV.");
            ReadOnlySpan<byte> chunk = data.AsSpan(offset + 8, (int)size);
            if (header[..4].SequenceEqual("fmt "u8))
            {
                if (size < 16 || BinaryPrimitives.ReadUInt16LittleEndian(chunk) != 1)
                    throw new InvalidDataException("Audio must be PCM WAV.");
                channels = BinaryPrimitives.ReadUInt16LittleEndian(chunk[2..]);
                uint sampleRate = BinaryPrimitives.ReadUInt32LittleEndian(chunk[4..]);
                bits = BinaryPrimitives.ReadUInt16LittleEndian(chunk[14..]);
                if (channels is not (1 or 2) || sampleRate == 0 || sampleRate > int.MaxValue || bits is not (8 or 16))
                    throw new InvalidDataException("Audio must be 8-bit or 16-bit mono or stereo PCM WAV.");
                rate = (int)sampleRate;
                haveFormat = true;
            }
            else if (header[..4].SequenceEqual("data"u8)) { samples = chunk; haveSamples = true; }
            long next = (long)offset + 8 + size + (size & 1);
            if (next > data.Length) throw new InvalidDataException("Audio must be PCM WAV.");
            offset = (int)next;
        }
        int bytesPerSample = bits / 8;
        if (!haveFormat || !haveSamples || samples.Length % (channels * bytesPerSample) != 0)
            throw new InvalidDataException("Audio must be PCM WAV.");
        var result = new float[samples.Length / bytesPerSample];
        for (int i = 0; i < result.Length; i++)
            result[i] = bits == 8 ? (samples[i] - 128) / 128f :
                BinaryPrimitives.ReadInt16LittleEndian(samples.Slice(i * 2, 2)) / 32768f;
        return new SoundClip(result, rate, channels);
    }
}

readonly record struct VoiceSettings(double Volume, double Pitch, bool Loop, string Group,
    double Spatial, double Reference, double Distance, double Pan);

sealed class SoundMixer
{
    internal const int Rate = 44100;
    sealed class Voice
    {
        internal object? Owner;
        internal string Id = "";
        internal SoundClip? Clip;
        internal double Cursor;
        internal VoiceSettings Settings;
    }

    readonly object gate = new();
    readonly Voice[] voices = Enumerable.Range(0, 32).Select(_ => new Voice()).ToArray();
    readonly Voice legacy = new();
    readonly Dictionary<string, double> groups = new() { ["master"] = 1, ["music"] = 1, ["sfx"] = 1 };
    double[] mixed = Array.Empty<double>();

    internal void Mix(string group, double volume)
    {
        if (group is not ("master" or "music" or "sfx")) throw new ArgumentException($"Unknown mix group '{group}'.");
        if (!double.IsFinite(volume) || volume < 0 || volume > 1) throw new ArgumentException("volume must be from 0 through 1.");
        lock (gate) groups[group] = volume;
    }

    double Gain(Voice voice)
    {
        if (ReferenceEquals(voice, legacy)) return groups["master"];
        VoiceSettings s = voice.Settings;
        double attenuation = Math.Min(1, s.Reference / Math.Max(s.Reference, s.Distance));
        return s.Volume * groups[s.Group] * groups["master"] * (1 - s.Spatial + s.Spatial * attenuation);
    }

    internal void PlayLegacy(SoundClip clip)
    {
        lock (gate)
        {
            legacy.Clip = clip; legacy.Cursor = 0;
            legacy.Settings = new VoiceSettings(1, 1, false, "master", 0, 5, 0, 0);
        }
    }

    static void Clear(Voice voice)
    {
        voice.Clip = null;
        voice.Owner = null;
        voice.Id = "";
        voice.Cursor = 0;
    }

    internal void StopLegacy() { lock (gate) Clear(legacy); }

    internal void Play(object owner, string id, SoundClip clip, VoiceSettings settings)
    {
        lock (gate)
        {
            foreach (Voice old in voices)
                if (ReferenceEquals(old.Owner, owner) && old.Id == id) Clear(old);
            Voice? voice = voices.FirstOrDefault(item => item.Clip == null);
            if (voice == null)
            {
                var nonLooping = voices.Where(item => !item.Settings.Loop).ToList();
                voice = nonLooping.Count > 0 ? nonLooping.MinBy(Gain)! :
                    voices.MinBy(item => (item.Clip!.Frames - item.Cursor) / (item.Clip.Rate * item.Settings.Pitch))!;
            }
            voice.Owner = owner; voice.Id = id; voice.Clip = clip; voice.Cursor = 0; voice.Settings = settings;
        }
    }

    internal void Stop(object owner, string? id = null)
    {
        lock (gate)
            foreach (Voice voice in voices)
                if (ReferenceEquals(voice.Owner, owner) && (id == null || voice.Id == id)) Clear(voice);
    }

    internal void Update(object owner, string id, VoiceSettings settings)
    {
        lock (gate)
            foreach (Voice voice in voices)
                if (voice.Clip != null && ReferenceEquals(voice.Owner, owner) && voice.Id == id) voice.Settings = settings;
    }

    internal bool Render(short[] output)
    {
        lock (gate)
        {
            if (mixed.Length != output.Length) mixed = new double[output.Length];
            else Array.Clear(mixed);
            foreach (Voice voice in voices.Append(legacy))
            {
                SoundClip? clip = voice.Clip;
                if (clip == null || clip.Frames == 0) { Clear(voice); continue; }
                VoiceSettings settings = voice.Settings;
                double gain = Gain(voice);
                double pan = Math.Clamp(settings.Pan, -1, 1) * settings.Spatial;
                double leftGain = gain * (pan > 0 ? 1 - pan : 1);
                double rightGain = gain * (pan < 0 ? 1 + pan : 1);
                for (int frame = 0; frame < output.Length / 2; frame++)
                {
                    if (voice.Cursor >= clip.Frames)
                    {
                        if (!settings.Loop) { Clear(voice); break; }
                        voice.Cursor %= clip.Frames;
                    }
                    int index = (int)voice.Cursor, next = Math.Min(index + 1, clip.Frames - 1);
                    double fraction = voice.Cursor - index;
                    double Sample(int channel)
                    {
                        int ch = clip.Channels == 1 ? 0 : channel;
                        double a = clip.Samples[index * clip.Channels + ch], b = clip.Samples[next * clip.Channels + ch];
                        return a + (b - a) * fraction;
                    }
                    int offset = frame * 2;
                    mixed[offset] += Sample(0) * leftGain;
                    mixed[offset + 1] += Sample(1) * rightGain;
                    voice.Cursor += (double)clip.Rate / Rate * settings.Pitch;
                }
            }
            for (int i = 0; i < output.Length; i++)
                output[i] = (short)(Math.Clamp(mixed[i], -1, 1) * 32767);
            return legacy.Clip != null || voices.Any(voice => voice.Clip != null);
        }
    }

    internal bool Active
    {
        get { lock (gate) return legacy.Clip != null || voices.Any(voice => voice.Clip != null); }
    }
}
