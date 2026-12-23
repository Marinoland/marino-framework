using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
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

    public double time()
    {
        Guard();
        return world.Time;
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
                control.Report("JavaScript action failed: " + exception.Message);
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
            scriptEvent.Set("text", "");
            scriptEvent.Set("value", JsValue.Null);
            scriptEvent.Set("checked", JsValue.Null);
            scriptEvent.Set("from", -1);
            scriptEvent.Set("index", -1);
            scriptEvent.Set("place", "");
            api.Engine.Invoke(handler, scriptEvent);
        }
        catch (Exception exception)
        {
            control.Report("JavaScript action failed: " + exception.Message);
        }
    }

    internal void StepWorld(double dt)
    {
        if (world.Paused) return;
        try
        {
            world.BeginFrame(dt);
            world.Drain(InvokeCall);
            world.QueuePhase("update");
            world.Drain(InvokeCall);
            world.QueuePhase("lateUpdate");
            world.Drain(InvokeCall);
        }
        catch (Exception exception)
        {
            control.Report(exception.Message);
        }
        SyncFromWorld();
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
        scene.Nodes.Clear();
        scene.Order.Clear();
        foreach (VisualSnapshot visual in world.Visuals())
        {
            var node = new GraphicsNode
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
                Image = visual.Image ?? "",
            };
            scene.Nodes[visual.Id] = node;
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
                if (component.LateUpdate != null) result.Set("lateUpdate", component.LateUpdate);
                if (component.OnDestroy != null) result.Set("onDestroy", component.OnDestroy);
                break;
        }
        return result;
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
        if (Stage.IsPaused)
        {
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
