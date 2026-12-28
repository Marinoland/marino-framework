namespace Marino.Windows;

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

sealed partial class GraphicsWorld
{
    static string ParticleColor(string start, string end, double progress)
    {
        float[] from = ToColor(start), to = ToColor(end);
        var channels = new int[4];
        for (int i = 0; i < channels.Length; i++)
            channels[i] = (int)Math.Round((from[i] + (to[i] - from[i]) * progress) * 255,
                MidpointRounding.AwayFromZero);
        return $"#{channels[0]:x2}{channels[1]:x2}{channels[2]:x2}{channels[3]:x2}";
    }

    static GfxComponent NormalizeParticles(RawObject source)
    {
        RejectUnknown(source, new[]
        {
            "image", "frame", "rate", "life", "speed", "angle", "spread", "size", "sizeEnd",
            "color", "colorEnd", "max", "space", "sortingLayer", "order", "enabled",
        }, "particles");
        var result = new GfxComponent { Type = "particles", Space = "world" };
        if (source.Has("image")) result.Image = ReadImage(source.Get("image"));
        if (source.Has("frame")) result.Frame = ReadTextValue(source.Get("frame"), "frame");
        if (source.Has("rate")) result.ParticleRate = Finite(source.Get("rate"), "rate");
        if (source.Has("life")) result.ParticleLife = Positive(Finite(source.Get("life"), "life"), "life");
        if (source.Has("speed")) result.ParticleSpeed = Finite(source.Get("speed"), "speed");
        if (source.Has("angle")) result.ParticleAngle = Finite(source.Get("angle"), "angle");
        if (source.Has("spread")) result.ParticleSpread = Finite(source.Get("spread"), "spread");
        if (source.Has("size")) result.ParticleSize = Positive(Finite(source.Get("size"), "size"), "size");
        if (source.Has("sizeEnd")) result.ParticleSizeEnd = Finite(source.Get("sizeEnd"), "sizeEnd");
        if (source.Has("color")) result.Color = HexColor(source.Get("color"));
        if (source.Has("colorEnd")) result.ParticleColorEnd = HexColor(source.Get("colorEnd"));
        if (source.Has("max")) result.ParticleMax = ReadWhole(source.Get("max"), "max");
        if (result.ParticleMax < 1 || result.ParticleMax > 1024) throw Fail("max must be from 1 through 1024.");
        if (source.Has("space")) result.Space = ReadEnum(source.Get("space"), "space", "screen", "world");
        if (source.Has("sortingLayer")) result.SortingLayer = ReadWhole(source.Get("sortingLayer"), "sortingLayer");
        if (source.Has("order")) result.Order = ReadWhole(source.Get("order"), "order");
        if (source.Has("enabled")) result.Enabled = ReadBool(source.Get("enabled"), "enabled");
        return result;
    }

    static void SpawnParticle(GfxComponent emitter, Pose origin)
    {
        while (emitter.Particles.Count >= emitter.ParticleMax) emitter.Particles.RemoveAt(0);
        double offset = emitter.ParticleSpread == 0 ? 0
            : (emitter.Particles.Count % 5 - 2) * (emitter.ParticleSpread / 4);
        double angle = (emitter.ParticleAngle + offset) * Math.PI / 180;
        emitter.Particles.Add(new Particle2d
        {
            X = origin.X, Y = origin.Y, Z = origin.Z,
            Vx = Math.Cos(angle) * emitter.ParticleSpeed,
            Vy = Math.Sin(angle) * emitter.ParticleSpeed,
            Life = emitter.ParticleLife,
            Size = emitter.ParticleSize,
        });
    }

    internal void Emit(string id, double count)
    {
        WorldNode node = NodeOrThrow(id, "emit");
        GfxComponent? emitter = node.Components.FirstOrDefault(component => component.Type == "particles");
        if (emitter == null) throw Fail($"Graphics object '{id}' has no particles.");
        FiniteNumber(count, "count");
        Pose origin = WorldPose(node);
        int amount = (int)Math.Min(Math.Max(Math.Floor(count), 0), emitter.ParticleMax * 2);
        for (int index = 0; index < amount; index++) SpawnParticle(emitter, origin);
    }

    void StepParticles(double dt)
    {
        foreach (string id in order)
        {
            WorldNode node = nodes[id];
            if (node.Removing || !Active(node)) continue;
            GfxComponent? emitter = node.Components.FirstOrDefault(component => component.Type == "particles" && component.Enabled);
            if (emitter == null) continue;
            emitter.ParticleCredit += emitter.ParticleRate * dt;
            Pose origin = WorldPose(node);
            int spawned = 0;
            while (emitter.ParticleCredit >= 1 && spawned < emitter.ParticleMax)
            {
                emitter.ParticleCredit -= 1;
                spawned++;
                SpawnParticle(emitter, origin);
            }
            foreach (Particle2d particle in emitter.Particles)
            {
                particle.Age += dt;
                particle.X += particle.Vx * dt;
                particle.Y += particle.Vy * dt;
            }
            emitter.Particles.RemoveAll(particle => particle.Age >= particle.Life);
        }
    }
}
