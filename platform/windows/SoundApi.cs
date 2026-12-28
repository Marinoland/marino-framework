using System.Diagnostics;
using System.Runtime.InteropServices;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class SoundApi
{
    private const int Rate = 22050;
    private const uint AsyncMemory = 1 | 4 | 2;
    private static byte[]? current;
    private static bool warned;

    [DllImport("winmm.dll", EntryPoint = "PlaySound")]
    private static extern bool PlaySound(byte[] sound, IntPtr module, uint flags);

    [DllImport("winmm.dll", EntryPoint = "PlaySound", CharSet = CharSet.Unicode)]
    private static extern bool PlaySoundStop(string? sound, IntPtr module, uint flags);

    public void play(JsValue name)
    {
        if (!name.IsString() || name.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("sound.play requires a sound name."));
        }
        string sound = name.AsString();
        if (sound.EndsWith(".wav", StringComparison.OrdinalIgnoreCase))
        {
            try
            {
                current = EmbeddedResources.ReadBytes(sound);
                if (!PlaySound(current, IntPtr.Zero, AsyncMemory) && !warned)
                {
                    Debug.WriteLine("Sounds will be silent.");
                    warned = true;
                }
            }
            catch (System.IO.FileNotFoundException missing)
            {
                throw new JavaScriptException(new JsString(missing.Message));
            }
            catch (Exception exception)
            {
                if (!warned)
                {
                    Debug.WriteLine("Sounds will be silent: " + exception.Message);
                    warned = true;
                }
            }
            return;
        }
        (double Frequency, int Milliseconds)[]? notes = Notes(sound);
        if (notes == null)
        {
            throw new JavaScriptException(new JsString($"Unknown sound '{sound}'."));
        }
        try
        {
            current = Render(notes);
            if (!PlaySound(current, IntPtr.Zero, AsyncMemory) && !warned)
            {
                Debug.WriteLine("Sounds will be silent.");
                warned = true;
            }
        }
        catch (Exception exception)
        {
            if (!warned)
            {
                Debug.WriteLine("Sounds will be silent: " + exception.Message);
                warned = true;
            }
        }
    }

    public void stop()
    {
        PlaySoundStop(null, IntPtr.Zero, 0x40);
        current = null;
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
