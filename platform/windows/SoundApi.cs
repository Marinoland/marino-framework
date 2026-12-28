using System.Runtime.InteropServices;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class SoundApi
{
    private const int Rate = 22050;
    internal static readonly SoundMixer Mixer = new();
    private static readonly SoundOutput Output = new(Mixer);
    private static GCHandle fallbackBuffer;

    [DllImport("winmm.dll", EntryPoint = "PlaySoundW", CharSet = CharSet.Unicode)]
    private static extern bool PlaySoundMemory(IntPtr sound, IntPtr module, uint flags);

    public void play(JsValue name)
    {
        if (!name.IsString() || name.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("sound.play requires a sound name."));
        }
        string sound = name.AsString();
        if (sound.EndsWith(".wav", StringComparison.OrdinalIgnoreCase))
        {
            byte[] data;
            try { data = EmbeddedResources.ReadBytes(sound); }
            catch (Exception error) when (error is FileNotFoundException or InvalidDataException)
            {
                throw new JavaScriptException(new JsString(error.Message));
            }
            SoundClip clip;
            try { clip = SoundClip.FromWav(data); }
            catch (InvalidDataException)
            {
                StopFallback();
                Mixer.StopLegacy();
                fallbackBuffer = GCHandle.Alloc(data, GCHandleType.Pinned);
                if (!PlaySoundMemory(fallbackBuffer.AddrOfPinnedObject(), IntPtr.Zero, 1 | 2 | 4)) StopFallback();
                return;
            }
            StopFallback();
            Mixer.PlayLegacy(clip);
            Output.Start();
            return;
        }
        SoundClip synthesized = Load(sound);
        StopFallback();
        Mixer.PlayLegacy(synthesized);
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

    internal static void Play(object owner, string id, string clip, VoiceSettings settings)
    {
        Mixer.Play(owner, id, Load(clip), settings);
        Output.Start();
    }

    static void StopFallback()
    {
        if (!fallbackBuffer.IsAllocated) return;
        PlaySoundMemory(IntPtr.Zero, IntPtr.Zero, 0x40);
        fallbackBuffer.Free();
    }

    public void stop()
    {
        StopFallback();
        Mixer.StopLegacy();
    }

    private static (double Frequency, int Milliseconds)[]? Notes(string name) => name switch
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

    private static byte[] Render((double Frequency, int Milliseconds)[] notes)
    {
        var pcm = new List<byte>();
        foreach ((double frequency, int milliseconds) in notes)
        {
            int samples = milliseconds * Rate / 1000;
            for (int sample = 0; sample < samples; sample++)
            {
                double envelope = 1.0 - ((double)sample / samples);
                double wave = frequency == 0
                    ? 0
                    : Math.Sin(2.0 * Math.PI * frequency * sample / Rate);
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
        wav.AddRange(U32(Rate));
        wav.AddRange(U32(Rate * 2));
        wav.AddRange(U16(2));
        wav.AddRange(U16(16));
        wav.AddRange("data"u8.ToArray());
        wav.AddRange(U32(dataSize));
        wav.AddRange(pcm);
        return wav.ToArray();
    }

    private static byte[] U16(int value) => new[] { (byte)(value & 0xff), (byte)((value >> 8) & 0xff) };

    private static byte[] U32(int value) => new[]
    {
        (byte)(value & 0xff),
        (byte)((value >> 8) & 0xff),
        (byte)((value >> 16) & 0xff),
        (byte)((value >> 24) & 0xff)
    };
}
