using System.Drawing;
using System.Linq.Expressions;
using System.Reflection;
using System.Runtime.InteropServices;
using Jint;
using Jint.Native;
using Marino.Windows;

internal static class Program
{
    [STAThread]
    static int Main(string[] args)
    {
        try
        {
            if (args.Length == 1 && args[0] == "--audio-device-test")
            {
                RunSilentAudioDevice();
                Console.WriteLine("Silent Windows audio output completed.");
                return 0;
            }
            if (args.Length == 1 && args[0] == "--render-test")
            {
                RunRenderTest();
                Console.WriteLine("Direct3D canvas depth and overlay readback passed.");
                return 0;
            }
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Assembly assembly = typeof(GraphicsApi).Assembly;
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, "ui/arena.scene" }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                var pool = stage.pool("ui/shot.component", 1);
                var shot = stage.acquire(pool, 480, 270, 0);
                stage.set("sparks", { x: 480, y: 270 });
                stage.emit("sparks", 3);
                var moved = stage.move2d("player", 10, 0);
                if (moved.x !== 490 || moved.y !== 270) throw new Error("move2d returned the wrong position");
                stage.release(shot);
                if (stage.acquire(pool, 400, 200, 0) !== shot) throw new Error("pool did not reuse the shot");
                """);
            typeof(GraphicsStage).GetMethod("StepWorld", BindingFlags.Instance | BindingFlags.NonPublic)!
                .Invoke(stage, new object[] { 0.04 });
            object scene = typeof(GraphicsStage).GetField("scene", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(stage)!;
            Type sceneType = scene.GetType();
            string projection = (string)sceneType.GetField("Projection", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(scene)!;
            var nodes = (System.Collections.IDictionary)sceneType
                .GetField("Nodes", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(scene)!;
            if (projection != "orthographic" || !nodes.Contains("player") || !nodes.Contains("sparks#particle0"))
                throw new InvalidOperationException("The live stage did not synchronize the camera, player and particles.");
            engine.Execute("stage.camera({ projection: 'orthographic', size: 135 });");
            double cameraSize = (double)sceneType.GetField("CameraSize", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(scene)!;
            if (cameraSize != 135)
                throw new InvalidOperationException("The live camera did not retain its orthographic size.");
            RunGame(assembly);
            RunControls(assembly);
            RunPhysicsQueries(assembly);
            RunDynamicPhysics(assembly);
            RunPhysics3d(assembly);
            RunFollowCamera(assembly);
            RunIk2(assembly);
            RunBlendedBones(assembly);
            RunTimelineAndParallax(assembly);
            RunSnapshot(assembly);
            RunNavigation(assembly);
            RunAudio(assembly);
            RunCanvas(assembly);
            RunWorldCanvas(assembly);
            RunCameraClip(assembly);
            RunCameraOwnership(assembly);
            RunTransformRotation(assembly);
            RunText(assembly);
            RunSpriteFrames(assembly);
            RunPrimitiveMeshes(assembly);
            Console.WriteLine("Live Windows stage passed scene, movement, pool, particle, control and gameplay checks.");
            return 0;
        }
        catch (Exception error)
        {
            Console.Error.WriteLine(error);
            return 1;
        }

        static void RunCameraClip(Assembly assembly)
        {
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic;
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType, flags, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.instantiate({id:"camera",z:20,components:[
                  {type:"camera",near:2,far:50,mask:2,projection:"orthographic",size:5}
                ]});
                stage.instantiate({id:"masked-sprite",layer:1,components:[{type:"sprite",space:"world"}]});
                var inspected = stage.components("camera","camera")[0];
                if (inspected.near !== 2 || inspected.far !== 50 || inspected.mask !== 2)
                  throw new Error("camera clipping fields were not exposed");
                stage.camera({near:4});
                var rejected = false;
                try { stage.camera({near:50,far:50}); } catch (_) { rejected = true; }
                if (!rejected) throw new Error("invalid camera range was accepted");
                rejected = false;
                try { stage.camera({near:3,mask:1.5}); } catch (_) { rejected = true; }
                if (!rejected) throw new Error("invalid camera mask was accepted");
                """);
            object scene = typeof(GraphicsStage).GetField("scene", flags)!.GetValue(stage)!;
            Type sceneType = scene.GetType();
            double Field(string name) => (double)sceneType.GetField(name, flags)!.GetValue(scene)!;
            if (Field("CameraZ") != 20 || Field("Near") != 4 || Field("Far") != 50)
                throw new InvalidOperationException("Partial or invalid camera update changed the active camera incorrectly.");
            var nodes = (System.Collections.IDictionary)sceneType.GetField("Nodes", flags)!.GetValue(scene)!;
            if (!nodes.Contains("masked-sprite"))
                throw new InvalidOperationException("Camera update failed to preserve the component mask.");
            if (!engine.Evaluate("stage.components('camera','camera')[0].near === 4").AsBoolean())
                throw new InvalidOperationException("Camera update did not modify the component.");
        }

        static void RunCameraOwnership(Assembly assembly)
        {
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic;
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType, flags, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.camera({x:1,y:0,z:10,targetX:1,targetY:0,targetZ:0});
                stage.instantiate({id:"rig",x:10,y:20,rotation:90,scaleX:2,scaleY:2,
                  components:[{type:"sprite",enabled:false}],children:[
                  {id:"eye",x:1,y:2,z:10,components:[{type:"camera",fov:35}]}
                ]});
                stage.instantiate({id:"second",z:15,components:[{type:"camera",fov:40}]});
                """);
            object scene = typeof(GraphicsStage).GetField("scene", flags)!.GetValue(stage)!;
            Type sceneType = scene.GetType();
            double Field(string name) => (double)sceneType.GetField(name, flags)!.GetValue(scene)!;
            void Expect(string name, double value)
            {
                if (Math.Abs(Field(name) - value) > 1e-8)
                    throw new InvalidOperationException($"Camera {name} did not reflect the live component: {Field(name)}.");
            }
            Expect("CameraX", 6); Expect("CameraY", 22); Expect("CameraZ", 10); Expect("Fov", 35);
            engine.Execute("""
                stage.camera({x:3,fov:60,near:2,far:40,mask:2});
                if (stage.node("eye").x !== 3 || stage.components("eye","camera")[0].fov !== 60 ||
                    stage.components("eye","camera")[0].near !== 2 ||
                    stage.components("eye","camera")[0].mask !== 2 ||
                    stage.components("second","camera")[0].fov !== 40)
                  throw new Error("stage.camera did not update only the first camera");
                var savedCamera = stage.capture();
                var failed = false;
                try { stage.camera({x:4,targetX:6,targetY:28,targetZ:10,fov:80}); } catch (_) { failed = true; }
                if (!failed || stage.node("eye").x !== 3 || stage.components("eye","camera")[0].fov !== 60)
                  throw new Error("invalid parented camera update was not atomic");
                """);
            Expect("CameraX", 6); Expect("CameraY", 26); Expect("Fov", 60);
            engine.Execute("stage.set('rig',{x:20});");
            Expect("CameraX", 16); Expect("CameraY", 26);
            engine.Execute("""
                stage.camera({x:5,fov:70});
                stage.apply(savedCamera);
                if (stage.node("eye").x !== 3 || stage.components("eye","camera")[0].fov !== 60)
                  throw new Error("camera snapshot did not restore the component");
                """);
            Expect("CameraX", 6); Expect("CameraY", 26); Expect("Fov", 60);
            engine.Execute("""
                stage.setComponentEnabled("eye",0,false);
                stage.camera({z:8,fov:75});
                if (stage.node("second").z !== 8 || stage.components("second","camera")[0].fov !== 75)
                  throw new Error("disabled camera did not yield to the next camera");
                stage.setComponentEnabled("eye",0,true);
                """);
            Expect("CameraX", 6); Expect("CameraY", 26); Expect("Fov", 60);
            engine.Execute("""
                stage.set("rig",{enabled:false});
                stage.setComponentEnabled("second",0,false);
                stage.instantiate({id:"rig3",x:3,rotationY:90,scaleZ:2,components:[
                  {type:"mesh",enabled:false}
                ],children:[{id:"eye3",x:1,z:5,components:[{type:"camera"}]}]});
                stage.set("eye3",{x:2});
                var target = stage.node("eye3");
                stage.set("eye3",{x:1});
                var invalid = false;
                try {
                  stage.camera({x:2,targetX:target.worldX,targetY:target.worldY,targetZ:target.worldZ});
                } catch (_) { invalid = true; }
                if (!invalid || stage.node("eye3").x !== 1)
                  throw new Error("parented 3D camera validation was not atomic");
                stage.camera({x:2,fov:55});
                """);
            Expect("CameraX", engine.Evaluate("stage.node('eye3').worldX").AsNumber());
            Expect("CameraY", engine.Evaluate("stage.node('eye3').worldY").AsNumber());
            Expect("CameraZ", engine.Evaluate("stage.node('eye3').worldZ").AsNumber());
            Expect("Fov", 55);
        }

        static void RunTransformRotation(Assembly assembly)
        {
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic;
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType, flags, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            engine.SetValue("stage", api.view(new JsString("stage")));
            engine.Execute("""
                stage.instantiate({id:"parent",x:5,y:6,rotation:45,scaleX:2,scaleY:3,
                  components:[{type:"sprite",enabled:false}]});
                stage.instantiate({id:"child",x:13,y:17,components:[{type:"sprite"}]});
                stage.set("child",{parent:"parent",keepWorld:true});
                var placed = stage.node("child");
                if (Math.abs(placed.worldX - 13) > 1e-8 || Math.abs(placed.worldY - 17) > 1e-8)
                  throw new Error("keepWorld did not preserve the position at 45 degrees");
                stage.set("child",{parent:"",keepWorld:true});
                placed = stage.node("child");
                if (Math.abs(placed.x - 13) > 1e-8 || Math.abs(placed.y - 17) > 1e-8)
                  throw new Error("detaching did not preserve the position");
                """);
        }

        static void RunRenderTest()
        {
            const BindingFlags flags = BindingFlags.Static | BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Assembly assembly = typeof(GraphicsApi).Assembly;
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", true)!;
            using var control = (System.Windows.Forms.Control)Activator.CreateInstance(controlType, flags, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            control.ClientSize = new Size(100, 100);
            using var window = new System.Windows.Forms.Control { ClientSize = new Size(100, 100) };
            Type rendererType = assembly.GetType("Marino.Windows.GraphicsDevice", true)!;
            using var renderer = (IDisposable?)rendererType.GetMethod("TryCreate", flags)!
                .Invoke(null, new object[] { window.Handle, 100, 100 })
                ?? throw new InvalidOperationException("Direct3D device creation failed.");
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.camera({x:0,y:0,z:10,targetX:0,targetY:0,targetZ:0,projection:"orthographic",size:5});
                var planeClicks = 0;
                stage.instantiate({id:"world-ui",x:-2,y:-2,components:[
                  {type:"canvas",mode:"world",size:{width:4,height:4}}
                ],children:[{id:"panel",components:[
                  {type:"rect",pivot:{x:0,y:1},width:4,height:4},
                  {type:"button",background:"#00ff00",click:{function:"planeClicks++;"}}
                ]}]});
                stage.instantiate({id:"cube",z:2,components:[
                  {type:"mesh",width:2,height:2,depth:1,color:"#ff0000"}
                ]});
                """);
            object scene = typeof(GraphicsStage).GetField("scene", flags)!.GetValue(stage)!;
            object device = rendererType.GetField("device", flags)!.GetValue(renderer)!;
            object context = rendererType.GetField("context", flags)!.GetValue(renderer)!;
            object swapChain = rendererType.GetField("swapChain", flags)!.GetValue(renderer)!;
            Type deviceType = assembly.GetType("Marino.Windows.ID3D11Device", true)!;
            Type contextType = assembly.GetType("Marino.Windows.ID3D11DeviceContext", true)!;
            Type swapType = assembly.GetType("Marino.Windows.IDXGISwapChain", true)!;
            Type descType = assembly.GetType("Marino.Windows.Texture2DDesc", true)!;
            object desc = Activator.CreateInstance(descType)!;
            void Set(string name, object value) => descType.GetField(name)!.SetValue(desc, value);
            Set("Width", 100u); Set("Height", 100u); Set("MipLevels", 1u); Set("ArraySize", 1u);
            Set("Format", 28); Set("SampleCount", 1u); Set("Usage", 3); Set("CpuAccessFlags", 0x20000u);
            object?[] textureArgs = { desc, IntPtr.Zero, null };
            if ((int)deviceType.GetMethod("CreateTexture2D")!.Invoke(device, textureArgs)! < 0)
                throw new InvalidOperationException("Could not create a Direct3D readback texture.");
            object texture = textureArgs[2]!;
            object?[] bufferArgs = { 0u, new Guid("6f15aaf2-d208-4e89-9ab4-489535d34f9c"), null };
            if ((int)swapType.GetMethod("GetBuffer")!.Invoke(swapChain, bufferArgs)! < 0)
                throw new InvalidOperationException("Could not get the Direct3D back buffer.");
            object buffer = bufferArgs[2]!;
            try
            {
                byte[] Pixel(int x, int y)
                {
                    if (!(bool)rendererType.GetMethod("DrawFrame", flags)!.Invoke(renderer, new object[] { scene, 100, 100, 1f })!)
                        throw new InvalidOperationException("Direct3D frame drawing failed.");
                    contextType.GetMethod("CopyResource")!.Invoke(context, new[] { texture, buffer });
                    object?[] mapArgs = { texture, 0u, 1, 0u, null };
                    if ((int)contextType.GetMethod("Map")!.Invoke(context, mapArgs)! < 0)
                        throw new InvalidOperationException("Could not map the Direct3D readback texture.");
                    try
                    {
                        object mapped = mapArgs[4]!;
                        IntPtr data = (IntPtr)mapped.GetType().GetField("Data")!.GetValue(mapped)!;
                        uint pitch = (uint)mapped.GetType().GetField("RowPitch")!.GetValue(mapped)!;
                        var pixel = new byte[4];
                        Marshal.Copy(IntPtr.Add(data, checked((int)(pitch * (uint)y + 4u * (uint)x))), pixel, 0, 4);
                        return pixel;
                    }
                    finally
                    {
                        contextType.GetMethod("Unmap")!.Invoke(context, new object[] { texture, 0u });
                    }
                }
                byte[] front = Pixel(50, 50), edge = Pixel(34, 50);
                if (!(front[0] > 30 && front[1] < 10 && edge[1] > 200 && edge[0] < 10))
                    throw new InvalidOperationException($"Front mesh or canvas depth failed: {string.Join(",", front)} / {string.Join(",", edge)}.");
                engine.Execute("""
                    stage.instantiate({id:"test-line",components:[
                      {type:"line",points:[{x:-2},{x:2},{x:2,y:2}],width:0.6,color:"#0000ff"}
                    ]});
                    """);
                byte[] ribbonEdge = Pixel(35, 50), ribbonHidden = Pixel(50, 50), ribbonJoin = Pixel(72, 52);
                if (!(ribbonEdge[2] > 200 && ribbonEdge[1] < 10 && ribbonHidden[0] > 30 && ribbonHidden[2] < 10 && ribbonJoin[2] > 200))
                    throw new InvalidOperationException($"Ribbon drawing or mesh occlusion failed: {string.Join(",", ribbonEdge)} / {string.Join(",", ribbonHidden)}.");
                engine.Execute("stage.remove('test-line');");
                engine.Execute("""
                    stage.instantiate({id:"test-trail",x:-2,components:[
                      {type:"trail",width:0.6,color:"#0000ff",time:1}
                    ]});
                    """);
                MethodInfo stepWorld = typeof(GraphicsStage).GetMethod("StepWorld", flags)!;
                stepWorld.Invoke(stage, new object[] { 0.05 });
                engine.Execute("stage.set('test-trail',{x:2});");
                stepWorld.Invoke(stage, new object[] { 0.05 });
                ribbonEdge = Pixel(35, 50); ribbonHidden = Pixel(50, 50);
                if (!(ribbonEdge[2] > 200 && ribbonEdge[1] < 10 && ribbonHidden[0] > 30 && ribbonHidden[2] < 10))
                    throw new InvalidOperationException($"Trail sampling or mesh occlusion failed: {string.Join(",", ribbonEdge)} / {string.Join(",", ribbonHidden)}.");
                if (!engine.Evaluate("stage.components('test-trail','trail')[0].length === 16").AsBoolean())
                    throw new InvalidOperationException("Trail component inspection failed.");
                engine.Execute("stage.remove('test-trail');");
                MethodInfo pointer = typeof(GraphicsStage).GetMethod("DeliverPointerWithId", flags)!;
                void Click(double x, double y)
                {
                    pointer.Invoke(stage, new object[] { "down", x, y, 1 });
                    pointer.Invoke(stage, new object[] { "up", x, y, 1 });
                }
                Click(50, 50);
                Click(34, 50);
                if (engine.Evaluate("planeClicks").AsNumber() != 1)
                    throw new InvalidOperationException("Widget input did not match mesh-occluded pixels.");
                FieldInfo resourceBytes = assembly.GetType("Marino.Windows.GraphicsMeshAssets", true)!
                    .GetField("ResourceBytes", flags)!;
                object? previousBytes = resourceBytes.GetValue(null);
                FieldInfo resourceText = assembly.GetType("Marino.Windows.GraphicsWorld", true)!
                    .GetField("ResourceText", flags)!;
                object? previousText = resourceText.GetValue(null);
                Type imageCacheType = assembly.GetType("Marino.Windows.SpriteImages", true)!;
                var imageCache = (System.Collections.IDictionary)imageCacheType.GetField("Cache", flags)!.GetValue(null)!;
                const string texturePath = "assets/mesh-material-check.png";
                bool hadTexture = imageCache.Contains(texturePath);
                object? previousTexture = imageCache[texturePath];
                try
                {
                    using var stream = new MemoryStream();
                    using (var writer = new BinaryWriter(stream, System.Text.Encoding.UTF8, leaveOpen: true))
                    {
                        writer.Write(new byte[] { (byte)'M', (byte)'M', (byte)'S', (byte)'H' });
                        writer.Write(1u); writer.Write(3u); writer.Write(3u); writer.Write(0u);
                        foreach (float value in new float[] { -2, -1, 0, 0, 0, 2, -1, 0, 0, 0, 0, 1, 0, 0, 0 })
                            writer.Write(value);
                        writer.Write((ushort)0); writer.Write((ushort)1); writer.Write((ushort)2);
                    }
                    byte[] cooked = stream.ToArray();
                    using var normalStream = new MemoryStream();
                    using (var writer = new BinaryWriter(normalStream, System.Text.Encoding.UTF8, leaveOpen: true))
                    {
                        writer.Write(new byte[] { (byte)'M', (byte)'M', (byte)'S', (byte)'H' });
                        writer.Write(1u); writer.Write(3u); writer.Write(3u); writer.Write(1u);
                        foreach ((float x, float y) in new[] { (-2f, -1f), (2f, -1f), (0f, 1f) })
                        {
                            writer.Write(x); writer.Write(y); writer.Write(0f);
                            writer.Write(1f); writer.Write(0f); writer.Write(-1f);
                            writer.Write(0f); writer.Write(0f);
                        }
                        writer.Write((ushort)0); writer.Write((ushort)1); writer.Write((ushort)2);
                    }
                    byte[] cookedNormals = normalStream.ToArray();
                    using var texturedStream = new MemoryStream();
                    using (var writer = new BinaryWriter(texturedStream, System.Text.Encoding.UTF8, leaveOpen: true))
                    {
                        writer.Write(new byte[] { (byte)'M', (byte)'M', (byte)'S', (byte)'H' });
                        writer.Write(1u); writer.Write(3u); writer.Write(3u); writer.Write(0u);
                        foreach ((float x, float y, float u, float v) in new[]
                            { (-2f, -1f, 0f, 0f), (2f, -1f, 1f, 0f), (0f, 1f, 0.5f, 1f) })
                        {
                            writer.Write(x); writer.Write(y); writer.Write(0f); writer.Write(u); writer.Write(v);
                        }
                        writer.Write((ushort)0); writer.Write((ushort)1); writer.Write((ushort)2);
                    }
                    byte[] cookedTexture = texturedStream.ToArray();
                    resourceBytes.SetValue(null, (Func<string, byte[]>)(path =>
                        path == "imported/triangle.gltf.mesh" ? cooked :
                        path == "imported/normals.gltf.mesh" ? cookedNormals :
                        path == "imported/textured.gltf.mesh" ? cookedTexture : throw new FileNotFoundException(path)));
                    resourceText.SetValue(null, (Func<string, string>)(path => path switch
                    {
                        "cutout.material.json" => """{"shader":"unlit","color":"#80ffffff","albedo":"assets/mesh-material-check.png","cutoff":0.5}""",
                        "lit.material.json" => """{"shader":"lit","color":"#80ffffff","albedo":"assets/mesh-material-check.png","cutoff":0.5}""",
                        "alpha-red.material.json" => """{"shader":"unlit","blend":"alpha","color":"#ff000080"}""",
                        "alpha-blue.material.json" => """{"shader":"unlit","blend":"alpha","color":"#0000ff80"}""",
                        "alpha-texture.material.json" => """{"shader":"unlit","blend":"alpha","color":"#ffffff80","albedo":"assets/mesh-material-check.png"}""",
                        "alpha-cutoff.material.json" => """{"shader":"unlit","blend":"alpha","color":"#ff000080","cutoff":0.4}""",
                        _ => throw new FileNotFoundException(path)
                    }));
                    Type materialImageType = assembly.GetType("Marino.Windows.SpriteImage", true)!;
                    object materialImage = Activator.CreateInstance(materialImageType, nonPublic: true)!;
                    materialImageType.GetField("Width", flags)!.SetValue(materialImage, 2);
                    materialImageType.GetField("Height", flags)!.SetValue(materialImage, 1);
                    materialImageType.GetField("Filter", flags)!.SetValue(materialImage, 0);
                    materialImageType.GetField("Rgba", flags)!.SetValue(materialImage,
                        new byte[] { 255, 0, 0, 255, 0, 0, 255, 0 });
                    imageCache[texturePath] = materialImage;
                    engine.Execute("""
                        stage.set("cube",{enabled:false});
                        stage.instantiate({id:"imported",z:2,components:[
                          {type:"mesh",mesh:"triangle.gltf",color:"#ff0000"}
                        ]});
                        if (stage.get("imported").mesh !== "triangle.gltf" ||
                            stage.components("imported","mesh")[0].mesh !== "triangle.gltf")
                          throw new Error("Imported mesh path inspection failed");
                        var meshSnapshot = stage.capture();
                        stage.set("imported",{mesh:""});
                        stage.apply(meshSnapshot);
                        """);
                    foreach (string projection in new[] { "orthographic", "perspective" })
                    {
                        engine.Execute($"stage.camera({{projection:'{projection}',fov:90,size:5}});");
                        foreach ((int x, int y) in new[] { (50, 50), (56, 55), (40, 42) })
                        {
                            byte[] sample = Pixel(x, y);
                            bool drawn = sample[0] > 30 && sample[1] < 10;
                            bool canvas = sample[1] > 200 && sample[0] < 10;
                            double before = engine.Evaluate("planeClicks").AsNumber();
                            Click(x + 0.5, y + 0.5);
                            bool accepted = engine.Evaluate("planeClicks").AsNumber() > before;
                            if ((!drawn && !canvas) || drawn != (x != 40) || drawn == accepted)
                                throw new InvalidOperationException($"{projection} imported mesh disagreed with pointer input at {x},{y}: {string.Join(",", sample)}.");
                        }
                    }
                    engine.Execute("stage.camera({projection:'orthographic',size:5}); stage.set('imported',{mesh:'',shape:'box'});");
                    byte[] primitivePixel = Pixel(56, 55);
                    engine.Execute("stage.set('imported',{mesh:'triangle.gltf'});");
                    byte[] restoredPixel = Pixel(56, 55);
                    if (!(primitivePixel[1] > 200 && restoredPixel[0] > 30 && restoredPixel[1] < 10))
                        throw new InvalidOperationException("Switching between a primitive and an imported mesh failed.");
                    engine.Execute("""
                        stage.set("imported",{x:0.2,y:0.1,rotationX:15,rotationY:20,rotationZ:12,
                          width:1.2,height:0.8,depth:1});
                        """);
                    int meshSamples = 0, canvasSamples = 0;
                    foreach (int y in new[] { 44, 48, 52, 56 })
                    foreach (int x in new[] { 44, 48, 52, 56 })
                    {
                        byte[] sample = Pixel(x, y);
                        bool drawn = sample[0] > 30 && sample[1] < 10;
                        bool canvas = sample[1] > 200 && sample[0] < 10;
                        double before = engine.Evaluate("planeClicks").AsNumber();
                        Click(x + 0.5, y + 0.5);
                        bool accepted = engine.Evaluate("planeClicks").AsNumber() > before;
                        if ((!drawn && !canvas) || drawn == accepted)
                            throw new InvalidOperationException($"Transformed imported mesh disagreed with pointer input at {x},{y}.");
                        if (drawn) meshSamples++; else canvasSamples++;
                    }
                    if (meshSamples == 0 || canvasSamples == 0)
                        throw new InvalidOperationException("Transformed mesh readback did not exercise both mesh and canvas.");
                    engine.Execute("""
                        stage.set("imported",{mesh:"normals.gltf",x:0,y:0,rotationX:0,rotationY:0,rotationZ:0,
                          width:0.5,height:1,depth:2});
                        """);
                    byte[] scaledNormal = Pixel(50, 50);
                    if (!(scaledNormal[0] > 95 && scaledNormal[1] < 10))
                        throw new InvalidOperationException($"Nonuniform scale distorted the imported mesh normal: {string.Join(",", scaledNormal)}.");
                    engine.Execute("""
                        stage.set("imported",{mesh:"textured.gltf",material:"cutout.material.json",
                          width:1,height:1,depth:1,color:"#ffffff"});
                        if (stage.components("imported","mesh")[0].material !== "cutout.material.json" ||
                            stage.get("imported").material !== "cutout.material.json")
                          throw new Error("Mesh material inspection failed");
                        var badMaterial = false;
                        try { stage.set("imported",{x:5,material:"missing.material.json"}); } catch (_) { badMaterial = true; }
                        if (!badMaterial || stage.node("imported").x !== 0 ||
                            stage.components("imported","mesh")[0].material !== "cutout.material.json")
                          throw new Error("Invalid material change was not atomic");
                        badMaterial = false;
                        try { stage.instantiate({id:"bad-material",components:[{type:"mesh",material:"missing.material.json"}]}); }
                        catch (_) { badMaterial = true; }
                        if (!badMaterial) throw new Error("Invalid material was accepted");
                        stage.instantiate({id:"bad-material",components:[{type:"mesh",enabled:false}]});
                        stage.remove("bad-material");
                        var materialSnapshot = stage.capture();
                        stage.set("imported",{material:""});
                        stage.apply(materialSnapshot);
                        """);
                    byte[] solidTexel = Pixel(46, 53), cutoutTexel = Pixel(54, 53);
                    double cutoutClicks = engine.Evaluate("planeClicks").AsNumber();
                    Click(46.5, 53.5);
                    Click(54.5, 53.5);
                    if (!(solidTexel[0] > 115 && solidTexel[0] < 140 && solidTexel[1] < 10 &&
                          cutoutTexel[1] > 200 && cutoutTexel[0] < 10) ||
                        engine.Evaluate("planeClicks").AsNumber() != cutoutClicks + 1)
                        throw new InvalidOperationException($"Textured material cutout disagreed with pointer input: {string.Join(",", solidTexel)} / {string.Join(",", cutoutTexel)}.");
                    engine.Execute("stage.set('imported',{material:'lit.material.json'});");
                    byte[] litTexel = Pixel(46, 53);
                    if (!(litTexel[0] > 30 && litTexel[0] < solidTexel[0] - 10))
                        throw new InvalidOperationException($"Lit and unlit materials rendered alike: {string.Join(",", litTexel)}.");
                    engine.Execute("stage.set('imported',{material:'cutout.material.json',color:'#ffffff00'});");
                    byte[] transparentTint = Pixel(46, 53);
                    cutoutClicks = engine.Evaluate("planeClicks").AsNumber();
                    Click(46.5, 53.5);
                    if (!(transparentTint[1] > 200 && engine.Evaluate("planeClicks").AsNumber() == cutoutClicks + 1))
                        throw new InvalidOperationException("Material cutout ignored mesh color alpha.");
                    engine.Execute("stage.set('imported',{color:'#ffffff'});");
                    materialImageType.GetField("Filter", flags)!.SetValue(materialImage, 0x14);
                    foreach (int x in new[] { 46, 48, 51, 53 })
                    {
                        byte[] sample = Pixel(x, 53);
                        bool visible = sample[0] > 30 && sample[1] < 10;
                        double before = engine.Evaluate("planeClicks").AsNumber();
                        Click(x + 0.5, 53.5);
                        bool accepted = engine.Evaluate("planeClicks").AsNumber() > before;
                        if (visible == accepted)
                            throw new InvalidOperationException($"Filtered cutout disagreed with pointer input at {x}: {string.Join(",", sample)}.");
                    }
                    materialImageType.GetField("Filter", flags)!.SetValue(materialImage, 0);
                    engine.Execute("stage.set('imported',{mesh:'',shape:'box',width:4,height:2,depth:0.5});");
                    byte[] primitiveSolid = Pixel(46, 53), primitiveCutout = Pixel(54, 53);
                    cutoutClicks = engine.Evaluate("planeClicks").AsNumber();
                    Click(46.5, 53.5); Click(54.5, 53.5);
                    if (!(primitiveSolid[0] > 115 && primitiveCutout[1] > 200) ||
                        engine.Evaluate("planeClicks").AsNumber() != cutoutClicks + 1)
                        throw new InvalidOperationException($"Primitive texture or cutoff failed: {string.Join(",", primitiveSolid)} / {string.Join(",", primitiveCutout)}.");
                    engine.Execute("""
                        stage.set("imported",{mesh:"triangle.gltf",material:"alpha-red.material.json",
                          width:1,height:1,depth:1,z:2});
                        """);
                    byte[] redOverCanvas = Pixel(50, 50);
                    double alphaClicks = engine.Evaluate("planeClicks").AsNumber();
                    Click(50.5, 50.5);
                    if (!(redOverCanvas[0] is > 115 and < 140 && redOverCanvas[1] is > 115 and < 140 &&
                          redOverCanvas[2] < 10) || engine.Evaluate("planeClicks").AsNumber() != alphaClicks)
                        throw new InvalidOperationException($"Transparent mesh in front of canvas failed: {string.Join(",", redOverCanvas)}.");
                    engine.Execute("stage.camera({projection:'perspective',fov:90});");
                    byte[] perspectiveAlpha = Pixel(50, 50);
                    Click(50.5, 50.5);
                    if (!(perspectiveAlpha[0] is > 115 and < 140 && perspectiveAlpha[1] is > 115 and < 140) ||
                        engine.Evaluate("planeClicks").AsNumber() != alphaClicks)
                        throw new InvalidOperationException("Perspective transparent mesh disagreed with world input.");
                    engine.Execute("stage.camera({projection:'orthographic',size:5,near:9,far:100});");
                    byte[] clippedAlpha = Pixel(50, 50);
                    Click(50.5, 50.5);
                    if (!(clippedAlpha[1] > 200 && clippedAlpha[0] < 10) ||
                        engine.Evaluate("planeClicks").AsNumber() != alphaClicks + 1)
                        throw new InvalidOperationException("Near-clipped transparent mesh remained visible or blocked input.");
                    engine.Execute("stage.camera({near:0.1,mask:1}); stage.set('imported',{layer:1});");
                    alphaClicks = engine.Evaluate("planeClicks").AsNumber();
                    byte[] maskedAlpha = Pixel(50, 50);
                    Click(50.5, 50.5);
                    if (!(maskedAlpha[1] > 200 && maskedAlpha[0] < 10) ||
                        engine.Evaluate("planeClicks").AsNumber() != alphaClicks + 1)
                        throw new InvalidOperationException("Masked transparent mesh remained visible or blocked input.");
                    engine.Execute("stage.camera({mask:4294967295}); stage.set('imported',{layer:0,color:'#ffffff00'});");
                    alphaClicks = engine.Evaluate("planeClicks").AsNumber();
                    byte[] zeroAlpha = Pixel(50, 50);
                    Click(50.5, 50.5);
                    if (!(zeroAlpha[1] > 200 && zeroAlpha[0] < 10) ||
                        engine.Evaluate("planeClicks").AsNumber() != alphaClicks + 1)
                        throw new InvalidOperationException("Zero-alpha mesh tint blocked world input.");
                    engine.Execute("stage.set('imported',{color:'#ffffff'});");
                    engine.Execute("stage.set('imported',{z:-2});");
                    byte[] behindCanvas = Pixel(50, 50);
                    alphaClicks = engine.Evaluate("planeClicks").AsNumber();
                    Click(50.5, 50.5);
                    if (!(behindCanvas[1] > 200 && behindCanvas[0] < 10) ||
                        engine.Evaluate("planeClicks").AsNumber() != alphaClicks + 1)
                        throw new InvalidOperationException("Transparent mesh behind the canvas covered it or blocked input.");
                    engine.Execute("stage.set('imported',{z:2,mesh:'textured.gltf',material:'alpha-texture.material.json'});");
                    byte[] alphaSolid = Pixel(46, 53), alphaClear = Pixel(54, 53);
                    alphaClicks = engine.Evaluate("planeClicks").AsNumber();
                    Click(46.5, 53.5); Click(54.5, 53.5);
                    if (!(alphaSolid[0] is > 115 and < 140 && alphaSolid[1] is > 115 and < 140 &&
                          alphaClear[0] < 10 && alphaClear[1] > 200) ||
                        engine.Evaluate("planeClicks").AsNumber() != alphaClicks + 1)
                        throw new InvalidOperationException($"Transparent texel input disagreed with pixels: {string.Join(",", alphaSolid)} / {string.Join(",", alphaClear)}.");
                    materialImageType.GetField("Filter", flags)!.SetValue(materialImage, 0x14);
                    byte[] filteredAlpha = Pixel(54, 53), filteredClear = Pixel(60, 55);
                    alphaClicks = engine.Evaluate("planeClicks").AsNumber();
                    Click(54.5, 53.5); Click(60.5, 55.5);
                    if (!(filteredAlpha[1] is > 200 and < 245 && filteredClear[1] > 245) ||
                        engine.Evaluate("planeClicks").AsNumber() != alphaClicks + 1)
                        throw new InvalidOperationException($"Filtered transparency disagreed with input: {string.Join(",", filteredAlpha)} / {string.Join(",", filteredClear)}.");
                    materialImageType.GetField("Filter", flags)!.SetValue(materialImage, 0);
                    engine.Execute("""
                        stage.set("imported",{mesh:"triangle.gltf",material:"alpha-red.material.json"});
                        stage.instantiate({id:"alpha-ui",x:-2,y:-2,z:1,components:[
                          {type:"canvas",mode:"world",size:{width:4,height:4}}
                        ],children:[{id:"alpha-panel",components:[
                          {type:"rect",pivot:{x:0,y:1},width:4,height:4},
                          {type:"button",background:"#0000ff80"}
                        ]}]});
                        """);
                    byte[] alphaBeforePlanes = Pixel(50, 50);
                    if (!(alphaBeforePlanes[0] is > 115 and < 140 && alphaBeforePlanes[1] is > 50 and < 75 &&
                          alphaBeforePlanes[2] is > 50 and < 75))
                        throw new InvalidOperationException($"Alpha mesh did not render in front of world planes: {string.Join(",", alphaBeforePlanes)}.");
                    engine.Execute("stage.set('imported',{z:0.5});");
                    byte[] alphaBetweenPlanes = Pixel(50, 50);
                    if (!(alphaBetweenPlanes[0] is > 50 and < 75 && alphaBetweenPlanes[1] is > 50 and < 75 &&
                          alphaBetweenPlanes[2] is > 115 and < 140))
                        throw new InvalidOperationException($"Alpha mesh did not render between world planes: {string.Join(",", alphaBetweenPlanes)}.");
                    engine.Execute("""
                        stage.set("imported",{z:2,width:4,height:2});
                        stage.instantiate({id:"early-overlay",x:50,y:50,components:[
                          {type:"sprite",width:80,height:80,color:"#0000ff",sortingLayer:-1}
                        ]});
                        """);
                    byte[] earlyOverlay = Pixel(25, 50);
                    if (!(earlyOverlay[2] > 200 && earlyOverlay[0] < 10 && earlyOverlay[1] < 10))
                        throw new InvalidOperationException($"Screen overlay lost priority over transparent mesh: {string.Join(",", earlyOverlay)}.");
                    engine.Execute("""
                        stage.remove("early-overlay"); stage.remove("alpha-ui");
                        stage.set("imported",{z:2,width:1,height:1});
                        stage.instantiate({id:"alpha-far",z:1,components:[
                          {type:"mesh",mesh:"triangle.gltf",material:"alpha-blue.material.json"}
                        ]});
                        """);
                    byte[] sortedAlpha = Pixel(50, 50);
                    if (!(sortedAlpha[0] is > 115 and < 140 && sortedAlpha[1] is > 50 and < 75 &&
                          sortedAlpha[2] is > 50 and < 75))
                        throw new InvalidOperationException($"Transparent meshes were not sorted back-to-front: {string.Join(",", sortedAlpha)}.");
                    engine.Execute("stage.set('world-ui',{enabled:false});");
                    byte[] alphaOnly = Pixel(50, 50);
                    if (!(alphaOnly[0] is > 115 and < 140 && alphaOnly[1] < 10 && alphaOnly[2] is > 50 and < 75))
                        throw new InvalidOperationException($"Transparent-only scene rendered incorrectly: {string.Join(",", alphaOnly)}.");
                    engine.Execute("stage.set('world-ui',{enabled:true});");
                    engine.Execute("stage.set('imported',{z:1}); stage.set('alpha-far',{z:2});");
                    byte[] reverseAlpha = Pixel(50, 50);
                    if (!(reverseAlpha[0] is > 50 and < 75 && reverseAlpha[1] is > 50 and < 75 &&
                          reverseAlpha[2] is > 115 and < 140))
                        throw new InvalidOperationException($"Transparent mesh sorting did not follow motion: {string.Join(",", reverseAlpha)}.");
                    engine.Execute("stage.set('imported',{z:2});");
                    byte[] tiedAlpha = Pixel(50, 50);
                    if (!(tiedAlpha[0] is > 50 and < 75 && tiedAlpha[2] is > 115 and < 140))
                        throw new InvalidOperationException($"Equal-depth alpha order was not stable: {string.Join(",", tiedAlpha)}.");
                    engine.Execute("stage.set('alpha-far',{z:1}); stage.set('imported',{material:'alpha-cutoff.material.json'});");
                    byte[] opaqueCutoff = Pixel(50, 50);
                    if (!(opaqueCutoff[0] > 240 && opaqueCutoff[1] < 10 && opaqueCutoff[2] < 10))
                        throw new InvalidOperationException($"Alpha cutoff did not retain opaque depth writes: {string.Join(",", opaqueCutoff)}.");
                    engine.Execute("""
                        stage.set("imported",{material:"alpha-red.material.json"});
                        stage.set("cube",{enabled:true,z:3});
                        """);
                    byte[] opaqueFront = Pixel(50, 50);
                    if (!(opaqueFront[0] > 30 && opaqueFront[1] < 10 && opaqueFront[2] < 10))
                        throw new InvalidOperationException($"Opaque mesh did not occlude transparency: {string.Join(",", opaqueFront)}.");
                    engine.Execute("""
                        stage.set("cube",{enabled:false,z:2});
                        stage.instantiate({id:"alpha-overlay",x:50,y:50,components:[
                          {type:"sprite",width:8,height:8,color:"#0000ff"}
                        ]});
                        """);
                    byte[] alphaOverlay = Pixel(50, 50);
                    if (!(alphaOverlay[2] > 200 && alphaOverlay[0] < 10 && alphaOverlay[1] < 10))
                        throw new InvalidOperationException("Screen overlay did not draw over transparent meshes.");
                    engine.Execute("""
                        stage.remove("alpha-overlay"); stage.remove("alpha-far");
                        stage.remove("imported"); stage.set("cube",{enabled:true});
                        stage.camera({projection:"orthographic",size:5});
                        """);
                }
                finally
                {
                    resourceBytes.SetValue(null, previousBytes);
                    resourceText.SetValue(null, previousText);
                    if (hadTexture) imageCache[texturePath] = previousTexture;
                    else imageCache.Remove(texturePath);
                }
                engine.Execute("stage.set('panel',{layer:1}); stage.set('cube',{layer:2}); stage.camera({mask:2});");
                byte[] maskedMesh = Pixel(50, 50);
                double maskClicks = engine.Evaluate("planeClicks").AsNumber();
                Click(50, 50);
                if (!(maskedMesh[1] > 200 && maskedMesh[0] < 10) ||
                    engine.Evaluate("planeClicks").AsNumber() != maskClicks + 1)
                    throw new InvalidOperationException("Masked mesh still rendered or occluded the world button.");
                engine.Execute("stage.camera({mask:4});");
                byte[] maskedCanvas = Pixel(50, 50);
                maskClicks = engine.Evaluate("planeClicks").AsNumber();
                Click(50, 50);
                if (!(maskedCanvas[0] > 30 && maskedCanvas[1] < 10) ||
                    engine.Evaluate("planeClicks").AsNumber() != maskClicks)
                    throw new InvalidOperationException("Masked world button still rendered or accepted input.");
                engine.Execute("""
                    stage.camera({mask:0});
                    stage.instantiate({id:"mask-overlay",x:50,y:50,layer:31,components:[
                      {type:"sprite",width:8,height:8,color:"#0000ff"}
                    ]});
                    """);
                byte[] maskOverlay = Pixel(50, 50);
                if (!(maskOverlay[2] > 200 && maskOverlay[0] < 10))
                    throw new InvalidOperationException("Camera mask hid a screen-space sprite.");
                engine.Execute("""
                    stage.remove("mask-overlay"); stage.set("panel",{layer:0}); stage.set("cube",{layer:0});
                    stage.camera({mask:4294967295});
                    """);
                foreach (string projection in new[] { "orthographic", "perspective" })
                {
                    engine.Execute($"stage.camera({{projection:'{projection}',fov:90,size:5,near:8,far:12}});");
                    byte[] clippedMesh = Pixel(50, 50);
                    double before = engine.Evaluate("planeClicks").AsNumber();
                    Click(50, 50);
                    if (!(clippedMesh[1] > 200 && clippedMesh[0] < 10) ||
                        engine.Evaluate("planeClicks").AsNumber() != before + 1)
                        throw new InvalidOperationException($"{projection} near clipping disagreed with mesh occlusion.");
                    engine.Execute("stage.set('cube',{enabled:false}); stage.camera({near:0.1,far:9});");
                    byte[] clippedCanvas = Pixel(50, 50);
                    before = engine.Evaluate("planeClicks").AsNumber();
                    Click(50, 50);
                    if (clippedCanvas[1] > 200 || engine.Evaluate("planeClicks").AsNumber() != before)
                        throw new InvalidOperationException($"{projection} far clipping disagreed with canvas input.");
                    engine.Execute("stage.camera({near:10.5,far:12});");
                    clippedCanvas = Pixel(50, 50);
                    Click(50, 50);
                    if (clippedCanvas[1] > 200 || engine.Evaluate("planeClicks").AsNumber() != before)
                        throw new InvalidOperationException($"{projection} near clipping disagreed with canvas input.");
                    engine.Execute("""
                        stage.camera({near:0.1,far:11});
                        stage.set("world-ui",{enabled:false});
                        stage.instantiate({id:"world-sprite",components:[
                          {type:"sprite",space:"world",width:1,height:1,color:"#00ff00"}
                        ]});
                        """);
                    byte[] visibleSprite = Pixel(50, 50);
                    engine.Execute("stage.camera({far:9});");
                    byte[] clippedSprite = Pixel(50, 50);
                    if (visibleSprite[1] < 200 || clippedSprite[1] > 200)
                        throw new InvalidOperationException($"{projection} sprite clipping failed.");
                    engine.Execute("""
                        stage.remove("world-sprite"); stage.set("world-ui",{enabled:true});
                        stage.set("cube",{enabled:true}); stage.camera({near:0.1,far:100});
                        """);
                }
                foreach (string shape in new[] { "sphere", "capsule", "cylinder", "plane", "quad" })
                {
                    double rotation = shape is "plane" or "quad" ? 90 : 0;
                    engine.Execute($"stage.set('cube',{{shape:'{shape}',rotationX:{rotation}}});");
                    byte[] center = Pixel(50, 50);
                    double before = engine.Evaluate("planeClicks").AsNumber();
                    Click(50, 50);
                    bool drawn = center[0] > 30 && center[1] < 10;
                    bool accepted = engine.Evaluate("planeClicks").AsNumber() > before;
                    if (drawn == accepted)
                        throw new InvalidOperationException($"{shape} pointer hit disagreed with GPU depth: {string.Join(",", center)}.");
                }
                foreach (string projection in new[] { "orthographic", "perspective" })
                {
                    engine.Execute($"stage.camera({{projection:'{projection}',fov:90,size:5}});");
                    foreach (string shape in new[] { "box", "sphere", "capsule", "cylinder", "plane", "quad" })
                    {
                        engine.Execute($"stage.set('cube',{{shape:'{shape}',x:0.25,y:0.15,z:2," +
                            "width:2.7,height:1.9,depth:1.1,rotationX:60,rotationY:30,rotationZ:20});");
                        foreach (int y in new[] { 44, 48, 52, 56 })
                        foreach (int x in new[] { 44, 48, 52, 56 })
                        {
                            byte[] sample = Pixel(x, y);
                            bool meshDrawn = sample[0] > 30 && sample[1] < 10;
                            bool canvasDrawn = sample[1] > 200 && sample[0] < 10;
                            if (!meshDrawn && !canvasDrawn)
                                throw new InvalidOperationException($"Unexpected GPU sample for {shape}: {string.Join(",", sample)}.");
                            double before = engine.Evaluate("planeClicks").AsNumber();
                            Click(x + 0.5, y + 0.5);
                            bool accepted = engine.Evaluate("planeClicks").AsNumber() > before;
                            if (meshDrawn == accepted)
                                throw new InvalidOperationException($"{projection} {shape} input disagreed with GPU at {x},{y}.");
                        }
                    }
                }
                engine.Execute("""
                    stage.camera({projection:"orthographic",size:5});
                    stage.set("cube",{shape:"box",x:0,y:0,z:2,width:2,height:2,depth:1,
                      rotationX:0,rotationY:0,rotationZ:0});
                    """);
                engine.Execute("stage.set('cube',{z:10,width:4,height:4,depth:4});");
                byte[] inside = Pixel(50, 50);
                double insideClicks = engine.Evaluate("planeClicks").AsNumber();
                Click(50, 50);
                if (!(inside[1] > 200 && inside[0] < 10) ||
                    engine.Evaluate("planeClicks").AsNumber() != insideClicks + 1)
                    throw new InvalidOperationException("Back-face culling did not match pointer input from inside a mesh.");
                engine.Execute("stage.set('cube',{width:2,height:2,depth:1});");
                engine.Execute("stage.set('cube',{z:-2});");
                byte[] behind = Pixel(50, 50);
                if (!(behind[1] > 200 && behind[0] < 10))
                    throw new InvalidOperationException($"Canvas did not draw in front of the mesh: {string.Join(",", behind)}.");
                engine.Execute("stage.set('cube',{z:-10}); stage.set('panel',{rotationY:60});");
                byte[] tilted = Pixel(40, 50), outsideTilt = Pixel(60, 50);
                double tiltedClicks = engine.Evaluate("planeClicks").AsNumber();
                Click(40.5, 50.5);
                Click(60.5, 50.5);
                if (!(tilted[1] > 200 && tilted[0] < 10) ||
                    (outsideTilt[1] > 200 && outsideTilt[0] < 10) ||
                    engine.Evaluate("planeClicks").AsNumber() != tiltedClicks + 1)
                    throw new InvalidOperationException("Child 3D tilt did not match rendered pixels and pointer input.");
                engine.Execute("stage.set('panel',{rotationY:0}); stage.set('cube',{z:-2});");
                engine.Execute("""
                    stage.set("world-ui",{enabled:false}); stage.set("cube",{enabled:false});
                    stage.instantiate({id:"nested-ui",x:-1,y:-1,components:[
                      {type:"canvas",mode:"world",size:{width:2,height:2}}
                    ],children:[{id:"nested-parent",rotationY:60,components:[
                      {type:"rect",pivot:{x:0,y:1},width:2,height:2}
                    ],children:[{id:"nested-button",components:[
                      {type:"rect",pivot:{x:0,y:1},left:1,width:1,height:1},
                      {type:"button",background:"#00ff00",click:{function:"planeClicks++;"}}
                    ]}]}]});
                    """);
                byte[] nested = Pixel(47, 55), outsideNested = Pixel(55, 55);
                double nestedClicks = engine.Evaluate("planeClicks").AsNumber();
                Click(47.5, 55.5);
                Click(55.5, 55.5);
                if (!(nested[1] > 200 && nested[0] < 10) ||
                    (outsideNested[1] > 200 && outsideNested[0] < 10) ||
                    engine.Evaluate("planeClicks").AsNumber() != nestedClicks + 1)
                    throw new InvalidOperationException("Nested 3D transforms did not match rendered pixels and pointer input.");
                engine.Execute("""
                    stage.remove("nested-ui");
                    stage.set("world-ui",{enabled:true}); stage.set("cube",{enabled:true});
                    """);
                engine.Execute("""
                    stage.instantiate({id:"back-ui",x:-2,y:-2,z:-1,components:[
                      {type:"canvas",mode:"world",size:{width:4,height:4}}
                    ],children:[{id:"back-panel",components:[
                      {type:"rect",pivot:{x:0,y:1},width:4,height:4},
                      {type:"button",background:"#0000ff"}
                    ]}]});
                    """);
                byte[] sorted = Pixel(50, 50);
                if (!(sorted[2] > 200 && sorted[0] < 10 && sorted[1] < 10))
                    throw new InvalidOperationException($"Canvas ordering or depth writes failed: {string.Join(",", sorted)}.");
                engine.Execute("stage.remove('back-ui');");
                engine.Execute("""
                    stage.instantiate({id:"overlay",x:50,y:50,components:[
                      {type:"sprite",width:8,height:8,color:"#0000ff"}
                    ]});
                    """);
                byte[] overlay = Pixel(50, 50);
                if (!(overlay[2] > 200 && overlay[0] < 10 && overlay[1] < 10))
                    throw new InvalidOperationException($"Overlay did not draw over the canvas: {string.Join(",", overlay)}.");
                Type imageType = assembly.GetType("Marino.Windows.SpriteImage", true)!;
                object image = Activator.CreateInstance(imageType, nonPublic: true)!;
                imageType.GetField("Width", flags)!.SetValue(image, 2);
                imageType.GetField("Height", flags)!.SetValue(image, 1);
                imageType.GetField("Filter", flags)!.SetValue(image, 0);
                imageType.GetField("Rgba", flags)!.SetValue(image, new byte[] { 255, 255, 0, 255, 255, 0, 255, 255 });
                Type imagesType = assembly.GetType("Marino.Windows.SpriteImages", true)!;
                var cache = (System.Collections.IDictionary)imagesType.GetField("Cache", flags)!.GetValue(null)!;
                cache["ui/render-check.png"] = image;
                engine.Execute("""
                    stage.remove("overlay");
                    stage.instantiate({id:"texture",x:50,y:50,components:[
                      {type:"sprite",width:20,height:10,image:"ui/render-check.png"}
                    ]});
                    """);
                byte[] left = Pixel(45, 50), right = Pixel(55, 50);
                if (!(left[0] > 200 && left[1] > 200 && left[2] < 10 &&
                      right[0] > 200 && right[1] < 10 && right[2] > 200))
                    throw new InvalidOperationException($"Sprite texture or UV sampling failed: {string.Join(",", left)} / {string.Join(",", right)}.");
                engine.Execute("""
                    stage.remove("texture");
                    stage.camera({projection:"perspective",fov:90});
                    stage.set("cube",{z:2});
                    """);
                front = Pixel(50, 50);
                edge = Pixel(42, 50);
                if (!(front[0] > 30 && front[1] < 10 && edge[1] > 200 && edge[0] < 10))
                    throw new InvalidOperationException($"Perspective depth failed: {string.Join(",", front)} / {string.Join(",", edge)}.");
                engine.Execute("stage.set('cube',{z:-2});");
                behind = Pixel(50, 50);
                if (!(behind[1] > 200 && behind[0] < 10))
                    throw new InvalidOperationException($"Perspective canvas did not draw in front: {string.Join(",", behind)}.");
                engine.Execute("stage.set('cube',{z:9.84,width:0.1,height:0.1,depth:0.04});");
                front = Pixel(50, 50);
                if (!(front[0] > 30 && front[1] < 10))
                    throw new InvalidOperationException($"Near-plane mesh was clipped: {string.Join(",", front)}.");
                engine.Execute("""
                    stage.set("cube",{enabled:false});
                    stage.instantiate({id:"live-eye",z:10,components:[
                      {type:"camera",projection:"orthographic",size:5}
                    ]});
                    stage.camera({projection:"orthographic",size:5});
                    """);
                byte[] originalEye = Pixel(33, 50);
                double eyeClicks = engine.Evaluate("planeClicks").AsNumber();
                Click(33.5, 50.5);
                engine.Execute("stage.set('live-eye',{x:10});");
                byte[] movedEye = Pixel(33, 50);
                Click(33.5, 50.5);
                if (!(originalEye[1] > 200 && movedEye[1] < 10) ||
                    engine.Evaluate("planeClicks").AsNumber() != eyeClicks + 1)
                    throw new InvalidOperationException("Camera component movement did not update rendered pixels and pointer projection.");
                engine.Execute("""
                    stage.set("world-ui",{enabled:false});
                    stage.instantiate({id:"rotation-root",x:50,y:50,rotation:90,
                      components:[{type:"sprite",enabled:false}],children:[
                      {id:"rotated-sprite",x:10,y:15,components:[
                        {type:"sprite",width:4,height:4,color:"#0000ff"}
                      ]}
                    ]});
                    """);
                byte[] rotated = Pixel(35, 60), oldPosition = Pixel(65, 60);
                if (!(rotated[2] > 200 && oldPosition[2] < 100))
                    throw new InvalidOperationException("Rotated child did not render at its clockwise parent position.");
            }
            finally
            {
                Marshal.ReleaseComObject(buffer);
                Marshal.ReleaseComObject(texture);
            }
            if (!(bool)rendererType.GetMethod("Resize", flags)!.Invoke(renderer, new object[] { 80, 60 })! ||
                !(bool)rendererType.GetMethod("DrawFrame", flags)!.Invoke(renderer, new object[] { scene, 80, 60, 1f })!)
                throw new InvalidOperationException("Direct3D resize or redraw failed.");
            rendererType.GetMethod("Render", flags)!.Invoke(renderer, new object[] { scene, 80, 60, 1f });
        }

        static void RunSilentAudioDevice()
        {
            Assembly assembly = typeof(GraphicsApi).Assembly;
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
            Type mixerType = assembly.GetType("Marino.Windows.SoundMixer", throwOnError: true)!;
            Type clipType = assembly.GetType("Marino.Windows.SoundClip", throwOnError: true)!;
            Type outputType = assembly.GetType("Marino.Windows.SoundOutput", throwOnError: true)!;
            object mixer = Activator.CreateInstance(mixerType, flags, null, Array.Empty<object>(), null)!;
            object clip = Activator.CreateInstance(clipType, flags, null, new object[] { new float[4410], 44100, 1 }, null)!;
            mixerType.GetMethod("PlayLegacy", flags)!.Invoke(mixer, new[] { clip });
            object output = Activator.CreateInstance(outputType, flags, null, new[] { mixer }, null)!;
            FieldInfo running = outputType.GetField("running", flags)!;
            FieldInfo warned = outputType.GetField("warned", flags)!;
            outputType.GetMethod("Start", flags)!.Invoke(output, null);
            if (!SpinWait.SpinUntil(() => !(bool)running.GetValue(output)!, 5000) || (bool)warned.GetValue(output)!)
                throw new InvalidOperationException("The Windows audio device did not complete silent playback.");
        }

        static void RunGame(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, "ui/arena.scene" }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                var hudText = "";
                var dom = { setText: function(id, value) { if (id === "hud") hudText = value; } };
                var api = {
                  graphics: { view: function() { return stage; } },
                  file: { storage: {
                    read: function() { return { then: function(ok, fail) { fail(); } }; },
                    write: function() { return { then: function(ok) { ok(); } }; }
                  } },
                  input: {
                    pressed: function() { return false; },
                    action: function(name) {
                      if (name === "move" || name === "aim") return { x: 1, y: 0, value: 1 };
                      return { x: 0, y: 0, value: name === "fire" ? 1 : 0 };
                    }

                  },
                  sound: { play: function() {} },
                  onReady: function(callback) { callback(); }
                };
                """);
            Type resources = assembly.GetType("Marino.Windows.EmbeddedResources", throwOnError: true)!;
            string game = (string)resources.GetMethod("ReadText", BindingFlags.Static | BindingFlags.NonPublic)!
                .Invoke(null, new object[] { "ui/game.js" })!;
            engine.Execute(game);
            MethodInfo stepWorld = typeof(GraphicsStage).GetMethod("StepWorld", BindingFlags.Instance | BindingFlags.NonPublic)!;
            JsValue handler = (JsValue)typeof(GraphicsStage).GetField("frameHandler", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(stage)!;
            for (int tick = 0; tick < 40; tick++)
            {
                stepWorld.Invoke(stage, new object[] { 0.05 });
                var frame = new JsObject(engine);
                frame.Set("time", tick * 0.05);
                frame.Set("width", 960);
                frame.Set("height", 540);
                engine.Invoke(handler, frame);
            }
            string hud = engine.Evaluate("hudText").AsString();
            double playerX = engine.Evaluate("stage.node('player').x").AsNumber();
            if (!hud.StartsWith("WAVE 1", StringComparison.Ordinal) || playerX <= 480)
                throw new InvalidOperationException($"Game loop did not advance: {hud}, player x={playerX}.");
            if (engine.Evaluate("stage.find('enemy-1')").AsString() != "enemy-1")
                throw new InvalidOperationException("The game did not spawn an enemy.");
        }

        static void RunCanvas(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (System.Windows.Forms.Control)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            control.ClientSize = new Size(400, 200);
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                var uiEvents = [];
                var forwarded = 0;
                stage.onPointer(function() { forwarded++; });
                stage.instantiate({id:"canvas",components:[{type:"canvas"}],children:[
                  {id:"panel",components:[
                    {type:"rect",anchorMax:{x:1,y:1},left:10,right:20,top:5,bottom:15},
                    {type:"sprite"},{type:"slider",change:{function:"uiEvents.push(event.value);"}}
                  ]},
                  {id:"toggle",components:[
                    {type:"rect",pivot:{x:0,y:0},width:50,height:20},
                    {type:"toggle",blocks:false,change:{function:"uiEvents.push(event.value);"}}
                  ]},
                  {id:"auto-slider",components:[
                    {type:"rect",pivot:{x:0,y:0},left:200,bottom:-30,width:100,height:20},
                    {type:"slider"}
                  ]}
                ]});
                if (stage.components("canvas","canvas")[0].mode !== "overlay" ||
                    stage.components("panel","rect")[0].anchorMax.x !== 1)
                  throw new Error("Canvas component inspection failed");
                var canvasSnapshot = stage.capture();
                stage.apply(canvasSnapshot);
                """);
            object scene = typeof(GraphicsStage).GetField("scene", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(stage)!;
            void Check(double width, double height)
            {
                var nodes = (System.Collections.IDictionary)scene.GetType().GetField("Nodes", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(scene)!;
                object panel = nodes["panel"]!;
                Type type = panel.GetType();
                double w = (double)type.GetField("Width", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(panel)!;
                double h = (double)type.GetField("Height", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(panel)!;
                if (w != width || h != height) throw new InvalidOperationException($"Canvas resize failed: {w} x {h}.");
            }
            Check(370, 180);
            var initialNodes = (System.Collections.IDictionary)scene.GetType().GetField("Nodes", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(scene)!;
            if (!initialNodes.Contains("toggle#widget-background") || initialNodes.Contains("toggle#widget-check") ||
                !initialNodes.Contains("auto-slider#widget-track") || initialNodes.Contains("panel#widget-track"))
                throw new InvalidOperationException("Default or custom widget visuals were not synchronized.");
            control.ClientSize = new Size(600, 300);
            Check(570, 280);
            MethodInfo pointer = typeof(GraphicsStage).GetMethod("DeliverPointerWithId", BindingFlags.Instance | BindingFlags.NonPublic)!;
            pointer.Invoke(stage, new object[] { "down", 295.0, 100.0, 1 });
            pointer.Invoke(stage, new object[] { "move", 580.0, 100.0, 1 });
            pointer.Invoke(stage, new object[] { "up", 580.0, 100.0, 1 });
            pointer.Invoke(stage, new object[] { "down", 20.0, 10.0, 2 });
            pointer.Invoke(stage, new object[] { "up", 20.0, 10.0, 2 });
            pointer.Invoke(stage, new object[] { "down", 250.0, 40.0, 3 });
            pointer.Invoke(stage, new object[] { "up", 250.0, 40.0, 3 });
            if (!initialNodes.Contains("toggle#widget-check") || !initialNodes.Contains("auto-slider#widget-fill"))
                throw new InvalidOperationException("Widget visuals did not update after pointer input.");
            object fill = initialNodes["auto-slider#widget-fill"]!;
            if ((double)fill.GetType().GetField("Width", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(fill)! != 50)
                throw new InvalidOperationException("The slider fill did not follow its value.");
            if (!engine.Evaluate("uiEvents.join() === '0.5,1,true' && forwarded === 2 && " +
                "stage.components('panel','slider')[0].value === 1 && stage.components('toggle','toggle')[0].checked").AsBoolean())
                throw new InvalidOperationException("Widget actions or nonblocking pointer forwarding failed.");
        }

        static void RunWorldCanvas(Assembly assembly)
        {
            const BindingFlags flags = BindingFlags.Static | BindingFlags.Instance | BindingFlags.NonPublic;
            Type device = assembly.GetType("Marino.Windows.GraphicsDevice", throwOnError: true)!;
            string source = (string)device.GetField("SpriteVertexShader", flags)!.GetRawConstantValue()!;
            object?[] compileArgs = { source, "vs_4_0", null };
            if (!(bool)device.GetMethod("Compile", flags)!.Invoke(null, compileArgs)!)
                throw new InvalidOperationException("The world-canvas vertex shader did not compile.");

            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (System.Windows.Forms.Control)Activator.CreateInstance(controlType, flags, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            control.ClientSize = new Size(200, 200);
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.camera({x:0,y:0,z:10,targetX:0,targetY:0,targetZ:0,projection:"orthographic",size:5});
                var planeEvents = 0;
                stage.instantiate({id:"world-ui",x:-0.5,y:-1,rotationY:60,components:[
                  {type:"canvas",mode:"world",size:{width:2,height:2}}
                ],children:[{id:"plane-button",components:[
                  {type:"rect",pivot:{x:0,y:1},width:2,height:2},
                  {type:"button",click:{function:"planeEvents++;"}}
                ]}]});
                """);
            object scene = typeof(GraphicsStage).GetField("scene", flags)!.GetValue(stage)!;
            var nodes = (System.Collections.IDictionary)scene.GetType().GetField("Nodes", flags)!.GetValue(scene)!;
            object button = nodes["plane-button#widget-background"]!;
            Type type = button.GetType();
            if (!(bool)type.GetField("Plane", flags)!.GetValue(button)! ||
                Math.Abs((double)type.GetField("RightX", flags)!.GetValue(button)! - 1) > 1e-8 ||
                Math.Abs((double)type.GetField("RightZ", flags)!.GetValue(button)! + Math.Sqrt(3)) > 1e-8)
                throw new InvalidOperationException("World canvas plane geometry did not reach the renderer.");
            MethodInfo pointer = typeof(GraphicsStage).GetMethod("DeliverPointerWithId", flags)!;
            pointer.Invoke(stage, new object[] { "down", 100.0, 100.0, 1 });
            pointer.Invoke(stage, new object[] { "up", 100.0, 100.0, 1 });
            if (engine.Evaluate("planeEvents").AsNumber() != 1)
                throw new InvalidOperationException("World canvas pointer input did not reach the button.");
        }

        static void RunText(Assembly assembly)
        {
            Type resources = assembly.GetType("Marino.Windows.EmbeddedResourceData", throwOnError: true)!;
            const BindingFlags flags = BindingFlags.Static | BindingFlags.Instance | BindingFlags.NonPublic;
            var files = (Dictionary<string, byte[]>)resources.GetField("Files", flags)!.GetValue(null)!;
            var key = (byte[])resources.GetField("Key", flags)!.GetValue(null)!;
            const string metadata = "imported/ui/stage-font.ttf.json";
            const string atlas = "imported/ui/stage-font.ttf.png";
            byte[] Encode(byte[] plain)
            {
                var data = new byte[plain.Length];
                for (int i = 0; i < plain.Length; i++) data[i] = (byte)(plain[i] ^ key[i % key.Length] ^ ((i * 13 + 7) & 255));
                return data;
            }
            files[metadata] = Encode(System.Text.Encoding.UTF8.GetBytes("""
                {"size":16,"lineHeight":20,"glyphs":{
                  "H":{"advance":10,"width":8,"height":12,"u0":0,"v0":0,"u1":0.5,"v1":0.5},
                  "i":{"advance":4,"width":2,"height":12,"u0":0.5,"v0":0,"u1":0.75,"v1":0.5}
                }}
                """));
            using (var bitmap = new Bitmap(4, 4))
            using (var bytes = new MemoryStream())
            {
                bitmap.SetPixel(0, 0, Color.White);
                bitmap.Save(bytes, System.Drawing.Imaging.ImageFormat.Png);
                files[atlas] = Encode(bytes.ToArray());
            }
            try
            {
                var engine = new Engine();
                var api = new GraphicsApi(engine, new InputSnapshot(engine));
                Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
                using var control = (IDisposable)Activator.CreateInstance(controlType,
                    BindingFlags.Instance | BindingFlags.NonPublic, null,
                    new object?[] { "stage", api, Color.Black, null }, null)!;
                GraphicsStage stage = api.view(new JsString("stage"));
                engine.SetValue("stage", stage);
                engine.Execute("""
                    stage.instantiate({id:"label",x:20,y:30,components:[
                      {type:"text",font:"ui/stage-font.ttf",text:"Hi",size:32,color:"#ff0000"}
                    ]});
                    if (stage.components("label","text")[0].text !== "Hi") throw new Error("Text inspection failed");
                    var textSnapshot = stage.capture();
                    """);
                object scene = typeof(GraphicsStage).GetField("scene", flags)!.GetValue(stage)!;
                System.Collections.IDictionary Nodes() => (System.Collections.IDictionary)scene.GetType().GetField("Nodes", flags)!.GetValue(scene)!;
                var nodes = Nodes();
                object first = nodes["label#glyph0"]!, second = nodes["label#glyph1"]!;
                Type type = first.GetType();
                double Value(object node, string name) => (double)type.GetField(name, flags)!.GetValue(node)!;
                float Uv(object node, string name) => (float)type.GetField(name, flags)!.GetValue(node)!;
                if (Value(first, "X") != 20 || Value(second, "X") != 40 || Value(first, "Width") != 16 ||
                    Uv(first, "U1") != 0.5f || Uv(second, "U0") != 0.5f ||
                    (string)type.GetField("Image", flags)!.GetValue(first)! != atlas)
                    throw new InvalidOperationException("Cooked glyph positions or atlas UVs did not reach the renderer.");
                Type images = assembly.GetType("Marino.Windows.SpriteImages", throwOnError: true)!;
                var cache = (System.Collections.IDictionary)images.GetField("Cache", flags)!.GetValue(null)!;
                if (!cache.Contains(atlas)) throw new InvalidOperationException("Font PNG was not decoded.");
                engine.Execute("""
                    stage.set("label",{text:"i"});
                    if (stage.components("label","text")[0].text !== "i") throw new Error("Text set failed");
                    stage.apply(textSnapshot);
                    if (stage.components("label","text")[0].text !== "Hi") throw new Error("Text snapshot failed");
                    """);
                if (!Nodes().Contains("label#glyph1")) throw new InvalidOperationException("Text snapshot did not restore glyphs.");
                engine.Execute("""
                    stage.instantiate({id:"ui",components:[{type:"canvas"}],children:[
                      {id:"button",components:[
                        {type:"rect",pivot:{x:0,y:0},width:100,height:20},
                        {type:"button",text:"Hi",font:"ui/stage-font.ttf",background:"#123456"}
                      ]}
                    ]});
                    """);
                if (!Nodes().Contains("button#widget-background") || !Nodes().Contains("button#widget-label#glyph1"))
                    throw new InvalidOperationException("Button background or cooked-font label did not reach the live renderer.");
                cache.Remove(atlas);
            }
            finally
            {
                files.Remove(metadata);
                files.Remove(atlas);
            }
        }

        static void RunControls(Assembly assembly)
        {
            var engine = new Engine();
            var input = new InputSnapshot(engine);
            var api = new GraphicsApi(engine, input);
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.SetValue("input", input);
            engine.Execute("""
                input.load({maps:[{name:"game", actions:[
                  {name:"move",kind:"axis2",bindings:[{positiveX:"D"}]},
                  {name:"fire",kind:"button",bindings:[{code:"Space"}]}
                ]}]});
                stage.instantiate({id:"stick",x:60,y:100,components:[{type:"stick",action:"move",radius:40}]});
                stage.instantiate({id:"button",x:200,y:100,components:[{type:"touchButton",action:"fire",radius:30}]});
                var delivered = 0;
                stage.onPointer(function() { delivered++; });
                """);
            MethodInfo pointer = typeof(GraphicsStage).GetMethod("DeliverPointer", BindingFlags.Instance | BindingFlags.NonPublic)!;
            MethodInfo prepare = typeof(InputSnapshot).GetMethod("PrepareFrame", BindingFlags.Instance | BindingFlags.NonPublic)!;
            MethodInfo begin = typeof(InputSnapshot).GetMethod("BeginFrame", BindingFlags.Instance | BindingFlags.NonPublic)!;
            void Frame() { prepare.Invoke(input, null); begin.Invoke(input, null); }
            pointer.Invoke(stage, new object[] { "down", 200.0, 100.0 });
            Frame();
            if (!engine.Evaluate("input.action('fire').value === 1 && input.pressed('fire') && delivered === 0").AsBoolean())
                throw new InvalidOperationException("Touch button did not drive input or consume its pointer.");
            pointer.Invoke(stage, new object[] { "up", 200.0, 100.0 });
            Frame();
            if (!engine.Evaluate("input.action('fire').value === 0 && input.released('fire') && delivered === 0").AsBoolean())
                throw new InvalidOperationException("Touch button release did not update input.");
            pointer.Invoke(stage, new object[] { "down", 200.0, 100.0 });
            pointer.Invoke(stage, new object[] { "up", 200.0, 100.0 });
            Frame();
            if (!engine.Evaluate("input.pressed('fire') && input.released('fire') && input.action('fire').value === 0").AsBoolean())
                throw new InvalidOperationException("A short touch button tap was lost between frames.");
            pointer.Invoke(stage, new object[] { "down", 60.0, 100.0 });
            pointer.Invoke(stage, new object[] { "move", 20.0, 100.0 });
            Frame();
            if (!engine.Evaluate("input.action('move').x === -1 && delivered === 0").AsBoolean())
                throw new InvalidOperationException("Virtual stick did not drive input.");
            object scene = typeof(GraphicsStage).GetField("scene", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(stage)!;
            var nodes = (System.Collections.IDictionary)scene.GetType()
                .GetField("Nodes", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(scene)!;
            object knob = nodes["stick#control0-knob"]!;
            if (knob == null || (double)knob.GetType().GetField("X", BindingFlags.Instance | BindingFlags.NonPublic)!
                    .GetValue(knob)! != 20)
                throw new InvalidOperationException("Virtual stick knob was not rendered at its driven position.");
            pointer.Invoke(stage, new object[] { "up", 20.0, 100.0 });
            pointer.Invoke(stage, new object[] { "down", 400.0, 100.0 });
            if (!engine.Evaluate("input.action('move').x === 0 && delivered === 1").AsBoolean())
                throw new InvalidOperationException("Unconsumed pointer was not delivered.");
            MethodInfo multiPointer = typeof(GraphicsStage).GetMethod("DeliverPointerWithId", BindingFlags.Instance | BindingFlags.NonPublic)!;
            multiPointer.Invoke(stage, new object[] { "down", 60.0, 100.0, 10 });
            multiPointer.Invoke(stage, new object[] { "move", 20.0, 100.0, 10 });
            multiPointer.Invoke(stage, new object[] { "down", 200.0, 100.0, 11 });
            Frame();
            if (!engine.Evaluate("input.action('move').x === -1 && input.action('fire').value === 1").AsBoolean())
                throw new InvalidOperationException("Simultaneous controls did not retain independent pointer IDs.");
            multiPointer.Invoke(stage, new object[] { "cancel", 0.0, 0.0, 11 });
            Frame();
            if (!engine.Evaluate("input.action('move').x === -1 && input.action('fire').value === 0").AsBoolean())
                throw new InvalidOperationException("Canceling one pointer affected another control.");
            multiPointer.Invoke(stage, new object[] { "up", 20.0, 100.0, 10 });
            engine.Execute("var lastPointer = -1; stage.onPointer(function(e) { lastPointer = e.pointerId; });");
            multiPointer.Invoke(stage, new object[] { "down", 400.0, 100.0, 42 });
            if (!engine.Evaluate("lastPointer === 42").AsBoolean())
                throw new InvalidOperationException("Unconsumed pointer ID was not delivered to JavaScript.");
        }

        static void RunPhysicsQueries(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            engine.SetValue("stage", api.view(new JsString("stage")));
            engine.Execute("""
                stage.instantiate({id:"box",x:5,layer:2,components:[
                  {type:"body2d",motion:"static"},{type:"box2d",width:2,height:2}
                ]});
                stage.instantiate({id:"circle",x:10,layer:31,components:[
                  {type:"body2d",motion:"static"},{type:"circle2d",radius:1,trigger:true}
                ]});
                stage.instantiate({id:"disabled",x:2,enabled:false,components:[
                  {type:"body2d",motion:"static"},{type:"box2d",width:1,height:1}
                ]});
                stage.instantiate({id:"disabled-collider",x:2,components:[
                  {type:"body2d",motion:"static"},{type:"circle2d",radius:1,enabled:false}
                ]});
                var hit = stage.raycast2d(0,0,1,0);
                var safe = stage.safeArea();
                if (safe.left !== 0 || safe.top !== 0 || safe.right !== 0 || safe.bottom !== 0)
                  throw new Error("desktop safe area failed");
                if (!hit || hit.id !== "box" || hit.x !== 4 || hit.nx !== -1 || hit.distance !== 4)
                  throw new Error("box raycast failed");
                if (stage.raycast2d(0,0,1e308,0).distance !== 4)
                  throw new Error("large ray direction failed");
                hit = stage.raycast2d(0,0,1,0,0x80000000);
                if (!hit || hit.id !== "circle" || hit.distance !== 9) throw new Error("circle raycast failed");
                hit = stage.raycast2d(8,0,-1,0,4);
                if (!hit || hit.id !== "box" || hit.distance !== 2 || hit.nx !== 1)
                  throw new Error("reverse raycast normal failed");
                hit = stage.raycast2d(10,0,1,0);
                if (!hit || hit.id !== "circle" || hit.distance !== 1 || hit.nx !== 1)
                  throw new Error("ray from inside circle failed");
                if (stage.raycast2d(0,0,0,0) !== null || stage.raycast2d(0,0,1,0,1) !== null)
                  throw new Error("empty raycast failed");
                if (stage.overlap2d(5,0,0.2,4).join() !== "box" ||
                    stage.overlap2d(5,0,0.2,1).length !== 0 ||
                    stage.overlap2d(10,0,0.2).join() !== "circle")
                  throw new Error("overlap failed");
                stage.set("box",{x:7});
                if (stage.raycast2d(0,0,1,0).distance !== 6) throw new Error("query used stale pose");
                if (stage.overlap2d(8.5,0,2).join() !== "box,circle")
                  throw new Error("overlap order failed");
                """);
        }

        static void RunDynamicPhysics(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                var contacts = [];
                stage.setGravity({x:0,y:-10});
                stage.instantiate({id:"ball",y:4,components:[
                  {type:"body2d"}, {type:"circle2d",radius:0.5},
                  {type:"material2d",friction:0.2,bounce:0}
                ]});
                stage.instantiate({id:"probe",components:[
                  {type:"body2d",motion:"kinematic"}, {type:"circle2d",radius:0.5},
                  {type:"script",onTriggerEnter:{function:"contacts.push(event.type + ':' + event.value);"},
                                 onTriggerExit:{function:"contacts.push(event.type + ':' + event.value);"}}
                ]});
                stage.instantiate({id:"zone",x:3,components:[
                  {type:"body2d",motion:"static"}, {type:"box2d",width:1,height:1,trigger:true}
                ]});
                stage.instantiate({id:"wall",x:10,layer:2,components:[
                  {type:"body2d",motion:"static"}, {type:"box2d",width:1,height:4}
                ]});
                stage.instantiate({id:"fast",x:13,layer:3,components:[
                  {type:"body2d",gravityScale:0}, {type:"circle2d",radius:0.5},
                  {type:"script",onCollisionEnter:{function:"contacts.push(event.type + ':' + event.value);"},
                                 onCollisionExit:{function:"contacts.push(event.type + ':' + event.value);"}}
                ]});
                stage.setVelocity("ball",2,0);
                stage.setVelocity("fast",-1000,0);
                """);
            MethodInfo step = typeof(GraphicsStage).GetMethod("StepWorld", BindingFlags.Instance | BindingFlags.NonPublic)!;
            step.Invoke(stage, new object[] { 0.02 });
            if (!engine.Evaluate("Math.abs(stage.bodyState('ball').x - 0.04) < 1e-8 && Math.abs(stage.bodyState('ball').y - 3.996) < 1e-8 && Math.abs(stage.bodyState('ball').vy + 0.2) < 1e-8").AsBoolean())
                throw new InvalidOperationException("Dynamic 2D body did not integrate gravity and velocity.");
            if (!engine.Evaluate("stage.bodyState('fast').x > 10 && stage.bodyState('fast').vx === 0 && contacts.join() === 'onCollisionEnter:wall'").AsBoolean())
                throw new InvalidOperationException("Fast reverse collision did not stop or dispatch its event.");
            engine.Execute("contacts.length = 0;");
            step.Invoke(stage, new object[] { 0.02 });
            if (!engine.Evaluate("contacts.join() === 'onCollisionExit:wall'").AsBoolean())
                throw new InvalidOperationException("Separating fast collision did not dispatch an exit event.");
            engine.Execute("contacts.length = 0;");
            engine.Execute("stage.set('probe',{x:3});");
            step.Invoke(stage, new object[] { 0.02 });
            engine.Execute("stage.set('probe',{x:0});");
            step.Invoke(stage, new object[] { 0.02 });
            if (!engine.Evaluate("contacts.join() === 'onTriggerEnter:zone,onTriggerExit:zone'").AsBoolean())
                throw new InvalidOperationException("Trigger events did not reach JavaScript.");
            engine.Execute("""
                var matrix = [];
                for (var i = 0; i < 32; i++) matrix.push("00000000000000000000000000000000");
                stage.setPhysicsMatrix(matrix);
                stage.set("fast",{x:13});
                stage.setVelocity("fast",-1000,0);
                """);
            step.Invoke(stage, new object[] { 0.02 });
            if (!engine.Evaluate("stage.bodyState('fast').x === -7 && stage.bodyState('fast').vx === -1000").AsBoolean())
                throw new InvalidOperationException("Fast sweep ignored the physics collision matrix.");
        }

        static void RunFollowCamera(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.instantiate({id:"target",x:10,components:[{type:"sprite"}]});
                stage.instantiate({id:"camera",z:10,components:[
                  {type:"camera"}, {type:"follow",target:"target",smooth:0.15,deadZ:100}
                ]});
                stage.camera({fov:60});
                """);
            MethodInfo step = typeof(GraphicsStage).GetMethod("StepWorld", BindingFlags.Instance | BindingFlags.NonPublic)!;
            for (int i = 0; i < 3; i++) step.Invoke(stage, new object[] { 0.05 });
            object scene = typeof(GraphicsStage).GetField("scene", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(stage)!;
            double cameraX = (double)scene.GetType().GetField("CameraX", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(scene)!;
            if (cameraX <= 4 || cameraX >= 8)
                throw new InvalidOperationException("Follow camera did not update the live renderer.");
        }

        static void RunIk2(Assembly assembly)
        {
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic;
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType, flags, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.instantiate({id:"upper",x:2,y:3,components:[{type:"sprite",enabled:false}],children:[
                  {id:"lower",x:1,components:[{type:"sprite",enabled:false}],children:[
                    {id:"end",x:1,components:[{type:"sprite",enabled:false}]}
                  ]}
                ]});
                stage.instantiate({id:"solver",components:[
                  {type:"ik2",upper:"upper",lower:"lower",end:"end",target:{x:1}}
                ]});
                var inspected = stage.components("solver","ik2")[0];
                if (inspected.upper !== "upper" || inspected.lower !== "lower" || inspected.end !== "end" ||
                    inspected.target.x !== 1 || inspected.target.y !== 0 || inspected.target.z !== 0)
                  throw new Error("IK point inspection failed");
                var savedIk = stage.capture();
                var changedIk = JSON.parse(savedIk);
                changedIk.nodes.find(n => n.id === "solver").components[0].fields.target = "goal";
                stage.apply(changedIk);
                if (stage.components("solver","ik2")[0].target !== "goal")
                  throw new Error("IK ID snapshot inspection failed");
                stage.apply(savedIk);
                """);
            object world = typeof(GraphicsStage).GetField("world", flags)!.GetValue(stage)!;
            MethodInfo hasMotion = world.GetType().GetMethod("HasMotion", flags)!;
            if (!(bool)hasMotion.Invoke(world, null)!) throw new InvalidOperationException("Enabled IK did not request frames.");
            engine.Execute("stage.setComponentEnabled('solver',0,false);");
            if ((bool)hasMotion.Invoke(world, null)!) throw new InvalidOperationException("Disabled IK requested frames.");
            engine.Execute("""
                stage.setComponentEnabled("solver",0,true);
                var observedIk = [];
                stage.addComponent("solver",{type:"script",lateUpdate:{function:"observedIk.push(stage.node('end').worldX);"}});
                """);
            MethodInfo step = typeof(GraphicsStage).GetMethod("StepWorld", flags)!;
            step.Invoke(stage, new object[] { 0.016 });
            if (!engine.Evaluate("Math.abs(stage.node('end').worldX-3)<1e-8 && " +
                "Math.abs(stage.node('end').worldY-3)<1e-8 && observedIk.length===1 && " +
                "Math.abs(observedIk[0]-3)<1e-8").AsBoolean())
                throw new InvalidOperationException("Live IK was not solved before lateUpdate.");
        }

        static void RunBlendedBones(Assembly assembly)
        {
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic;
            Type worldType = assembly.GetType("Marino.Windows.GraphicsWorld", true)!;
            FieldInfo resources = worldType.GetField("ResourceText", BindingFlags.Static | BindingFlags.NonPublic)!;
            object? previous = resources.GetValue(null);
            var files = new Dictionary<string, string>
            {
                ["idle.clip.json"] = """
                    {"length":1,"tracks":[{"path":"bone:bone.rotationZ","keys":[{"time":0,"value":0}]}],
                     "events":[{"time":0.05,"function":"events.push('idle')"}]}
                    """,
                ["run.clip.json"] = """
                    {"length":1,"tracks":[{"path":"bone:bone.rotationZ","keys":[{"time":0,"value":90}]}]}
                    """,
            };
            resources.SetValue(null, (Func<string, string>)(path =>
                files.TryGetValue(path, out string? text) ? text : throw new FileNotFoundException(path)));
            try
            {
                var engine = new Engine();
                var api = new GraphicsApi(engine, new InputSnapshot(engine));
                Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", true)!;
                using var control = (IDisposable)Activator.CreateInstance(controlType, flags, null,
                    new object?[] { "stage", api, Color.Black, null }, null)!;
                GraphicsStage stage = api.view(new JsString("stage"));
                engine.SetValue("stage", stage);
                engine.Execute("""
                    var events = [], seen = [];
                    stage.instantiate({id:"actor",components:[
                      {type:"animator",clips:{idle:"idle.clip.json",run:"run.clip.json"},
                       states:[{name:"move",blend:{parameter:"speed",clips:[
                         {clip:"run",at:1},{clip:"idle",at:0}
                       ]}}],default:"move",parameters:{speed:{kind:"number",value:0.5}}},
                      {type:"script",lateUpdate:{function:"seen.push(stage.node('tip').worldY)"}}
                    ],children:[{id:"bone",components:[{type:"mesh",enabled:false}],children:[
                      {id:"tip",x:1,components:[{type:"mesh",enabled:false}]}
                    ]}]});
                    var animatorInfo = stage.components("actor","animator")[0];
                    if (animatorInfo.states[0].blend.clips[0].clip !== "idle" ||
                        animatorInfo.parameters.speed.value !== 0.5) throw new Error("Animator inspection failed");
                    animatorInfo.states[0].blend.clips[0].at = 99;
                    if (stage.components("actor","animator")[0].states[0].blend.clips[0].at !== 0)
                      throw new Error("Animator inspection exposed mutable state");
                    var savedBlend = stage.capture();
                    stage.setParameter("actor",0,"speed",1);
                    stage.apply(savedBlend);
                    if (stage.components("actor","animator")[0].parameters.speed.value !== 0.5)
                      throw new Error("Blend snapshot did not restore parameter");
                    """);
                MethodInfo step = typeof(GraphicsStage).GetMethod("StepWorld", flags)!;
                step.Invoke(stage, new object[] { 0.1 });
                if (!engine.Evaluate("Math.abs(stage.node('tip').worldX-Math.SQRT1_2)<1e-8 && " +
                    "Math.abs(stage.node('tip').worldY-Math.SQRT1_2)<1e-8 && seen.length===1 && " +
                    "Math.abs(seen[0]-Math.SQRT1_2)<1e-8 && events.join()==='idle'").AsBoolean())
                    throw new InvalidOperationException("Live blended bone animation did not run before lateUpdate.");
            }
            finally { resources.SetValue(null, previous); }
        }

        static void RunTimelineAndParallax(Assembly assembly)
        {
            Type worldType = assembly.GetType("Marino.Windows.GraphicsWorld", throwOnError: true)!;
            FieldInfo resourceText = worldType.GetField("ResourceText", BindingFlags.Static | BindingFlags.NonPublic)!;
            object? previous = resourceText.GetValue(null);
            var files = new Dictionary<string, string>
            {
                ["idle.clip.json"] = """{"length":1,"tracks":[]}""",
                ["cut.timeline.json"] = """
                    {"tracks":[
                      {"kind":"animator","id":"hero","state":"wave","time":0.05},
                      {"kind":"audio","path":"tap","time":0.1},
                      {"kind":"load","scene":"next.scene","time":0.15}
                    ]}
                    """,
                ["next.scene"] = """{"objects":[{"id":"loaded","components":[{"type":"sprite"}]}]}""",
            };
            resourceText.SetValue(null, (Func<string, string>)(path =>
                files.TryGetValue(path, out string? text) ? text : throw new FileNotFoundException(path)));
            try
            {
                var engine = new Engine();
                var api = new GraphicsApi(engine, new InputSnapshot(engine));
                Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
                using var control = (IDisposable)Activator.CreateInstance(controlType,
                    BindingFlags.Instance | BindingFlags.NonPublic, null,
                    new object?[] { "stage", api, Color.Black, null }, null)!;
                GraphicsStage stage = api.view(new JsString("stage"));
                engine.SetValue("stage", stage);
                object world = typeof(GraphicsStage).GetField("world", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(stage)!;
                FieldInfo audio = worldType.GetField("TimelineAudio", BindingFlags.Instance | BindingFlags.NonPublic)!;
                if (audio.GetValue(world) == null) throw new InvalidOperationException("Timeline sound was not connected.");
                var sounds = new List<string>();
                audio.SetValue(world, (Action<string>)(path => sounds.Add(path)));
                MethodInfo hasMotion = worldType.GetMethod("HasMotion", BindingFlags.Instance | BindingFlags.NonPublic)!;
                engine.Execute("""
                    stage.instantiate({id:"director",components:[
                      {type:"timeline",source:"cut.timeline.json",playOnAwake:false}
                    ]});
                    """);
                if ((bool)hasMotion.Invoke(world, null)!) throw new InvalidOperationException("Paused timeline kept the stage active.");
                engine.Execute("stage.timeline('director','play');");
                if (!(bool)hasMotion.Invoke(world, null)!) throw new InvalidOperationException("Playing timeline did not activate the stage.");
                engine.Execute("stage.timeline('director','pause');");
                if ((bool)hasMotion.Invoke(world, null)!) throw new InvalidOperationException("Pausing the timeline did not stop the stage.");
                engine.Execute("""
                    stage.instantiate({id:"eye",components:[{type:"camera"}]});
                    stage.instantiate({id:"hill",components:[{type:"parallax",factorX:0.5}]});
                    stage.instantiate({id:"hero",components:[{
                      type:"animator",clips:{idle:"idle.clip.json",wave:"idle.clip.json"},
                      states:[{name:"idle",clip:"idle"},{name:"wave",clip:"wave"}],default:"idle"
                    },{type:"body3d"},{type:"sphere3d"}]});
                    if (stage.components("hill","parallax")[0].factorX !== 0.5 ||
                        stage.components("director","timeline")[0].playOnAwake !== false ||
                        stage.components("hero","body3d")[0].motion !== "dynamic")
                      throw new Error("Component inspection failed");
                    stage.timeline("director","play");
                    """);
                MethodInfo step = typeof(GraphicsStage).GetMethod("StepWorld", BindingFlags.Instance | BindingFlags.NonPublic)!;
                step.Invoke(stage, new object[] { 0.05 });
                if (!engine.Evaluate("stage.animator('hero').state === 'wave'").AsBoolean())
                    throw new InvalidOperationException("Timeline did not change the live animator.");
                engine.Execute("stage.set('eye',{x:10});");
                step.Invoke(stage, new object[] { 0.05 });
                if (!engine.Evaluate("stage.node('hill').x === 5").AsBoolean() || !sounds.SequenceEqual(new[] { "tap" }))
                    throw new InvalidOperationException("Parallax or the timeline audio track failed.");
                step.Invoke(stage, new object[] { 0.05 });
                if (!engine.Evaluate("stage.find('loaded') === 'loaded'").AsBoolean())
                    throw new InvalidOperationException("Timeline did not load the next scene.");
            }
            finally
            {
                resourceText.SetValue(null, previous);
            }
        }

        static void RunSnapshot(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.instantiate({id:"hero",x:2,components:[
                  {type:"sprite",width:3}, {type:"script",update:{function:"update()"},fields:{score:1}}
                ]});
                stage.instantiate({id:"other",components:[{type:"script",update:{function:"update()"},fields:{score:1}}]});
                stage.set("hero",{x:9});
                stage.setField("hero",1,"score",42);
                var saved = stage.capture();
                stage.set("hero",{x:1});
                stage.setField("hero",1,"score",0);
                stage.setComponentEnabled("hero",0,false);
                stage.apply(saved);
                if (stage.node("hero").x !== 9 || stage.field("hero",1,"score") !== 42 ||
                    !stage.components("hero","sprite")[0].enabled) throw new Error("String snapshot did not restore state");
                var objectSnapshot = JSON.parse(saved);
                objectSnapshot.nodes[0].x = 13;
                objectSnapshot.nodes[0].components[0].fields.width = 8;
                objectSnapshot.nodes[0].components[1].fields.fields.score = 90;
                stage.apply(objectSnapshot);
                if (stage.node("hero").x !== 13 || stage.field("hero",1,"score") !== 90)
                  throw new Error("Object snapshot did not restore state");
                objectSnapshot.nodes[0].x = 99;
                objectSnapshot.nodes[1].components[0].fields.fields.score = {};
                var failed = false;
                try { stage.apply(objectSnapshot); } catch (error) { failed = true; }
                if (!failed || stage.node("hero").x !== 13 || stage.field("hero",1,"score") !== 90)
                  throw new Error("Invalid snapshot changed the live world");
                """);
            object scene = typeof(GraphicsStage).GetField("scene", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(stage)!;
            var nodes = (System.Collections.IDictionary)scene.GetType().GetField("Nodes", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(scene)!;
            object hero = nodes["hero"]!;
            if ((double)hero.GetType().GetField("X", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(hero)! != 13 ||
                (double)hero.GetType().GetField("Width", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(hero)! != 8)
                throw new InvalidOperationException("Snapshot changes did not reach the live renderer.");
        }

        static void RunNavigation(Assembly assembly)
        {
            Type worldType = assembly.GetType("Marino.Windows.GraphicsWorld", throwOnError: true)!;
            FieldInfo resourceText = worldType.GetField("ResourceText", BindingFlags.Static | BindingFlags.NonPublic)!;
            object? previous = resourceText.GetValue(null);
            resourceText.SetValue(null, (Func<string, string>)(path => path == "imported/level.gltf.nav" ? """
                {"cell":0.5,"radius":0.4,"polygons":[
                  {"center":{"x":0,"y":2,"z":0},"neighbors":[1]},
                  {"center":{"x":1,"y":2,"z":0},"neighbors":[0,2]},
                  {"center":{"x":2,"y":2,"z":0},"neighbors":[1]}
                ]}
                """ : throw new FileNotFoundException(path)));
            try
            {
                var engine = new Engine();
                var api = new GraphicsApi(engine, new InputSnapshot(engine));
                Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
                using var control = (IDisposable)Activator.CreateInstance(controlType,
                    BindingFlags.Instance | BindingFlags.NonPublic, null,
                    new object?[] { "stage", api, Color.Black, null }, null)!;
                GraphicsStage stage = api.view(new JsString("stage"));
                engine.SetValue("stage", stage);
                engine.Execute("""
                    var path = "imported/level.gltf.nav";
                    var from = {x:0,y:0,z:0}, to = {x:2,y:0,z:0};
                    var points = stage.navPath(path, from, to);
                    if (points.length !== 3 || points[1].x !== 1 || points[1].y !== 2)
                      throw new Error("Nav path did not reach JavaScript");
                    stage.navBlock(path,1,0,0);
                    if (stage.navPath(path, from, to) !== null) throw new Error("Obstacle was ignored");
                    stage.navClear(path);
                    if (stage.navPath(path, from, to).length !== 3 ||
                        stage.navPath("missing.nav",from,to) !== null) throw new Error("Nav clear failed");
                    var failed = false;
                    try { stage.navBlock(path,1,0,-1); } catch (error) { failed = true; }
                    if (!failed) throw new Error("Invalid obstacle radius was accepted");
                    """);
            }
            finally { resourceText.SetValue(null, previous); }
        }

        static void RunAudio(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            object world = typeof(GraphicsStage).GetField("world", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(stage)!;
            Type worldType = world.GetType();
            var events = new List<string>();
            FieldInfo play = worldType.GetField("AudioPlay", BindingFlags.Instance | BindingFlags.NonPublic)!;
            if (play.GetValue(world) == null) throw new InvalidOperationException("Audio was not connected to the sound capability.");
            var args = play.FieldType.GetMethod("Invoke")!.GetParameters()
                .Select(parameter => Expression.Parameter(parameter.ParameterType)).ToArray();
            var record = Expression.Call(Expression.Constant(events), typeof(List<string>).GetMethod("Add")!, args[1]);
            play.SetValue(world, Expression.Lambda(play.FieldType, record, args).Compile());
            worldType.GetField("AudioStop", BindingFlags.Instance | BindingFlags.NonPublic)!
                .SetValue(world, (Action<object, string?>)((_, id) => events.Add("stop:" + id)));
            double gain = -1;
            worldType.GetField("AudioMix", BindingFlags.Instance | BindingFlags.NonPublic)!
                .SetValue(world, (Action<string, double>)((_, volume) => gain = volume));
            engine.Execute("""
                stage.instantiate({id:"speaker",components:[
                  {type:"audio",clip:"tap",loop:true,playOnAwake:true,group:"music"},
                  {type:"listener"}
                ]});
                if (stage.components("speaker","audio")[0].clip !== "tap" ||
                    stage.components("speaker","listener").length !== 1)
                  throw new Error("Audio components did not reach JavaScript");
                var saved = stage.capture();
                stage.apply(saved);
                stage.audio("speaker","stop");
                stage.audio("speaker","play");
                stage.mix("music",0.5);
                """);
            if (!events.SequenceEqual(new[] { "speaker", "stop:speaker", "speaker" }) || gain != 0.5)
                throw new InvalidOperationException("Live component audio controls did not reach the mixer.");
        }

        static void RunPhysics3d(Assembly assembly)
        {
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                var hits3d = [];
                stage.instantiate({id:"floor",y:-0.5,components:[
                  {type:"body3d",motion:"static"},{type:"box3d",width:100,height:1,depth:20}
                ]});
                stage.instantiate({id:"wall",x:2,y:1,layer:2,components:[
                  {type:"body3d",motion:"static"},{type:"box3d",width:1,height:2,depth:4}
                ]});
                stage.instantiate({id:"hero",y:1,components:[{type:"character3d"}]});
                var move = stage.move3d("hero",5,-1,0);
                if (!move.grounded || Math.abs(stage.node("hero").x - 1.1) > 1e-8)
                  throw new Error("3D character did not land and slide");
                var ray = stage.raycast3d({x:8,y:1,z:0},{x:-1,y:0,z:0},4);
                if (!ray || ray.id !== "wall" || ray.nx !== 1 || ray.distance !== 5.5)
                  throw new Error("3D reverse ray failed");
                stage.instantiate({id:"capsule",x:10,layer:31,components:[
                  {type:"body3d",motion:"static"},{type:"capsule3d",radius:0.4,height:2}
                ]});
                ray = stage.raycast3d({x:0,y:0,z:0},{x:1,y:0,z:0},0x80000000);
                if (!ray || ray.id !== "capsule" || Math.abs(ray.distance - 9.6) > 1e-8 || Math.abs(ray.nx + 1) > 1e-8)
                  throw new Error("3D capsule ray failed");
                ray = stage.raycast3d({x:10,y:0,z:0},{x:0,y:1,z:0},0x80000000);
                if (!ray || ray.id !== "capsule" || Math.abs(ray.distance - 1) > 1e-8 || Math.abs(ray.ny - 1) > 1e-8)
                  throw new Error("3D ray from inside a capsule failed");
                stage.instantiate({id:"fixed-sphere",x:20,y:10,components:[
                  {type:"body3d",motion:"static"},{type:"sphere3d",radius:0.5}
                ]});
                stage.instantiate({id:"moving-sphere",x:18.9,y:10,components:[
                  {type:"body3d",gravityScale:0},{type:"sphere3d",radius:0.5},
                  {type:"script",onCollisionEnter:{function:"hits3d.push(event.type + ':' + event.value);"}}
                ]});
                stage.setVelocity3d("moving-sphere",10,0,0);
                stage.instantiate({id:"probe3d",x:30,y:10,components:[
                  {type:"body3d",motion:"kinematic"},{type:"sphere3d",radius:0.5},
                  {type:"script",onTriggerEnter:{function:"hits3d.push(event.type + ':' + event.value);"},
                                 onTriggerExit:{function:"hits3d.push(event.type + ':' + event.value);"}}
                ]});
                stage.instantiate({id:"zone3d",x:33,y:10,components:[
                  {type:"body3d",motion:"static"},{type:"box3d",trigger:true}
                ]});
                """);
            MethodInfo step = typeof(GraphicsStage).GetMethod("StepWorld", BindingFlags.Instance | BindingFlags.NonPublic)!;
            step.Invoke(stage, new object[] { 0.02 });
            if (!engine.Evaluate("Math.abs(stage.bodyState3d('moving-sphere').x - 19) < 1e-8 && stage.bodyState3d('moving-sphere').vx === 0 && hits3d.join() === 'onCollisionEnter:fixed-sphere'").AsBoolean())
                throw new InvalidOperationException("Dynamic 3D sphere collision was not resolved or reported.");
            engine.Execute("hits3d.length = 0; stage.set('probe3d',{x:33});");
            step.Invoke(stage, new object[] { 0.02 });
            engine.Execute("stage.set('probe3d',{x:30});");
            step.Invoke(stage, new object[] { 0.02 });
            if (!engine.Evaluate("hits3d.join() === 'onTriggerEnter:zone3d,onTriggerExit:zone3d'").AsBoolean())
                throw new InvalidOperationException("3D trigger callbacks were not delivered.");
        }

        static void RunSpriteFrames(Assembly assembly)
        {
            Type imageType = assembly.GetType("Marino.Windows.SpriteImage", throwOnError: true)!;
            Type rectType = assembly.GetType("Marino.Windows.SpriteRect", throwOnError: true)!;
            Type imagesType = assembly.GetType("Marino.Windows.SpriteImages", throwOnError: true)!;
            object image = Activator.CreateInstance(imageType, nonPublic: true)!;
            imageType.GetField("Width", BindingFlags.Instance | BindingFlags.NonPublic)!.SetValue(image, 100);
            imageType.GetField("Height", BindingFlags.Instance | BindingFlags.NonPublic)!.SetValue(image, 100);
            object rect = Activator.CreateInstance(rectType, new object[] { 0.1f, 0.2f, 0.3f, 0.4f })!;
            var sprites = (System.Collections.IDictionary)Activator.CreateInstance(
                typeof(Dictionary<,>).MakeGenericType(typeof(string), rectType))!;
            sprites.Add("idle", rect);
            imageType.GetField("Sprites", BindingFlags.Instance | BindingFlags.NonPublic)!.SetValue(image, sprites);
            var cache = (System.Collections.IDictionary)imagesType.GetField("Cache", BindingFlags.Static | BindingFlags.NonPublic)!
                .GetValue(null)!;
            cache["ui/stage-fixture.png"] = image;

            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("""
                stage.instantiate({id:"sprite",components:[{type:"sprite",
                  image:"ui/stage-fixture.png",frame:"idle",flipX:true,flipY:true}]});
                stage.instantiate({id:"tile",components:[{type:"sprite",image:"ui/stage-fixture.png",
                  width:200,height:50,tile:true}]});
                stage.instantiate({id:"slice",components:[{type:"sprite",image:"ui/stage-fixture.png",
                  width:100,height:60,slice:{left:10,right:20,top:5,bottom:15}}]});
                stage.instantiate({id:"plane-canvas",rotationY:60,components:[
                  {type:"canvas",mode:"world",size:{width:100,height:60}}
                ],children:[{id:"plane-slice",components:[
                  {type:"rect",pivot:{x:0,y:1},width:100,height:60},
                  {type:"sprite",image:"ui/stage-fixture.png",slice:{left:10,right:20,top:5,bottom:15}}
                ]}]});
                stage.instantiate({id:"emitter",components:[{type:"particles",image:"ui/stage-fixture.png",
                  frame:"idle",life:0.08,size:10,sizeEnd:2,color:"#ff0000",colorEnd:"#0000ff00"}]});
                stage.emit("emitter",1);
                """);
            object scene = typeof(GraphicsStage).GetField("scene", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(stage)!;
            var nodes = (System.Collections.IDictionary)scene.GetType().GetField("Nodes", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(scene)!;
            object sprite = nodes["sprite"]!;
            float Value(string name) => (float)sprite.GetType().GetField(name, BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(sprite)!;
            if (Value("U0") != 0.3f || Value("V0") != 0.4f || Value("U1") != 0.1f || Value("V1") != 0.2f)
                throw new InvalidOperationException("Sprite frame and flips did not reach the renderer.");
            engine.Execute("stage.set('sprite',{frame:'',flipX:false,flipY:false});");
            sprite = nodes["sprite"]!;
            if (Value("U0") != 0 || Value("V0") != 0 || Value("U1") != 1 || Value("V1") != 1)
                throw new InvalidOperationException("Sprite frame and flip updates did not reach the renderer.");
            sprite = nodes["tile"]!;
            if (Value("U1") != 2 || Value("V1") != 0.5f ||
                !(bool)sprite.GetType().GetField("Tile", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(sprite)!)
                throw new InvalidOperationException("Tiled sprite did not preserve texture repetitions.");
            sprite = nodes["slice#slice4"]!;
            double Number(string name) => (double)sprite.GetType().GetField(name, BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(sprite)!;
            if (sprite == null || Number("X") != -5 || Number("Y") != -5 ||
                Number("Width") != 70 || Number("Height") != 40 ||
                Math.Abs(Value("U0") - 0.1f) > 1e-6 || Math.Abs(Value("V1") - 0.85f) > 1e-6)
                throw new InvalidOperationException("Nine-slice center did not reach the renderer.");
            sprite = nodes["plane-slice#slice4"]!;
            if (!(bool)sprite.GetType().GetField("Plane", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(sprite)! ||
                Math.Abs(Number("X") - 5) > 1e-8 || Math.Abs(Number("Y") - 55) > 1e-8 ||
                Math.Abs(Number("RightX") - 35) > 1e-8 || Math.Abs(Number("DownY") + 40) > 1e-8)
                throw new InvalidOperationException("World-canvas nine-slice geometry did not reach the renderer.");
            typeof(GraphicsStage).GetMethod("StepWorld", BindingFlags.Instance | BindingFlags.NonPublic)!
                .Invoke(stage, new object[] { 0.04 });
            sprite = nodes["emitter#particle0"]!;
            var color = (float[])sprite.GetType().GetField("Color", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(sprite)!;
            if (Number("Width") != 6 || Value("U0") != 0.1f || Value("V1") != 0.4f ||
                Math.Abs(color[0] - 128f / 255) > 1e-6 || Math.Abs(color[2] - 128f / 255) > 1e-6 ||
                Math.Abs(color[3] - 128f / 255) > 1e-6)
                throw new InvalidOperationException("Particle frame, size or color interpolation did not reach the renderer.");
            Type worldType = assembly.GetType("Marino.Windows.GraphicsWorld", throwOnError: true)!;
            FieldInfo resourceText = worldType.GetField("ResourceText", BindingFlags.Static | BindingFlags.NonPublic)!;
            object? previous = resourceText.GetValue(null);
            resourceText.SetValue(null, (Func<string, string>)(path => path == "ui/stage-fixture.tileset.json"
                ? """{"atlas":"ui/stage-fixture.png","tiles":[{"id":1,"frame":"idle","solid":true},{"id":2,"frame":"idle"}]}"""
                : throw new FileNotFoundException(path)));
            try
            {
                engine.Execute("""
                    stage.instantiate({id:"map",x:100,y:50,components:[{
                      type:"tilemap",tileset:"ui/stage-fixture.tileset.json",
                      cell:8,columns:2,rows:1,data:[1,2],collision:true
                    }]});
                    if (stage.tile("map",0,0) !== 1 || stage.components("map","tilemap")[0].data[1] !== 2)
                      throw new Error("Tile access or component export failed");
                    """);
                sprite = nodes["map#0,0"]!;
                if (Number("X") != 100 || Number("Y") != 50 || Number("Width") != 8 ||
                    Value("U0") != 0.1f || Value("V1") != 0.4f)
                    throw new InvalidOperationException("Tile atlas frame did not reach the renderer.");
                sprite = nodes["map#1,0"]!;
                if (Number("X") != 108) throw new InvalidOperationException("Tile cell position is incorrect.");
                engine.Execute("""
                    stage.setTile("map",0,0,0);
                    if (stage.tile("map",0,0) !== 0 || stage.path("map",0,0,1,0).length !== 2)
                      throw new Error("Tile edit or grid path failed");
                    stage.setTile("map",1,0,1);
                    if (stage.path("map",0,0,1,0) !== null)
                      throw new Error("Solid tile did not block the grid path");
                    """);
                if (nodes.Contains("map#0,0")) throw new InvalidOperationException("Removed tile remained in the renderer.");
            }
            finally
            {
                resourceText.SetValue(null, previous);
            }
            cache.Remove("ui/stage-fixture.png");
        }

        static void RunPrimitiveMeshes(Assembly assembly)
        {
            Type device = assembly.GetType("Marino.Windows.GraphicsDevice", throwOnError: true)!;
            MethodInfo primitive = device.GetMethod("Primitive", BindingFlags.Static | BindingFlags.NonPublic)!;
            foreach ((string shape, int count) in new[] {
                ("box", 36), ("plane", 6), ("quad", 6), ("sphere", 432), ("capsule", 432), ("cylinder", 84)
            })
            {
                var vertices = (float[])primitive.Invoke(null, new object[] { shape })!;
                if (vertices.Length != count * 6 || vertices.Any(value => !float.IsFinite(value)))
                    throw new InvalidOperationException($"Invalid {shape} primitive geometry.");
                for (int i = 0; i < vertices.Length; i += 18)
                {
                    float ax = vertices[i + 6] - vertices[i], ay = vertices[i + 7] - vertices[i + 1], az = vertices[i + 8] - vertices[i + 2];
                    float bx = vertices[i + 12] - vertices[i], by = vertices[i + 13] - vertices[i + 1], bz = vertices[i + 14] - vertices[i + 2];
                    float dot = (ay * bz - az * by) * vertices[i + 3] +
                        (az * bx - ax * bz) * vertices[i + 4] + (ax * by - ay * bx) * vertices[i + 5];
                    if (dot < -1e-6) throw new InvalidOperationException($"Incorrect {shape} primitive winding.");
                }
                if (shape == "capsule" && (vertices.Where((_, i) => i % 6 == 1).Max() != 1 ||
                    vertices.Where((_, i) => i % 6 == 1).Min() != -1))
                    throw new InvalidOperationException("Capsule primitive has incorrect bounds.");
            }
            var engine = new Engine();
            var api = new GraphicsApi(engine, new InputSnapshot(engine));
            Type controlType = assembly.GetType("Marino.Windows.GraphicsControl", throwOnError: true)!;
            using var control = (IDisposable)Activator.CreateInstance(controlType,
                BindingFlags.Instance | BindingFlags.NonPublic, null,
                new object?[] { "stage", api, Color.Black, null }, null)!;
            GraphicsStage stage = api.view(new JsString("stage"));
            engine.SetValue("stage", stage);
            engine.Execute("stage.instantiate({id:'sphere',components:[{type:'mesh',shape:'sphere'}]});");
            object scene = typeof(GraphicsStage).GetField("scene", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(stage)!;
            var nodes = (System.Collections.IDictionary)scene.GetType().GetField("Nodes", BindingFlags.Instance | BindingFlags.NonPublic)!
                .GetValue(scene)!;
            object mesh = nodes["sphere"]!;
            if ((string)mesh.GetType().GetField("Shape", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(mesh)! != "sphere")
                throw new InvalidOperationException("Mesh shape did not reach the renderer.");
        }
    }
}
