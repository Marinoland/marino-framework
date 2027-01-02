using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

static class AudioEngine
{
    internal static readonly SoundMixer Mixer = new();
    internal static readonly SoundOutput Output = new(Mixer);

    internal static void Play(object owner, string id, string clip, VoiceSettings settings)
    {
        Mixer.Play(owner, id, Load(clip), settings);
        Output.Start();
    }

    internal static SoundClip Load(string sound)
    {
        try
        {
            if (sound.EndsWith(".wav", StringComparison.OrdinalIgnoreCase))
                return SoundClip.FromWav(EmbeddedResources.ReadBytes(sound));
            var notes = Notes(sound);
            if (notes == null) throw new JavaScriptException(new JsString($"Unknown sound '{sound}'."));
            return SoundClip.FromWav(Render(notes));
        }
        catch (Exception error) when (error is FileNotFoundException or InvalidDataException)
        {
            throw new JavaScriptException(new JsString(error.Message));
        }
    }

    static (double Frequency, int Milliseconds)[]? Notes(string name) => name switch
    {
        "tap" => new[] { (740d, 50) },
        "place" => new[] { (523d, 45), (784d, 75) },
        "conflict" => new[] { (196d, 70), (0d, 30), (155d, 100) },
        "clear" => new[] { (440d, 40), (294d, 70) },
        "solved" => new[] { (523d, 70), (659d, 70), (784d, 70), (1046d, 140) },
        "new" => new[] { (392d, 60), (523d, 60), (659d, 100) },
        "denied" => new[] { (140d, 110) },
        _ => null
    };

    static byte[] Render((double Frequency, int Milliseconds)[] notes)
    {
        const int rate = 22050;
        var pcm = new List<byte>();
        foreach ((double frequency, int milliseconds) in notes)
        {
            int samples = milliseconds * rate / 1000;
            for (int sample = 0; sample < samples; sample++)
            {
                double envelope = 1.0 - ((double)sample / samples);
                double wave = frequency == 0
                    ? 0
                    : Math.Sin(2.0 * Math.PI * frequency * sample / rate);
                int value = (int)(wave * envelope * 0.35 * 32767.0);
                if (value > 32767) value = 32767;
                if (value < -32768) value = -32768;
                pcm.Add((byte)(value & 0xff));
                pcm.Add((byte)((value >> 8) & 0xff));
            }
        }
        int dataSize = pcm.Count;
        var wav = new List<byte>(44 + dataSize);
        wav.AddRange("RIFF"u8.ToArray());
        wav.AddRange(U32(36 + dataSize));
        wav.AddRange("WAVEfmt "u8.ToArray());
        wav.AddRange(U32(16));
        wav.AddRange(U16(1));
        wav.AddRange(U16(1));
        wav.AddRange(U32(rate));
        wav.AddRange(U32(rate * 2));
        wav.AddRange(U16(2));
        wav.AddRange(U16(16));
        wav.AddRange("data"u8.ToArray());
        wav.AddRange(U32(dataSize));
        wav.AddRange(pcm);
        return wav.ToArray();
    }

    static byte[] U16(int value) => new[] { (byte)(value & 0xff), (byte)((value >> 8) & 0xff) };

    static byte[] U32(int value) => new[]
    {
        (byte)(value & 0xff),
        (byte)((value >> 8) & 0xff),
        (byte)((value >> 16) & 0xff),
        (byte)((value >> 24) & 0xff)
    };
}
