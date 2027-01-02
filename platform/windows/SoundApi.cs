using System.Runtime.InteropServices;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class SoundApi
{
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
                AudioEngine.Mixer.StopLegacy();
                fallbackBuffer = GCHandle.Alloc(data, GCHandleType.Pinned);
                if (!PlaySoundMemory(fallbackBuffer.AddrOfPinnedObject(), IntPtr.Zero, 1 | 2 | 4)) StopFallback();
                return;
            }
            StopFallback();
            AudioEngine.Mixer.PlayLegacy(clip);
            AudioEngine.Output.Start();
            return;
        }
        SoundClip synthesized = AudioEngine.Load(sound);
        StopFallback();
        AudioEngine.Mixer.PlayLegacy(synthesized);
        AudioEngine.Output.Start();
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
        AudioEngine.Mixer.StopLegacy();
    }
}
