using System.Diagnostics;
using System.Runtime.InteropServices;

namespace Marino.Windows;

sealed class SoundOutput
{
    [StructLayout(LayoutKind.Sequential, Pack = 2)]
    struct WaveFormat
    {
        internal ushort Format, Channels;
        internal uint SamplesPerSecond, BytesPerSecond;
        internal ushort BlockAlign, BitsPerSample, ExtraSize;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct WaveHeader
    {
        internal IntPtr Data;
        internal uint BufferLength, BytesRecorded;
        internal UIntPtr User;
        internal uint Flags, Loops;
        internal IntPtr Next;
        internal UIntPtr Reserved;
    }

    [DllImport("winmm.dll")] static extern uint waveOutOpen(out IntPtr device, uint deviceId, ref WaveFormat format, IntPtr callback, IntPtr instance, uint flags);
    [DllImport("winmm.dll")] static extern uint waveOutPrepareHeader(IntPtr device, IntPtr header, uint size);
    [DllImport("winmm.dll")] static extern uint waveOutWrite(IntPtr device, IntPtr header, uint size);
    [DllImport("winmm.dll")] static extern uint waveOutUnprepareHeader(IntPtr device, IntPtr header, uint size);
    [DllImport("winmm.dll")] static extern uint waveOutReset(IntPtr device);
    [DllImport("winmm.dll")] static extern uint waveOutClose(IntPtr device);

    readonly SoundMixer mixer;
    readonly object gate = new();
    bool running;
    bool warned;

    internal SoundOutput(SoundMixer mixer) { this.mixer = mixer; }

    internal void Start()
    {
        lock (gate)
        {
            if (running) return;
            running = true;
            new Thread(Run) { IsBackground = true, Name = "Marino sound output" }.Start();
        }
    }

    void Run()
    {
        IntPtr device = IntPtr.Zero;
        var buffers = new List<(IntPtr Header, IntPtr Data)>();
        uint headerSize = (uint)Marshal.SizeOf<WaveHeader>();
        bool failed = false;
        try
        {
            var format = new WaveFormat { Format = 1, Channels = 2, SamplesPerSecond = SoundMixer.Rate,
                BytesPerSecond = SoundMixer.Rate * 4, BlockAlign = 4, BitsPerSample = 16 };
            if (waveOutOpen(out device, uint.MaxValue, ref format, IntPtr.Zero, IntPtr.Zero, 0) != 0)
                throw new InvalidOperationException("The audio output device could not be opened.");
            const int sampleCount = 2048;
            var samples = new short[sampleCount];
            for (int i = 0; i < 3; i++)
            {
                IntPtr data = Marshal.AllocHGlobal(sampleCount * sizeof(short));
                IntPtr header = Marshal.AllocHGlobal((int)headerSize);
                buffers.Add((header, data));
                Marshal.StructureToPtr(new WaveHeader { Data = data, BufferLength = sampleCount * sizeof(short) }, header, false);
                if (waveOutPrepareHeader(device, header, headerSize) != 0) throw new InvalidOperationException("Audio buffer preparation failed.");
                mixer.Render(samples);
                Marshal.Copy(samples, 0, data, sampleCount);
                if (waveOutWrite(device, header, headerSize) != 0) throw new InvalidOperationException("Audio output failed.");
            }
            int queued = buffers.Count;
            var pending = new bool[buffers.Count];
            Array.Fill(pending, true);
            while (queued > 0)
            {
                for (int i = 0; i < buffers.Count; i++)
                {
                    if (!pending[i] || (Marshal.PtrToStructure<WaveHeader>(buffers[i].Header).Flags & 1) == 0) continue;
                    if (mixer.Active)
                    {
                        mixer.Render(samples);
                        Marshal.Copy(samples, 0, buffers[i].Data, sampleCount);
                        if (waveOutWrite(device, buffers[i].Header, headerSize) != 0) throw new InvalidOperationException("Audio output failed.");
                    }
                    else { pending[i] = false; queued--; }
                }
                if (queued > 0) Thread.Sleep(5);
            }
        }
        catch (Exception error)
        {
            failed = true;
            if (!warned) { Debug.WriteLine("Sounds will be silent: " + error.Message); warned = true; }
        }
        finally
        {
            if (device != IntPtr.Zero) waveOutReset(device);
            foreach (var buffer in buffers)
            {
                if (device != IntPtr.Zero) waveOutUnprepareHeader(device, buffer.Header, headerSize);
                Marshal.FreeHGlobal(buffer.Header);
                Marshal.FreeHGlobal(buffer.Data);
            }
            if (device != IntPtr.Zero) waveOutClose(device);
            lock (gate)
            {
                running = false;
                if (mixer.Active && !failed) Start();
            }
        }
    }
}
