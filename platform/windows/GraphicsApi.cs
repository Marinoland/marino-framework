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
}

internal sealed class SpriteImage
{
    internal int Width;
    internal int Height;
    internal byte[] Rgba = Array.Empty<byte>();
}

internal static class SpriteImages
{
    static readonly Dictionary<string, SpriteImage> Cache = new();

    internal static string Load(string path)
    {
        string normalized = EmbeddedResources.Normalize(path);
        string extension = Path.GetExtension(normalized).ToLowerInvariant();
        if (extension != ".png" && extension != ".jpg" && extension != ".jpeg" && extension != ".gif")
        {
            throw new InvalidDataException("image must be a JPEG, PNG, or GIF file.");
        }
        if (Cache.ContainsKey(normalized)) return normalized;
        byte[] bytes = EmbeddedResources.ReadBytes(normalized);
        Cache[normalized] = Decode(bytes);
        return normalized;
    }

    internal static bool TryGet(string path, out SpriteImage? image)
    {
        return Cache.TryGetValue(path, out image);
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
    readonly Dictionary<string, GraphicsControl> controls = new();

    public GraphicsApi(Engine engine)
    {
        this.engine = engine;
    }

    internal Engine Engine => engine;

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
    readonly GraphicsSceneState scene = new();
    bool hasFrame;
    JsValue frameHandler = JsValue.Undefined;
    bool hasPointer;
    JsValue pointerHandler = JsValue.Undefined;

    internal GraphicsStage(GraphicsApi api, GraphicsControl control)
    {
        this.api = api;
        this.control = control;
    }

    internal GraphicsSceneState Scene => scene;

    internal Engine Engine => api.Engine;

    internal bool HasFrame => hasFrame;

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
        string id = RequireId(source);
        if (scene.Nodes.ContainsKey(id))
        {
            throw new JavaScriptException(new JsString($"A graphics object with id '{id}' already exists."));
        }
        var node = new GraphicsNode
        {
            Id = id,
            X = OptionalNumber(source, "x") ?? 0,
            Y = OptionalNumber(source, "y") ?? 0,
            Width = Positive(OptionalNumber(source, "width"), 32, "width"),
            Height = Positive(OptionalNumber(source, "height"), 32, "height"),
            Rotation = OptionalNumber(source, "rotation") ?? 0,
            AnchorX = OptionalNumber(source, "anchorX") ?? 0.5,
            AnchorY = OptionalNumber(source, "anchorY") ?? 0.5,
            Circle = OptionalBoolean(source, "circle") ?? false,
            Color = ColorOf(source, "#ffffff"),
            Image = ReadImage(source) ?? ""
        };
        scene.Nodes[id] = node;
        scene.Order.Add(node);
        control.InvalidateScene();
    }

    public void mesh(JsValue description)
    {
        Guard();
        JsObject source = RequireObject(description, "mesh");
        string id = RequireId(source);
        if (scene.Nodes.ContainsKey(id))
        {
            throw new JavaScriptException(new JsString($"A graphics object with id '{id}' already exists."));
        }
        string shape = "box";
        if (source.HasProperty("shape") && !source.Get("shape").IsUndefined())
        {
            JsValue value = source.Get("shape");
            shape = value.IsString() ? value.AsString() : "";
        }
        if (shape != "box")
        {
            throw new JavaScriptException(new JsString("shape must be \"box\"."));
        }
        var node = new GraphicsNode
        {
            Id = id,
            Mesh = true,
            X = OptionalNumber(source, "x") ?? 0,
            Y = OptionalNumber(source, "y") ?? 0,
            Z = OptionalNumber(source, "z") ?? 0,
            Width = Positive(OptionalNumber(source, "width"), 1, "width"),
            Height = Positive(OptionalNumber(source, "height"), 1, "height"),
            Depth = Positive(OptionalNumber(source, "depth"), 1, "depth"),
            RotationX = OptionalNumber(source, "rotationX") ?? 0,
            RotationY = OptionalNumber(source, "rotationY") ?? 0,
            RotationZ = OptionalNumber(source, "rotationZ") ?? 0,
            Color = ColorOf(source, "#ffffff")
        };
        scene.Nodes[id] = node;
        scene.Order.Add(node);
        control.InvalidateScene();
    }

    public void camera(JsValue description)
    {
        Guard();
        JsObject source = RequireObject(description, "camera");
        double x = NumberOr(source, "x", scene.CameraX);
        double y = NumberOr(source, "y", scene.CameraY);
        double z = NumberOr(source, "z", scene.CameraZ);
        double targetX = NumberOr(source, "targetX", scene.TargetX);
        double targetY = NumberOr(source, "targetY", scene.TargetY);
        double targetZ = NumberOr(source, "targetZ", scene.TargetZ);
        double fov = NumberOr(source, "fov", scene.Fov);
        string? error = GraphicsMath.CameraError(x, y, z, targetX, targetY, targetZ, fov);
        if (error != null)
        {
            throw new JavaScriptException(new JsString(error));
        }
        scene.CameraX = x;
        scene.CameraY = y;
        scene.CameraZ = z;
        scene.TargetX = targetX;
        scene.TargetY = targetY;
        scene.TargetZ = targetZ;
        scene.Fov = fov;
        control.InvalidateScene();
    }

    public void set(JsValue id, JsValue description)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("set requires a graphics object id."));
        }
        string name = id.AsString();
        if (!scene.Nodes.TryGetValue(name, out GraphicsNode? node))
        {
            throw new JavaScriptException(new JsString($"No graphics object with id '{name}'."));
        }
        JsObject source = RequireObject(description, "set");
        string? image = node.Mesh ? null : ReadImage(source);
        if (!node.Mesh)
        {
            Apply(source, "x", value => node.X = value);
            Apply(source, "y", value => node.Y = value);
            Apply(source, "rotation", value => node.Rotation = value);
            Apply(source, "anchorX", value => node.AnchorX = value);
            Apply(source, "anchorY", value => node.AnchorY = value);
            if (Present(source, "width")) node.Width = Positive(OptionalNumber(source, "width"), 0, "width");
            if (Present(source, "height")) node.Height = Positive(OptionalNumber(source, "height"), 0, "height");
            bool? circle = OptionalBoolean(source, "circle");
            if (circle != null) node.Circle = circle.Value;
            if (image != null) node.Image = image;
        }
        else
        {
            Apply(source, "x", value => node.X = value);
            Apply(source, "y", value => node.Y = value);
            Apply(source, "z", value => node.Z = value);
            Apply(source, "rotationX", value => node.RotationX = value);
            Apply(source, "rotationY", value => node.RotationY = value);
            Apply(source, "rotationZ", value => node.RotationZ = value);
            if (Present(source, "width")) node.Width = Positive(OptionalNumber(source, "width"), 0, "width");
            if (Present(source, "height")) node.Height = Positive(OptionalNumber(source, "height"), 0, "height");
            if (Present(source, "depth")) node.Depth = Positive(OptionalNumber(source, "depth"), 0, "depth");
        }
        if (Present(source, "color")) node.Color = ColorOf(source, "");
        control.InvalidateScene();
    }

    public JsValue get(JsValue id)
    {
        Guard();
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("get requires a graphics object id."));
        }
        string name = id.AsString();
        if (!scene.Nodes.TryGetValue(name, out GraphicsNode? node) || node == null)
        {
            throw new JavaScriptException(new JsString($"No graphics object with id '{name}'."));
        }
        var result = new JsObject(api.Engine);
        result.Set("kind", node.Mesh ? "mesh" : "sprite");
        result.Set("x", node.X);
        result.Set("y", node.Y);
        result.Set("z", node.Z);
        result.Set("width", node.Width);
        result.Set("height", node.Height);
        result.Set("color", FormatColor(node.Color));
        if (node.Mesh)
        {
            result.Set("shape", "box");
            result.Set("depth", node.Depth);
            result.Set("rotationX", node.RotationX);
            result.Set("rotationY", node.RotationY);
            result.Set("rotationZ", node.RotationZ);
        }
        else
        {
            result.Set("rotation", node.Rotation);
            result.Set("anchorX", node.AnchorX);
            result.Set("anchorY", node.AnchorY);
            result.Set("circle", node.Circle);
            result.Set("image", node.Image ?? "");
        }
        return result;
    }

    static string FormatColor(float[] color)
    {
        int Channel(float channel)
        {
            int value = (int)Math.Round(channel * 255f);
            if (value < 0) return 0;
            if (value > 255) return 255;
            return value;
        }
        int red = Channel(color[0]);
        int green = Channel(color[1]);
        int blue = Channel(color[2]);
        int alpha = Channel(color[3]);
        string hex = $"{red:x2}{green:x2}{blue:x2}";
        return alpha == 255 ? "#" + hex : "#" + hex + $"{alpha:x2}";
    }

    public void remove(JsValue id)
    {
        Guard();
        string name = id.IsString() ? id.AsString() : id.ToString();
        GraphicsNode? node = null;
        bool found = id.IsString() && name.Length > 0 && scene.Nodes.Remove(name, out node);
        if (!found || node == null)
        {
            throw new JavaScriptException(new JsString($"No graphics object with id '{name}'."));
        }
        scene.Order.Remove(node);
        control.InvalidateScene();
    }

    public void onFrame(JsValue handler)
    {
        Guard();
        if (handler.IsNull() || handler.IsUndefined())
        {
            hasFrame = false;
            control.SetAnimating(false);
            return;
        }
        if (!handler.IsObject() || handler.AsObject() is not Jint.Native.Function.Function)
        {
            throw new JavaScriptException(new JsString("onFrame requires a function."));
        }
        frameHandler = handler;
        hasFrame = true;
        control.SetAnimating(true);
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
            control.SetAnimating(false);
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

    static string RequireId(JsObject source)
    {
        if (!source.HasProperty("id") || !source.Get("id").IsString() || source.Get("id").AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("A graphics object requires a non-empty id."));
        }
        return source.Get("id").AsString();
    }

    static bool Present(JsObject source, string name)
    {
        return source.HasProperty(name) && !source.Get(name).IsUndefined();
    }

    static double? OptionalNumber(JsObject source, string name)
    {
        if (!Present(source, name)) return null;
        JsValue value = source.Get(name);
        if (!value.IsNumber() || !double.IsFinite(value.AsNumber()))
        {
            throw new JavaScriptException(new JsString($"{name} must be a finite number."));
        }
        return value.AsNumber();
    }

    static double NumberOr(JsObject source, string name, double fallback)
    {
        return OptionalNumber(source, name) ?? fallback;
    }

    static void Apply(JsObject source, string name, Action<double> write)
    {
        double? value = OptionalNumber(source, name);
        if (value != null) write(value.Value);
    }

    static string? ReadImage(JsObject source)
    {
        if (!Present(source, "image")) return null;
        JsValue value = source.Get("image");
        if (!value.IsString())
        {
            throw new JavaScriptException(new JsString("image must be a string."));
        }
        string text = value.AsString();
        if (text.Length == 0) return "";
        try
        {
            return SpriteImages.Load(text);
        }
        catch (JavaScriptException)
        {
            throw;
        }
        catch (FileNotFoundException error)
        {
            throw new JavaScriptException(new JsString(error.Message));
        }
        catch (InvalidDataException error)
        {
            throw new JavaScriptException(new JsString(error.Message));
        }
        catch (Exception)
        {
            throw new JavaScriptException(new JsString("image must be a JPEG, PNG, or GIF file."));
        }
    }

    static bool? OptionalBoolean(JsObject source, string name)
    {
        if (!Present(source, name)) return null;
        JsValue value = source.Get(name);
        if (!value.IsBoolean())
        {
            throw new JavaScriptException(new JsString($"{name} must be a boolean."));
        }
        return value.AsBoolean();
    }

    static double Positive(double? value, double fallback, string name)
    {
        double number = value ?? fallback;
        if (!(number > 0))
        {
            throw new JavaScriptException(new JsString($"{name} must be greater than 0."));
        }
        return number;
    }

    static float[] ColorOf(JsObject source, string fallback)
    {
        string text = fallback;
        if (Present(source, "color"))
        {
            JsValue value = source.Get("color");
            text = value.IsString() ? value.AsString() : "";
        }
        if (text.Length != 7 && text.Length != 9 || text.Length == 0 || text[0] != '#')
        {
            throw new JavaScriptException(new JsString("color must be #RRGGBB or #RRGGBBAA."));
        }
        for (int index = 1; index < text.Length; index++)
        {
            if (!Uri.IsHexDigit(text[index]))
            {
                throw new JavaScriptException(new JsString("color must be #RRGGBB or #RRGGBBAA."));
            }
        }
        int red = Convert.ToInt32(text.Substring(1, 2), 16);
        int green = Convert.ToInt32(text.Substring(3, 2), 16);
        int blue = Convert.ToInt32(text.Substring(5, 2), 16);
        int alpha = text.Length == 9 ? Convert.ToInt32(text.Substring(7, 2), 16) : 255;
        return new[] { red / 255f, green / 255f, blue / 255f, alpha / 255f };
    }
}

static class GraphicsSceneFile
{
    static readonly string[] ComponentFields =
    {
        "shape", "x", "y", "z", "width", "height", "depth", "rotation",
        "rotationX", "rotationY", "rotationZ", "anchorX", "anchorY", "color", "circle", "image"
    };

    static readonly string[] InstanceFields =
    {
        "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
        "width", "height", "depth", "color", "circle", "image"
    };

    static readonly string[] CameraFields = { "x", "y", "z", "targetX", "targetY", "targetZ", "fov" };

    internal static void Apply(GraphicsStage stage, string scenePath)
    {
        JsonElement root = ParseObject(ReadText(scenePath), "Scene", scenePath);
        var created = new List<string>();
        try
        {
            if (root.TryGetProperty("objects", out JsonElement objects))
            {
                if (objects.ValueKind != JsonValueKind.Array)
                {
                    throw new JavaScriptException(new JsString("Scene objects must be an array."));
                }
                var seen = new HashSet<string>();
                foreach (JsonElement instance in objects.EnumerateArray())
                {
                    if (instance.ValueKind != JsonValueKind.Object)
                    {
                        throw new JavaScriptException(new JsString("A scene object must be an object."));
                    }
                    string id = RequireText(instance, "id", "A scene object requires a non-empty id.");
                    if (!seen.Add(id))
                    {
                        throw new JavaScriptException(new JsString($"A graphics object with id '{id}' already exists."));
                    }
                    string component = RequireText(instance, "component", $"Scene object '{id}' requires a component.");
                    string componentPath = Resolve(scenePath, component);
                    JsonElement source = ParseObject(ReadText(componentPath), "Component", componentPath);
                    JsObject description = Merge(stage, source, instance, id, componentPath);
                    string kind = description.Get("kind").AsString();
                    if (kind == "sprite") stage.sprite(description);
                    else stage.mesh(description);
                    created.Add(id);
                }
            }
            if (root.TryGetProperty("camera", out JsonElement camera))
            {
                if (camera.ValueKind != JsonValueKind.Object)
                {
                    throw new JavaScriptException(new JsString("Scene camera must be an object."));
                }
                stage.camera(CopyObject(stage, camera, CameraFields));
            }
        }
        catch
        {
            foreach (string id in created) stage.remove(new JsString(id));
            throw;
        }
    }

    static JsObject Merge(GraphicsStage stage, JsonElement component, JsonElement instance, string id, string componentPath)
    {
        if (!component.TryGetProperty("kind", out JsonElement kindValue) ||
            kindValue.ValueKind != JsonValueKind.String ||
            (kindValue.GetString() != "sprite" && kindValue.GetString() != "mesh"))
        {
            throw new JavaScriptException(new JsString(
                $"Component '{componentPath}' kind must be \"sprite\" or \"mesh\"."));
        }
        var description = new JsObject(Engine(stage));
        description.Set("kind", kindValue.GetString());
        description.Set("id", id);
        CopyOnto(component, description, ComponentFields);
        CopyOnto(instance, description, InstanceFields);
        return description;
    }

    static JsObject CopyObject(GraphicsStage stage, JsonElement source, string[] names)
    {
        var description = new JsObject(Engine(stage));
        CopyOnto(source, description, names);
        return description;
    }

    static void CopyOnto(JsonElement source, JsObject target, string[] names)
    {
        foreach (string name in names)
        {
            if (!source.TryGetProperty(name, out JsonElement value)) continue;
            if (name is "color" or "image" or "shape")
            {
                if (value.ValueKind != JsonValueKind.String)
                {
                    throw new JavaScriptException(new JsString(
                        name == "color" ? "color must be #RRGGBB or #RRGGBBAA." : $"{name} must be a string."));
                }
                target.Set(name, value.GetString());
            }
            else if (name == "circle")
            {
                if (value.ValueKind is not (JsonValueKind.True or JsonValueKind.False))
                {
                    throw new JavaScriptException(new JsString("circle must be a boolean."));
                }
                target.Set(name, value.GetBoolean());
            }
            else
            {
                if (value.ValueKind != JsonValueKind.Number ||
                    !value.TryGetDouble(out double number) || !double.IsFinite(number))
                {
                    throw new JavaScriptException(new JsString($"{name} must be a finite number."));
                }
                target.Set(name, number);
            }
        }
    }

    static Engine Engine(GraphicsStage stage) => stage.Engine;

    static string RequireText(JsonElement source, string name, string message)
    {
        if (!source.TryGetProperty(name, out JsonElement value) ||
            value.ValueKind != JsonValueKind.String ||
            string.IsNullOrEmpty(value.GetString()))
        {
            throw new JavaScriptException(new JsString(message));
        }
        return value.GetString()!;
    }

    static string ReadText(string path)
    {
        try
        {
            return EmbeddedResources.ReadText(path);
        }
        catch (Exception error) when (error is FileNotFoundException or InvalidDataException)
        {
            throw new JavaScriptException(new JsString(error.Message));
        }
    }

    static string Resolve(string scenePath, string component)
    {
        try
        {
            return EmbeddedResources.Resolve(scenePath, component);
        }
        catch (InvalidDataException error)
        {
            throw new JavaScriptException(new JsString(error.Message));
        }
    }

    static JsonElement ParseObject(string text, string label, string path)
    {
        try
        {
            using JsonDocument document = JsonDocument.Parse(text);
            if (document.RootElement.ValueKind != JsonValueKind.Object)
            {
                throw new JavaScriptException(new JsString($"{label} file '{path}' must be an object."));
            }
            return document.RootElement.Clone();
        }
        catch (JsonException)
        {
            throw new JavaScriptException(new JsString($"{label} file '{path}' is not valid JSON."));
        }
        catch (JavaScriptException)
        {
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

    internal GraphicsControl(string id, GraphicsApi api, Color background, string? scene)
    {
        this.api = api;
        scenePath = string.IsNullOrEmpty(scene) ? null : scene;
        sceneLoaded = scenePath == null;
        Stage = new GraphicsStage(api, this);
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
            timer.Start();
            InvalidateScene();
        }
        else if (!failed)
        {
            timer.Stop();
        }
    }

    internal void InvalidateScene()
    {
        if (!animating) Draw();
    }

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
        else Draw();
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
        if (failed)
        {
            timer.Stop();
            return;
        }
        if (Stage.HasFrame && ClientSize.Width >= 1 && ClientSize.Height >= 1)
        {
            Stage.DeliverFrame(clock.Elapsed.TotalSeconds, ClientSize.Width, ClientSize.Height);
        }
        if (!failed && animating) Draw();
    }

    void ResizeDevice()
    {
        if (device == null || failed || !IsHandleCreated) return;
        if (!device.Resize(PhysicalWidth, PhysicalHeight))
        {
            Fail("Graphics is unavailable.");
            return;
        }
        Draw();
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
