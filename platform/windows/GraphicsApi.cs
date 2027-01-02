using System.Diagnostics;
using System.Drawing;
using System.Reflection;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

internal sealed class GraphicsNode
{
    internal string Id = "";
    internal bool Mesh;
    internal bool HasEndDown;
    internal double EndDownX, EndDownY, EndDownZ;
    internal bool Plane;
    internal double RightX, RightY, RightZ, DownX, DownY, DownZ;
    internal string Shape = "box";
    internal string MeshPath = "";
    internal float[]? MeshVertices;
    internal float[]? MeshUvs;
    internal bool Skinned;
    internal GraphicsMaterial? Material;
    internal double X;
    internal double Y;
    internal double Z;
    internal double Width = 1;
    internal double Height = 1;
    internal double Depth = 1;
    internal double Rotation;
    internal double RotationX;
    internal double RotationY;
    internal double RotationZ;
    internal double AnchorX = 0.5;
    internal double AnchorY = 0.5;
    internal bool Circle;
    internal float[] Color = { 1, 1, 1, 1 };
    internal string Image = "";
    internal string Space = "screen";
    internal bool Tile;
    internal float U0;
    internal float V0;
    internal float U1 = 1;
    internal float V1 = 1;
}

internal sealed class SpriteImage
{
    internal int Width;
    internal int Height;
    internal byte[] Rgba = Array.Empty<byte>();
    internal int Filter = 0x14;
    internal int Address = 3;
    internal Dictionary<string, SpriteRect>? Sprites;
    internal Dictionary<string, SpriteRect>? Table;
}

readonly record struct SpriteRect(float U0, float V0, float U1, float V1);

internal static class SpriteImages
{
    static readonly Dictionary<string, SpriteImage> Cache = new();

    internal static string Load(string path)
    {
        int hash = path.IndexOf('#');
        string file = hash < 0 ? path : path.Substring(0, hash);
        string normalized = EmbeddedResources.Normalize(file);
        string extension = Path.GetExtension(normalized).ToLowerInvariant();
        if (extension != ".png" && extension != ".jpg" && extension != ".jpeg" && extension != ".gif")
        {
            throw new InvalidDataException("image must be a JPEG, PNG, or GIF file.");
        }
        if (!Cache.ContainsKey(normalized))
        {
            byte[] bytes = EmbeddedResources.ReadBytes(normalized);
            var image = Decode(bytes);
            ReadCatalog(normalized, image);
            Cache[normalized] = image;
        }
        if (hash < 0) return normalized;
        return normalized + "#" + path.Substring(hash + 1);
    }

    internal static string FilePath(string path)
    {
        int hash = path.IndexOf('#');
        return hash < 0 ? path : path.Substring(0, hash);
    }

    internal static bool TryGet(string path, out SpriteImage? image)
    {
        return Cache.TryGetValue(FilePath(path), out image);
    }

    internal static double AlphaAt(string path, double u, double v)
    {
        if (path.Length == 0 || !TryGet(path, out SpriteImage? image) || image == null) return 1;
        bool repeat = image.Address == 1;
        u = repeat ? u - Math.Floor(u) : Math.Clamp(u, 0, 1);
        v = repeat ? v - Math.Floor(v) : Math.Clamp(v, 0, 1);
        int Index(int value, int size) => repeat ? (value % size + size) % size : Math.Clamp(value, 0, size - 1);
        double Pixel(int x, int y) => image.Rgba[(Index(y, image.Height) * image.Width + Index(x, image.Width)) * 4 + 3] / 255.0;
        double x = u * image.Width, y = v * image.Height;
        if (image.Filter == 0) return Pixel((int)Math.Floor(x), (int)Math.Floor(y));
        x -= 0.5; y -= 0.5;
        int x0 = (int)Math.Floor(x), y0 = (int)Math.Floor(y);
        double fx = x - x0, fy = y - y0;
        return (Pixel(x0, y0) * (1 - fx) + Pixel(x0 + 1, y0) * fx) * (1 - fy) +
            (Pixel(x0, y0 + 1) * (1 - fx) + Pixel(x0 + 1, y0 + 1) * fx) * fy;
    }

    internal static void Sampling(string path, out int filter, out int address)
    {
        filter = 0x14;
        address = 3;
        if (TryGet(path, out SpriteImage? image) && image != null)
        {
            filter = image.Filter;
            address = image.Address;
        }
    }

    internal static void UvWindow(string image, out float u0, out float v0, out float u1, out float v1)
    {
        u0 = 0;
        v0 = 0;
        u1 = 1;
        v1 = 1;
        int hash = image.IndexOf('#');
        if (hash < 0) return;
        string file = image.Substring(0, hash);
        string name = image.Substring(hash + 1);
        if (!Cache.TryGetValue(file, out SpriteImage? sprite) || sprite == null ||
            !TryRect(sprite, file, name, out SpriteRect rect))
        {
            throw new JavaScriptException(new JsString($"Sprite '{name}' was not found in '{file}'."));
        }
        u0 = rect.U0;
        v0 = rect.V0;
        u1 = rect.U1;
        v1 = rect.V1;
    }

    static bool TryRect(SpriteImage sprite, string file, string name, out SpriteRect rect)
    {
        if (sprite.Sprites != null && sprite.Sprites.TryGetValue(name, out rect)) return true;
        if (sprite.Table != null && sprite.Table.TryGetValue(file + "#" + name, out rect)) return true;
        rect = default;
        return false;
    }

    static void ReadCatalog(string normalized, SpriteImage image)
    {
        string text;
        try
        {
            text = EmbeddedResources.ReadText("imported/" + normalized + ".json");
        }
        catch (Exception error) when (error is FileNotFoundException or InvalidDataException)
        {
            return;
        }
        try
        {
            using JsonDocument document = JsonDocument.Parse(text);
            if (document.RootElement.ValueKind != JsonValueKind.Object) return;
            JsonElement root = document.RootElement;
            if (root.TryGetProperty("filter", out JsonElement filter) &&
                filter.ValueKind == JsonValueKind.String &&
                filter.GetString() == "nearest")
            {
                image.Filter = 0;
            }
            if (root.TryGetProperty("wrap", out JsonElement wrap) &&
                wrap.ValueKind == JsonValueKind.String &&
                wrap.GetString() == "repeat")
            {
                image.Address = 1;
            }
            if (root.TryGetProperty("sprites", out JsonElement sprites) &&
                sprites.ValueKind == JsonValueKind.Array)
            {
                var named = new Dictionary<string, SpriteRect>();
                foreach (JsonElement sprite in sprites.EnumerateArray())
                {
                    if (sprite.ValueKind != JsonValueKind.Object) continue;
                    if (!sprite.TryGetProperty("name", out JsonElement nameElement) ||
                        nameElement.ValueKind != JsonValueKind.String)
                    {
                        continue;
                    }
                    string? name = nameElement.GetString();
                    if (string.IsNullOrEmpty(name) || !TryJsonRect(sprite, out SpriteRect rect)) continue;
                    named[name] = rect;
                }
                image.Sprites = named;
            }
            if (root.TryGetProperty("table", out JsonElement table) &&
                table.ValueKind == JsonValueKind.Object)
            {
                var entries = new Dictionary<string, SpriteRect>();
                foreach (JsonProperty property in table.EnumerateObject())
                {
                    if (!TryJsonRect(property.Value, out SpriteRect rect)) continue;
                    entries[property.Name] = rect;
                }
                image.Table = entries;
            }
        }
        catch (JsonException)
        {
            image.Filter = 0x14;
            image.Address = 3;
            image.Sprites = null;
            image.Table = null;
        }
    }

    static bool TryJsonRect(JsonElement element, out SpriteRect rect)
    {
        rect = default;
        if (element.ValueKind != JsonValueKind.Object) return false;
        if (!TryJsonFloat(element, "u0", out float u0) ||
            !TryJsonFloat(element, "v0", out float v0) ||
            !TryJsonFloat(element, "u1", out float u1) ||
            !TryJsonFloat(element, "v1", out float v1))
        {
            return false;
        }
        rect = new SpriteRect(u0, v0, u1, v1);
        return true;
    }

    static bool TryJsonFloat(JsonElement element, string name, out float value)
    {
        value = 0;
        if (!element.TryGetProperty(name, out JsonElement property) ||
            property.ValueKind != JsonValueKind.Number ||
            !property.TryGetDouble(out double number) ||
            !double.IsFinite(number))
        {
            return false;
        }
        value = (float)number;
        return true;
    }

    static SpriteImage Decode(byte[] bytes)
    {
        try
        {
            using var stream = new MemoryStream(bytes);
            using Image source = Image.FromStream(stream);
            using var bitmap = new Bitmap(source.Width, source.Height, PixelFormat.Format32bppArgb);
            using (Graphics canvas = Graphics.FromImage(bitmap))
            {
                canvas.DrawImage(source, 0, 0, source.Width, source.Height);
            }
            var rectangle = new Rectangle(0, 0, bitmap.Width, bitmap.Height);
            BitmapData data = bitmap.LockBits(rectangle, ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            try
            {
                int width = bitmap.Width;
                int height = bitmap.Height;
                byte[] rgba = new byte[width * height * 4];
                byte[] row = new byte[width * 4];
                for (int y = 0; y < height; y++)
                {
                    Marshal.Copy(IntPtr.Add(data.Scan0, y * data.Stride), row, 0, row.Length);
                    for (int x = 0; x < width; x++)
                    {
                        int sourceIndex = x * 4;
                        int target = (y * width + x) * 4;
                        rgba[target] = row[sourceIndex + 2];
                        rgba[target + 1] = row[sourceIndex + 1];
                        rgba[target + 2] = row[sourceIndex];
                        rgba[target + 3] = row[sourceIndex + 3];
                    }
                }
                return new SpriteImage { Width = width, Height = height, Rgba = rgba };
            }
            finally
            {
                bitmap.UnlockBits(data);
            }
        }
        catch (Exception error) when (error is ArgumentException or OutOfMemoryException or ExternalException)
        {
            throw new InvalidDataException("image must be a JPEG, PNG, or GIF file.");
        }
    }
}

internal sealed class GraphicsSceneState
{
    internal readonly Dictionary<string, GraphicsNode> Nodes = new();
    internal readonly List<GraphicsNode> Order = new();
    internal double CameraX;
    internal double CameraY = 1.2;
    internal double CameraZ = 3.4;
    internal double TargetX;
    internal double TargetY;
    internal double TargetZ;
    internal double Fov = 45;
    internal string Projection = "perspective";
    internal double CameraSize = 5;
    internal double Near = 0.1;
    internal double Far = 100;
    internal float ClearR = 16f / 255f;
    internal float ClearG = 20f / 255f;
    internal float ClearB = 24f / 255f;
    internal bool FogOn;
    internal float FogR, FogG, FogB;
    internal string FogMode = "linear";
    internal double FogStart, FogEnd, FogDensity;
    internal bool SkyOn;
    internal float SkyR, SkyG, SkyB;

    internal double FogAmount(double distance)
    {
        if (!FogOn) return 0;
        if (FogMode == "exp") return 1.0 - Math.Exp(-FogDensity * distance);
        if (FogEnd == FogStart) return distance >= FogEnd ? 1 : 0;
        double t = (distance - FogStart) / (FogEnd - FogStart);
        return t < 0 ? 0 : t > 1 ? 1 : t;
    }
}

public sealed class GraphicsApi
{
    readonly Engine engine;
    readonly InputSnapshot input;
    readonly Dictionary<string, GraphicsControl> controls;

    public GraphicsApi(Engine engine, InputSnapshot input)
    {
        this.engine = engine;
        this.input = input;
        controls = new();
        input.ControlReading = ControlReading;
    }

    internal GraphicsApi(Engine engine, Dictionary<string, GraphicsControl> sharedControls)
    {
        this.engine = engine;
        input = new InputSnapshot(engine);
        controls = sharedControls;
    }

    internal Engine Engine => engine;

    internal InputSnapshot Input => input;

    internal Dictionary<string, GraphicsControl> SharedControls => controls;

    internal GraphicsStage? EditorStage(string id)
    {
        if (!controls.TryGetValue(id, out GraphicsControl? control) || control.IsDisposed || control.Failed)
        {
            return null;
        }
        control.EnsureScene();
        return control.Stage;
    }

    ControlActionReading? ControlReading(string name)
    {
        ControlActionReading? idle = null;
        foreach (GraphicsControl control in controls.Values)
        {
            if (control.IsDisposed || control.Failed) continue;
            if (!control.Stage.World.TryActionReading(name, out bool button, out bool active,
                    out double x, out double y, out double value)) continue;
            var reading = new ControlActionReading(button, active, x, y, value);
            if (active) return reading;
            idle ??= reading;
        }
        return idle;
    }

    internal bool TryGraphicsPoint(Point screen, out double x, out double y)
    {
        x = 0;
        y = 0;
        GraphicsControl? hit = null;
        GraphicsControl? first = null;
        foreach (GraphicsControl control in controls.Values)
        {
            if (control.IsDisposed || !control.IsHandleCreated) continue;
            first ??= control;
            if (hit == null && control.Visible &&
                control.RectangleToScreen(control.ClientRectangle).Contains(screen))
            {
                hit = control;
            }
        }
        GraphicsControl? chosen = hit ?? first;
        if (chosen == null) return false;
        Point client = chosen.PointToClient(screen);
        x = client.X;
        y = client.Y;
        return true;
    }

    internal void Register(string id, GraphicsControl control)
    {
        controls[id] = control;
    }

    static GraphicsStage? StageTarget(JsValue stage)
    {
        if (!stage.IsObject()) return null;
        object wrapper = stage.AsObject();
        PropertyInfo? target = wrapper.GetType().GetProperty("Target");
        return target?.GetValue(wrapper) as GraphicsStage;
    }

    public void applyScene(JsValue stage, JsValue path)
    {
        if (!stage.IsObject() || !path.IsString())
        {
            throw new JavaScriptException(new JsString("applyScene requires a stage and a scene path."));
        }
        string scenePath = path.AsString();
        if (scenePath.Length == 0)
        {
            throw new JavaScriptException(new JsString("applyScene requires a scene path."));
        }
        GraphicsStage? target = StageTarget(stage);
        if (target == null || target.IsDead || target.Control.Failed)
        {
            throw new JavaScriptException(new JsString("Graphics is unavailable."));
        }
        JsValue reader = stage.AsObject().Get("readResource");
        Engine stageEngine = target.Engine;
        Func<string, string>? read = null;
        if (reader.IsObject() && reader.AsObject() is Jint.Native.Function.Function)
        {
            read = resource =>
            {
                JsValue result = stageEngine.Invoke(reader, resource);
                if (!result.IsString())
                {
                    throw new JavaScriptException(new JsString(
                        "Embedded resource '" + resource + "' was not found."));
                }
                return result.AsString();
            };
        }
        string text;
        try
        {
            text = read != null ? read(scenePath) : EmbeddedResources.ReadText(scenePath);
        }
        catch (Exception error)
        {
            throw new JavaScriptException(new JsString(error.Message));
        }
        GraphicsSceneFile.ApplyText(target, scenePath, text, read);
    }

    public GraphicsStage view(JsValue id)
    {
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("view requires a graphics control id."));
        }
        string name = id.AsString();
        if (!controls.TryGetValue(name, out GraphicsControl? control) || control.IsDisposed)
        {
            throw new JavaScriptException(new JsString(
                $"No graphics control with id '{name}'. Call api.graphics.view from onReady."));
        }
        if (control.Failed)
        {
            throw new JavaScriptException(new JsString("Graphics is unavailable."));
        }
        control.EnsureScene();
        return control.Stage;
    }
}

public sealed class GraphicsStage
{
    readonly GraphicsApi api;
    readonly GraphicsControl control;
    readonly GraphicsWorld world;
    readonly GraphicsSceneState scene = new();
    readonly Dictionary<string, JsValue> behaviors = new();
    readonly string? scenePath;
    bool hasFrame;
    JsValue frameHandler = JsValue.Undefined;
    bool hasPointer;
    JsValue pointerHandler = JsValue.Undefined;

    readonly string viewId;

    internal GraphicsStage(GraphicsApi api, GraphicsControl control, string viewId, string? scenePath,
        GraphicsWorld? sharedWorld = null)
    {
        this.api = api;
        this.control = control;
        this.scenePath = scenePath;
        this.viewId = viewId;
        world = sharedWorld ?? new GraphicsWorld(viewId);
        world.TimelineLog = Console.WriteLine;
        world.TimelineScene = path => ReplaceScene(new JsString(path), true);
#if MARINO_CAP_SOUND
        var timelineSound = new SoundApi();
        world.TimelineAudio = path => timelineSound.play(new JsString(path));
#endif
#if MARINO_CAP_AUDIO_CORE
        world.AudioPlay = AudioEngine.Play;
        world.AudioStop = AudioEngine.Mixer.Stop;
        world.AudioUpdate = AudioEngine.Mixer.Update;
        world.AudioMix = AudioEngine.Mixer.Mix;
#endif
    }

    internal GraphicsSceneState Scene => scene;

    internal GraphicsWorld World => world;

    internal Engine Engine => api.Engine;

    internal GraphicsControl Control => control;

    internal string ViewId => viewId;

    internal bool IsDead { get; private set; }

    internal GraphicsStage CreatePlayStage(GraphicsApi playApi) =>
        new(playApi, control, viewId, scenePath, world);

    internal void RetirePlay()
    {
        IsDead = true;
        hasFrame = false;
        frameHandler = JsValue.Undefined;
        hasPointer = false;
        pointerHandler = JsValue.Undefined;
        behaviors.Clear();
    }

    internal bool HasFrame => hasFrame;

    internal bool IsPaused => world.Paused;

    internal string ScenePath => string.IsNullOrEmpty(scenePath) ? "app.scene" : scenePath;

    internal void ApplyClear(byte red, byte green, byte blue)
    {
        scene.ClearR = red / 255f;
        scene.ClearG = green / 255f;
        scene.ClearB = blue / 255f;
    }

    public void sprite(JsValue description)
    {
        Guard();
        JsObject source = RequireObject(description, "sprite");
        world.Place(world.FromCall("sprite", source));
        FinishWorldEdit();
    }

    public void mesh(JsValue description)
    {
        Guard();
        JsObject source = RequireObject(description, "mesh");
        world.Place(world.FromCall("mesh", source));
        FinishWorldEdit();
    }

    public void camera(JsValue description)
    {
        Guard();
        JsObject source = RequireObject(description, "camera");
        Dictionary<string, double> fields = world.ReadCameraFields(source);
        CameraState next = world.PeekCamera(fields, projection: world.ReadCameraProjection(source));
        string? error = GraphicsMath.CameraError(
            next.X, next.Y, next.Z, next.TargetX, next.TargetY, next.TargetZ, next.Fov);
        if (error != null) throw new JavaScriptException(new JsString(error));
        world.CommitCamera(next);
        FinishWorldEdit();
    }

    public void set(JsValue id, JsValue description)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("set requires a graphics object id."));
        }
        JsObject source = RequireObject(description, "set");
        world.SetFromJs(id.AsString(), source);
        FinishWorldEdit();
    }

    public JsValue get(JsValue id)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("get requires a graphics object id."));
        }
        VisualSnapshot visual = world.Visual(id.AsString());
        var result = new JsObject(api.Engine);
        result.Set("kind", visual.Mesh ? "mesh" : "sprite");
        result.Set("x", visual.X);
        result.Set("y", visual.Y);
        result.Set("z", visual.Z);
        result.Set("width", visual.Width);
        result.Set("height", visual.Height);
        result.Set("color", visual.Color);
        if (visual.Mesh)
        {
            result.Set("shape", visual.Shape);
            result.Set("mesh", visual.MeshPath);
            result.Set("material", visual.MaterialPath);
            result.Set("depth", visual.Depth);
            result.Set("rotationX", visual.RotationX);
            result.Set("rotationY", visual.RotationY);
            result.Set("rotationZ", visual.RotationZ);
        }
        else
        {
            result.Set("rotation", visual.Rotation);
            result.Set("anchorX", visual.AnchorX);
            result.Set("anchorY", visual.AnchorY);
            result.Set("circle", visual.Circle);
            result.Set("image", visual.Image ?? "");
        }
        return result;
    }

    public JsValue node(JsValue id)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("node requires a graphics object id."));
        }
        NodeSnapshot described = world.Describe(id.AsString());
        var result = new JsObject(api.Engine);
        result.Set("id", described.Id);
        result.Set("parent", described.Parent);
        var children = new JsArray(api.Engine, described.Children.Select(item => (JsValue)item).ToArray());
        result.Set("children", children);
        result.Set("x", described.Local.X);
        result.Set("y", described.Local.Y);
        result.Set("z", described.Local.Z);
        result.Set("rotation", described.Local.Rotation);
        result.Set("rotationX", described.Local.RotationX);
        result.Set("rotationY", described.Local.RotationY);
        result.Set("rotationZ", described.Local.RotationZ);
        result.Set("scaleX", described.Local.ScaleX);
        result.Set("scaleY", described.Local.ScaleY);
        result.Set("scaleZ", described.Local.ScaleZ);
        result.Set("worldX", described.World.X);
        result.Set("worldY", described.World.Y);
        result.Set("worldZ", described.World.Z);
        result.Set("worldRotation", described.World.Rotation);
        result.Set("worldRotationX", described.World.RotationX);
        result.Set("worldRotationY", described.World.RotationY);
        result.Set("worldRotationZ", described.World.RotationZ);
        result.Set("worldScaleX", described.World.ScaleX);
        result.Set("worldScaleY", described.World.ScaleY);
        result.Set("worldScaleZ", described.World.ScaleZ);
        result.Set("enabled", described.Enabled);
        result.Set("active", described.Active);
        result.Set("tag", described.Tag ?? "");
        result.Set("layer", described.Layer);
        result.Set("scene", described.Scene ?? "");
        var components = new JsArray(api.Engine, described.Components.Select(ExportComponent).ToArray());
        result.Set("components", components);
        return result;
    }

    public string instantiate(JsValue description)
    {
        Guard();
        JsObject source = RequireObject(description, "instantiate");
        List<string> before = world.OrderIds();
        try
        {
            Realized realized = world.Instantiate(source, ScenePath);
            world.Place(realized);
            world.Drain(InvokeCall);
            FinishWorldEdit();
            return realized.Id;
        }
        catch
        {
            world.DiscardFresh(before);
            FinishWorldEdit();
            throw;
        }
    }

    public string pool(JsValue path, JsValue count)
    {
        Guard();
        if (!count.IsNumber() || !double.IsFinite(count.AsNumber()) ||
            count.AsNumber() != Math.Floor(count.AsNumber()) || count.AsNumber() < 1 || count.AsNumber() > 200)
            throw new JavaScriptException(new JsString("count must be from 1 through 200."));
        if (!path.IsString() || path.AsString().Length == 0)
            throw new JavaScriptException(new JsString("pool requires a component path."));
        string id = world.Pool(path.AsString(), (int)count.AsNumber());
        world.Drain(InvokeCall);
        FinishWorldEdit();
        return id;
    }

    public string acquire(JsValue poolId, JsValue x, JsValue y, JsValue z)
    {
        Guard();
        if (!poolId.IsString()) throw new JavaScriptException(new JsString("acquire requires a pool id."));
        string id = world.Acquire(poolId.AsString(),
            x.IsNumber() ? x.AsNumber() : double.NaN,
            y.IsNumber() ? y.AsNumber() : double.NaN,
            z.IsNumber() ? z.AsNumber() : double.NaN);
        world.Drain(InvokeCall);
        FinishWorldEdit();
        return id;
    }

    public void release(JsValue id)
    {
        Guard();
        if (id.IsString()) world.Release(id.AsString());
        world.Drain(InvokeCall);
        FinishWorldEdit();
    }

    public void emit(JsValue id, JsValue count)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("emit requires a graphics object id."));
        world.Emit(id.AsString(), count.IsNumber() ? count.AsNumber() : double.NaN);
        FinishWorldEdit();
    }

    static double TileNumber(JsValue value) => value.IsNumber() ? value.AsNumber() : double.NaN;

    public double tile(JsValue id, JsValue column, JsValue row)
    {
        Guard();
        return world.Tile(MotionId(id, "tile"), TileNumber(column), TileNumber(row));
    }

    public void setTile(JsValue id, JsValue column, JsValue row, JsValue value)
    {
        Guard();
        world.SetTile(MotionId(id, "setTile"), TileNumber(column), TileNumber(row), TileNumber(value));
        FinishWorldEdit();
    }

    public JsValue path(JsValue id, JsValue fromColumn, JsValue fromRow, JsValue toColumn, JsValue toRow)
    {
        Guard();
        List<GraphicsWorld.TilePoint>? points = world.Path(MotionId(id, "path"), TileNumber(fromColumn),
            TileNumber(fromRow), TileNumber(toColumn), TileNumber(toRow));
        if (points == null) return JsValue.Null;
        return new JsArray(api.Engine, points.Select(point =>
        {
            var value = new JsObject(api.Engine);
            value.Set("column", point.Column);
            value.Set("row", point.Row);
            return (JsValue)value;
        }).ToArray());
    }

    public string capture()
    {
        Guard();
        return world.Capture();
    }

    public JsObject stats()
    {
        Guard();
#if !MARINO_CAP_GRAPHICS_SNAPSHOT
        throw new JavaScriptException(new JsString("Snapshots are not in this build."));
#else
        var result = new JsObject(api.Engine);
        List<VisualSnapshot> visuals = world.Visuals();
        int spriteBatches = 0, meshCalls = 0;
        string? lastSpriteKey = null, lastMeshKey = null;
        bool lastSliced = false, haveSprite = false;
        foreach (VisualSnapshot visual in visuals)
        {
            if (visual.Mesh)
            {
                string key = visual.Shape;
                if (lastMeshKey != key) meshCalls++;
                lastMeshKey = key; lastSpriteKey = null;
                lastSliced = false; haveSprite = false;
            }
            else
            {
                string key = visual.Image;
                if (!haveSprite || lastSliced || visual.HasSlice || lastSpriteKey != key)
                {
                    spriteBatches++;
                    lastSpriteKey = key;
                }
                lastSliced = visual.HasSlice;
                haveSprite = true;
                lastMeshKey = null;
            }
        }
        result.Set("frameMs", 0);
        result.Set("scriptMs", 0);
        result.Set("fixedSteps", 0);
        result.Set("nodes", world.OrderIds().Count);
        result.Set("drawCalls", meshCalls + spriteBatches);
        result.Set("batches", spriteBatches);
        return result;
#endif
    }

    public void audio(JsValue id, JsValue action)
    {
        Guard();
        world.Audio(MotionId(id, "audio"), action.IsString() ? action.AsString() : action.ToString());
    }

    public void mix(JsValue group, JsValue volume)
    {
        Guard();
        world.Mix(group.IsString() ? group.AsString() : group.ToString(), QueryNumber(volume, "volume"));
    }

    static GraphicsWorld.NavPoint NavPoint(JsValue value, string name)
    {
        if (!value.IsObject() || value.IsArray()) throw new JavaScriptException(new JsString($"{name} must be an object."));
        var point = value.AsObject();
        return new GraphicsWorld.NavPoint(QueryNumber(point.Get("x"), $"{name}.x"),
            QueryNumber(point.Get("y"), $"{name}.y"), QueryNumber(point.Get("z"), $"{name}.z"));
    }

    public JsValue navPath(JsValue path, JsValue from, JsValue to)
    {
        Guard();
        List<GraphicsWorld.NavPoint>? points = world.NavPath(MotionId(path, "navPath"),
            NavPoint(from, "from"), NavPoint(to, "to"));
        if (points == null) return JsValue.Null;
        return new JsArray(api.Engine, points.Select(point =>
        {
            var value = new JsObject(api.Engine);
            value.Set("x", point.X); value.Set("y", point.Y); value.Set("z", point.Z);
            return (JsValue)value;
        }).ToArray());
    }

    public void navBlock(JsValue path, JsValue x, JsValue z, JsValue radius)
    {
        Guard();
        world.NavBlock(MotionId(path, "navBlock"), QueryNumber(x, "x"), QueryNumber(z, "z"),
            QueryNumber(radius, "radius"));
    }

    public void navClear(JsValue path)
    {
        Guard();
        world.NavClear(MotionId(path, "navClear"));
    }

    public void apply(JsValue snapshot)
    {
        Guard();
        world.ApplyCaptureJs(snapshot);
        FinishWorldEdit();
    }

    static double QueryNumber(JsValue value, string name)
    {
        if (!value.IsNumber() || !double.IsFinite(value.AsNumber()))
            throw new JavaScriptException(new JsString($"{name} must be a finite number."));
        return value.AsNumber();
    }

    static uint QueryMask(JsValue mask) =>
        mask.IsUndefined() || mask.IsNull() ? uint.MaxValue : Jint.Runtime.TypeConverter.ToUint32(mask);

    public JsValue raycast2d(JsValue x, JsValue y, JsValue dx, JsValue dy) =>
        raycast2d(x, y, dx, dy, JsValue.Undefined);

    public JsValue raycast2d(JsValue x, JsValue y, JsValue dx, JsValue dy, JsValue mask)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS2D
        Guard();
        GraphicsWorld.RayHit2d? hit = world.Raycast2d(QueryNumber(x, "x"), QueryNumber(y, "y"),
            QueryNumber(dx, "dx"), QueryNumber(dy, "dy"), QueryMask(mask));
        if (hit == null) return JsValue.Null;
        var result = new JsObject(api.Engine);
        result.Set("id", hit.Value.Id);
        result.Set("x", hit.Value.X);
        result.Set("y", hit.Value.Y);
        result.Set("nx", hit.Value.Nx);
        result.Set("ny", hit.Value.Ny);
        result.Set("distance", hit.Value.Distance);
        return result;
#else
        throw new JavaScriptException(new JsString("2D physics is not in this build."));
#endif
    }

    public JsArray overlap2d(JsValue x, JsValue y, JsValue radius) =>
        overlap2d(x, y, radius, JsValue.Undefined);

    public JsArray overlap2d(JsValue x, JsValue y, JsValue radius, JsValue mask)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS2D
        Guard();
        List<string> ids = world.Overlap2d(QueryNumber(x, "x"), QueryNumber(y, "y"),
            QueryNumber(radius, "radius"), QueryMask(mask));
        return new JsArray(api.Engine, ids.Select(item => (JsValue)item).ToArray());
#else
        throw new JavaScriptException(new JsString("2D physics is not in this build."));
#endif
    }

    public JsObject safeArea()
    {
        Guard();
        var result = new JsObject(api.Engine);
        result.Set("left", 0);
        result.Set("top", 0);
        result.Set("right", 0);
        result.Set("bottom", 0);
        return result;
    }

    public void setGravity(JsValue value)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS2D
        Guard();
        if (!value.IsObject() || value.IsArray()) throw new JavaScriptException(new JsString("gravity must be an object."));
        var gravity = value.AsObject();
        world.SetGravity2d(QueryNumber(gravity.Get("x"), "gravity.x"), QueryNumber(gravity.Get("y"), "gravity.y"));
#else
        throw new JavaScriptException(new JsString("2D physics is not in this build."));
#endif
    }

    public void setPhysicsMatrix(JsValue matrix)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS2D
        Guard();
        world.SetPhysicsMatrixFromJs(matrix);
#else
        throw new JavaScriptException(new JsString("2D physics is not in this build."));
#endif
    }

    public void setVelocity(JsValue id, JsValue vx, JsValue vy)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS2D
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("velocity requires a graphics object id."));
        world.SetVelocity2d(id.AsString(), QueryNumber(vx, "vx"), QueryNumber(vy, "vy"));
        RefreshAnimation();
#else
        throw new JavaScriptException(new JsString("2D physics is not in this build."));
#endif
    }

    public JsObject bodyState(JsValue id)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS2D
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("body requires a graphics object id."));
        var state = world.BodyState2d(id.AsString());
        var result = new JsObject(api.Engine);
        result.Set("x", state.X);
        result.Set("y", state.Y);
        result.Set("vx", state.Vx);
        result.Set("vy", state.Vy);
        result.Set("rotation", state.Rotation);
        return result;
#else
        throw new JavaScriptException(new JsString("2D physics is not in this build."));
#endif
    }

    public JsObject move2d(JsValue id, JsValue dx, JsValue dy)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS2D
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("move2d requires a graphics object id."));
        if (!dx.IsNumber() || !double.IsFinite(dx.AsNumber()))
            throw new JavaScriptException(new JsString("dx must be a finite number."));
        if (!dy.IsNumber() || !double.IsFinite(dy.AsNumber()))
            throw new JavaScriptException(new JsString("dy must be a finite number."));
        GraphicsWorld.CharacterMove2d moved = world.Move2d(id.AsString(), dx.AsNumber(), dy.AsNumber());
        FinishWorldEdit();
        var result = new JsObject(api.Engine);
        result.Set("x", moved.X);
        result.Set("y", moved.Y);
        result.Set("grounded", moved.Grounded);
        return result;
#else
        throw new JavaScriptException(new JsString("2D physics is not in this build."));
#endif
    }

    public JsObject move3d(JsValue id, JsValue dx, JsValue dy, JsValue dz)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS3D
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("move3d requires a graphics object id."));
        GraphicsWorld.MoveResult3d moved = world.Move3d(id.AsString(), QueryNumber(dx, "dx"),
            QueryNumber(dy, "dy"), QueryNumber(dz, "dz"));
        FinishWorldEdit();
        var result = new JsObject(api.Engine);
        result.Set("grounded", moved.Grounded);
        return result;
#else
        throw new JavaScriptException(new JsString("3D physics is not in this build."));
#endif
    }

    public JsValue raycast3d(JsValue origin, JsValue direction) => raycast3d(origin, direction, JsValue.Undefined);

    public JsValue raycast3d(JsValue origin, JsValue direction, JsValue mask)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS3D
        Guard();
        if (!origin.IsObject() || origin.IsArray()) throw new JavaScriptException(new JsString("origin must be an object."));
        if (!direction.IsObject() || direction.IsArray()) throw new JavaScriptException(new JsString("direction must be an object."));
        var start = origin.AsObject();
        var delta = direction.AsObject();
        GraphicsWorld.RayHit3d? hit = world.Raycast3d(
            QueryNumber(start.Get("x"), "origin.x"), QueryNumber(start.Get("y"), "origin.y"), QueryNumber(start.Get("z"), "origin.z"),
            QueryNumber(delta.Get("x"), "direction.x"), QueryNumber(delta.Get("y"), "direction.y"), QueryNumber(delta.Get("z"), "direction.z"), QueryMask(mask));
        if (hit == null) return JsValue.Null;
        var result = new JsObject(api.Engine);
        result.Set("id", hit.Value.Id);
        result.Set("x", hit.Value.X); result.Set("y", hit.Value.Y); result.Set("z", hit.Value.Z);
        result.Set("nx", hit.Value.Nx); result.Set("ny", hit.Value.Ny); result.Set("nz", hit.Value.Nz);
        result.Set("distance", hit.Value.Distance);
        return result;
#else
        throw new JavaScriptException(new JsString("3D physics is not in this build."));
#endif
    }

    public void setVelocity3d(JsValue id, JsValue vx, JsValue vy, JsValue vz)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS3D
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("velocity3d requires a graphics object id."));
        world.SetVelocity3d(id.AsString(), QueryNumber(vx, "vx"), QueryNumber(vy, "vy"), QueryNumber(vz, "vz"));
        RefreshAnimation();
#else
        throw new JavaScriptException(new JsString("3D physics is not in this build."));
#endif
    }

    public JsObject bodyState3d(JsValue id)
    {
#if MARINO_CAP_GRAPHICS_PHYSICS3D
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("body3d requires a graphics object id."));
        var state = world.BodyState3d(id.AsString());
        var result = new JsObject(api.Engine);
        result.Set("x", state.X); result.Set("y", state.Y); result.Set("z", state.Z);
        result.Set("vx", state.Vx); result.Set("vy", state.Vy); result.Set("vz", state.Vz);
        return result;
#else
        throw new JavaScriptException(new JsString("3D physics is not in this build."));
#endif
    }

    public void replicate(JsValue path)
    {
        Guard();
        if (!path.IsString() || path.AsString().Length == 0)
            throw new JavaScriptException(new JsString("replicate requires a path."));
        world.Replicate(path.AsString());
    }

    public bool remote(JsValue id, JsValue name, JsValue value)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("remote requires a graphics object id."));
        if (!name.IsString() || name.AsString().Length == 0)
            throw new JavaScriptException(new JsString("remote requires a name."));
        if (!value.IsNull() && !value.IsBoolean() && !value.IsNumber() && !value.IsString())
            throw new JavaScriptException(new JsString("remote value must be a number, string, boolean, or null."));
        return world.Remote(id.AsString(), name.AsString());
    }

    public void interest(JsValue id, JsValue radius)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
            throw new JavaScriptException(new JsString("interest requires a graphics object id."));
        world.Interest(id.AsString(), QueryNumber(radius, "radius"));
    }

    public void setComponentEnabled(JsValue id, JsValue index, JsValue enabled)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("setComponentEnabled requires a graphics object id."));
        }
        if (!index.IsNumber() || !double.IsFinite(index.AsNumber()) || index.AsNumber() != Math.Floor(index.AsNumber()))
        {
            throw new JavaScriptException(new JsString("setComponentEnabled requires a component index."));
        }
        if (!enabled.IsBoolean())
        {
            throw new JavaScriptException(new JsString("setComponentEnabled requires a boolean."));
        }
        world.SetComponentEnabled(id.AsString(), (int)index.AsNumber(), enabled.AsBoolean());
        FinishWorldEdit();
    }

    public int addComponent(JsValue id, JsValue component)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("addComponent requires a graphics object id."));
        }
        if (component.IsNull() || component.IsUndefined() || !component.IsObject() || component.AsObject() is not JsObject source)
        {
            throw new JavaScriptException(new JsString("A component must be an object."));
        }
        int index = world.AddFromJs(id.AsString(), source);
        world.Drain(InvokeCall);
        FinishWorldEdit();
        return index;
    }

    public void removeComponent(JsValue id, JsValue index)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("removeComponent requires a graphics object id."));
        }
        if (!index.IsNumber() || !double.IsFinite(index.AsNumber()) || index.AsNumber() != Math.Floor(index.AsNumber()))
        {
            throw new JavaScriptException(new JsString("removeComponent requires a component index."));
        }
        world.RemoveComponent(id.AsString(), (int)index.AsNumber());
        world.Drain(InvokeCall);
        FinishWorldEdit();
    }

    public JsArray components(JsValue id, JsValue type)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("components requires a graphics object id."));
        }
        if (!type.IsString())
        {
            throw new JavaScriptException(new JsString("components requires a string."));
        }
        var values = world.ComponentsOf(id.AsString(), type.AsString()).Select(item =>
        {
            JsObject exported = (JsObject)ExportComponent(item.Component);
            exported.Set("index", (double)item.Index);
            return (JsValue)exported;
        }).ToArray();
        return new JsArray(api.Engine, values);
    }

    public JsValue field(JsValue id, JsValue index, JsValue name)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("field requires a graphics object id."));
        }
        if (!index.IsNumber() || !double.IsFinite(index.AsNumber()) || index.AsNumber() != Math.Floor(index.AsNumber()))
        {
            throw new JavaScriptException(new JsString("field requires a component index."));
        }
        string fieldName = name.IsString() ? name.AsString() : "";
        return BoxField(world.FieldValue(id.AsString(), (int)index.AsNumber(), fieldName));
    }

    public void setField(JsValue id, JsValue index, JsValue name, JsValue value)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("setField requires a graphics object id."));
        }
        if (!index.IsNumber() || !double.IsFinite(index.AsNumber()) || index.AsNumber() != Math.Floor(index.AsNumber()))
        {
            throw new JavaScriptException(new JsString("setField requires a component index."));
        }
        string fieldName = name.IsString() ? name.AsString() : "";
        world.SetFieldJs(id.AsString(), (int)index.AsNumber(), fieldName, value);
    }

    public void setParameter(JsValue id, JsValue index, JsValue name, JsValue value)
    {
        Guard();
        string objectId = MotionId(id, "setParameter");
        int component = MotionIndex(index, "setParameter");
        string parameter = name.IsString() ? name.AsString() : "";
        bool isBoolean = value.IsBoolean();
        double number = value.IsNumber() ? value.AsNumber() : double.NaN;
        world.SetParameter(objectId, component, parameter, isBoolean, isBoolean && value.AsBoolean(), number);
    }

    public void setTrigger(JsValue id, JsValue index, JsValue name)
    {
        Guard();
        world.SetTrigger(MotionId(id, "setTrigger"), MotionIndex(index, "setTrigger"),
            name.IsString() ? name.AsString() : "");
    }

    public JsObject animator(JsValue id)
    {
        Guard();
        string objectId = MotionId(id, "animator");
        foreach (var item in world.ComponentsOf(objectId, "animator"))
        {
            var result = new JsObject(api.Engine);
            result.Set("state", item.Component.AnimStateName ?? "");
            result.Set("time", item.Component.AnimTime);
            return result;
        }
        throw new JavaScriptException(new JsString($"Graphics object '{objectId}' has no animator."));
    }

    public void timeline(JsValue id, JsValue action)
    {
        Guard();
        world.Timeline(MotionId(id, "timeline"), action.IsString() ? action.AsString() : action.ToString());
        RefreshAnimation();
    }

    static string MotionId(JsValue id, string label)
    {
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString($"{label} requires a graphics object id."));
        }
        return id.AsString();
    }

    static int MotionIndex(JsValue index, string label)
    {
        if (!index.IsNumber() || !double.IsFinite(index.AsNumber()) || index.AsNumber() != Math.Floor(index.AsNumber()))
        {
            throw new JavaScriptException(new JsString($"{label} requires a component index."));
        }
        return (int)index.AsNumber();
    }

    public void setPause(JsValue paused)
    {
        Guard();
        if (!paused.IsBoolean())
        {
            throw new JavaScriptException(new JsString("setPause requires a boolean."));
        }
        world.SetPause(paused.AsBoolean());
        RefreshAnimation();
    }

    public void setTimeScale(JsValue scale)
    {
        Guard();
        if (!scale.IsNumber())
        {
            throw new JavaScriptException(new JsString("timeScale must be a finite number."));
        }
        world.SetTimeScale(scale.AsNumber());
    }

    public void setFixedStep(JsValue seconds)
    {
        Guard();
        if (!seconds.IsNumber())
        {
            throw new JavaScriptException(new JsString("fixed step must be a finite number."));
        }
        world.SetFixedStep(seconds.AsNumber());
    }

    public double alpha()
    {
        Guard();
        return world.Alpha;
    }

    public double time()
    {
        Guard();
        return world.Time;
    }

    public string find(JsValue id)
    {
        Guard();
        if (id.IsNull() || id.IsUndefined() || !id.IsString()) return "";
        return world.Find(id.AsString());
    }

    public JsArray findTag(JsValue tag)
    {
        Guard();
        string[] ids = world.FindTag(world.RequireTag(tag)).ToArray();
        return new JsArray(api.Engine, ids.Select(item => (JsValue)item).ToArray());
    }

    public JsArray findLayer(JsValue layer)
    {
        Guard();
        string[] ids = world.FindLayer(world.RequireLayer(layer)).ToArray();
        return new JsArray(api.Engine, ids.Select(item => (JsValue)item).ToArray());
    }

    public void broadcast(JsValue name, JsValue extra)
    {
        Guard();
        world.BroadcastJs(name, extra);
        world.Drain(InvokeCall);
        FinishWorldEdit();
    }

    public int after(JsValue seconds, JsValue source)
    {
        Guard();
        int id = world.ScheduleJs("after", seconds, source);
        RefreshAnimation();
        return id;
    }

    public int every(JsValue seconds, JsValue source)
    {
        Guard();
        int id = world.ScheduleJs("every", seconds, source);
        RefreshAnimation();
        return id;
    }

    public void cancel(JsValue id)
    {
        Guard();
        world.CancelJs(id);
        RefreshAnimation();
    }

    public void load(JsValue path)
    {
        Guard();
        try
        {
            ReplaceScene(path, true);
        }
        finally
        {
            FinishWorldEdit();
        }
    }

    public void loadAdditive(JsValue path)
    {
        Guard();
        try
        {
            ReplaceScene(path, false);
        }
        finally
        {
            FinishWorldEdit();
        }
    }

    public void unload(JsValue path)
    {
        Guard();
        try
        {
            if (!path.IsString())
            {
                throw new JavaScriptException(new JsString("unload requires a scene path."));
            }
            world.Unload(path.AsString());
            world.Drain(InvokeCall);
        }
        finally
        {
            FinishWorldEdit();
        }
    }

    void ReplaceScene(JsValue path, bool replacing)
    {
        if (!path.IsString() || path.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString(replacing
                ? "load requires a scene path."
                : "loadAdditive requires a scene path."));
        }
        string scenePath = path.AsString();
        string? rejected = EmbeddedResources.SceneListError(scenePath);
        if (rejected != null)
        {
            throw new JavaScriptException(new JsString(rejected));
        }
        LoadedScene loaded = GraphicsWorld.LoadFile(scenePath);
        if (replacing) world.LoadScene(loaded, scenePath, InvokeCall);
        else
        {
            world.AddScene(loaded, scenePath);
            world.Drain(InvokeCall);
        }
    }

    public void remove(JsValue id)
    {
        Guard();
        string name = id.IsString() ? id.AsString() : id.ToString();
        if (!id.IsString() || name.Length == 0)
        {
            throw new JavaScriptException(new JsString($"No graphics object with id '{name}'."));
        }
        world.Remove(name);
        world.Drain(InvokeCall);
        FinishWorldEdit();
    }

    public void onFrame(JsValue handler)
    {
        Guard();
        if (handler.IsNull() || handler.IsUndefined())
        {
            hasFrame = false;
            frameHandler = JsValue.Undefined;
            RefreshAnimation();
            return;
        }
        if (!handler.IsObject() || handler.AsObject() is not Jint.Native.Function.Function)
        {
            throw new JavaScriptException(new JsString("onFrame requires a function."));
        }
        frameHandler = handler;
        hasFrame = true;
        RefreshAnimation();
    }

    public void onPointer(JsValue handler)
    {
        Guard();
        if (handler.IsNull() || handler.IsUndefined())
        {
            hasPointer = false;
            return;
        }
        if (!handler.IsObject() || handler.AsObject() is not Jint.Native.Function.Function)
        {
            throw new JavaScriptException(new JsString("onPointer requires a function."));
        }
        pointerHandler = handler;
        hasPointer = true;
    }

    internal void DeliverFrame(double time, int width, int height)
    {
        if (!hasFrame || control.Failed) return;
        try
        {
            var frame = new JsObject(api.Engine);
            frame.Set("time", time);
            frame.Set("width", width);
            frame.Set("height", height);
            api.Engine.Invoke(frameHandler, frame);
        }
        catch (Exception exception)
        {
            hasFrame = false;
            RefreshAnimation();
            control.Report(exception.Message);
        }
    }

    internal void DeliverPointer(string type, double x, double y) => DeliverPointerWithId(type, x, y, 0);

    internal void DeliverPointerWithId(string type, double x, double y, int pointerId)
    {
        if (control.Failed) return;
        bool consumed;
        try
        {
            consumed = world.OfferPointer(type, x, y, pointerId);
            if (consumed && type == "down" && world.PointerButtonAction(pointerId) is string action)
                api.Input.NoteControlPress(action);
            world.Drain(InvokeCall);
            FinishWorldEdit();
        }
        catch (Exception exception) { control.Report(exception.Message); return; }
        if (consumed) return;
        if (!hasPointer) return;
        try
        {
            var pointer = new JsObject(api.Engine);
            pointer.Set("type", type);
            pointer.Set("x", x);
            pointer.Set("y", y);
            pointer.Set("pointerId", pointerId);
            api.Engine.Invoke(pointerHandler, pointer);
        }
        catch (Exception exception)
        {
            hasPointer = false;
            control.Report(exception.Message);
        }
    }

    internal void InvokeCall(ScriptCall call)
    {
        if (!behaviors.TryGetValue(call.Source, out JsValue? handler))
        {
            try
            {
                handler = api.Engine.Evaluate("(function(event) {\n" + call.Source + "\n})");
            }
            catch (Exception exception)
            {
                control.Report("JavaScript action failed (" + CallLabel(call) + "): " + exception.Message);
                return;
            }
            behaviors[call.Source] = handler;
        }
        try
        {
            var scriptEvent = new JsObject(api.Engine);
            scriptEvent.Set("type", call.Type);
            scriptEvent.Set("targetId", call.TargetId);
            scriptEvent.Set("view", world.ViewId);
            scriptEvent.Set("time", call.Time);
            scriptEvent.Set("dt", call.Dt);
            scriptEvent.Set("text", call.Text ?? "");
            scriptEvent.Set("value", BoxExtra(call.Value));
            if (call.Checked is bool checkedValue) scriptEvent.Set("checked", checkedValue);
            else scriptEvent.Set("checked", JsValue.Null);
            scriptEvent.Set("from", call.From);
            scriptEvent.Set("index", call.Index);
            scriptEvent.Set("place", call.Place ?? "");
            scriptEvent.Set("fields", FieldsObject(call.Fields));
            api.Engine.Invoke(handler, scriptEvent);
        }
        catch (Exception exception)
        {
            control.Report("JavaScript action failed (" + CallLabel(call) + "): " + exception.Message);
        }
    }

    static string CallLabel(ScriptCall call) =>
        call.TimerId > 0 ? "timer " + call.TimerId : call.TargetId;

    internal void StepWorld(double dt)
    {
        api.Input.BeginFrame();
        if (world.Paused) return;
        try
        {
            world.BeginFrame(dt);
            world.Drain(InvokeCall);
            world.StepFixed(InvokeCall);
            world.QueuePhase("update");
            world.Drain(InvokeCall);
            world.SampleAnimation();
            world.Drain(InvokeCall);
            world.QueuePhase("lateUpdate");
            world.Drain(InvokeCall);
            world.FinishFrame();
            world.StepTimers(InvokeCall);
        }
        catch (Exception exception)
        {
            control.Report(exception.Message);
        }
        try
        {
            SyncFromWorld();
        }
        catch (Exception exception)
        {
            control.Report(exception.Message);
        }
    }

    internal void FinishWorldEdit()
    {
        world.UpdateAudio();
        SyncFromWorld();
        RefreshAnimation();
        control.PresentScene();
    }

    internal void RefreshAnimation()
    {
        bool run = !world.Paused && (hasFrame || world.HasMotion());
        control.SetAnimating(run);
    }

    internal void SyncFromWorld()
    {
        world.SetViewport(control.ClientSize.Width, control.ClientSize.Height);
        var next = new List<GraphicsNode>();
        foreach (VisualSnapshot visual in world.Visuals())
        {
            string image = visual.Image ?? "";
            string frameImage = visual.Frame.Length == 0 ? image : SpriteImages.FilePath(image) + "#" + visual.Frame;
            SpriteImages.UvWindow(frameImage, out float u0, out float v0, out float u1, out float v1);
            if (visual.HasUv) { u0 = visual.U0; v0 = visual.V0; u1 = visual.U1; v1 = visual.V1; }
            SpriteImages.TryGet(image, out SpriteImage? texture);
            void Add(string id, double x, double y, double width, double height, double anchorX, double anchorY,
                float left, float top, float right, float bottom, bool tile,
                double planeX = 0, double planeY = 0, double planeWidth = 1, double planeHeight = 1)
            {
                if (visual.FlipX) (left, right) = (right, left);
                if (visual.FlipY) (top, bottom) = (bottom, top);
                next.Add(new GraphicsNode
                {
                    Id = id,
                    Mesh = visual.Mesh,
                    Shape = visual.Shape,
                    MeshPath = visual.MeshPath,
                    MeshVertices = visual.MeshVertices,
                    MeshUvs = visual.MeshUvs,
                    Skinned = visual.Skinned,
                    Material = visual.Material,
                    X = visual.Plane ? visual.X + planeX * visual.RightX + planeY * visual.DownX : x,
                    Y = visual.Plane ? visual.Y + planeX * visual.RightY + planeY * visual.DownY : y,
                    Z = visual.Plane ? visual.Z + planeX * visual.RightZ + planeY * visual.DownZ : visual.Z,
                    Plane = visual.Plane,
                    RightX = visual.RightX * planeWidth,
                    RightY = visual.RightY * planeWidth,
                    RightZ = visual.RightZ * planeWidth,
                    DownX = visual.DownX * planeHeight,
                    DownY = visual.DownY * planeHeight,
                    DownZ = visual.DownZ * planeHeight,
                    HasEndDown = visual.HasEndDown,
                    EndDownX = visual.EndDownX * planeHeight,
                    EndDownY = visual.EndDownY * planeHeight,
                    EndDownZ = visual.EndDownZ * planeHeight,
                    Width = width,
                    Height = height,
                    Depth = visual.Depth,
                    Rotation = visual.Rotation,
                    RotationX = visual.RotationX,
                    RotationY = visual.RotationY,
                    RotationZ = visual.RotationZ,
                    AnchorX = anchorX,
                    AnchorY = anchorY,
                    Circle = visual.Circle,
                    Color = GraphicsWorld.ToColor(visual.Color),
                    Image = image,
                    Space = visual.Space,
                    Tile = tile,
                    U0 = left,
                    V0 = top,
                    U1 = right,
                    V1 = bottom,
                });
            }
            if (visual.HasSlice)
            {
                if (texture == null || texture.Width <= 0 || texture.Height <= 0)
                    throw new JavaScriptException(new JsString("sprite slice needs a texture size."));
                double left = visual.SliceLeft, right = visual.SliceRight, top = visual.SliceTop, bottom = visual.SliceBottom;
                if (left + right > visual.Width && left + right > 0)
                {
                    double fit = visual.Width / (left + right);
                    left *= fit; right *= fit;
                }
                if (top + bottom > visual.Height && top + bottom > 0)
                {
                    double fit = visual.Height / (top + bottom);
                    top *= fit; bottom *= fit;
                }
                double midWidth = Math.Max(0, visual.Width - left - right);
                double midHeight = Math.Max(0, visual.Height - top - bottom);
                double[] widths = { left, midWidth, right }, heights = { top, midHeight, bottom };
                double[] columns = { left / 2, left + midWidth / 2, left + midWidth + right / 2 };
                double[] rows = { top / 2, top + midHeight / 2, top + midHeight + bottom / 2 };
                float[] us = { u0, u0 + (float)(visual.SliceLeft / texture.Width) * (u1 - u0),
                    u1 - (float)(visual.SliceRight / texture.Width) * (u1 - u0), u1 };
                float[] vs = { v0, v0 + (float)(visual.SliceTop / texture.Height) * (v1 - v0),
                    v1 - (float)(visual.SliceBottom / texture.Height) * (v1 - v0), v1 };
                double radians = visual.Rotation * Math.PI / 180;
                double cos = Math.Cos(radians), sin = Math.Sin(radians);
                for (int row = 0; row < 3; row++)
                for (int column = 0; column < 3; column++)
                {
                    double localX = -visual.AnchorX * visual.Width + columns[column];
                    double localY = visual.Space == "world"
                        ? visual.AnchorY * visual.Height - rows[row]
                        : -visual.AnchorY * visual.Height + rows[row];
                    Add($"{visual.Id}#slice{row * 3 + column}", visual.X + localX * cos - localY * sin,
                        visual.Y + localX * sin + localY * cos, widths[column], heights[row], 0.5, 0.5,
                        us[column], vs[row], us[column + 1], vs[row + 1], false,
                        visual.Width == 0 ? 0 : (columns[column] - widths[column] / 2) / visual.Width,
                        visual.Height == 0 ? 0 : (rows[row] - heights[row] / 2) / visual.Height,
                        visual.Width == 0 ? 0 : widths[column] / visual.Width,
                        visual.Height == 0 ? 0 : heights[row] / visual.Height);
                }
            }
            else
            {
                if (visual.Tile && texture != null && texture.Width > 0 && texture.Height > 0)
                {
                    float spanU = Math.Abs(u1 - u0), spanV = Math.Abs(v1 - v0);
                    double frameWidth = spanU * texture.Width, frameHeight = spanV * texture.Height;
                    if (frameWidth > 0 && frameHeight > 0)
                    {
                        u0 = Math.Min(u0, u1); v0 = Math.Min(v0, v1);
                        u1 = u0 + spanU * (float)(visual.Width / frameWidth);
                        v1 = v0 + spanV * (float)(visual.Height / frameHeight);
                    }
                }
                Add(visual.Id, visual.X, visual.Y, visual.Width, visual.Height, visual.AnchorX, visual.AnchorY,
                    u0, v0, u1, v1, visual.Tile);
            }
        }
        scene.Nodes.Clear();
        scene.Order.Clear();
        foreach (GraphicsNode node in next)
        {
            scene.Nodes[node.Id] = node;
            scene.Order.Add(node);
        }
        {
            CameraState camera = world.Cameras().FirstOrDefault() ?? new CameraState();
            scene.CameraX = camera.X;
            scene.CameraY = camera.Y;
            scene.CameraZ = camera.Z;
            scene.TargetX = camera.TargetX;
            scene.TargetY = camera.TargetY;
            scene.TargetZ = camera.TargetZ;
            scene.Fov = camera.Fov;
            scene.Projection = camera.Projection;
            scene.CameraSize = camera.Size;
            scene.Near = camera.Near;
            scene.Far = camera.Far;
        }
        scene.FogOn = world.Fog != null;
        if (world.Fog != null)
        {
            float[] fogColor = GraphicsWorld.ToColor(world.Fog.Color);
            scene.FogR = fogColor[0]; scene.FogG = fogColor[1]; scene.FogB = fogColor[2];
            scene.FogMode = world.Fog.Mode;
            scene.FogStart = world.Fog.Start;
            scene.FogEnd = world.Fog.End;
            scene.FogDensity = world.Fog.Density;
        }
        scene.SkyOn = world.Sky != null && world.Sky.Faces == null && world.Sky.Color != null;
        if (scene.SkyOn)
        {
            float[] skyColor = GraphicsWorld.ToColor(world.Sky!.Color!);
            scene.SkyR = skyColor[0]; scene.SkyG = skyColor[1]; scene.SkyB = skyColor[2];
        }
    }

    JsValue ExportComponent(GfxComponent component)
    {
        var result = new JsObject(api.Engine);
        result.Set("type", component.Type);
        switch (component.Type)
        {
            case "sprite":
                result.Set("width", component.Width);
                result.Set("height", component.Height);
                result.Set("anchorX", component.AnchorX);
                result.Set("anchorY", component.AnchorY);
                result.Set("circle", component.Circle);
                result.Set("color", component.Color);
                result.Set("image", component.Image ?? "");
                break;
            case "mesh":
                result.Set("shape", component.Shape);
                result.Set("mesh", component.MeshPath);
                result.Set("material", component.MaterialPath);
                result.Set("width", component.Width);
                result.Set("height", component.Height);
                result.Set("depth", component.Depth);
                result.Set("color", component.Color);
                break;
            case "line":
                result.Set("points", new JsArray(api.Engine, component.RibbonPoints.Select(point =>
                {
                    var value = new JsObject(api.Engine);
                    value.Set("x", point.X); value.Set("y", point.Y); value.Set("z", point.Z);
                    return (JsValue)value;
                }).ToArray()));
                result.Set("width", component.RibbonWidth); result.Set("color", component.Color);
                break;
            case "trail":
                result.Set("length", component.RibbonLength); result.Set("width", component.RibbonWidth);
                result.Set("color", component.Color); result.Set("time", component.RibbonTime);
                break;
            case "camera":
                result.Set("targetX", component.TargetX);
                result.Set("targetY", component.TargetY);
                result.Set("targetZ", component.TargetZ);
                result.Set("fov", component.Fov);
                result.Set("projection", component.Projection);
                result.Set("size", component.CameraSize);
                result.Set("near", component.CameraNear);
                result.Set("far", component.CameraFar);
                result.Set("mask", component.CameraMask);
                break;
            case "body2d":
            case "body3d":
                result.Set("motion", component.PhysicsMotion);
                result.Set("mass", component.PhysicsMass);
                result.Set("gravityScale", component.PhysicsGravityScale);
                result.Set("freezeRotation", component.PhysicsFreezeRotation);
                break;
            case "box2d":
                if (!double.IsNaN(component.PhysicsWidth)) result.Set("width", component.PhysicsWidth);
                if (!double.IsNaN(component.PhysicsHeight)) result.Set("height", component.PhysicsHeight);
                result.Set("trigger", component.PhysicsTrigger);
                break;
            case "circle2d":
                if (!double.IsNaN(component.PhysicsRadius)) result.Set("radius", component.PhysicsRadius);
                result.Set("trigger", component.PhysicsTrigger);
                break;
            case "material2d":
            case "material3d":
                result.Set("friction", component.PhysicsFriction);
                result.Set("bounce", component.PhysicsBounce);
                break;
            case "box3d":
                result.Set("width", component.PhysicsWidth); result.Set("height", component.PhysicsHeight);
                result.Set("depth", component.PhysicsDepth); result.Set("trigger", component.PhysicsTrigger);
                break;
            case "sphere3d":
                result.Set("radius", component.PhysicsRadius); result.Set("trigger", component.PhysicsTrigger);
                break;
            case "capsule3d":
                result.Set("radius", component.PhysicsRadius); result.Set("height", component.PhysicsHeight);
                result.Set("trigger", component.PhysicsTrigger);
                break;
            case "character3d":
                result.Set("radius", component.PhysicsRadius); result.Set("height", component.PhysicsHeight);
                result.Set("step", component.PhysicsStep); result.Set("slope", component.PhysicsSlope);
                result.Set("gravity", component.PhysicsGravity);
                break;
            case "distance2d":
                result.Set("other", component.JointOther);
                result.Set("min", component.JointMin);
                result.Set("max", component.JointMax);
                break;
            case "hinge2d":
                result.Set("other", component.JointOther);
                result.Set("anchorX", component.JointAnchorX);
                result.Set("anchorY", component.JointAnchorY);
                if (!double.IsNaN(component.JointLower)) result.Set("lower", component.JointLower);
                if (!double.IsNaN(component.JointUpper)) result.Set("upper", component.JointUpper);
                break;
            case "follow":
                result.Set("target", component.FollowTarget);
                result.Set("smooth", component.FollowSmooth);
                result.Set("deadX", component.FollowDeadX);
                result.Set("deadY", component.FollowDeadY);
                result.Set("deadZ", component.FollowDeadZ);
                break;
            case "ik2":
                result.Set("upper", component.IkUpper);
                result.Set("lower", component.IkLower);
                result.Set("end", component.IkEnd);
                if (component.IkTargetIsPoint)
                {
                    var target = new JsObject(api.Engine);
                    target.Set("x", component.IkTargetX);
                    target.Set("y", component.IkTargetY);
                    target.Set("z", component.IkTargetZ);
                    result.Set("target", target);
                }
                else result.Set("target", component.IkTarget);
                break;
            case "animator":
                var clips = new JsObject(api.Engine);
                foreach (var clip in component.AnimClips) clips.Set(clip.Key, clip.Value);
                result.Set("clips", clips);
                result.Set("default", component.AnimDefault);
                result.Set("state", component.AnimStateName);
                result.Set("time", component.AnimTime);
                result.Set("states", new JsArray(api.Engine, component.AnimStates.Select(state =>
                {
                    var item = new JsObject(api.Engine);
                    item.Set("name", state.Name); item.Set("clip", state.Clip);
                    item.Set("speed", state.Speed); item.Set("loop", state.Loop);
                    if (state.Blend == null) item.Set("blend", JsValue.Null);
                    else
                    {
                        var blend = new JsObject(api.Engine);
                        blend.Set("parameter", state.Blend.Parameter);
                        blend.Set("clips", new JsArray(api.Engine, state.Blend.Clips.Select(clip =>
                        {
                            var entry = new JsObject(api.Engine);
                            entry.Set("clip", clip.Clip); entry.Set("at", clip.At);
                            return (JsValue)entry;
                        }).ToArray()));
                        item.Set("blend", blend);
                    }
                    return (JsValue)item;
                }).ToArray()));
                var parameters = new JsObject(api.Engine);
                foreach (var pair in component.AnimParameters)
                {
                    var parameter = new JsObject(api.Engine);
                    parameter.Set("kind", pair.Value.Kind == 0 ? "number" : pair.Value.Kind == 1 ? "boolean" : "trigger");
                    if (pair.Value.Kind == 0) parameter.Set("value", pair.Value.Number);
                    else parameter.Set("value", pair.Value.Flag);
                    parameters.Set(pair.Key, parameter);
                }
                result.Set("parameters", parameters);
                result.Set("transitions", new JsArray(api.Engine, component.AnimTransitions.Select(transition =>
                {
                    var item = new JsObject(api.Engine);
                    item.Set("from", transition.From); item.Set("to", transition.To);
                    item.Set("parameter", transition.Parameter); item.Set("op", transition.Op);
                    if (transition.Numeric) item.Set("value", transition.Number);
                    else item.Set("value", transition.Flag);
                    item.Set("duration", transition.Duration);
                    return (JsValue)item;
                }).ToArray()));
                break;
            case "parallax":
                result.Set("factorX", component.ParallaxFactorX);
                result.Set("factorY", component.ParallaxFactorY);
                result.Set("factorZ", component.ParallaxFactorZ);
                break;
            case "timeline":
                result.Set("source", component.TimelineSource);
                result.Set("playOnAwake", component.TimelinePlayOnAwake);
                break;
            case "audio":
                result.Set("clip", component.AudioClip);
                result.Set("loop", component.AudioLoop);
                result.Set("volume", component.AudioVolume);
                result.Set("pitch", component.AudioPitch);
                result.Set("playOnAwake", component.AudioPlayOnAwake);
                result.Set("group", component.AudioGroup);
                result.Set("spatial", component.AudioSpatial);
                result.Set("reference", component.AudioReference);
                break;
            case "canvas":
                result.Set("mode", component.CanvasMode);
                result.Set("camera", component.CanvasCamera);
                result.Set("safe", component.CanvasSafe);
                if (component.CanvasHasSize)
                {
                    var size = new JsObject(api.Engine);
                    size.Set("width", component.CanvasWidth); size.Set("height", component.CanvasHeight);
                    result.Set("size", size);
                }
                break;
            case "rect":
                JsObject Point(double x, double y)
                {
                    var point = new JsObject(api.Engine);
                    point.Set("x", x); point.Set("y", y);
                    return point;
                }
                result.Set("anchorMin", Point(component.RectMinX, component.RectMinY));
                result.Set("anchorMax", Point(component.RectMaxX, component.RectMaxY));
                result.Set("pivot", Point(component.RectPivotX, component.RectPivotY));
                result.Set("left", component.RectLeft); result.Set("right", component.RectRight);
                result.Set("top", component.RectTop); result.Set("bottom", component.RectBottom);
                result.Set("width", component.RectWidth); result.Set("height", component.RectHeight);
                break;
            case "button":
                result.Set("text", component.WidgetText); result.Set("font", component.WidgetFont);
                result.Set("color", component.Color); result.Set("background", component.WidgetBackground);
                if (component.WidgetAction != null) result.Set("click", component.WidgetAction);
                result.Set("blocks", component.WidgetBlocks);
                break;
            case "slider":
                result.Set("min", component.WidgetMin); result.Set("max", component.WidgetMax);
                result.Set("value", component.WidgetValue);
                if (component.WidgetAction != null) result.Set("change", component.WidgetAction);
                result.Set("blocks", component.WidgetBlocks);
                break;
            case "toggle":
                result.Set("checked", component.WidgetChecked);
                if (component.WidgetAction != null) result.Set("change", component.WidgetAction);
                result.Set("blocks", component.WidgetBlocks);
                break;
            case "text":
                result.Set("font", component.TextFont); result.Set("text", component.TextValue);
                if (!double.IsNaN(component.TextSize)) result.Set("size", component.TextSize);
                result.Set("color", component.Color); result.Set("align", component.TextAlign);
                result.Set("space", component.Space); result.Set("sortingLayer", component.SortingLayer);
                result.Set("order", component.Order);
                if (!double.IsNaN(component.TextAnchorX)) result.Set("anchorX", component.TextAnchorX);
                if (!double.IsNaN(component.TextAnchorY)) result.Set("anchorY", component.TextAnchorY);
                break;
            case "tilemap":
                result.Set("tileset", component.TileSet);
                result.Set("cell", component.TileCell);
                result.Set("columns", component.TileColumns);
                result.Set("rows", component.TileRows);
                result.Set("data", new JsArray(api.Engine, component.TileData.Select(value => (JsValue)value).ToArray()));
                result.Set("dataFile", component.TileDataFile);
                result.Set("collision", component.TileCollision);
                result.Set("sortingLayer", component.SortingLayer);
                result.Set("order", component.Order);
                break;
            case "character2d":
                result.Set("radius", component.PhysicsRadius);
                result.Set("height", component.PhysicsHeight);
                result.Set("step", component.PhysicsStep);
                result.Set("slope", component.PhysicsSlope);
                break;
            case "particles":
                result.Set("image", component.Image);
                result.Set("frame", component.Frame);
                result.Set("rate", component.ParticleRate);
                result.Set("life", component.ParticleLife);
                result.Set("speed", component.ParticleSpeed);
                result.Set("angle", component.ParticleAngle);
                result.Set("spread", component.ParticleSpread);
                result.Set("size", component.ParticleSize);
                result.Set("sizeEnd", component.ParticleSizeEnd);
                result.Set("color", component.Color);
                result.Set("colorEnd", component.ParticleColorEnd);
                result.Set("max", component.ParticleMax);
                result.Set("space", component.Space);
                result.Set("sortingLayer", component.SortingLayer);
                result.Set("order", component.Order);
                break;
            case "script":
                if (component.Awake != null) result.Set("awake", component.Awake);
                if (component.Start != null) result.Set("start", component.Start);
                if (component.Update != null) result.Set("update", component.Update);
                if (component.FixedUpdate != null) result.Set("fixedUpdate", component.FixedUpdate);
                if (component.LateUpdate != null) result.Set("lateUpdate", component.LateUpdate);
                if (component.OnEnable != null) result.Set("onEnable", component.OnEnable);
                if (component.OnDisable != null) result.Set("onDisable", component.OnDisable);
                if (component.OnDestroy != null) result.Set("onDestroy", component.OnDestroy);
                if (component.Actions != null)
                {
                    foreach (KeyValuePair<string, string> pair in component.Actions)
                    {
                        result.Set(pair.Key, pair.Value);
                    }
                }
                result.Set("order", component.Order);
                if (component.Fields != null && component.Fields.Count > 0)
                {
                    result.Set("fields", FieldsObject(component.Fields));
                }
                break;
        }
        result.Set("enabled", component.Enabled);
        if (component.Stored != null)
        {
            foreach (KeyValuePair<string, object?> pair in component.Stored)
            {
                if (pair.Key == "type" || result.HasProperty(pair.Key)) continue;
                result.Set(pair.Key, StoredJs(pair.Value));
            }
        }
        return result;
    }

    JsValue StoredJs(object? value)
    {
        if (value == null) return JsValue.Null;
        if (value is bool flag) return flag;
        if (value is string text) return text;
        if (value is double number) return number;
        if (value is int whole) return (double)whole;
        if (value is Dictionary<string, object?> map)
        {
            var obj = new JsObject(api.Engine);
            foreach (KeyValuePair<string, object?> pair in map) obj.Set(pair.Key, StoredJs(pair.Value));
            return obj;
        }
        if (value is System.Collections.IList list)
        {
            var items = new JsValue[list.Count];
            for (int index = 0; index < list.Count; index++) items[index] = StoredJs(list[index]);
            return new JsArray(api.Engine, items);
        }
        return value.ToString() ?? "";
    }

    JsObject FieldsObject(Dictionary<string, object>? fields)
    {
        var result = new JsObject(api.Engine);
        if (fields == null) return result;
        foreach (KeyValuePair<string, object> pair in fields) result.Set(pair.Key, BoxField(pair.Value));
        return result;
    }

    JsValue BoxExtra(object? value) => value == null ? JsValue.Null : BoxField(value);

    JsValue BoxField(object value)
    {
        if (value is double number) return number;
        if (value is string text) return text;
        if (value is bool flag) return flag;
        if (value is List<object> list)
        {
            return new JsArray(api.Engine, list.Select(BoxField).ToArray());
        }
        return JsValue.Null;
    }

    void Guard()
    {
        if (control.Failed)
        {
            throw new JavaScriptException(new JsString("Graphics is unavailable."));
        }
    }

    static JsObject RequireObject(JsValue value, string name)
    {
        if (value.IsNull() || value.IsUndefined() || !value.IsObject() || value.AsObject() is not JsObject source)
        {
            throw new JavaScriptException(new JsString($"{name} requires an object."));
        }
        return source;
    }
}

static class GraphicsSceneFile
{
    internal static void Apply(GraphicsStage stage, string scenePath)
    {
        List<string> before = stage.World.OrderIds();
        try
        {
            LoadedScene loaded = GraphicsWorld.LoadFile(scenePath);
            foreach (Realized placement in loaded.Placements) stage.World.Place(placement);
            stage.World.Drain(stage.InvokeCall);
            if (loaded.Camera != null)
            {
                CameraState next = stage.World.PeekCamera(loaded.Camera, projection: loaded.CameraProjection);
                string? error = GraphicsMath.CameraError(
                    next.X, next.Y, next.Z, next.TargetX, next.TargetY, next.TargetZ, next.Fov);
                if (error != null) throw new JavaScriptException(new JsString(error));
                stage.World.CommitCamera(next);
            }
            stage.FinishWorldEdit();
        }
        catch
        {
            stage.World.DiscardFresh(before);
            stage.FinishWorldEdit();
            throw;
        }
    }

    internal static void ApplyText(GraphicsStage stage, string scenePath, string text, Func<string, string>? reader)
    {
        List<string> before = stage.World.OrderIds();
        Func<string, string>? saved = GraphicsWorld.ResourceText;
        GraphicsWorld.ResourceText = reader;
        try
        {
            LoadedScene loaded = GraphicsWorld.LoadText(text, scenePath);
            foreach (Realized placement in loaded.Placements) stage.World.Place(placement);
            stage.World.Drain(stage.InvokeCall);
            if (loaded.Camera != null)
            {
                CameraState next = stage.World.PeekCamera(loaded.Camera, projection: loaded.CameraProjection);
                string? error = GraphicsMath.CameraError(
                    next.X, next.Y, next.Z, next.TargetX, next.TargetY, next.TargetZ, next.Fov);
                if (error != null) throw new JavaScriptException(new JsString(error));
                stage.World.CommitCamera(next);
            }
            stage.FinishWorldEdit();
        }
        catch
        {
            stage.World.DiscardFresh(before);
            stage.FinishWorldEdit();
            throw;
        }
        finally
        {
            GraphicsWorld.ResourceText = saved;
        }
    }
}

internal sealed class GraphicsControl : Control
{
    const int PointerUpdate = 0x0245;
    const int PointerDown = 0x0246;
    const int PointerUp = 0x0247;
    const int PointerCaptureChanged = 0x024c;
    const uint PointerCanceled = 0x8000;
    readonly HashSet<int> activePointers = new();

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool GetPointerType(uint pointerId, out uint pointerType);

    readonly GraphicsApi api;
    readonly string? scenePath;
    readonly System.Windows.Forms.Timer timer;
    readonly Stopwatch clock = new();
    GraphicsDevice? device;
    bool sceneLoaded;
    bool failed;
    bool reported;
    bool animating;
    bool drawing;
    bool stepping;
    bool haveTick;
    bool everTicked;
    double lastTick;

    internal GraphicsControl(string id, GraphicsApi api, Color background, string? scene)
    {
        this.api = api;
        scenePath = string.IsNullOrEmpty(scene) ? null : scene;
        sceneLoaded = scenePath == null;
        Stage = new GraphicsStage(api, this, id, scenePath);
        BackColor = background;
        Stage.ApplyClear(background.R, background.G, background.B);
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.Opaque | ControlStyles.UserPaint, true);
        Size = new Size(320, 200);
        timer = new System.Windows.Forms.Timer { Interval = 16 };
        timer.Tick += (_, _) => Tick();
        api.Register(id, this);
    }

    internal GraphicsStage Stage { get; }

    private GraphicsStage? playStage;

    internal GraphicsStage ActiveStage => playStage ?? Stage;

    internal void BeginPlay(GraphicsStage stage)
    {
        playStage = stage;
    }

    internal void EndPlay(GraphicsStage stage)
    {
        if (ReferenceEquals(playStage, stage)) playStage = null;
    }

    internal bool Failed => failed;

    internal void EnsureScene()
    {
        if (sceneLoaded || scenePath == null)
        {
            sceneLoaded = true;
            return;
        }
        GraphicsSceneFile.Apply(Stage, scenePath);
        sceneLoaded = true;
    }

    internal void SetAnimating(bool value)
    {
        animating = value;
        if (value)
        {
            if (!clock.IsRunning) clock.Start();
            if (!timer.Enabled)
            {
                // The paused gap is not part of the next dt. The first tick stays at dt 0.
                if (everTicked)
                {
                    lastTick = clock.Elapsed.TotalSeconds;
                    haveTick = true;
                }
                timer.Start();
            }
        }
        else if (!failed)
        {
            timer.Stop();
        }
    }

    internal void InvalidateScene()
    {
        if (!animating) Invalidate();
    }

    internal void PresentScene() => Invalidate();

    internal void Report(string message)
    {
        if (reported) return;
        reported = true;
        string text = string.IsNullOrEmpty(message) ? "Graphics is unavailable." : message;
        Form? owner = FindForm();
        if (owner == null) MessageBox.Show(text, "Script");
        else MessageBox.Show(owner, text, "Script");
    }

    protected override CreateParams CreateParams
    {
        get
        {
            CreateParams parameters = base.CreateParams;
            parameters.ClassStyle |= 0x0001 | 0x0002;
            return parameters;
        }
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        try
        {
            device = GraphicsDevice.TryCreate(Handle, PhysicalWidth, PhysicalHeight, EmbeddedResources.ReadPlayerQuality());
        }
        catch (Exception exception)
        {
            Debug.WriteLine(exception);
            device = null;
        }
        if (device == null) Fail("Graphics is unavailable.");
        else Invalidate();
    }

    protected override void OnHandleDestroyed(EventArgs e)
    {
        int[] pointers = activePointers.ToArray();
        activePointers.Clear();
        foreach (int id in pointers) ActiveStage.DeliverPointerWithId("cancel", 0, 0, id);
        base.OnHandleDestroyed(e);
    }

    protected override void OnResize(EventArgs e)
    {
        base.OnResize(e);
        ResizeDevice();
        if (sceneLoaded && Stage != null)
        {
            try { ActiveStage.SyncFromWorld(); }
            catch (Exception exception) { Report(exception.Message); }
            Invalidate();
        }
    }

    protected override void OnDpiChangedAfterParent(EventArgs e)
    {
        base.OnDpiChangedAfterParent(e);
        ResizeDevice();
    }

    protected override void OnPaintBackground(PaintEventArgs e)
    {
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        base.OnPaint(e);
        Draw();
    }

    protected override void WndProc(ref Message message)
    {
        int kind = message.Msg;
        if (kind is PointerUpdate or PointerDown or PointerUp or PointerCaptureChanged)
        {
            long wParam = message.WParam.ToInt64();
            int id = (int)(wParam & 0xffff);
            bool tracked = activePointers.Contains(id);
            bool touchOrPen = GetPointerType((uint)id, out uint pointerType) && pointerType is 2 or 3;
            if (tracked || touchOrPen)
            {
                if (kind == PointerCaptureChanged)
                {
                    if (activePointers.Remove(id)) ActiveStage.DeliverPointerWithId("cancel", 0, 0, id);
                }
                else
                {
                    long lParam = message.LParam.ToInt64();
                    var screen = new Point(unchecked((short)(lParam & 0xffff)), unchecked((short)((lParam >> 16) & 0xffff)));
                    Point position = PointToClient(screen);
                    bool canceled = ((uint)(wParam >> 16) & PointerCanceled) != 0;
                    string type = canceled ? "cancel" : kind == PointerDown ? "down" : kind == PointerUp ? "up" : "move";
                    if (type == "down") activePointers.Add(id);
                    if (type is "up" or "cancel") activePointers.Remove(id);
                    ActiveStage.DeliverPointerWithId(type, position.X, position.Y, id);
                }
                message.Result = IntPtr.Zero;
                return;
            }
        }
        base.WndProc(ref message);
    }

    protected override void OnMouseDown(MouseEventArgs e)
    {
        base.OnMouseDown(e);
        if (e.Button != MouseButtons.Left || failed) return;
        Capture = true;
        ActiveStage.DeliverPointer("down", e.X, e.Y);
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        if (failed) return;
        ActiveStage.DeliverPointer("move", e.X, e.Y);
    }

    protected override void OnMouseUp(MouseEventArgs e)
    {
        base.OnMouseUp(e);
        if (e.Button != MouseButtons.Left) return;
        Capture = false;
        if (!failed) ActiveStage.DeliverPointer("up", e.X, e.Y);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            timer.Stop();
            Stage.World.StopAudio();
            timer.Dispose();
            device?.Dispose();
            device = null;
            failed = true;
        }
        base.Dispose(disposing);
    }

    int PhysicalWidth => Math.Max(1, (int)Math.Ceiling(ClientSize.Width * DeviceDpi / 96.0));

    int PhysicalHeight => Math.Max(1, (int)Math.Ceiling(ClientSize.Height * DeviceDpi / 96.0));

    void Tick()
    {
        if (failed || stepping)
        {
            if (failed) timer.Stop();
            return;
        }
        api.Input.PrepareFrame();
        GraphicsStage active = ActiveStage;
        if (active.IsPaused)
        {
            api.Input.BeginFrame();
            timer.Stop();
            return;
        }
        stepping = true;
        try
        {
            double now = clock.Elapsed.TotalSeconds;
            double dt = haveTick ? Math.Max(0, now - lastTick) : 0;
            lastTick = now;
            haveTick = true;
            everTicked = true;
            active.StepWorld(dt);
            if (!failed && !active.IsPaused && active.HasFrame && ClientSize.Width >= 1 && ClientSize.Height >= 1)
            {
                active.DeliverFrame(now, ClientSize.Width, ClientSize.Height);
            }
            if (!failed) Invalidate();
            if (!failed) active.RefreshAnimation();
        }
        finally
        {
            stepping = false;
        }
    }

    void ResizeDevice()
    {
        if (device == null || failed || !IsHandleCreated) return;
        if (!device.Resize(PhysicalWidth, PhysicalHeight))
        {
            Fail("Graphics is unavailable.");
            return;
        }
        Invalidate();
    }

    void Draw()
    {
        if (drawing || device == null || failed || !IsHandleCreated) return;
        GraphicsStage active = ActiveStage;
        active.ApplyClear(BackColor.R, BackColor.G, BackColor.B);
        drawing = true;
        try
        {
            float scale = (float)(DeviceDpi / 96.0);
            device.Render(active.Scene, PhysicalWidth, PhysicalHeight, scale);
        }
        catch (Exception exception)
        {
            Debug.WriteLine(exception);
            Fail("Graphics is unavailable.");
        }
        finally
        {
            drawing = false;
        }
    }

    void Fail(string message)
    {
        if (failed) return;
        failed = true;
        timer.Stop();
        device?.Dispose();
        device = null;
        Report(message);
    }
}
