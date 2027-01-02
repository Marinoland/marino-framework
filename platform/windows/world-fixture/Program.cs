using System.Globalization;
using System.Text.Json;
using Jint.Runtime;

namespace Marino.Windows;

internal static class Program
{
    static SoundMixer? fixtureMixer;
    static readonly Dictionary<string, SoundClip> audioClips = new();
    static int Main(string[] args)
    {
        if (args.Length != 1 || args[0].Length == 0)
        {
            Console.Error.WriteLine("Usage: world-fixture <fixture.json>");
            return 2;
        }
        try
        {
            using JsonDocument document = JsonDocument.Parse(File.ReadAllText(args[0]));
            if (document.RootElement.ValueKind != JsonValueKind.Object)
            {
                throw new InvalidOperationException("A fixture must be an object.");
            }
            Console.WriteLine(Run(document.RootElement));
            return 0;
        }
        catch (Exception error)
        {
            Console.Error.WriteLine(Message(error));
            return 1;
        }
    }

    static string Message(Exception error)
    {
        if (error is JavaScriptException script)
        {
            string text = script.Message;
            const string prefix = "Error: ";
            if (text.StartsWith(prefix, StringComparison.Ordinal)) text = text.Substring(prefix.Length);
            return text;
        }
        return error.Message;
    }

    static string JsNumber(double value)
    {
        if (double.IsNaN(value)) return "NaN";
        if (double.IsPositiveInfinity(value)) return "Infinity";
        if (double.IsNegativeInfinity(value)) return "-Infinity";
        if (value == 0) return "0";
        return value.ToString("0.################", CultureInfo.InvariantCulture);
    }

    static string Run(JsonElement fixture)
    {
        if (fixture.ValueKind != JsonValueKind.Object) throw new InvalidOperationException("A fixture must be an object.");
        if (!fixture.TryGetProperty("files", out JsonElement filesElement) ||
            filesElement.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidOperationException("Fixture files must be an object.");
        }
        if (!fixture.TryGetProperty("scene", out JsonElement sceneElement) ||
            sceneElement.ValueKind != JsonValueKind.String ||
            string.IsNullOrEmpty(sceneElement.GetString()))
        {
            throw new InvalidOperationException("Fixture scene must be a non-empty path.");
        }
        string scenePath = sceneElement.GetString()!;
        var files = new Dictionary<string, string>();
        foreach (JsonProperty property in filesElement.EnumerateObject())
        {
            files[property.Name] = property.Value.ValueKind == JsonValueKind.String
                ? property.Value.GetString() ?? ""
                : property.Value.GetRawText();
        }
        var binaryFiles = new Dictionary<string, byte[]>();
        if (fixture.TryGetProperty("binaryFiles", out JsonElement binaries))
        {
            foreach (JsonProperty property in binaries.EnumerateObject())
                binaryFiles[property.Name] = Convert.FromBase64String(property.Value.GetString() ?? "");
        }
#if MARINO_CAP_GRAPHICS_ASSETS
        GraphicsMeshAssets.ResourceBytes = path => binaryFiles.TryGetValue(path, out byte[]? bytes)
            ? bytes : throw new FileNotFoundException($"Embedded resource '{path}' was not found.");
#endif
        GraphicsWorld.ResourceText = path =>
        {
            if (!files.TryGetValue(path, out string? text))
            {
                throw new FileNotFoundException($"Embedded resource '{path}' was not found.");
            }
            return text;
        };
        if (!files.TryGetValue(scenePath, out string? sceneText))
        {
            throw new FileNotFoundException($"Embedded resource '{scenePath}' was not found.");
        }
        JsonElement steps = default;
        bool hasSteps = fixture.TryGetProperty("steps", out steps);
        if (hasSteps && steps.ValueKind != JsonValueKind.Array)
        {
            throw new InvalidOperationException("Fixture steps must be an array.");
        }
        var world = new GraphicsWorld("fixture");
        if (fixture.TryGetProperty("audioClips", out JsonElement clips))
        {
            fixtureMixer = new SoundMixer();
            audioClips.Clear();
            foreach (JsonProperty clip in clips.EnumerateObject())
            {
                JsonElement definition = clip.Value;
                float[] samples = definition.GetProperty("samples").EnumerateArray().Select(value => value.GetSingle()).ToArray();
                int rate = definition.TryGetProperty("rate", out JsonElement rawRate) ? rawRate.GetInt32() : SoundMixer.Rate;
                int channels = definition.TryGetProperty("channels", out JsonElement rawChannels) ? rawChannels.GetInt32() : 1;
                audioClips[clip.Name] = new SoundClip(samples, rate, channels);
            }
            world.AudioPlay = (owner, id, clip, settings) => fixtureMixer.Play(owner, id, audioClips[clip], settings);
            world.AudioStop = fixtureMixer.Stop;
            world.AudioUpdate = fixtureMixer.Update;
            world.AudioMix = fixtureMixer.Mix;
        }
        var calls = new List<string>();
        world.TimelineLog = message => calls.Add("timelineLog:" + message);
        if (!fixture.TryGetProperty("timelineAudio", out JsonElement audioAvailable) ||
            audioAvailable.ValueKind != JsonValueKind.False)
            world.TimelineAudio = path => calls.Add("timelineAudio:" + path);
        world.TimelineScene = path => calls.Add("timelineLoad:" + path);
        DefineSprites(world, fixture);
        bool deferClips = fixture.TryGetProperty("deferClips", out JsonElement deferClipsElement) &&
            deferClipsElement.ValueKind == JsonValueKind.True;
        foreach (KeyValuePair<string, string> file in files)
        {
            if (!deferClips && file.Key.EndsWith(".clip.json", StringComparison.Ordinal)) world.DefineClip(file.Key, file.Value);
        }
        LoadedScene loaded = GraphicsWorld.LoadText(sceneText, scenePath);
        PlaceLoaded(world, loaded, calls);
        var replication = new ReplicationFixture();
        if (hasSteps)
        {
            foreach (JsonElement step in steps.EnumerateArray())
            {
                if (step.ValueKind != JsonValueKind.Object)
                {
                    throw new InvalidOperationException("A fixture step must be an object.");
                }
                ApplyStep(world, files, scenePath, step, calls, replication);
                world.UpdateAudio();
                world.CheckSprites();
            }
        }
        world.CheckSprites();
        Dictionary<string, Dictionary<string, double>>? actions = null;
        if (fixture.TryGetProperty("recordActions", out JsonElement record) && record.ValueKind == JsonValueKind.True)
        {
            actions = new Dictionary<string, Dictionary<string, double>>();
            foreach (string name in world.ActionNames())
            {
                if (!world.TryActionReading(name, out bool button, out _, out double x, out double y, out double value)) continue;
                actions[name] = button
                    ? new Dictionary<string, double> { ["value"] = value }
                    : new Dictionary<string, double> { ["x"] = x, ["y"] = y };
            }
        }
        return Serialize(calls, Nodes(world), world.Alpha, actions);
    }

    static void DefineSprites(GraphicsWorld world, JsonElement fixture)
    {
        if (!fixture.TryGetProperty("sprites", out JsonElement sprites)) return;
        if (sprites.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidOperationException("sprites must be an object.");
        }
        foreach (JsonProperty property in sprites.EnumerateObject())
        {
            JsonElement rect = property.Value;
            if (rect.ValueKind != JsonValueKind.Object)
            {
                throw new InvalidOperationException("a sprite rect must be an object.");
            }
            double[] values = new double[4];
            string[] names = { "u0", "v0", "u1", "v1" };
            for (int index = 0; index < names.Length; index++)
            {
                if (!rect.TryGetProperty(names[index], out JsonElement number) ||
                    number.ValueKind != JsonValueKind.Number ||
                    !number.TryGetDouble(out values[index]) ||
                    !double.IsFinite(values[index]))
                {
                    throw new InvalidOperationException("a sprite rect needs u0, v0, u1, and v1.");
                }
            }
            double texWidth = 0;
            double texHeight = 0;
            bool hasSize = rect.TryGetProperty("texWidth", out JsonElement width) &&
                width.ValueKind == JsonValueKind.Number && width.TryGetDouble(out texWidth) &&
                double.IsFinite(texWidth) &&
                rect.TryGetProperty("texHeight", out JsonElement height) &&
                height.ValueKind == JsonValueKind.Number && height.TryGetDouble(out texHeight) &&
                double.IsFinite(texHeight);
            world.DefineSprite(property.Name, values[0], values[1], values[2], values[3],
                hasSize, texWidth, texHeight);
        }
    }

    static void PlaceLoaded(GraphicsWorld world, LoadedScene loaded, List<string> calls)
    {
        List<string> before = world.OrderIds();
        try
        {
            foreach (Realized placement in loaded.Placements) world.Place(placement);
            Drain(world, calls);
            if (loaded.Camera != null)
                world.CommitCamera(world.PeekCamera(loaded.Camera, projection: loaded.CameraProjection));
            world.Fog = loaded.Fog;
            world.Sky = loaded.Sky;
        }
        catch
        {
            world.DiscardFresh(before);
            throw;
        }
    }

    static void Drain(GraphicsWorld world, List<string> calls)
    {
        world.Drain(call => calls.Add(FormatCall(call)));
    }

    static string FormatCall(ScriptCall call)
    {
        string line = $"{call.Type}:{call.TargetId}:{JsNumber(call.Dt)}";
        string fields = GraphicsWorld.FormatFields(call.Fields);
        if (fields.Length > 0) line += ":" + fields;
        string extra = GraphicsWorld.FormatExtra(call);
        if (extra.Length > 0) line += ":" + extra;
        return line;
    }

    static void Frame(GraphicsWorld world, double dt, List<string> calls)
    {
        world.BeginFrame(dt);
        Drain(world, calls);
        world.StepFixed(call => calls.Add(FormatCall(call)));
        world.QueuePhase("update");
        Drain(world, calls);
        world.SampleAnimation();
        Drain(world, calls);
        world.QueuePhase("lateUpdate");
        Drain(world, calls);
        world.FinishFrame();
        world.StepTimers(call => calls.Add(FormatCall(call)));
    }

    static void ApplyStep(GraphicsWorld world, Dictionary<string, string> files, string scenePath, JsonElement step, List<string> calls, ReplicationFixture replication)
    {
        if (!step.TryGetProperty("op", out JsonElement opElement) || opElement.ValueKind != JsonValueKind.String)
        {
            throw new InvalidOperationException("Unknown fixture op ''.");
        }
        string op = opElement.GetString() ?? "";
        if (replication.Handle(op, step, calls)) return;
        switch (op)
        {
            case "project":
            {
                string target = StepString(step, "id");
                VisualSnapshot visual = world.Visual(target);
                CameraState camera = world.Cameras().First();
                if (!step.TryGetProperty("width", out JsonElement projectWidth) || !projectWidth.TryGetDouble(out double width) ||
                    !step.TryGetProperty("height", out JsonElement projectHeight) || !projectHeight.TryGetDouble(out double height))
                    throw new InvalidOperationException("project requires viewport dimensions.");
                var view = new float[16];
                string? error = GraphicsProjection.LookAt(camera.X, camera.Y, camera.Z,
                    camera.TargetX, camera.TargetY, camera.TargetZ, view);
                if (error != null) throw new InvalidOperationException(error);
                GraphicsProjection.Rectangle? projected = visual.Space == "world"
                    ? GraphicsProjection.Sprite(view, camera.Projection, camera.Size, camera.Fov,
                        visual.X, visual.Y, visual.Z, visual.Width, visual.Height, width, height, camera.Near, camera.Far)
                    : new GraphicsProjection.Rectangle(visual.X, visual.Y, visual.Width, visual.Height);
                if (projected == null) calls.Add($"project:{target}:hidden");
                else
                {
                    GraphicsProjection.Rectangle rect = projected.Value;
                    calls.Add($"project:{target}:{JsNumber(rect.X)}:{JsNumber(rect.Y)}:{JsNumber(rect.Width)}:{JsNumber(rect.Height)}");
                }
                return;
            }
            case "emit":
                if (!step.TryGetProperty("count", out JsonElement emitCount) || !emitCount.TryGetDouble(out double amount))
                    throw new InvalidOperationException("count must be a finite number.");
                world.Emit(StepString(step, "id"), amount);
                return;
            case "stats":
                {
                    List<VisualSnapshot> visualList = world.Visuals();
                    int spriteBatches = 0, meshCalls = 0;
                    string? lastSprite = null, lastMesh = null;
                    bool lastSliced = false, haveSprite = false;
                    foreach (VisualSnapshot visual in visualList)
                    {
                        if (visual.Mesh)
                        {
                            string key = visual.Shape;
                            if (lastMesh != key) meshCalls++;
                            lastMesh = key; lastSprite = null;
                            lastSliced = false; haveSprite = false;
                        }
                        else
                        {
                            if (!haveSprite || lastSliced || visual.HasSlice || visual.Image != lastSprite)
                            {
                                spriteBatches++;
                                lastSprite = visual.Image;
                            }
                            lastSliced = visual.HasSlice;
                            haveSprite = true;
                            lastMesh = null;
                        }
                    }
                    int nodeCount = world.OrderIds().Count;
                    var stats = new Dictionary<string, object> {
                        ["frameMs"] = 0, ["scriptMs"] = 0, ["fixedSteps"] = 0, ["nodes"] = nodeCount,
                        ["drawCalls"] = meshCalls + spriteBatches, ["batches"] = spriteBatches,
                    };
                    calls.Add("stats:" + JsonSerializer.Serialize(stats));
                }
                return;
            case "capture":
                calls.Add("capture:" + world.Capture());
                return;
            case "apply":
                JsonElement snapshot = step.GetProperty("value");
                world.ApplyCaptureJson(snapshot.ValueKind == JsonValueKind.String ? snapshot.GetString() ?? "" : snapshot.GetRawText());
                return;
            case "tryApply":
                JsonElement candidate = step.GetProperty("value");
                try { world.ApplyCaptureJson(candidate.ValueKind == JsonValueKind.String ? candidate.GetString() ?? "" : candidate.GetRawText()); }
                catch (Exception error) { calls.Add("applyError:" + error.Message); }
                return;
            case "setQuality":
                if (!step.TryGetProperty("shadows", out JsonElement shadowsElement) ||
                    (shadowsElement.ValueKind != JsonValueKind.True && shadowsElement.ValueKind != JsonValueKind.False))
                    throw new InvalidOperationException("quality.shadows must be a boolean.");
                world.SetQuality(shadowsElement.GetBoolean());
                return;
            case "shadowPasses":
                world.Visuals();
                calls.Add("shadowPasses:" + world.ShadowPassesJson());
                return;
            case "fogFactor":
                double fogDistance = step.GetProperty("distance").GetDouble();
                calls.Add($"fogFactor:{JsNumber(fogDistance)}:{JsNumber(world.FogFactor(fogDistance))}");
                return;
            case "logs":
                world.Visuals();
                calls.Add("logs:" + world.LogsJson());
                return;
            case "renderInfo":
                calls.Add("renderInfo:" + world.RenderInfoJson());
                return;
            case "tile":
                string tileId = StepString(step, "id");
                calls.Add($"tile:{tileId}:{JsNumber(world.Tile(tileId, step.GetProperty("column").GetDouble(), step.GetProperty("row").GetDouble()))}");
                return;
            case "setTile":
                world.SetTile(StepString(step, "id"), step.GetProperty("column").GetDouble(),
                    step.GetProperty("row").GetDouble(), step.GetProperty("tile").GetDouble());
                return;
            case "path":
                string mapId = StepString(step, "id");
                var path = world.Path(mapId, step.GetProperty("fromColumn").GetDouble(), step.GetProperty("fromRow").GetDouble(),
                    step.GetProperty("toColumn").GetDouble(), step.GetProperty("toRow").GetDouble());
                calls.Add($"path:{mapId}:" + (path == null ? "null" :
                    JsonSerializer.Serialize(path.Select(point => new { column = point.Column, row = point.Row }))));
                return;
            case "navPath":
                string navPath = StepString(step, "path");
                GraphicsWorld.NavPoint NavPoint(string name)
                {
                    JsonElement point = step.GetProperty(name);
                    return new GraphicsWorld.NavPoint(point.GetProperty("x").GetDouble(),
                        point.GetProperty("y").GetDouble(), point.GetProperty("z").GetDouble());
                }
                var navResult = world.NavPath(navPath, NavPoint("from"), NavPoint("to"));
                calls.Add("navPath:" + (navResult == null ? "null" :
                    JsonSerializer.Serialize(navResult.Select(point => new { x = point.X, y = point.Y, z = point.Z }))));
                return;
            case "navBlock":
                world.NavBlock(StepString(step, "path"), step.GetProperty("x").GetDouble(),
                    step.GetProperty("z").GetDouble(), step.GetProperty("radius").GetDouble());
                return;
            case "navClear":
                world.NavClear(StepString(step, "path"));
                return;
            case "audio":
                world.Audio(StepString(step, "id"), StepString(step, "action"));
                return;
            case "mix":
                world.Mix(StepString(step, "group"), step.GetProperty("volume").GetDouble());
                return;
            case "legacyPlay":
                fixtureMixer!.PlayLegacy(audioClips[StepString(step, "clip")]);
                return;
            case "decodeWav":
                audioClips[StepString(step, "clip")] = SoundClip.FromWav(Convert.FromBase64String(StepString(step, "data")));
                return;
            case "legacyStop":
                fixtureMixer!.StopLegacy();
                return;
            case "renderAudio":
                var output = new short[step.GetProperty("frames").GetInt32() * 2];
                fixtureMixer!.Render(output);
                calls.Add("renderAudio:" + JsonSerializer.Serialize(output));
                return;
            case "tileDraw":
                string drawnMap = StepString(step, "id");
                foreach (VisualSnapshot cell in world.Visuals().Where(item => item.Id.StartsWith(drawnMap + "#", StringComparison.Ordinal)))
                    calls.Add($"tileDraw:{cell.Id}:{JsNumber(cell.X)}:{JsNumber(cell.Y)}:{JsNumber(cell.Width)}:{JsNumber(cell.Height)}");
                return;
            case "viewport":
                world.SetViewport(step.GetProperty("width").GetDouble(), step.GetProperty("height").GetDouble());
                return;
            case "layout":
                string layoutId = StepString(step, "id");
                var layout = world.LayoutOf(layoutId);
                calls.Add(layout == null ? $"layout:{layoutId}:null" :
                    $"layout:{layoutId}:{JsNumber(layout.Value.X)}:{JsNumber(layout.Value.Y)}:{JsNumber(layout.Value.Width)}:{JsNumber(layout.Value.Height)}");
                return;
            case "uiDraw":
                string uiId = StepString(step, "id");
                var uiVisual = world.Visuals().FirstOrDefault(item => item.Id == uiId);
                calls.Add(uiVisual == null ? $"uiDraw:{uiId}:null" :
                    $"uiDraw:{uiId}:{JsNumber(uiVisual.X)}:{JsNumber(uiVisual.Y)}:{JsNumber(uiVisual.Width)}:{JsNumber(uiVisual.Height)}:{JsNumber(uiVisual.AnchorX)}:{JsNumber(uiVisual.AnchorY)}");
                return;
            case "planeDraw":
                string planeId = StepString(step, "id");
                calls.Add("planeDraw:" + JsonSerializer.Serialize(world.Visuals()
                    .Where(item => item.Id == planeId || item.Id.StartsWith(planeId + "#", StringComparison.Ordinal))
                    .Select(item => new { id = item.Id, plane = item.Plane, x = item.X, y = item.Y, z = item.Z,
                        right = new[] { item.RightX, item.RightY, item.RightZ },
                        down = new[] { item.DownX, item.DownY, item.DownZ } })));
                return;
            case "ribbonDraw":
                string ribbonId = StepString(step, "id");
                calls.Add("ribbonDraw:" + JsonSerializer.Serialize(world.Visuals()
                    .Where(item => item.Id.StartsWith(ribbonId + "#line", StringComparison.Ordinal) ||
                                  item.Id.StartsWith(ribbonId + "#trail", StringComparison.Ordinal))
                    .Select(item => new { id = item.Id, x = item.X, y = item.Y, z = item.Z,
                        right = new[] { item.RightX, item.RightY, item.RightZ },
                        down = new[] { item.DownX, item.DownY, item.DownZ },
                        endDown = new[] { item.EndDownX, item.EndDownY, item.EndDownZ } })));
                return;
            case "meshDraw":
                string meshId = StepString(step, "id");
                VisualSnapshot meshVisual = world.VisualById(meshId) ?? world.Visual(meshId);
                calls.Add("meshDraw:" + JsonSerializer.Serialize(new
                {
                    mesh = meshVisual.MeshPath, shape = meshVisual.Shape,
                    vertices = meshVisual.MeshVertices, uvs = meshVisual.MeshUvs,
                    materialPath = meshVisual.MaterialPath,
                    material = meshVisual.Material == null ? null : new
                    {
                        shader = meshVisual.Material.Shader, color = meshVisual.Material.Color,
                        albedo = meshVisual.Material.Albedo, cutoff = meshVisual.Material.Cutoff,
                        blend = meshVisual.Material.Blend,
                    },
                }));
                return;
            case "meshCalls":
                calls.Add("meshCalls:" + world.MeshCallsJson());
                return;
            case "primitiveMesh":
                string shape = StepString(step, "shape");
                calls.Add("primitiveMesh:" + JsonSerializer.Serialize(new
                {
                    vertices = GraphicsPrimitives.Get(shape), uvs = GraphicsPrimitives.GetUvs(shape),
                }));
                return;
            case "trailSamples":
                string trailId = StepString(step, "id");
                var trail = world.ComponentsOf(trailId, "trail").First().Component;
                calls.Add("trailSamples:" + JsonSerializer.Serialize(trail.RibbonSamples.Select(point =>
                    new { x = point.X, y = point.Y, z = point.Z, age = point.Age })));
                return;
            case "textDraw":
                string textId = StepString(step, "id");
                foreach (VisualSnapshot glyph in world.Visuals().Where(item => item.Id.StartsWith(textId + "#glyph", StringComparison.Ordinal)))
                    calls.Add($"textDraw:{glyph.Id}:{JsNumber(glyph.X)}:{JsNumber(glyph.Y)}:{JsNumber(glyph.Width)}:{JsNumber(glyph.Height)}:{glyph.Image}:{JsNumber(glyph.U0)}:{JsNumber(glyph.V0)}:{JsNumber(glyph.U1)}:{JsNumber(glyph.V1)}");
                return;
            case "drawIds":
                calls.Add("drawIds:" + string.Join(",", world.Visuals().Select(item => item.Id)));
                return;
            case "widgetDraw":
                string widgetDrawId = StepString(step, "id");
                calls.Add("widgetDraw:" + JsonSerializer.Serialize(world.Visuals()
                    .Where(item => item.Id.StartsWith(widgetDrawId + "#widget-", StringComparison.Ordinal))
                    .Select(item => new { id = item.Id, x = item.X, y = item.Y, width = item.Width, height = item.Height,
                        rotation = item.Rotation, color = item.Color, image = item.Image, u0 = item.U0, u1 = item.U1 })));
                return;
            case "textTransform":
                string textTransformId = StepString(step, "id");
                foreach (VisualSnapshot glyph in world.Visuals().Where(item => item.Id.StartsWith(textTransformId + "#glyph", StringComparison.Ordinal)))
                    calls.Add($"textTransform:{glyph.Id}:{JsNumber(glyph.X)}:{JsNumber(glyph.Y)}:{JsNumber(glyph.Width)}:{JsNumber(glyph.Height)}:{JsNumber(glyph.Rotation)}");
                return;
            case "timeline":
                world.Timeline(StepString(step, "id"), StepString(step, "action"));
                return;
            case "animator":
                string actorId = StepString(step, "id");
                var animator = world.ComponentsOf(actorId, "animator").FirstOrDefault();
                if (animator.Component == null) throw new InvalidOperationException($"Graphics object '{actorId}' has no animator.");
                calls.Add($"animator:{actorId}:{animator.Component.AnimStateName}");
                return;
            case "particles":
                string emitterId = StepString(step, "id");
                foreach (VisualSnapshot visual in world.Visuals().Where(item => item.Id.StartsWith(emitterId + "#particle", StringComparison.Ordinal)))
                    calls.Add($"particle:{emitterId}:{JsNumber(visual.X)}:{JsNumber(visual.Y)}:{JsNumber(visual.Width)}");
                return;
            case "pool":
                if (!step.TryGetProperty("count", out JsonElement countElement) ||
                    !countElement.TryGetInt32(out int count))
                    throw new InvalidOperationException("count must be from 1 through 200.");
                string poolId = world.Pool(StepString(step, "path"), count);
                Drain(world, calls);
                calls.Add($"pool:{poolId}");
                return;
            case "acquire":
            {
                if (!step.TryGetProperty("x", out JsonElement acquireX) || !acquireX.TryGetDouble(out double x))
                    throw new InvalidOperationException("x must be a finite number.");
                if (!step.TryGetProperty("y", out JsonElement acquireY) || !acquireY.TryGetDouble(out double y))
                    throw new InvalidOperationException("y must be a finite number.");
                if (!step.TryGetProperty("z", out JsonElement zElement) || !zElement.TryGetDouble(out double z))
                    throw new InvalidOperationException("z must be a finite number.");
                string acquired = world.Acquire(StepString(step, "pool"), x, y, z);
                Drain(world, calls);
                calls.Add($"acquire:{acquired}");
                return;
            }
            case "release":
                world.Release(StepString(step, "id"));
                Drain(world, calls);
                return;
#if MARINO_CAP_GRAPHICS_PHYSICS2D
            case "setGravity":
                world.SetGravity2d(step.GetProperty("x").GetDouble(), step.GetProperty("y").GetDouble());
                return;
            case "setVelocity":
                world.SetVelocity2d(StepString(step, "id"), step.GetProperty("vx").GetDouble(), step.GetProperty("vy").GetDouble());
                return;
            case "setPhysicsMatrix":
                world.SetPhysicsMatrix2d(GraphicsWorld.JsonToRaw(step.GetProperty("matrix")));
                return;
            case "bodyState":
                string bodyId = StepString(step, "id");
                var body = world.BodyState2d(bodyId);
                calls.Add($"bodyState:{bodyId}:" + JsonSerializer.Serialize(new
                {
                    x = body.X, y = body.Y, vx = body.Vx, vy = body.Vy, rotation = body.Rotation,
                }));
                return;
#endif
#if MARINO_CAP_GRAPHICS_PHYSICS3D
            case "bodyState3d":
                string body3dId = StepString(step, "id");
                var state3d = world.BodyState3d(body3dId);
                calls.Add($"bodyState3d:{body3dId}:" + JsonSerializer.Serialize(new
                {
                    x = state3d.X, y = state3d.Y, z = state3d.Z,
                    vx = state3d.Vx, vy = state3d.Vy, vz = state3d.Vz,
                }));
                return;
            case "setVelocity3d":
                world.SetVelocity3d(StepString(step, "id"),
                    step.GetProperty("vx").GetDouble(), step.GetProperty("vy").GetDouble(),
                    step.GetProperty("vz").GetDouble());
                return;
            case "move3d":
                string move3dId = StepString(step, "id");
                var moved3d = world.Move3d(move3dId, step.GetProperty("dx").GetDouble(),
                    step.GetProperty("dy").GetDouble(), step.GetProperty("dz").GetDouble());
                calls.Add($"move3d:{move3dId}:{(moved3d.Grounded ? "true" : "false")}");
                return;
            case "raycast3d":
                JsonElement origin = step.GetProperty("origin"), direction = step.GetProperty("direction");
                uint mask = step.TryGetProperty("mask", out JsonElement maskElement) && maskElement.ValueKind != JsonValueKind.Null
                    ? unchecked((uint)maskElement.GetInt64()) : uint.MaxValue;
                var hit3d = world.Raycast3d(origin.GetProperty("x").GetDouble(), origin.GetProperty("y").GetDouble(),
                    origin.GetProperty("z").GetDouble(), direction.GetProperty("x").GetDouble(),
                    direction.GetProperty("y").GetDouble(), direction.GetProperty("z").GetDouble(), mask);
                calls.Add("raycast3d:" + (hit3d == null ? "null" : JsonSerializer.Serialize(new
                {
                    id = hit3d.Value.Id, x = hit3d.Value.X, y = hit3d.Value.Y, z = hit3d.Value.Z,
                    nx = hit3d.Value.Nx, ny = hit3d.Value.Ny, nz = hit3d.Value.Nz, distance = hit3d.Value.Distance,
                })));
                return;
#endif
#if MARINO_CAP_GRAPHICS_PHYSICS2D
            case "raycast2d":
            {
                uint rayMask2d = uint.MaxValue;
                if (step.TryGetProperty("mask", out JsonElement rayMaskElement) &&
                    rayMaskElement.ValueKind == JsonValueKind.Number && rayMaskElement.TryGetDouble(out double rayMask))
                    rayMask2d = unchecked((uint)(long)rayMask);
                if (!step.TryGetProperty("x", out JsonElement rayX) || !rayX.TryGetDouble(out double rayOriginX))
                    throw new InvalidOperationException("x must be a finite number.");
                if (!step.TryGetProperty("y", out JsonElement rayY) || !rayY.TryGetDouble(out double rayOriginY))
                    throw new InvalidOperationException("y must be a finite number.");
                if (!step.TryGetProperty("dx", out JsonElement rayDx) || !rayDx.TryGetDouble(out double rayDirX))
                    throw new InvalidOperationException("dx must be a finite number.");
                if (!step.TryGetProperty("dy", out JsonElement rayDy) || !rayDy.TryGetDouble(out double rayDirY))
                    throw new InvalidOperationException("dy must be a finite number.");
                GraphicsWorld.RayHit2d? hit2d = world.Raycast2d(rayOriginX, rayOriginY, rayDirX, rayDirY, rayMask2d);
                calls.Add("raycast2d:" + (hit2d == null ? "null" : JsonSerializer.Serialize(new
                {
                    id = hit2d.Value.Id, x = hit2d.Value.X, y = hit2d.Value.Y,
                    nx = hit2d.Value.Nx, ny = hit2d.Value.Ny, distance = hit2d.Value.Distance,
                })));
                return;
            }
            case "overlap2d":
            {
                uint overlapMask2d = uint.MaxValue;
                if (step.TryGetProperty("mask", out JsonElement overlapMaskElement) &&
                    overlapMaskElement.ValueKind == JsonValueKind.Number && overlapMaskElement.TryGetDouble(out double overlapMask))
                    overlapMask2d = unchecked((uint)(long)overlapMask);
                if (!step.TryGetProperty("x", out JsonElement overlapX) || !overlapX.TryGetDouble(out double overlapAtX))
                    throw new InvalidOperationException("x must be a finite number.");
                if (!step.TryGetProperty("y", out JsonElement overlapY) || !overlapY.TryGetDouble(out double overlapAtY))
                    throw new InvalidOperationException("y must be a finite number.");
                if (!step.TryGetProperty("radius", out JsonElement overlapRadius) || !overlapRadius.TryGetDouble(out double overlapAtRadius))
                    throw new InvalidOperationException("radius must be a finite number.");
                List<string> overlapIds = world.Overlap2d(overlapAtX, overlapAtY, overlapAtRadius, overlapMask2d);
                calls.Add("overlap2d:" + JsonSerializer.Serialize(overlapIds));
                return;
            }
            case "move2d":
                string moveId = StepString(step, "id");
                if (!step.TryGetProperty("dx", out JsonElement dxElement) || !dxElement.TryGetDouble(out double dx))
                    throw new InvalidOperationException("dx must be a finite number.");
                if (!step.TryGetProperty("dy", out JsonElement dyElement) || !dyElement.TryGetDouble(out double dy))
                    throw new InvalidOperationException("dy must be a finite number.");
                GraphicsWorld.CharacterMove2d moved = world.Move2d(moveId, dx, dy);
                calls.Add($"move2d:{moveId}:{JsNumber(moved.X)}:{JsNumber(moved.Y)}:{(moved.Grounded ? "true" : "false")}");
                return;
#endif
            case "frame":
                if (!step.TryGetProperty("dt", out JsonElement dtElement) || !dtElement.TryGetDouble(out double dt))
                {
                    throw new InvalidOperationException("dt must be a finite number.");
                }
                Frame(world, dt, calls);
                return;
            case "set":
                string id = step.TryGetProperty("id", out JsonElement idElement) &&
                    idElement.ValueKind == JsonValueKind.String
                    ? idElement.GetString() ?? ""
                    : "";
                if (!step.TryGetProperty("fields", out JsonElement fields) || fields.ValueKind != JsonValueKind.Object)
                {
                    throw new InvalidOperationException("set fields must be an object.");
                }
                world.ApplyJson(id, fields.GetRawText());
                Drain(world, calls);
                return;
            case "phase":
                string phase = step.TryGetProperty("type", out JsonElement phaseElement) &&
                    phaseElement.ValueKind == JsonValueKind.String
                    ? phaseElement.GetString() ?? ""
                    : "";
                world.QueuePhase(phase);
                Drain(world, calls);
                return;
            case "pause":
                if (!step.TryGetProperty("paused", out JsonElement paused) ||
                    (paused.ValueKind != JsonValueKind.True && paused.ValueKind != JsonValueKind.False))
                {
                    throw new InvalidOperationException("setPause requires a boolean.");
                }
                world.SetPause(paused.GetBoolean());
                return;
            case "timeScale":
                if (!step.TryGetProperty("scale", out JsonElement scaleElement) ||
                    !scaleElement.TryGetDouble(out double scale))
                {
                    throw new InvalidOperationException("timeScale must be a finite number.");
                }
                world.SetTimeScale(scale);
                return;
            case "remove":
                string removeId = step.TryGetProperty("id", out JsonElement removeElement) &&
                    removeElement.ValueKind == JsonValueKind.String
                    ? removeElement.GetString() ?? ""
                    : "";
                world.Remove(removeId);
                Drain(world, calls);
                return;
            case "addComponent":
                string addId = step.TryGetProperty("id", out JsonElement addElement) &&
                    addElement.ValueKind == JsonValueKind.String
                    ? addElement.GetString() ?? ""
                    : "";
                if (!step.TryGetProperty("component", out JsonElement component) ||
                    component.ValueKind != JsonValueKind.Object)
                {
                    throw new InvalidOperationException("A component must be an object.");
                }
                world.AddJson(addId, component.GetRawText());
                Drain(world, calls);
                return;
            case "removeComponent":
                string componentId = step.TryGetProperty("id", out JsonElement componentElement) &&
                    componentElement.ValueKind == JsonValueKind.String
                    ? componentElement.GetString() ?? ""
                    : "";
                if (!step.TryGetProperty("index", out JsonElement indexElement) ||
                    !indexElement.TryGetDouble(out double indexNumber) ||
                    !double.IsFinite(indexNumber) || indexNumber != Math.Floor(indexNumber))
                {
                    throw new InvalidOperationException("removeComponent requires a component index.");
                }
                world.RemoveComponent(componentId, (int)indexNumber);
                Drain(world, calls);
                return;
            case "setField":
                string fieldId = step.TryGetProperty("id", out JsonElement fieldElement) &&
                    fieldElement.ValueKind == JsonValueKind.String
                    ? fieldElement.GetString() ?? ""
                    : "";
                if (!step.TryGetProperty("index", out JsonElement fieldIndex) ||
                    !fieldIndex.TryGetDouble(out double fieldNumber) ||
                    !double.IsFinite(fieldNumber) || fieldNumber != Math.Floor(fieldNumber))
                {
                    throw new InvalidOperationException("setField requires a component index.");
                }
                string fieldName = step.TryGetProperty("name", out JsonElement nameElement) &&
                    nameElement.ValueKind == JsonValueKind.String
                    ? nameElement.GetString() ?? ""
                    : "";
                string fieldJson = step.TryGetProperty("value", out JsonElement fieldValue)
                    ? fieldValue.GetRawText()
                    : "null";
                world.SetFieldJson(fieldId, (int)fieldNumber, fieldName, fieldJson);
                return;
            case "broadcast":
                string broadcastName = step.TryGetProperty("name", out JsonElement broadcastElement) &&
                    broadcastElement.ValueKind == JsonValueKind.String
                    ? broadcastElement.GetString() ?? ""
                    : "undefined";
                RawValue? broadcastExtra = null;
                if (step.TryGetProperty("extra", out JsonElement extraElement))
                {
                    broadcastExtra = GraphicsWorld.JsonToRaw(extraElement);
                }
                world.Broadcast(broadcastName, broadcastExtra);
                Drain(world, calls);
                return;
            case "after":
            case "every":
                RawValue seconds = step.TryGetProperty("seconds", out JsonElement secondsElement)
                    ? GraphicsWorld.JsonToRaw(secondsElement)
                    : new RawUndefined();
                RawValue source = step.TryGetProperty("source", out JsonElement sourceElement)
                    ? GraphicsWorld.JsonToRaw(sourceElement)
                    : new RawUndefined();
                world.ScheduleRaw(op, seconds, source);
                return;
            case "cancel":
                if (step.TryGetProperty("id", out JsonElement cancelElement) &&
                    cancelElement.ValueKind == JsonValueKind.Number &&
                    cancelElement.TryGetDouble(out double cancelId))
                {
                    world.Cancel(cancelId);
                }
                return;
            case "load":
            case "loadAdditive":
                string? loadPath = step.TryGetProperty("path", out JsonElement loadElement) &&
                    loadElement.ValueKind == JsonValueKind.String
                    ? loadElement.GetString()
                    : "";
                if (string.IsNullOrEmpty(loadPath))
                {
                    throw new InvalidOperationException(op == "load"
                        ? "load requires a scene path."
                        : "loadAdditive requires a scene path.");
                }
                if (!files.TryGetValue(loadPath, out string? loadText))
                {
                    throw new FileNotFoundException($"Embedded resource '{loadPath}' was not found.");
                }
                LoadedScene next = GraphicsWorld.LoadText(loadText, loadPath);
                if (op == "load") world.LoadScene(next, loadPath, call => calls.Add(FormatCall(call)));
                else
                {
                    world.AddScene(next, loadPath);
                    Drain(world, calls);
                }
                return;
            case "unload":
                string unloadPath = step.TryGetProperty("path", out JsonElement unloadElement) &&
                    unloadElement.ValueKind == JsonValueKind.String
                    ? unloadElement.GetString() ?? ""
                    : "";
                world.Unload(unloadPath);
                Drain(world, calls);
                return;
            case "instantiate":
                Instantiate(world, scenePath, step, calls);
                return;
            case "sample":
                string sampleId = StepString(step, "id");
                if (!step.TryGetProperty("clip", out JsonElement clipElement))
                {
                    throw new InvalidOperationException("a clip must be an object.");
                }
                if (!step.TryGetProperty("time", out JsonElement timeElement) ||
                    !timeElement.TryGetDouble(out double sampleTime) || !double.IsFinite(sampleTime))
                {
                    world.ApplyClipJson(sampleId, clipElement.GetRawText(), double.NaN);
                    return;
                }
                world.ApplyClipJson(sampleId, clipElement.GetRawText(), sampleTime);
                return;
            case "setParameter":
                SetMotion(world, step, true);
                return;
            case "setTrigger":
                SetMotion(world, step, false);
                return;
            case "pointer":
                if (!step.TryGetProperty("pointerId", out JsonElement pointerElement) ||
                    !pointerElement.TryGetDouble(out double pointerNumber) ||
                    !double.IsFinite(pointerNumber) || pointerNumber != Math.Floor(pointerNumber))
                {
                    return;
                }
                double pointerX = step.TryGetProperty("x", out JsonElement xElement) && xElement.TryGetDouble(out double rawX)
                    ? rawX : 0;
                double pointerY = step.TryGetProperty("y", out JsonElement yElement) && yElement.TryGetDouble(out double rawY)
                    ? rawY : 0;
                bool consumed = world.OfferPointer(StepString(step, "type"), pointerX, pointerY, (int)pointerNumber);
                if (step.TryGetProperty("record", out JsonElement recordPointer) && recordPointer.ValueKind == JsonValueKind.True)
                    calls.Add("pointer:" + (consumed ? "true" : "false"));
                Drain(world, calls);
                return;
            case "field":
            {
                object readValue = world.FieldValue(StepString(step, "id"), StepIndex(step, "field"), StepString(step, "name"));
                calls.Add($"field:{StepString(step, "name")}:{GraphicsWorld.Canonical(readValue)}");
                return;
            }
            case "componentField":
            {
                string fieldType = StepString(step, "type");
                string fieldKey = StepString(step, "name");
                string? encoded = world.ComponentField(StepString(step, "id"), fieldType, fieldKey);
                calls.Add($"componentField:{fieldType}:{fieldKey}:{encoded ?? "missing"}");
                return;
            }
            default:
                throw new InvalidOperationException($"Unknown fixture op '{op}'.");
        }
    }

    static void Instantiate(GraphicsWorld world, string scenePath, JsonElement step, List<string> calls)
    {
        if (!step.TryGetProperty("description", out JsonElement description) ||
            description.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidOperationException("instantiate description must be an object.");
        }
        bool missing = !description.TryGetProperty("id", out JsonElement idElement) ||
            idElement.ValueKind != JsonValueKind.String ||
            string.IsNullOrEmpty(idElement.GetString());
        string sceneJson = missing
            ? InsertId(description.GetRawText(), world.UniqueId())
            : "{\"objects\":[" + description.GetRawText() + "]}";
        LoadedScene loaded = GraphicsWorld.LoadText(sceneJson, scenePath);
        if (loaded.Placements.Count != 1)
        {
            throw new InvalidOperationException("instantiate description must be an object.");
        }
        List<string> before = world.OrderIds();
        try
        {
            world.Place(loaded.Placements[0]);
            Drain(world, calls);
        }
        catch
        {
            world.DiscardFresh(before);
            throw;
        }
    }

    static string InsertId(string description, string id)
    {
        using JsonDocument document = JsonDocument.Parse(description);
        using var stream = new MemoryStream();
        using (var writer = new Utf8JsonWriter(stream))
        {
            writer.WriteStartObject();
            writer.WriteString("id", id);
            foreach (JsonProperty property in document.RootElement.EnumerateObject())
            {
                if (property.Name == "id") continue;
                property.WriteTo(writer);
            }
            writer.WriteEndObject();
        }
        string body = System.Text.Encoding.UTF8.GetString(stream.ToArray());
        return "{\"objects\":[" + body + "]}";
    }

    static List<Dictionary<string, object>> Nodes(GraphicsWorld world)
    {
        var found = new List<Dictionary<string, object>>();
        var roots = new List<string>();
        foreach (string id in world.OrderIds())
        {
            NodeSnapshot node = world.Describe(id);
            if (node.Parent.Length == 0) roots.Add(id);
        }
        foreach (string id in roots) Walk(world, id, found);
        return found;
    }

    static void Walk(GraphicsWorld world, string id, List<Dictionary<string, object>> found)
    {
        NodeSnapshot node = world.Describe(id);
        found.Add(new Dictionary<string, object>
        {
            ["id"] = node.Id,
            ["x"] = node.World.X,
            ["y"] = node.World.Y,
            ["z"] = node.World.Z,
            ["parent"] = node.Parent,
            ["tag"] = node.Tag,
            ["layer"] = node.Layer,
            ["scene"] = node.Scene,
        });
        foreach (string child in node.Children) Walk(world, child, found);
    }

    static string StepString(JsonElement step, string name)
    {
        return step.TryGetProperty(name, out JsonElement element) && element.ValueKind == JsonValueKind.String
            ? element.GetString() ?? ""
            : "";
    }

    static int StepIndex(JsonElement step, string label)
    {
        if (!step.TryGetProperty("index", out JsonElement element) ||
            !element.TryGetDouble(out double number) ||
            !double.IsFinite(number) || number != Math.Floor(number))
        {
            throw new InvalidOperationException($"{label} requires a component index.");
        }
        return (int)number;
    }

    static void SetMotion(GraphicsWorld world, JsonElement step, bool parameter)
    {
        string id = StepString(step, "id");
        int index = StepIndex(step, parameter ? "setParameter" : "setTrigger");
        string name = StepString(step, "name");
        if (!parameter)
        {
            world.SetTrigger(id, index, name);
            return;
        }
        bool isBoolean = false;
        bool flag = false;
        double number = double.NaN;
        if (step.TryGetProperty("value", out JsonElement value))
        {
            if (value.ValueKind is JsonValueKind.True or JsonValueKind.False)
            {
                isBoolean = true;
                flag = value.GetBoolean();
            }
            else if (value.ValueKind == JsonValueKind.Number && value.TryGetDouble(out double parsed))
            {
                number = parsed;
            }
        }
        world.SetParameter(id, index, name, isBoolean, flag, number);
    }

    static string Serialize(List<string> calls, List<Dictionary<string, object>> nodes, double alpha,
        Dictionary<string, Dictionary<string, double>>? actions)
    {
        using var stream = new MemoryStream();
        using (var writer = new Utf8JsonWriter(stream))
        {
            writer.WriteStartObject();
            writer.WritePropertyName("calls");
            writer.WriteStartArray();
            foreach (string call in calls) writer.WriteStringValue(call);
            writer.WriteEndArray();
            writer.WritePropertyName("nodes");
            writer.WriteStartArray();
            foreach (Dictionary<string, object> node in nodes)
            {
                writer.WriteStartObject();
                writer.WriteString("id", (string)node["id"]);
                writer.WriteNumber("x", (double)node["x"]);
                writer.WriteNumber("y", (double)node["y"]);
                writer.WriteNumber("z", (double)node["z"]);
                writer.WriteString("parent", (string)node["parent"]);
                writer.WriteString("tag", (string)node["tag"]);
                writer.WriteNumber("layer", (int)node["layer"]);
                writer.WriteString("scene", (string)node["scene"]);
                writer.WriteEndObject();
            }
            writer.WriteEndArray();
            writer.WriteNumber("alpha", alpha);
            if (actions != null)
            {
                writer.WritePropertyName("actions");
                writer.WriteStartObject();
                foreach (KeyValuePair<string, Dictionary<string, double>> action in actions)
                {
                    writer.WritePropertyName(action.Key);
                    writer.WriteStartObject();
                    foreach (KeyValuePair<string, double> field in action.Value)
                    {
                        writer.WriteNumber(field.Key, field.Value);
                    }
                    writer.WriteEndObject();
                }
                writer.WriteEndObject();
            }
            writer.WriteEndObject();
        }
        return System.Text.Encoding.UTF8.GetString(stream.ToArray());
    }
    sealed class ReplNode
    {
        public string Id = "", Path = "", Owner = "host";
        public double X, Y, Z, Rotation, RotationX, RotationY, RotationZ;
        public bool Dirty;
        public Dictionary<string, JsonElement> Fields = new();
        public ReplNode Clone()
        {
            var copy = new ReplNode { Id = Id, Path = Path, Owner = Owner, X = X, Y = Y, Z = Z,
                Rotation = Rotation, RotationX = RotationX, RotationY = RotationY, RotationZ = RotationZ, Dirty = Dirty };
            foreach (var item in Fields) copy.Fields[item.Key] = item.Value;
            return copy;
        }
    }

    sealed class ReplPeer
    {
        public string Id = "";
        public double X, Y, Z;
        public List<string> Kinds = new();
        public int Calls;
        public Dictionary<string, ReplNode> Nodes = new();
    }

    sealed class ReplicationFixture
    {
        readonly HashSet<string> replicated = new();
        readonly Dictionary<string, ReplNode> nodes = new();
        readonly Dictionary<string, ReplPeer> peers = new();
        readonly Dictionary<string, double> interest = new();

        static double Number(JsonElement step, string name, double fallback = 0)
        {
            return step.TryGetProperty(name, out JsonElement value) && value.ValueKind == JsonValueKind.Number &&
                value.TryGetDouble(out double number) ? number : fallback;
        }

        static string FieldsText(Dictionary<string, JsonElement> fields)
        {
            return "{" + string.Join(",", fields.Select(item =>
                $"{JsonSerializer.Serialize(item.Key)}:{item.Value.GetRawText()}")) + "}";
        }

        public bool Handle(string op, JsonElement step, List<string> calls)
        {
            switch (op)
            {
                case "replicate":
                    replicated.Add(StepString(step, "path"));
                    return true;
                case "replPeer":
                {
                    var peer = new ReplPeer { Id = StepString(step, "id"), X = Number(step, "x"), Y = Number(step, "y"), Z = Number(step, "z") };
                    peers[peer.Id] = peer;
                    return true;
                }
                case "replMovePeer":
                {
                    string id = StepString(step, "id");
                    if (peers.TryGetValue(id, out ReplPeer? peer))
                    {
                        peer.X = Number(step, "x");
                        peer.Y = Number(step, "y");
                        peer.Z = Number(step, "z");
                    }
                    return true;
                }
                case "replSpawn":
                {
                    var node = new ReplNode
                    {
                        Id = StepString(step, "id"),
                        Path = StepString(step, "path"),
                        X = Number(step, "x"),
                        Y = Number(step, "y"),
                        Z = Number(step, "z"),
                        Owner = step.TryGetProperty("owner", out JsonElement owner) && owner.ValueKind == JsonValueKind.String
                            ? owner.GetString() ?? "host" : "host"
                    };
                    nodes[node.Id] = node;
                    foreach (ReplPeer peer in peers.Values)
                    {
                        peer.Kinds.Add("spawn");
                        peer.Nodes[node.Id] = new ReplNode { Id = node.Id, Path = node.Path, X = node.X, Y = node.Y, Z = node.Z };
                    }
                    return true;
                }
                case "replMutate":
                {
                    string id = StepString(step, "id");
                    if (!nodes.TryGetValue(id, out ReplNode? node)) return true;
                    if (step.TryGetProperty("fields", out JsonElement fields) && fields.ValueKind == JsonValueKind.Object)
                    {
                        foreach (JsonProperty property in fields.EnumerateObject()) node.Fields[property.Name] = property.Value.Clone();
                    }
                    if (step.TryGetProperty("x", out _)) node.X = Number(step, "x");
                    if (step.TryGetProperty("y", out _)) node.Y = Number(step, "y");
                    if (step.TryGetProperty("z", out _)) node.Z = Number(step, "z");
                    if (step.TryGetProperty("rotation", out _)) node.Rotation = Number(step, "rotation");
                    if (step.TryGetProperty("rotationX", out _)) node.RotationX = Number(step, "rotationX");
                    if (step.TryGetProperty("rotationY", out _)) node.RotationY = Number(step, "rotationY");
                    if (step.TryGetProperty("rotationZ", out _)) node.RotationZ = Number(step, "rotationZ");
                    node.Dirty = true;
                    return true;
                }
                case "replPublish":
                {
                    var changed = new List<ReplNode>();
                    foreach (ReplNode node in nodes.Values)
                    {
                        if (!node.Dirty) continue;
                        changed.Add(node.Clone());
                        node.Dirty = false;
                    }
                    if (changed.Count == 0) return true;
                    foreach (ReplPeer peer in peers.Values)
                    {
                        var visible = changed.Where(node =>
                        {
                            double radius = interest.TryGetValue(node.Id, out double value) ? value : 0;
                            if (!(radius > 0)) return true;
                            double dx = peer.X - node.X, dy = peer.Y - node.Y, dz = peer.Z - node.Z;
                            return Math.Sqrt(dx * dx + dy * dy + dz * dz) <= radius;
                        }).ToList();
                        if (visible.Count == 0) continue;
                        peer.Kinds.Add("state");
                        foreach (ReplNode item in visible)
                        {
                            if (!peer.Nodes.TryGetValue(item.Id, out ReplNode? target))
                            {
                                target = new ReplNode { Id = item.Id };
                                peer.Nodes[item.Id] = target;
                            }
                            target.X = item.X; target.Y = item.Y; target.Z = item.Z;
                            target.Rotation = item.Rotation; target.RotationX = item.RotationX;
                            target.RotationY = item.RotationY; target.RotationZ = item.RotationZ;
                            foreach (var field in item.Fields) target.Fields[field.Key] = field.Value;
                        }
                    }
                    return true;
                }
                case "replInterest":
                    interest[StepString(step, "id")] = Number(step, "radius");
                    return true;
                case "replRemote":
                {
                    string caller = step.TryGetProperty("caller", out JsonElement callerElement) && callerElement.ValueKind == JsonValueKind.String
                        ? callerElement.GetString() ?? "host" : "host";
                    string id = StepString(step, "id");
                    string name = StepString(step, "name");
                    bool ok = false;
                    if (nodes.TryGetValue(id, out ReplNode? node) && (caller == "host" || caller == node.Owner))
                    {
                        ok = true;
                        foreach (ReplPeer peer in peers.Values)
                        {
                            peer.Kinds.Add("call");
                            if (peer.Nodes.ContainsKey(id)) peer.Calls += 1;
                        }
                    }
                    calls.Add($"replRemote:{caller}:{id}:{(ok ? "true" : "false")}");
                    return true;
                }
                case "replRemove":
                {
                    string id = StepString(step, "id");
                    nodes.Remove(id);
                    foreach (ReplPeer peer in peers.Values)
                    {
                        peer.Kinds.Add("remove");
                        peer.Nodes.Remove(id);
                    }
                    return true;
                }
                case "replNode":
                {
                    string peerId = StepString(step, "peer");
                    string id = StepString(step, "id");
                    if (peers.TryGetValue(peerId, out ReplPeer? peer) && peer.Nodes.TryGetValue(id, out ReplNode? node))
                    {
                        calls.Add($"replNode:{peerId}:{id}:{{\"x\":{JsNumber(node.X)},\"y\":{JsNumber(node.Y)},\"z\":{JsNumber(node.Z)},\"fields\":{FieldsText(node.Fields)}}}");
                    }
                    else calls.Add($"replNode:{peerId}:{id}:null");
                    return true;
                }
                case "replKinds":
                {
                    string peerId = StepString(step, "peer");
                    string kinds = peers.TryGetValue(peerId, out ReplPeer? peer)
                        ? "[" + string.Join(",", peer.Kinds.Select(kind => $"\"{kind}\"")) + "]"
                        : "[]";
                    calls.Add($"replKinds:{peerId}:{kinds}");
                    return true;
                }
                case "replCalls":
                {
                    string peerId = StepString(step, "peer");
                    int count = peers.TryGetValue(peerId, out ReplPeer? peer) ? peer.Calls : 0;
                    calls.Add($"replCalls:{peerId}:{count}");
                    return true;
                }
            }
            return false;
        }
    }

}
