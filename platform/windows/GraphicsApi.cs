using System.Diagnostics;
using System.Drawing;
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
    internal float ClearR = 16f / 255f;
    internal float ClearG = 20f / 255f;
    internal float ClearB = 24f / 255f;
}

public sealed class GraphicsApi
{
    readonly Engine engine;
    readonly InputSnapshot input;
    readonly Dictionary<string, GraphicsControl> controls = new();

    public GraphicsApi(Engine engine, InputSnapshot input)
    {
        this.engine = engine;
        this.input = input;
    }

    internal Engine Engine => engine;

    internal InputSnapshot Input => input;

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

    internal GraphicsStage(GraphicsApi api, GraphicsControl control, string viewId, string? scenePath)
    {
        this.api = api;
        this.control = control;
        this.scenePath = scenePath;
        world = new GraphicsWorld(viewId);
    }

    internal GraphicsSceneState Scene => scene;

    internal GraphicsWorld World => world;

    internal Engine Engine => api.Engine;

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
        CameraState next = world.PeekCamera(fields);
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

    internal void DeliverPointer(string type, double x, double y)
    {
        if (!hasPointer || control.Failed) return;
        try
        {
            var pointer = new JsObject(api.Engine);
            pointer.Set("type", type);
            pointer.Set("x", x);
            pointer.Set("y", y);
            pointer.Set("pointerId", 0);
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
        var next = new List<GraphicsNode>();
        foreach (VisualSnapshot visual in world.Visuals())
        {
            string image = visual.Image ?? "";
            SpriteImages.UvWindow(image, out float u0, out float v0, out float u1, out float v1);
            next.Add(new GraphicsNode
            {
                Id = visual.Id,
                Mesh = visual.Mesh,
                X = visual.X,
                Y = visual.Y,
                Z = visual.Z,
                Width = visual.Width,
                Height = visual.Height,
                Depth = visual.Depth,
                Rotation = visual.Rotation,
                RotationX = visual.RotationX,
                RotationY = visual.RotationY,
                RotationZ = visual.RotationZ,
                AnchorX = visual.AnchorX,
                AnchorY = visual.AnchorY,
                Circle = visual.Circle,
                Color = GraphicsWorld.ToColor(visual.Color),
                Image = image,
                U0 = u0,
                V0 = v0,
                U1 = u1,
                V1 = v1,
            });
        }
        scene.Nodes.Clear();
        scene.Order.Clear();
        foreach (GraphicsNode node in next)
        {
            scene.Nodes[node.Id] = node;
            scene.Order.Add(node);
        }
        List<CameraState> cameras = world.Cameras();
        if (cameras.Count > 0)
        {
            CameraState camera = cameras[0];
            scene.CameraX = camera.X;
            scene.CameraY = camera.Y;
            scene.CameraZ = camera.Z;
            scene.TargetX = camera.TargetX;
            scene.TargetY = camera.TargetY;
            scene.TargetZ = camera.TargetZ;
            scene.Fov = camera.Fov;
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
                result.Set("width", component.Width);
                result.Set("height", component.Height);
                result.Set("depth", component.Depth);
                result.Set("color", component.Color);
                break;
            case "camera":
                result.Set("targetX", component.TargetX);
                result.Set("targetY", component.TargetY);
                result.Set("targetZ", component.TargetZ);
                result.Set("fov", component.Fov);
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
        return result;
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
                CameraState next = stage.World.PeekCamera(loaded.Camera);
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
}

internal sealed class GraphicsControl : Control
{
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
            device = GraphicsDevice.TryCreate(Handle, PhysicalWidth, PhysicalHeight);
        }
        catch (Exception exception)
        {
            Debug.WriteLine(exception);
            device = null;
        }
        if (device == null) Fail("Graphics is unavailable.");
        else Invalidate();
    }

    protected override void OnResize(EventArgs e)
    {
        base.OnResize(e);
        ResizeDevice();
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

    protected override void OnMouseDown(MouseEventArgs e)
    {
        base.OnMouseDown(e);
        if (e.Button != MouseButtons.Left || failed) return;
        Capture = true;
        Stage.DeliverPointer("down", e.X, e.Y);
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        if (failed) return;
        Stage.DeliverPointer("move", e.X, e.Y);
    }

    protected override void OnMouseUp(MouseEventArgs e)
    {
        base.OnMouseUp(e);
        if (e.Button != MouseButtons.Left) return;
        Capture = false;
        if (!failed) Stage.DeliverPointer("up", e.X, e.Y);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            timer.Stop();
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
        if (Stage.IsPaused)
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
            Stage.StepWorld(dt);
            if (!failed && !Stage.IsPaused && Stage.HasFrame && ClientSize.Width >= 1 && ClientSize.Height >= 1)
            {
                Stage.DeliverFrame(now, ClientSize.Width, ClientSize.Height);
            }
            if (!failed) Invalidate();
            if (!failed) Stage.RefreshAnimation();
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
        Stage.ApplyClear(BackColor.R, BackColor.G, BackColor.B);
        drawing = true;
        try
        {
            float scale = (float)(DeviceDpi / 96.0);
            device.Render(Stage.Scene, PhysicalWidth, PhysicalHeight, scale);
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
