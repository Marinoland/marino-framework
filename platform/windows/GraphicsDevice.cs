using System.Runtime.InteropServices;

namespace Marino.Windows;

internal static class GraphicsMath
{
    internal static float[] Identity()
    {
        return new float[]
        {
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            0, 0, 0, 1
        };
    }

    internal static float[] Multiply(float[] left, float[] right)
    {
        float[] result = new float[16];
        for (int column = 0; column < 4; column++)
        {
            for (int row = 0; row < 4; row++)
            {
                result[column * 4 + row] =
                    left[row] * right[column * 4] +
                    left[4 + row] * right[column * 4 + 1] +
                    left[8 + row] * right[column * 4 + 2] +
                    left[12 + row] * right[column * 4 + 3];
            }
        }
        return result;
    }

    internal static float[] Translation(double x, double y, double z)
    {
        float[] result = Identity();
        result[12] = (float)x;
        result[13] = (float)y;
        result[14] = (float)z;
        return result;
    }

    internal static float[] Scaling(double x, double y, double z)
    {
        float[] result = Identity();
        result[0] = (float)x;
        result[5] = (float)y;
        result[10] = (float)z;
        return result;
    }

    internal static float[] RotationX(double degrees)
    {
        double radians = degrees * Math.PI / 180.0;
        float c = (float)Math.Cos(radians);
        float s = (float)Math.Sin(radians);
        float[] result = Identity();
        result[5] = c;
        result[6] = s;
        result[9] = -s;
        result[10] = c;
        return result;
    }

    internal static float[] RotationY(double degrees)
    {
        double radians = degrees * Math.PI / 180.0;
        float c = (float)Math.Cos(radians);
        float s = (float)Math.Sin(radians);
        float[] result = Identity();
        result[0] = c;
        result[2] = -s;
        result[8] = s;
        result[10] = c;
        return result;
    }

    internal static float[] RotationZ(double degrees)
    {
        double radians = degrees * Math.PI / 180.0;
        float c = (float)Math.Cos(radians);
        float s = (float)Math.Sin(radians);
        float[] result = Identity();
        result[0] = c;
        result[1] = s;
        result[4] = -s;
        result[5] = c;
        return result;
    }

    internal static string? LookAt(
        double eyeX, double eyeY, double eyeZ,
        double targetX, double targetY, double targetZ,
        float[] result)
    {
        return GraphicsProjection.LookAt(eyeX, eyeY, eyeZ, targetX, targetY, targetZ, result);
    }

    internal static float[] Perspective(double fov, double aspect, double near, double far)
    {
        float f = (float)(1.0 / Math.Tan((fov * Math.PI / 180.0) / 2.0));
        float[] result = new float[16];
        result[0] = f / (float)aspect;
        result[5] = f;
        result[10] = (float)((far + near) / (near - far));
        result[11] = -1;
        result[14] = (float)((2 * far * near) / (near - far));
        return result;
    }

    internal static string? CameraError(
        double eyeX, double eyeY, double eyeZ,
        double targetX, double targetY, double targetZ,
        double fov)
    {
        if (!(fov > 0 && fov < 180) || !double.IsFinite(fov))
        {
            return "fov must be between 0 and 180 degrees.";
        }
        float[] ignored = new float[16];
        return LookAt(eyeX, eyeY, eyeZ, targetX, targetY, targetZ, ignored);
    }
}

internal sealed class GraphicsDevice : IDisposable
{
    const int SdkVersion = 7;
    const int DriverHardware = 1;
    const int DriverWarp = 5;
    const int FormatColor = 28;
    const int FormatDepth = 45;
    const int FormatFloat2 = 16;
    const int FormatFloat3 = 6;
    const int FormatFloat4 = 2;
    const int UsageDefault = 0;
    const int UsageImmutable = 1;
    const int BindVertex = 1;
    const int BindConstant = 4;
    const int BindDepth = 0x40;
    const int TopologyTriangle = 4;

    static readonly Guid TextureGuid = new("6f15aaf2-d208-4e89-9ab4-489535d34f9c");

    readonly IDXGISwapChain swapChain;
    readonly ID3D11Device device;
    readonly ID3D11DeviceContext context;
    ID3D11RenderTargetView renderTarget;
    ID3D11DepthStencilView depthView;
    ID3D11Texture2D depthTexture;
    ID3D11Texture2D? backbufferTexture;
    ID3D11VertexShader? gradeVertex;
    ID3D11PixelShader? gradePixel;
    ID3D11InputLayout? gradeLayout;
    ID3D11Buffer? gradeConstants;
    int samples = 1;
    bool gradeEnabled;
    float gradeContrast = 1f;
    float gradeBrightness;
    float gradeSaturate = 1f;
    ID3D11Texture2D? sceneTexture;
    ID3D11RenderTargetView? sceneTarget;
    ID3D11Texture2D? sceneDepthTexture;
    ID3D11DepthStencilView? sceneDepthView;
    ID3D11ShaderResourceView? sceneView;
    ID3D11Texture2D? resolveTexture;
    ID3D11RenderTargetView? resolveTarget;
    ID3D11ShaderResourceView? resolveView;
    readonly ID3D11VertexShader spriteVertex;
    readonly ID3D11PixelShader spritePixel;
    readonly ID3D11VertexShader meshVertex;
    readonly ID3D11PixelShader meshPixel;
    readonly ID3D11InputLayout spriteLayout;
    readonly ID3D11InputLayout meshLayout;
    readonly ID3D11Buffer quad;
    readonly ID3D11Buffer box;
    readonly ID3D11Buffer spriteConstants;
    readonly ID3D11Buffer meshConstants;
    readonly ID3D11BlendState blend;
    readonly ID3D11DepthStencilState meshDepth;
    readonly ID3D11DepthStencilState spriteDepth;
    readonly ID3D11DepthStencilState planeDepth;
    readonly ID3D11RasterizerState rasterizer;
    readonly ID3D11RasterizerState spriteRasterizer;
    readonly Dictionary<string, ID3D11ShaderResourceView> spriteViews = new();
    readonly Dictionary<string, (ID3D11Buffer Buffer, uint Count)> primitiveBuffers = new();
    readonly Dictionary<string, (ID3D11Buffer Buffer, uint Count)> importedBuffers = new();
    readonly Dictionary<(int Filter, int Address), ID3D11SamplerState> samplers = new();
    ID3D11ShaderResourceView? whiteView;
    bool disposed;

    GraphicsDevice(
        IDXGISwapChain swapChain,
        ID3D11Device device,
        ID3D11DeviceContext context,
        ID3D11RenderTargetView renderTarget,
        ID3D11DepthStencilView depthView,
        ID3D11Texture2D depthTexture,
        ID3D11VertexShader spriteVertex,
        ID3D11PixelShader spritePixel,
        ID3D11VertexShader meshVertex,
        ID3D11PixelShader meshPixel,
        ID3D11InputLayout spriteLayout,
        ID3D11InputLayout meshLayout,
        ID3D11Buffer quad,
        ID3D11Buffer box,
        ID3D11Buffer spriteConstants,
        ID3D11Buffer meshConstants,
        ID3D11BlendState blend,
        ID3D11DepthStencilState meshDepth,
        ID3D11DepthStencilState spriteDepth,
        ID3D11DepthStencilState planeDepth,
        ID3D11RasterizerState rasterizer,
        ID3D11RasterizerState spriteRasterizer)
    {
        this.swapChain = swapChain;
        this.device = device;
        this.context = context;
        this.renderTarget = renderTarget;
        this.depthView = depthView;
        this.depthTexture = depthTexture;
        this.spriteVertex = spriteVertex;
        this.spritePixel = spritePixel;
        this.meshVertex = meshVertex;
        this.meshPixel = meshPixel;
        this.spriteLayout = spriteLayout;
        this.meshLayout = meshLayout;
        this.quad = quad;
        this.box = box;
        this.spriteConstants = spriteConstants;
        this.meshConstants = meshConstants;
        this.blend = blend;
        this.meshDepth = meshDepth;
        this.spriteDepth = spriteDepth;
        this.planeDepth = planeDepth;
        this.rasterizer = rasterizer;
        this.spriteRasterizer = spriteRasterizer;
    }

    internal static GraphicsDevice? TryCreate(IntPtr window, int width, int height, PlayerQuality? quality = null)
    {
        width = Math.Max(1, width);
        height = Math.Max(1, height);
        quality ??= new PlayerQuality();
        int[] levels = { 0xb000, 0xa100, 0xa000 };
        foreach (int driver in new[] { DriverHardware, DriverWarp })
        {
            GraphicsDevice? created = TryDriver(window, width, height, driver, levels, quality);
            if (created != null) return created;
        }
        return null;
    }

    static GraphicsDevice? TryDriver(IntPtr window, int width, int height, int driver, int[] levels, PlayerQuality quality)
    {
        SwapChainDesc swap = new()
        {
            Width = (uint)width,
            Height = (uint)height,
            RefreshRateDenominator = 1,
            Format = FormatColor,
            SampleCount = 1,
            BufferUsage = 32,
            BufferCount = 1,
            OutputWindow = window,
            Windowed = 1,
            SwapEffect = 0
        };
        int hr = D3D11CreateDeviceAndSwapChain(
            IntPtr.Zero, driver, IntPtr.Zero, 0, levels, (uint)levels.Length, SdkVersion,
            ref swap, out IDXGISwapChain? swapChain, out ID3D11Device? device, out _, out ID3D11DeviceContext? context);
        if (hr < 0 || swapChain == null || device == null || context == null)
        {
            Release(swapChain);
            Release(device);
            Release(context);
            return null;
        }
        ID3D11RenderTargetView? renderTarget = null;
        ID3D11Texture2D? depthTexture = null;
        ID3D11DepthStencilView? depthView = null;
        ID3D11Texture2D? backbufferTexture = null;
        ID3D11VertexShader? gradeVertex = null;
        ID3D11PixelShader? gradePixel = null;
        ID3D11InputLayout? gradeLayout = null;
        ID3D11Buffer? gradeConstants = null;
        ID3D11VertexShader? spriteVertex = null;
        ID3D11PixelShader? spritePixel = null;
        ID3D11VertexShader? meshVertex = null;
        ID3D11PixelShader? meshPixel = null;
        ID3D11InputLayout? spriteLayout = null;
        ID3D11InputLayout? meshLayout = null;
        ID3D11Buffer? quad = null;
        ID3D11Buffer? box = null;
        ID3D11Buffer? spriteConstants = null;
        ID3D11Buffer? meshConstants = null;
        ID3D11BlendState? blend = null;
        ID3D11DepthStencilState? meshDepth = null;
        ID3D11DepthStencilState? spriteDepth = null;
        ID3D11DepthStencilState? planeDepth = null;
        ID3D11RasterizerState? rasterizer = null;
        ID3D11RasterizerState? spriteRasterizer = null;
        bool ready = false;
        try
        {
            if (!CreateTargets(device, swapChain, width, height, out renderTarget, out depthTexture, out depthView, out backbufferTexture) ||
                renderTarget == null || depthTexture == null || depthView == null || backbufferTexture == null)
            {
                return null;
            }
            if (!Compile(SpriteVertexShader, "vs_4_0", out byte[] spriteVsBytes) ||
                !Compile(SpritePixelShader, "ps_4_0", out byte[] spritePs) ||
                !Compile(MeshVertexShader, "vs_4_0", out byte[] meshVsBytes) ||
                !Compile(MeshPixelShader, "ps_4_0", out byte[] meshPs) ||
                !Compile(GradeVertexShader, "vs_4_0", out byte[] gradeVsBytes) ||
                !Compile(GradePixelShader, "ps_4_0", out byte[] gradePsBytes))
            {
                return null;
            }
            spriteVertex = CreateShader<ID3D11VertexShader>(device.CreateVertexShader, spriteVsBytes);
            spritePixel = CreateShader<ID3D11PixelShader>(device.CreatePixelShader, spritePs);
            meshVertex = CreateShader<ID3D11VertexShader>(device.CreateVertexShader, meshVsBytes);
            meshPixel = CreateShader<ID3D11PixelShader>(device.CreatePixelShader, meshPs);
            gradeVertex = CreateShader<ID3D11VertexShader>(device.CreateVertexShader, gradeVsBytes);
            gradePixel = CreateShader<ID3D11PixelShader>(device.CreatePixelShader, gradePsBytes);
            if (spriteVertex == null || spritePixel == null || meshVertex == null || meshPixel == null ||
                gradeVertex == null || gradePixel == null)
            {
                return null;
            }
            spriteLayout = CreateLayout(device, spriteVsBytes, new[]
            {
                Element("POSITION", FormatFloat2, 0)
            });
            meshLayout = CreateLayout(device, meshVsBytes, new[]
            {
                Element("POSITION", FormatFloat3, 0),
                Element("NORMAL", FormatFloat3, 12),
                Element("TEXCOORD", FormatFloat2, 24),
                InstanceElement(0, FormatFloat4, 0),
                InstanceElement(1, FormatFloat4, 16),
                InstanceElement(2, FormatFloat4, 32),
                InstanceElement(3, FormatFloat4, 48),
                InstanceElement(4, FormatFloat4, 64)
            });
            gradeLayout = CreateLayout(device, gradeVsBytes, new[]
            {
                Element("POSITION", FormatFloat2, 0)
            });
            quad = VertexBuffer(device, Quad());
            box = VertexBuffer(device, MeshData(Box(), GraphicsPrimitives.GetUvs("box")));
            spriteConstants = ConstantBuffer(device, 224);
            meshConstants = ConstantBuffer(device, 160);
            gradeConstants = ConstantBuffer(device, 16);
            blend = BlendState(device);
            meshDepth = DepthState(device, true, true);
            spriteDepth = DepthState(device, false, false);
            planeDepth = DepthState(device, true, false); // Preserve canvas sprite ordering.
            rasterizer = RasterState(device, 3);
            spriteRasterizer = RasterState(device, 1);
            if (spriteLayout == null || meshLayout == null || gradeLayout == null || quad == null || box == null ||
                spriteConstants == null || meshConstants == null || gradeConstants == null || blend == null ||
                meshDepth == null || spriteDepth == null || planeDepth == null || rasterizer == null ||
                spriteRasterizer == null)
            {
                return null;
            }
            var created = new GraphicsDevice(
                swapChain, device, context, renderTarget, depthView, depthTexture,
                spriteVertex, spritePixel, meshVertex, meshPixel, spriteLayout, meshLayout,
                quad, box, spriteConstants, meshConstants, blend, meshDepth, spriteDepth, planeDepth,
                rasterizer, spriteRasterizer);
            created.backbufferTexture = backbufferTexture;
            created.gradeVertex = gradeVertex;
            created.gradePixel = gradePixel;
            created.gradeLayout = gradeLayout;
            created.gradeConstants = gradeConstants;
            if (!created.ConfigureQuality(quality, width, height)) return null;
            ready = true;
            return created;
        }
        finally
        {
            if (!ready)
            {
                Release(renderTarget);
                Release(depthView);
                Release(depthTexture);
                Release(backbufferTexture);
                Release(gradeVertex);
                Release(gradePixel);
                Release(gradeLayout);
                Release(gradeConstants);
                Release(spriteVertex);
                Release(spritePixel);
                Release(meshVertex);
                Release(meshPixel);
                Release(spriteLayout);
                Release(meshLayout);
                Release(quad);
                Release(box);
                Release(spriteConstants);
                Release(meshConstants);
                Release(blend);
                Release(meshDepth);
                Release(spriteDepth);
                Release(planeDepth);
                Release(rasterizer);
                Release(spriteRasterizer);
                Release(context);
                Release(swapChain);
                Release(device);
            }
        }
    }

    internal void Render(GraphicsSceneState scene, int pixelWidth, int pixelHeight, float scale)
    {
        if (DrawFrame(scene, pixelWidth, pixelHeight, scale)) swapChain.Present(1, 0);
    }

    internal bool ConfigureQuality(PlayerQuality quality, int width, int height)
    {
        gradeEnabled = quality.Grade;
        gradeContrast = quality.Contrast;
        gradeBrightness = quality.Brightness;
        gradeSaturate = quality.Saturate;
        samples = 1;
        int requested = quality.Msaa;
        if (requested > 1)
        {
            int hr = device.CheckMultisampleQualityLevels(FormatColor, (uint)requested, out uint levels);
            if (hr >= 0 && levels > 0)
            {
                samples = requested;
            }
            else
            {
                Console.Error.WriteLine($"MSAA {requested} is unavailable.");
            }
        }
        if (!samplesConfigured(width, height))
        {
            if (samples > 1)
            {
                Console.Error.WriteLine($"MSAA {requested} is unavailable.");
                samples = 1;
                if (!samplesConfigured(width, height))
                {
                    gradeEnabled = false;
                    samplesConfigured(width, height);
                }
            }
            else
            {
                gradeEnabled = false;
                samplesConfigured(width, height);
            }
        }
        return true;
    }

    bool samplesConfigured(int width, int height)
    {
        ReleaseOffscreen();
        if (samples <= 1 && !gradeEnabled) return true;
        uint sampleCount = (uint)samples;
        Texture2DDesc sceneDesc = new()
        {
            Width = (uint)width,
            Height = (uint)height,
            MipLevels = 1,
            ArraySize = 1,
            Format = FormatColor,
            SampleCount = sampleCount,
            BindFlags = sampleCount == 1 ? 0x28u : 0x20u
        };
        if (device.CreateTexture2D(ref sceneDesc, IntPtr.Zero, out ID3D11Texture2D? sceneTexture) < 0 || sceneTexture == null)
        {
            ReleaseOffscreen();
            return false;
        }
        this.sceneTexture = sceneTexture;
        if (sampleCount == 1)
        {
            if (device.CreateRenderTargetView(sceneTexture, IntPtr.Zero, out ID3D11RenderTargetView? sceneTarget) < 0 || sceneTarget == null ||
                device.CreateShaderResourceView(sceneTexture, IntPtr.Zero, out ID3D11ShaderResourceView? sceneView) < 0 || sceneView == null)
            {
                ReleaseOffscreen();
                return false;
            }
            this.sceneTarget = sceneTarget;
            this.sceneView = sceneView;
        }
        else
        {
            if (device.CreateRenderTargetView(sceneTexture, IntPtr.Zero, out ID3D11RenderTargetView? sceneTarget) < 0 || sceneTarget == null)
            {
                ReleaseOffscreen();
                return false;
            }
            this.sceneTarget = sceneTarget;
            if (gradeEnabled)
            {
                Texture2DDesc resolveDesc = new()
                {
                    Width = (uint)width,
                    Height = (uint)height,
                    MipLevels = 1,
                    ArraySize = 1,
                    Format = FormatColor,
                    SampleCount = 1,
                    BindFlags = 0x28u
                };
                if (device.CreateTexture2D(ref resolveDesc, IntPtr.Zero, out ID3D11Texture2D? resolveTexture) < 0 || resolveTexture == null ||
                    device.CreateRenderTargetView(resolveTexture, IntPtr.Zero, out ID3D11RenderTargetView? resolveTarget) < 0 || resolveTarget == null ||
                    device.CreateShaderResourceView(resolveTexture, IntPtr.Zero, out ID3D11ShaderResourceView? resolveView) < 0 || resolveView == null)
                {
                    ReleaseOffscreen();
                    return false;
                }
                this.resolveTexture = resolveTexture;
                this.resolveTarget = resolveTarget;
                this.resolveView = resolveView;
            }
        }
        Texture2DDesc depthDesc = new()
        {
            Width = (uint)width,
            Height = (uint)height,
            MipLevels = 1,
            ArraySize = 1,
            Format = FormatDepth,
            SampleCount = sampleCount,
            BindFlags = BindDepth
        };
        if (device.CreateTexture2D(ref depthDesc, IntPtr.Zero, out ID3D11Texture2D? sceneDepthTexture) < 0 || sceneDepthTexture == null ||
            device.CreateDepthStencilView(sceneDepthTexture, IntPtr.Zero, out ID3D11DepthStencilView? sceneDepthView) < 0 || sceneDepthView == null)
        {
            ReleaseOffscreen();
            return false;
        }
        this.sceneDepthTexture = sceneDepthTexture;
        this.sceneDepthView = sceneDepthView;
        return true;
    }

    void ReleaseOffscreen()
    {
        Release(sceneTarget);
        Release(sceneDepthView);
        Release(sceneDepthTexture);
        Release(sceneTexture);
        Release(sceneView);
        Release(resolveTarget);
        Release(resolveView);
        Release(resolveTexture);
        sceneTarget = null;
        sceneDepthView = null;
        sceneDepthTexture = null;
        sceneTexture = null;
        sceneView = null;
        resolveTarget = null;
        resolveView = null;
        resolveTexture = null;
    }

    void PresentQuality(int width, int height)
    {
        if (sceneTarget == null) return;
        if (samples > 1)
        {
            if (gradeEnabled)
            {
                if (resolveTexture != null && resolveView != null)
                {
                    context.ResolveSubresource(resolveTexture, 0, sceneTexture!, 0, FormatColor);
                    DrawGrade(resolveView, width, height);
                }
            }
            else if (backbufferTexture != null)
            {
                context.ResolveSubresource(backbufferTexture, 0, sceneTexture!, 0, FormatColor);
            }
        }
        else if (gradeEnabled && sceneView != null)
        {
            DrawGrade(sceneView, width, height);
        }
    }

    void DrawGrade(ID3D11ShaderResourceView view, int width, int height)
    {
        if (gradeVertex == null || gradePixel == null || gradeLayout == null || gradeConstants == null) return;
        context.OMSetRenderTargets(1, new[] { renderTarget }, null);
        context.RSSetViewports(1, new[]
        {
            new Viewport { Width = width, Height = height, MaxDepth = 1 }
        });
        context.RSSetState(spriteRasterizer);
        context.IASetPrimitiveTopology(TopologyTriangle);
        context.IASetInputLayout(gradeLayout);
        context.IASetVertexBuffers(0, 1, new[] { quad }, new uint[] { 8 }, new uint[] { 0 });
        context.VSSetShader(gradeVertex, IntPtr.Zero, 0);
        context.PSSetShader(gradePixel, IntPtr.Zero, 0);
        context.VSSetConstantBuffers(0, 1, new[] { gradeConstants });
        context.PSSetConstantBuffers(0, 1, new[] { gradeConstants });
        context.OMSetDepthStencilState(spriteDepth, 0);
        context.OMSetBlendState(null, new[] { 1f, 1f, 1f, 1f }, 0xffffffff);
        WriteConstants(gradeConstants, new[] { gradeContrast, gradeBrightness, gradeSaturate, 0f });
        context.PSSetShaderResources(0, 1, new[] { view });
        ID3D11SamplerState? sampler = SamplerFor(0x15, 3);
        if (sampler != null) context.PSSetSamplers(0, 1, new[] { sampler });
        context.Draw(6, 0);
    }

    internal bool DrawFrame(GraphicsSceneState scene, int pixelWidth, int pixelHeight, float scale)
    {
        if (disposed || pixelWidth < 1 || pixelHeight < 1) return false;
        ID3D11RenderTargetView activeTarget = sceneTarget ?? renderTarget;
        ID3D11DepthStencilView activeDepth = sceneDepthView ?? depthView;
        context.OMSetRenderTargets(1, new[] { activeTarget }, activeDepth);
        context.RSSetViewports(1, new[]
        {
            new Viewport
            {
                Width = pixelWidth,
                Height = pixelHeight,
                MaxDepth = 1
            }
        });
        context.RSSetState(rasterizer);
        float[] clear = scene.SkyOn
            ? new[] { scene.SkyR, scene.SkyG, scene.SkyB, 1f }
            : new[] { scene.ClearR, scene.ClearG, scene.ClearB, 1f };
        context.ClearRenderTargetView(activeTarget, clear);
        context.ClearDepthStencilView(activeDepth, 1, 1, 0);
        float aspect = pixelHeight == 0 ? 1 : (float)pixelWidth / pixelHeight;
        float[] view = new float[16];
        string? cameraError = GraphicsMath.LookAt(
            scene.CameraX, scene.CameraY, scene.CameraZ,
            scene.TargetX, scene.TargetY, scene.TargetZ, view);
        if (cameraError != null) return false;
        float[] projection = scene.Projection == "orthographic"
            ? GraphicsProjection.Orthographic(scene.CameraSize, aspect, scene.Near, scene.Far)
            : GraphicsMath.Perspective(scene.Fov, aspect, scene.Near, scene.Far);
        float[] viewProjection = GraphicsMath.Multiply(projection, view);
        context.IASetPrimitiveTopology(TopologyTriangle);
        float[] blendFactors = { 1f, 1f, 1f, 1f };
        int pipeline = -1;
        void SetPipeline(int next)
        {
            if (pipeline == next) return;
            bool mesh = next < 2;
            if (pipeline < 0 || mesh != (pipeline < 2))
            {
                context.RSSetState(mesh ? rasterizer : spriteRasterizer);
                context.IASetInputLayout(mesh ? meshLayout : spriteLayout);
                if (!mesh) context.IASetVertexBuffers(0, 1, new[] { quad }, new uint[] { 8 }, new uint[] { 0 });
                context.VSSetShader(mesh ? meshVertex : spriteVertex, IntPtr.Zero, 0);
                context.PSSetShader(mesh ? meshPixel : spritePixel, IntPtr.Zero, 0);
                context.VSSetConstantBuffers(0, 1, new[] { mesh ? meshConstants : spriteConstants });
                context.PSSetConstantBuffers(0, 1, new[] { mesh ? meshConstants : spriteConstants });
            }
            context.OMSetDepthStencilState(next == 0 ? meshDepth : next == 2 ? spriteDepth : planeDepth, 0);
            context.OMSetBlendState(next == 0 ? null : blend, blendFactors, 0xffffffff);
            pipeline = next;
        }
        void DrawMeshGroup(IReadOnlyList<GraphicsNode> group, bool transparent)
        {
            if (group.Count == 0) return;
            GraphicsNode first = group[0];
            SetPipeline(transparent ? 1 : 0);
            ID3D11Buffer mesh = box;
            ID3D11Buffer? transientMesh = null;
            uint count = 36;
            if (first.MeshVertices != null)
            {
                if (first.Skinned)
                {
                    ID3D11Buffer? buffer = VertexBuffer(device, MeshData(first.MeshVertices, first.MeshUvs!));
                    if (buffer == null) return;
                    transientMesh = buffer;
                    mesh = buffer;
                    count = (uint)(first.MeshVertices.Length / 6);
                }
                else
                {
                    if (!importedBuffers.TryGetValue(first.MeshPath, out var imported))
                    {
                        ID3D11Buffer? buffer = VertexBuffer(device, MeshData(first.MeshVertices, first.MeshUvs!));
                        if (buffer == null) return;
                        imported = (buffer, (uint)(first.MeshVertices.Length / 6));
                        importedBuffers[first.MeshPath] = imported;
                    }
                    mesh = imported.Buffer;
                    count = imported.Count;
                }
            }
            else if (first.Shape != "box")
            {
                if (!primitiveBuffers.TryGetValue(first.Shape, out var primitive))
                {
                    float[] vertices = Primitive(first.Shape);
                    ID3D11Buffer? buffer = VertexBuffer(device, MeshData(vertices, GraphicsPrimitives.GetUvs(first.Shape)));
                    if (buffer == null) return;
                    primitive = (buffer, (uint)(vertices.Length / 6));
                    primitiveBuffers[first.Shape] = primitive;
                }
                mesh = primitive.Buffer;
                count = primitive.Count;
            }
            float[] instanceData = new float[group.Count * 20];
            for (int item = 0; item < group.Count; item++)
            {
                GraphicsNode node = group[item];
                float[] model = Model(node);
                Array.Copy(model, 0, instanceData, item * 20, 16);
                float red = node.Color[0], green = node.Color[1], blue = node.Color[2], alpha = node.Color[3];
                if (node.Material != null)
                {
                    float[] tint = GraphicsWorld.ToColor(node.Material.Color);
                    red *= tint[0]; green *= tint[1]; blue *= tint[2]; alpha *= tint[3];
                }
                if (scene.FogOn)
                {
                    double distance = Distance(node);
                    float amount = (float)scene.FogAmount(distance);
                    red += (scene.FogR - red) * amount;
                    green += (scene.FogG - green) * amount;
                    blue += (scene.FogB - blue) * amount;
                }
                instanceData[item * 20 + 16] = red;
                instanceData[item * 20 + 17] = green;
                instanceData[item * 20 + 18] = blue;
                instanceData[item * 20 + 19] = alpha;
            }
            ID3D11Buffer? instances = VertexBuffer(device, instanceData);
            if (instances == null) return;
            context.IASetVertexBuffers(0, 2, new[] { mesh, instances }, new uint[] { 32, 80 }, new uint[] { 0, 0 });
            float[] constants = new float[40];
            Array.Copy(viewProjection, 0, constants, 0, 16);
            constants[36] = first.Material != null ? (float)first.Material.Cutoff : 0f;
            constants[37] = first.Material != null && first.Material.Shader == "unlit" ? 1f : 0f;
            WriteConstants(meshConstants, constants);
            string albedo = first.Material?.Albedo ?? "";
            SpriteImages.Sampling(albedo, out int meshFilter, out int meshAddress);
            ID3D11SamplerState? meshSampler = SamplerFor(meshFilter, meshAddress);
            ID3D11ShaderResourceView? meshView = SpriteView(albedo);
            if (meshSampler != null) context.PSSetSamplers(0, 1, new[] { meshSampler });
            if (meshView != null) context.PSSetShaderResources(0, 1, new[] { meshView });
            context.DrawInstanced(count, (uint)group.Count, 0, 0);
            Release(instances);
            if (transientMesh != null) Release(transientMesh);
        }
        void DrawSprite(GraphicsNode node)
        {
            GraphicsProjection.Rectangle? projected = !node.Plane && node.Space == "world"
                ? GraphicsProjection.Sprite(view, scene.Projection, scene.CameraSize, scene.Fov,
                    node.X, node.Y, node.Z, node.Width, node.Height, pixelWidth / scale, pixelHeight / scale,
                    scene.Near, scene.Far)
                : new GraphicsProjection.Rectangle(node.X, node.Y, node.Width, node.Height);
            if (projected == null) return;
            SetPipeline(node.Plane ? 3 : 2);
            GraphicsProjection.Rectangle rect = projected.Value;
            float[] constants = new float[56];
            constants[0] = pixelWidth;
            constants[1] = pixelHeight;
            constants[4] = (float)rect.X;
            constants[5] = (float)rect.Y;
            constants[6] = (float)rect.Width;
            constants[7] = (float)rect.Height;
            constants[8] = (float)node.AnchorX;
            constants[9] = (float)node.AnchorY;
            constants[10] = (float)(node.Rotation * Math.PI / 180.0);
            constants[11] = scale;
            constants[12] = node.Color[0];
            constants[13] = node.Color[1];
            constants[14] = node.Color[2];
            constants[15] = node.Color[3];
            constants[16] = node.Circle ? 1 : 0;
            constants[20] = node.U0;
            constants[21] = node.V0;
            constants[22] = node.U1;
            constants[23] = node.V1;
            Array.Copy(viewProjection, 0, constants, 24, 16);
            constants[40] = (float)node.X;
            constants[41] = (float)node.Y;
            constants[42] = (float)node.Z;
            constants[43] = node.Plane ? 1 : 0;
            constants[44] = (float)node.RightX;
            constants[45] = (float)node.RightY;
            constants[46] = (float)node.RightZ;
            constants[48] = (float)node.DownX;
            constants[49] = (float)node.DownY;
            constants[50] = (float)node.DownZ;
            constants[52] = (float)(node.HasEndDown ? node.EndDownX : node.DownX);
            constants[53] = (float)(node.HasEndDown ? node.EndDownY : node.DownY);
            constants[54] = (float)(node.HasEndDown ? node.EndDownZ : node.DownZ);
            WriteConstants(spriteConstants, constants);
            SpriteImages.Sampling(node.Image, out int filter, out int address);
            if (node.Tile) address = 1;
            ID3D11SamplerState? sampler = SamplerFor(filter, address);
            if (sampler != null)
            {
                context.PSSetSamplers(0, 1, new[] { sampler });
            }
            ID3D11ShaderResourceView? spriteView = SpriteView(node.Image);
            if (spriteView != null)
            {
                context.PSSetShaderResources(0, 1, new[] { spriteView });
            }
            context.Draw(6, 0);
        }
        bool IsTransparent(GraphicsNode node) =>
            node.Mesh && node.Material?.Blend == "alpha" && node.Material.Cutoff == 0;
        bool SameMeshGroup(GraphicsNode left, GraphicsNode right)
        {
            if (left.Skinned || right.Skinned) return false;
            string leftKey = left.MeshVertices != null ? left.MeshPath : left.Shape;
            string rightKey = right.MeshVertices != null ? right.MeshPath : right.Shape;
            if (leftKey != rightKey) return false;
            if (left.Material == null && right.Material == null) return true;
            if (left.Material == null || right.Material == null) return false;
            return left.Material.Shader == right.Material.Shader &&
                left.Material.Albedo == right.Material.Albedo &&
                left.Material.Blend == right.Material.Blend &&
                left.Material.Color == right.Material.Color;
        }
        double Distance(GraphicsNode node)
        {
            double x = node.X, y = node.Y, z = node.Z;
            if (node.Plane)
            {
                x += node.RightX * 0.5 + (node.DownX + (node.HasEndDown ? node.EndDownX : node.DownX)) * 0.25;
                y += node.RightY * 0.5 + (node.DownY + (node.HasEndDown ? node.EndDownY : node.DownY)) * 0.25;
                z += node.RightZ * 0.5 + (node.DownZ + (node.HasEndDown ? node.EndDownZ : node.DownZ)) * 0.25;
            }
            double dx = x - scene.CameraX, dy = y - scene.CameraY, dz = z - scene.CameraZ;
            return Math.Sqrt(dx * dx + dy * dy + dz * dz);
        }
        List<GraphicsNode> opaqueMeshes = scene.Order.Where(node => node.Mesh && !IsTransparent(node)).ToList();
        int opaqueStart = 0;
        while (opaqueStart < opaqueMeshes.Count)
        {
            GraphicsNode first = opaqueMeshes[opaqueStart];
            int opaqueEnd = opaqueStart + 1;
            while (opaqueEnd < opaqueMeshes.Count && SameMeshGroup(first, opaqueMeshes[opaqueEnd])) opaqueEnd++;
            var group = new List<GraphicsNode>();
            for (int item = opaqueStart; item < opaqueEnd; item++) group.Add(opaqueMeshes[item]);
            DrawMeshGroup(group, false);
            opaqueStart = opaqueEnd;
        }

        List<GraphicsNode> transparentMeshes = scene.Order.Where(IsTransparent)
            .OrderByDescending(Distance).ToList();
        if (transparentMeshes.Count == 0)
        {
            foreach (GraphicsNode node in scene.Order) if (!node.Mesh) DrawSprite(node);
            PresentQuality(pixelWidth, pixelHeight);
            return true;
        }
        List<GraphicsNode> sprites = scene.Order.Where(node => !node.Mesh).ToList();
        var slots = new List<GraphicsNode>[sprites.Count + 1];
        int lastPlane = sprites.FindLastIndex(node => node.Plane);
        int firstOverlay = sprites.FindIndex(node => !node.Plane);
        int lastSlot = firstOverlay < 0 ? sprites.Count : firstOverlay;
        int previousSlot = 0;
        foreach (GraphicsNode mesh in transparentMeshes)
        {
            int slot = lastPlane + 1;
            double distance = Distance(mesh);
            for (int i = 0; i <= lastPlane; i++)
                if (sprites[i].Plane && Distance(sprites[i]) <= distance) { slot = i; break; }
            slot = Math.Min(Math.Max(slot, previousSlot), lastSlot);
            (slots[slot] ??= new List<GraphicsNode>()).Add(mesh);
            previousSlot = slot;
        }
        for (int i = 0; i <= sprites.Count; i++)
        {
            if (slots[i] != null) foreach (GraphicsNode mesh in slots[i]) DrawMeshGroup(new[] { mesh }, true);
            if (i < sprites.Count) DrawSprite(sprites[i]);
        }
        PresentQuality(pixelWidth, pixelHeight);
        return true;
    }

    internal bool Resize(int width, int height)
    {
        if (disposed) return false;
        width = Math.Max(1, width);
        height = Math.Max(1, height);
        context.OMSetRenderTargets(0, null, null);
        Release(renderTarget);
        Release(depthView);
        Release(depthTexture);
        Release(backbufferTexture);
        renderTarget = null!;
        depthView = null!;
        depthTexture = null!;
        backbufferTexture = null;
        ReleaseOffscreen();
        int hr = swapChain.ResizeBuffers(0, (uint)width, (uint)height, FormatColor, 0);
        if (hr < 0) return false;
        if (!CreateTargets(device, swapChain, width, height, out renderTarget, out depthTexture, out depthView, out backbufferTexture)) return false;
        if (!samplesConfigured(width, height) && samples > 1)
        {
            samples = 1;
            if (!samplesConfigured(width, height)) return false;
        }
        return true;
    }

    void EnsureSpriteResources()
    {
        if (whiteView == null)
        {
            whiteView = MakeTexture(new byte[] { 255, 255, 255, 255 }, 1, 1);
        }
    }

    ID3D11SamplerState? SamplerFor(int filter, int address)
    {
        var key = (filter, address);
        if (samplers.TryGetValue(key, out ID3D11SamplerState? cached)) return cached;
        var sampler = new SamplerDesc
        {
            Filter = filter,
            AddressU = address,
            AddressV = address,
            AddressW = address,
            MaxAnisotropy = 1,
            ComparisonFunc = 1,
            MaxLOD = 0
        };
        int hr = device.CreateSamplerState(ref sampler, out ID3D11SamplerState? created);
        if (hr < 0 || created == null) return null;
        samplers[key] = created;
        return created;
    }

    ID3D11ShaderResourceView? SpriteView(string image)
    {
        EnsureSpriteResources();
        if (string.IsNullOrEmpty(image)) return whiteView;
        string file = SpriteImages.FilePath(image);
        if (spriteViews.TryGetValue(file, out ID3D11ShaderResourceView? cached)) return cached;
        if (!SpriteImages.TryGet(file, out SpriteImage? sprite) || sprite == null) return whiteView;
        ID3D11ShaderResourceView? view = MakeTexture(sprite.Rgba, sprite.Width, sprite.Height);
        if (view == null) return whiteView;
        spriteViews[file] = view;
        return view;
    }

    ID3D11ShaderResourceView? MakeTexture(byte[] rgba, int width, int height)
    {
        var desc = new Texture2DDesc
        {
            Width = (uint)width,
            Height = (uint)height,
            MipLevels = 1,
            ArraySize = 1,
            Format = 28,
            SampleCount = 1,
            Usage = 0,
            BindFlags = 8
        };
        int hr = device.CreateTexture2D(ref desc, IntPtr.Zero, out ID3D11Texture2D? texture);
        if (hr < 0 || texture == null) return null;
        GCHandle pin = GCHandle.Alloc(rgba, GCHandleType.Pinned);
        try
        {
            context.UpdateSubresource(texture, 0, IntPtr.Zero, pin.AddrOfPinnedObject(), (uint)(width * 4), 0);
        }
        finally
        {
            pin.Free();
        }
        hr = device.CreateShaderResourceView(texture, IntPtr.Zero, out ID3D11ShaderResourceView? view);
        Release(texture);
        return hr < 0 ? null : view;
    }

    public void Dispose()
    {
        if (disposed) return;
        disposed = true;
        try
        {
            context.OMSetRenderTargets(0, null, null);
        }
        catch (Exception)
        {
            // The device may already be gone.
        }
        Release(renderTarget);
        Release(depthView);
        Release(depthTexture);
        Release(backbufferTexture);
        ReleaseOffscreen();
        Release(gradeVertex);
        Release(gradePixel);
        Release(gradeLayout);
        Release(gradeConstants);
        Release(spriteVertex);
        Release(spritePixel);
        Release(meshVertex);
        Release(meshPixel);
        Release(spriteLayout);
        Release(meshLayout);
        Release(quad);
        Release(box);
        foreach (var primitive in primitiveBuffers.Values) Release(primitive.Buffer);
        primitiveBuffers.Clear();
        foreach (var imported in importedBuffers.Values) Release(imported.Buffer);
        importedBuffers.Clear();
        Release(spriteConstants);
        Release(meshConstants);
        Release(blend);
        Release(meshDepth);
        Release(spriteDepth);
        Release(planeDepth);
        Release(rasterizer);
        Release(spriteRasterizer);
        foreach (ID3D11ShaderResourceView view in spriteViews.Values) Release(view);
        spriteViews.Clear();
        Release(whiteView);
        foreach (ID3D11SamplerState sampler in samplers.Values) Release(sampler);
        samplers.Clear();
        Release(context);
        Release(swapChain);
        Release(device);
    }

    static float[] Model(GraphicsNode node)
    {
        float[] spinX = GraphicsMath.RotationX(node.RotationX);
        float[] spinY = GraphicsMath.RotationY(node.RotationY);
        float[] spinZ = GraphicsMath.RotationZ(node.RotationZ);
        float[] scale = GraphicsMath.Scaling(node.Width, node.Height, node.Depth);
        float[] translation = GraphicsMath.Translation(node.X, node.Y, node.Z);
        return GraphicsMath.Multiply(
            translation,
            GraphicsMath.Multiply(spinZ, GraphicsMath.Multiply(spinY, GraphicsMath.Multiply(spinX, scale))));
    }

    void WriteConstants(ID3D11Buffer buffer, float[] values)
    {
        byte[] bytes = new byte[values.Length * sizeof(float)];
        Buffer.BlockCopy(values, 0, bytes, 0, bytes.Length);
        GCHandle pin = GCHandle.Alloc(bytes, GCHandleType.Pinned);
        try
        {
            context.UpdateSubresource(buffer, 0, IntPtr.Zero, pin.AddrOfPinnedObject(), 0, 0);
        }
        finally
        {
            pin.Free();
        }
    }

    static bool CreateTargets(
        ID3D11Device device,
        IDXGISwapChain swapChain,
        int width,
        int height,
        out ID3D11RenderTargetView renderTarget,
        out ID3D11Texture2D depthTexture,
        out ID3D11DepthStencilView depthView,
        out ID3D11Texture2D backbufferTexture)
    {
        renderTarget = null!;
        depthTexture = null!;
        depthView = null!;
        backbufferTexture = null!;
        Guid textureId = TextureGuid;
        int hr = swapChain.GetBuffer(0, ref textureId, out ID3D11Texture2D color);
        if (hr < 0 || color == null) return false;
        hr = device.CreateRenderTargetView(color, IntPtr.Zero, out renderTarget);
        if (hr < 0 || renderTarget == null)
        {
            Release(color);
            return false;
        }
        backbufferTexture = color;
        Texture2DDesc depthDesc = new()
        {
            Width = (uint)width,
            Height = (uint)height,
            MipLevels = 1,
            ArraySize = 1,
            Format = FormatDepth,
            SampleCount = 1,
            BindFlags = BindDepth
        };
        hr = device.CreateTexture2D(ref depthDesc, IntPtr.Zero, out depthTexture);
        if (hr < 0 || depthTexture == null) return false;
        hr = device.CreateDepthStencilView(depthTexture, IntPtr.Zero, out depthView);
        return hr >= 0 && depthView != null;
    }

    static ID3D11Buffer? VertexBuffer(ID3D11Device device, float[] vertices)
    {
        byte[] bytes = new byte[vertices.Length * sizeof(float)];
        Buffer.BlockCopy(vertices, 0, bytes, 0, bytes.Length);
        GCHandle pin = GCHandle.Alloc(bytes, GCHandleType.Pinned);
        IntPtr data = IntPtr.Zero;
        try
        {
            data = Marshal.AllocHGlobal(IntPtr.Size + 8);
            Marshal.WriteIntPtr(data, pin.AddrOfPinnedObject());
            Marshal.WriteInt32(data, IntPtr.Size, 0);
            Marshal.WriteInt32(data, IntPtr.Size + 4, 0);
            BufferDesc desc = new()
            {
                ByteWidth = (uint)bytes.Length,
                Usage = UsageImmutable,
                BindFlags = BindVertex
            };
            int hr = device.CreateBuffer(ref desc, data, out ID3D11Buffer buffer);
            return hr >= 0 ? buffer : null;
        }
        finally
        {
            if (data != IntPtr.Zero) Marshal.FreeHGlobal(data);
            pin.Free();
        }
    }

    static ID3D11Buffer? ConstantBuffer(ID3D11Device device, int bytes)
    {
        BufferDesc desc = new()
        {
            ByteWidth = (uint)bytes,
            Usage = UsageDefault,
            BindFlags = BindConstant
        };
        int hr = device.CreateBuffer(ref desc, IntPtr.Zero, out ID3D11Buffer buffer);
        return hr >= 0 ? buffer : null;
    }

    static ID3D11InputLayout? CreateLayout(ID3D11Device device, byte[] bytecode, InputElement[] elements)
    {
        GCHandle pin = GCHandle.Alloc(bytecode, GCHandleType.Pinned);
        try
        {
            int hr = device.CreateInputLayout(
                elements, (uint)elements.Length, pin.AddrOfPinnedObject(), (IntPtr)bytecode.Length,
                out ID3D11InputLayout layout);
            return hr >= 0 ? layout : null;
        }
        finally
        {
            pin.Free();
        }
    }

    static InputElement Element(string semantic, int format, uint offset)
    {
        return new InputElement
        {
            SemanticName = semantic,
            Format = format,
            AlignedByteOffset = offset
        };
    }

    static InputElement InstanceElement(uint index, int format, uint offset)
    {
        return new InputElement
        {
            SemanticName = "INSTANCE",
            SemanticIndex = index,
            Format = format,
            InputSlot = 1,
            AlignedByteOffset = offset,
            InputSlotClass = 1,
            InstanceDataStepRate = 1
        };
    }

    static T? CreateShader<T>(ShaderCreator<T> create, byte[] bytecode) where T : class
    {
        GCHandle pin = GCHandle.Alloc(bytecode, GCHandleType.Pinned);
        try
        {
            int hr = create(pin.AddrOfPinnedObject(), (IntPtr)bytecode.Length, IntPtr.Zero, out T shader);
            return hr < 0 ? null : shader;
        }
        finally
        {
            pin.Free();
        }
    }

    delegate int ShaderCreator<T>(IntPtr bytecode, IntPtr length, IntPtr linkage, out T shader);

    static ID3D11BlendState? BlendState(ID3D11Device device)
    {
        RenderTargetBlendDesc target = new()
        {
            BlendEnable = 1,
            SrcBlend = 5,
            DestBlend = 6,
            BlendOp = 1,
            SrcBlendAlpha = 5,
            DestBlendAlpha = 6,
            BlendOpAlpha = 1,
            RenderTargetWriteMask = 15
        };
        BlendDesc desc = new()
        {
            RenderTarget = new RenderTargetBlendDesc[8]
        };
        desc.RenderTarget[0] = target;
        int hr = device.CreateBlendState(ref desc, out ID3D11BlendState state);
        return hr >= 0 ? state : null;
    }

    static ID3D11DepthStencilState? DepthState(ID3D11Device device, bool enabled, bool write)
    {
        DepthStencilOpDesc face = new()
        {
            StencilFailOp = 1,
            StencilDepthFailOp = 1,
            StencilPassOp = 1,
            StencilFunc = 8
        };
        DepthStencilDesc desc = new()
        {
            DepthEnable = enabled ? 1 : 0,
            DepthWriteMask = write ? 1 : 0,
            DepthFunc = write ? 2 : 4,
            StencilReadMask = 255,
            StencilWriteMask = 255,
            FrontFace = face,
            BackFace = face
        };
        int hr = device.CreateDepthStencilState(ref desc, out ID3D11DepthStencilState state);
        return hr >= 0 ? state : null;
    }

    static ID3D11RasterizerState? RasterState(ID3D11Device device, int cullMode)
    {
        RasterizerDesc desc = new()
        {
            FillMode = 3,
            CullMode = cullMode,
            FrontCounterClockwise = 1,
            DepthClipEnable = 1
        };
        int hr = device.CreateRasterizerState(ref desc, out ID3D11RasterizerState state);
        return hr >= 0 ? state : null;
    }

    static bool Compile(string source, string target, out byte[] bytecode)
    {
        bytecode = Array.Empty<byte>();
        byte[] text = System.Text.Encoding.UTF8.GetBytes(source);
        int hr;
        ID3DBlob code;
        ID3DBlob errors;
        try
        {
            hr = D3DCompile(
                text, (IntPtr)text.Length, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero,
                "main", target, 0, 0, out code, out errors);
        }
        catch (DllNotFoundException)
        {
            return false;
        }
        if (hr < 0 || code == null)
        {
            Release(errors);
            Release(code);
            return false;
        }
        int size = (int)code.GetBufferSize();
        bytecode = new byte[size];
        Marshal.Copy(code.GetBufferPointer(), bytecode, 0, size);
        Release(code);
        Release(errors);
        return true;
    }

    static void Release(object? com)
    {
        if (com != null && Marshal.IsComObject(com))
        {
            Marshal.ReleaseComObject(com);
        }
    }

    static float[] Quad()
    {
        return new float[]
        {
            0, 0, 1, 0, 1, 1,
            0, 0, 1, 1, 0, 1
        };
    }

    static float[] Box() => GraphicsPrimitives.Get("box");

    static float[] Primitive(string shape) => GraphicsPrimitives.Get(shape);

    static float[] MeshData(float[] vertices, float[] uvs)
    {
        int count = vertices.Length / 6;
        var result = new float[count * 8];
        for (int i = 0; i < count; i++)
        {
            Array.Copy(vertices, i * 6, result, i * 8, 6);
            Array.Copy(uvs, i * 2, result, i * 8 + 6, 2);
        }
        return result;
    }

    const string SpriteVertexShader = """
        cbuffer Sprite : register(b0) {
          float2 resolution : packoffset(c0);
          float4 rect : packoffset(c1);
          float2 anchor : packoffset(c2);
          float rotation : packoffset(c2.z);
          float scale : packoffset(c2.w);
          float4 color : packoffset(c3);
          float circle : packoffset(c4);
          float4 uvWindow : packoffset(c5);
          float4x4 viewProjection : packoffset(c6);
          float4 worldOrigin : packoffset(c10);
          float4 worldRight : packoffset(c11);
          float4 worldDown : packoffset(c12);
          float4 worldEndDown : packoffset(c13);
        };
        struct VsIn { float2 corner : POSITION; };
        struct VsOut { float4 position : SV_Position; float2 uv : TEXCOORD0; float2 local : TEXCOORD1; };
        VsOut main(VsIn input) {
          VsOut output;
          float2 offset = (input.corner - anchor) * rect.zw;
          float c = cos(rotation);
          float s = sin(rotation);
          float2 rotated = float2(c * offset.x - s * offset.y, s * offset.x + c * offset.y);
          float2 pixel = (rect.xy + rotated) * scale;
          float2 clip = float2(pixel.x / resolution.x * 2.0 - 1.0, 1.0 - pixel.y / resolution.y * 2.0);
          output.position = worldOrigin.w > 0.5
            ? mul(viewProjection, float4(worldOrigin.xyz + input.corner.x * worldRight.xyz + input.corner.y * lerp(worldDown.xyz, worldEndDown.xyz, input.corner.x), 1.0))
            : float4(clip, 0.0, 1.0);
          if (worldOrigin.w > 0.5) output.position.z = (output.position.z + output.position.w) * 0.5;
          output.local = input.corner;
          output.uv = lerp(uvWindow.xy, uvWindow.zw, input.corner);
          return output;
        }
        """;

    const string SpritePixelShader = """
        cbuffer Sprite : register(b0) {
          float2 resolution : packoffset(c0);
          float4 rect : packoffset(c1);
          float2 anchor : packoffset(c2);
          float rotation : packoffset(c2.z);
          float scale : packoffset(c2.w);
          float4 color : packoffset(c3);
          float circle : packoffset(c4);
          float4 uvWindow : packoffset(c5);
        };
        Texture2D spriteImage : register(t0);
        SamplerState spriteSampler : register(s0);
        struct PsIn { float4 position : SV_Position; float2 uv : TEXCOORD0; float2 local : TEXCOORD1; };
        float4 main(PsIn input) : SV_Target {
          if (circle > 0.5) {
            float2 d = input.local - float2(0.5, 0.5);
            if (dot(d, d) > 0.25) discard;
          }
          return color * spriteImage.Sample(spriteSampler, input.uv);
        }
        """;

    const string MeshVertexShader = """
        cbuffer Mesh : register(b0) {
          float4x4 mvp : packoffset(c0);
          float4x4 model : packoffset(c4);
          float4 color : packoffset(c8);
          float4 material : packoffset(c9);
        };
        struct VsIn {
          float3 position : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0;
          float4 m0 : INSTANCE0; float4 m1 : INSTANCE1; float4 m2 : INSTANCE2;
          float4 m3 : INSTANCE3; float4 tint : INSTANCE4;
        };
        struct VsOut { float4 position : SV_Position; float3 normal : TEXCOORD0; float2 uv : TEXCOORD1; float4 color : TEXCOORD2; };
        VsOut main(VsIn input) {
          VsOut output;
          float4 world = input.m0 * input.position.x + input.m1 * input.position.y + input.m2 * input.position.z + input.m3;
          output.position = mul(mvp, world);
          output.position.z = (output.position.z + output.position.w) * 0.5;
          float3 scaleSquared = max(float3(dot(input.m0.xyz, input.m0.xyz), dot(input.m1.xyz, input.m1.xyz), dot(input.m2.xyz, input.m2.xyz)), 1e-20);
          float3 local = input.normal / scaleSquared;
          output.normal = input.m0.xyz * local.x + input.m1.xyz * local.y + input.m2.xyz * local.z;
          output.uv = input.uv;
          output.color = input.tint;
          return output;
        }
        """;

    const string MeshPixelShader = """
        cbuffer Mesh : register(b0) {
          float4x4 mvp : packoffset(c0);
          float4x4 model : packoffset(c4);
          float4 color : packoffset(c8);
          float4 material : packoffset(c9);
        };
        Texture2D albedo : register(t0);
        SamplerState albedoSampler : register(s0);
        struct PsIn { float4 position : SV_Position; float3 normal : TEXCOORD0; float2 uv : TEXCOORD1; float4 tint : TEXCOORD2; };
        float marinoPointAttenuation(float distance, float range) {
          return 1.0 / (1.0 + (distance * distance) / (range * range));
        }
        float4 main(PsIn input) : SV_Target {
          float4 surface = input.tint * albedo.Sample(albedoSampler, input.uv);
          if (material.x > 0) clip(surface.a - material.x);
          float3 normal = normalize(input.normal);
          float3 light = normalize(float3(0.4, 0.8, 0.5));
          float shade = material.y > 0 ? 1.0 : 0.25 + 0.75 * max(dot(normal, light), 0.0);
          return float4(surface.rgb * shade, surface.a);
        }
        """;

    const string GradeVertexShader = """
        struct VsIn { float2 position : POSITION; };
        struct VsOut { float4 position : SV_Position; float2 uv : TEXCOORD0; };
        VsOut main(VsIn input) {
          VsOut output;
          output.uv = input.position;
          output.position = float4(input.position.x * 2.0 - 1.0, 1.0 - input.position.y * 2.0, 0.5, 1.0);
          return output;
        }
        """;

    const string GradePixelShader = """
        cbuffer Grade : register(b0) { float4 params : packoffset(c0); };
        Texture2D sceneImage : register(t0);
        SamplerState sceneSampler : register(s0);
        struct PsIn { float4 position : SV_Position; float2 uv : TEXCOORD0; };
        float4 main(PsIn input) : SV_Target {
          float4 color = sceneImage.Sample(sceneSampler, input.uv);
          float3 graded = (color.rgb - 0.5) * params.x + 0.5 + params.y;
          graded = 0.5 + (graded - 0.5) * params.z;
          return float4(clamp(graded, 0.0, 1.0), color.a);
        }
        """;

    [DllImport("d3d11.dll", CallingConvention = CallingConvention.StdCall)]
    static extern int D3D11CreateDeviceAndSwapChain(
        IntPtr adapter,
        int driverType,
        IntPtr software,
        uint flags,
        int[] featureLevels,
        uint featureLevelCount,
        uint sdkVersion,
        ref SwapChainDesc swapChainDesc,
        out IDXGISwapChain swapChain,
        out ID3D11Device device,
        out int featureLevel,
        out ID3D11DeviceContext context);

    [DllImport("d3dcompiler_47.dll", CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Ansi)]
    static extern int D3DCompile(
        byte[] source,
        IntPtr sourceSize,
        IntPtr sourceName,
        IntPtr defines,
        IntPtr include,
        string entryPoint,
        string target,
        uint flags1,
        uint flags2,
        out ID3DBlob code,
        out ID3DBlob errors);
}

[StructLayout(LayoutKind.Sequential)]
struct SwapChainDesc
{
    public uint Width;
    public uint Height;
    public uint RefreshRateNumerator;
    public uint RefreshRateDenominator;
    public int Format;
    public int ScanlineOrdering;
    public int Scaling;
    public uint SampleCount;
    public uint SampleQuality;
    public uint BufferUsage;
    public uint BufferCount;
    public IntPtr OutputWindow;
    public int Windowed;
    public int SwapEffect;
    public uint Flags;
}

[StructLayout(LayoutKind.Sequential)]
struct BufferDesc
{
    public uint ByteWidth;
    public int Usage;
    public uint BindFlags;
    public uint CpuAccessFlags;
    public uint MiscFlags;
    public uint StructureByteStride;
}

[StructLayout(LayoutKind.Sequential)]
struct SamplerDesc
{
    public int Filter;
    public int AddressU;
    public int AddressV;
    public int AddressW;
    public float MipLODBias;
    public uint MaxAnisotropy;
    public int ComparisonFunc;
    public float Border0;
    public float Border1;
    public float Border2;
    public float Border3;
    public float MinLOD;
    public float MaxLOD;
}

[StructLayout(LayoutKind.Sequential)]
struct Texture2DDesc
{
    public uint Width;
    public uint Height;
    public uint MipLevels;
    public uint ArraySize;
    public int Format;
    public uint SampleCount;
    public uint SampleQuality;
    public int Usage;
    public uint BindFlags;
    public uint CpuAccessFlags;
    public uint MiscFlags;
}

[StructLayout(LayoutKind.Sequential)]
struct MappedSubresource
{
    public IntPtr Data;
    public uint RowPitch;
    public uint DepthPitch;
}

[StructLayout(LayoutKind.Sequential)]
struct Viewport
{
    public float TopLeftX;
    public float TopLeftY;
    public float Width;
    public float Height;
    public float MinDepth;
    public float MaxDepth;
}

[StructLayout(LayoutKind.Sequential)]
struct InputElement
{
    [MarshalAs(UnmanagedType.LPStr)]
    public string SemanticName;
    public uint SemanticIndex;
    public int Format;
    public uint InputSlot;
    public uint AlignedByteOffset;
    public int InputSlotClass;
    public uint InstanceDataStepRate;
}

[StructLayout(LayoutKind.Sequential)]
struct RenderTargetBlendDesc
{
    public int BlendEnable;
    public int SrcBlend;
    public int DestBlend;
    public int BlendOp;
    public int SrcBlendAlpha;
    public int DestBlendAlpha;
    public int BlendOpAlpha;
    public byte RenderTargetWriteMask;
    public byte Pad0;
    public byte Pad1;
    public byte Pad2;
}

[StructLayout(LayoutKind.Sequential)]
struct BlendDesc
{
    public int AlphaToCoverageEnable;
    public int IndependentBlendEnable;
    [MarshalAs(UnmanagedType.ByValArray, SizeConst = 8)]
    public RenderTargetBlendDesc[] RenderTarget;
}

[StructLayout(LayoutKind.Sequential)]
struct DepthStencilOpDesc
{
    public int StencilFailOp;
    public int StencilDepthFailOp;
    public int StencilPassOp;
    public int StencilFunc;
}

[StructLayout(LayoutKind.Sequential)]
struct DepthStencilDesc
{
    public int DepthEnable;
    public int DepthWriteMask;
    public int DepthFunc;
    public int StencilEnable;
    public byte StencilReadMask;
    public byte StencilWriteMask;
    public byte Pad0;
    public byte Pad1;
    public DepthStencilOpDesc FrontFace;
    public DepthStencilOpDesc BackFace;
}

[StructLayout(LayoutKind.Sequential)]
struct RasterizerDesc
{
    public int FillMode;
    public int CullMode;
    public int FrontCounterClockwise;
    public int DepthBias;
    public float DepthBiasClamp;
    public float SlopeScaledDepthBias;
    public int DepthClipEnable;
    public int ScissorEnable;
    public int MultisampleEnable;
    public int AntialiasedLineEnable;
}

[ComImport, Guid("8BA5FB08-5195-40e2-AC58-0D989C3A0102"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3DBlob
{
    [PreserveSig] IntPtr GetBufferPointer();
    [PreserveSig] IntPtr GetBufferSize();
}

[ComImport, Guid("dc8e63f3-d12b-4952-b47b-5e45026a862d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11Resource
{
}

[ComImport, Guid("48570b85-d1ee-4fcd-a250-eb350722b037"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11Buffer : ID3D11Resource
{
}

[ComImport, Guid("6f15aaf2-d208-4e89-9ab4-489535d34f9c"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11Texture2D : ID3D11Resource
{
}

[ComImport, Guid("b0e06fe0-8192-4e1a-b1ca-36d7414710b2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11ShaderResourceView
{
}

[ComImport, Guid("da6fea51-564c-4487-9810-f0d0f9b4e3a5"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11SamplerState
{
}

[ComImport, Guid("dfdba067-0b8d-4865-875b-d7b4516cc164"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11RenderTargetView
{
}

[ComImport, Guid("9fdac92a-1876-48c3-afad-25b94f84a9b6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11DepthStencilView
{
}

[ComImport, Guid("3b301d64-d678-4289-8897-22f8928b72f3"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11VertexShader
{
}

[ComImport, Guid("ea82e40d-51dc-4f33-93d4-db7c9125ae8c"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11PixelShader
{
}

[ComImport, Guid("e4819ddc-4cf0-4025-bd26-5de82a3e07b7"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11InputLayout
{
}

[ComImport, Guid("75b68faa-347d-4159-8f45-a0640f01cd9a"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11BlendState
{
}

[ComImport, Guid("03823efb-8d8f-4e1c-9aa2-f64bb2cbfdf1"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11DepthStencilState
{
}

[ComImport, Guid("9bb4ab81-ab1a-4d8f-b506-fc04200b6ee7"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11RasterizerState
{
}

[ComImport, Guid("db6f6ddb-ac77-4e88-8253-819df9bbf140"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11Device
{
    [PreserveSig] int CreateBuffer(ref BufferDesc desc, IntPtr data, out ID3D11Buffer buffer);
    [PreserveSig] void SkipTexture1D();
    [PreserveSig] int CreateTexture2D(ref Texture2DDesc desc, IntPtr data, out ID3D11Texture2D texture);
    [PreserveSig] void SkipTexture3D();
    [PreserveSig] int CreateShaderResourceView(ID3D11Resource resource, IntPtr desc, out ID3D11ShaderResourceView view);
    [PreserveSig] void SkipUnordered();
    [PreserveSig] int CreateRenderTargetView(ID3D11Resource resource, IntPtr desc, out ID3D11RenderTargetView view);
    [PreserveSig] int CreateDepthStencilView(ID3D11Resource resource, IntPtr desc, out ID3D11DepthStencilView view);
    [PreserveSig] int CreateInputLayout(
        [In, MarshalAs(UnmanagedType.LPArray)] InputElement[] elements, uint count,
        IntPtr bytecode, IntPtr bytecodeLength, out ID3D11InputLayout layout);
    [PreserveSig] int CreateVertexShader(IntPtr bytecode, IntPtr length, IntPtr linkage, out ID3D11VertexShader shader);
    [PreserveSig] void SkipGeometry();
    [PreserveSig] void SkipGeometryStream();
    [PreserveSig] int CreatePixelShader(IntPtr bytecode, IntPtr length, IntPtr linkage, out ID3D11PixelShader shader);
    [PreserveSig] void SkipHull();
    [PreserveSig] void SkipDomain();
    [PreserveSig] void SkipCompute();
    [PreserveSig] void SkipLinkage();
    [PreserveSig] int CreateBlendState(ref BlendDesc desc, out ID3D11BlendState state);
    [PreserveSig] int CreateDepthStencilState(ref DepthStencilDesc desc, out ID3D11DepthStencilState state);
    [PreserveSig] int CreateRasterizerState(ref RasterizerDesc desc, out ID3D11RasterizerState state);
    [PreserveSig] int CreateSamplerState(ref SamplerDesc desc, out ID3D11SamplerState state);
    [PreserveSig] void SkipQuery();
    [PreserveSig] void SkipPredicate();
    [PreserveSig] void SkipCounter();
    [PreserveSig] void SkipDeferredContext();
    [PreserveSig] void SkipSharedResource();
    [PreserveSig] void SkipFormatSupport();
    [PreserveSig] int CheckMultisampleQualityLevels(int format, uint sampleCount, out uint qualityLevels);
}

[ComImport, Guid("c0bfa96c-e089-44fb-8eaf-26f8796190da"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ID3D11DeviceContext
{
    // ID3D11DeviceChild occupies these four slots before the context methods.
    [PreserveSig] void GetDevice();
    [PreserveSig] void GetPrivateData();
    [PreserveSig] void SetPrivateData();
    [PreserveSig] void SetPrivateDataInterface();
    [PreserveSig] void VSSetConstantBuffers(uint start, uint count, [MarshalAs(UnmanagedType.LPArray)] ID3D11Buffer[] buffers);
    [PreserveSig] void PSSetShaderResources(uint start, uint count, [MarshalAs(UnmanagedType.LPArray)] ID3D11ShaderResourceView[] views);
    [PreserveSig] void PSSetShader(ID3D11PixelShader shader, IntPtr instances, uint count);
    [PreserveSig] void PSSetSamplers(uint start, uint count, [MarshalAs(UnmanagedType.LPArray)] ID3D11SamplerState[] samplers);
    [PreserveSig] void VSSetShader(ID3D11VertexShader shader, IntPtr instances, uint count);
    [PreserveSig] void DrawIndexed();
    [PreserveSig] void Draw(uint vertexCount, uint start);
    [PreserveSig] int Map(ID3D11Resource resource, uint subresource, int mapType, uint flags, out MappedSubresource mapped);
    [PreserveSig] void Unmap(ID3D11Resource resource, uint subresource);
    [PreserveSig] void PSSetConstantBuffers(uint start, uint count, [MarshalAs(UnmanagedType.LPArray)] ID3D11Buffer[] buffers);
    [PreserveSig] void IASetInputLayout(ID3D11InputLayout layout);
    [PreserveSig] void IASetVertexBuffers(
        uint start, uint count,
        [MarshalAs(UnmanagedType.LPArray)] ID3D11Buffer[] buffers,
        [MarshalAs(UnmanagedType.LPArray)] uint[] strides,
        [MarshalAs(UnmanagedType.LPArray)] uint[] offsets);
    [PreserveSig] void IASetIndexBuffer();
    [PreserveSig] void DrawIndexedInstanced();
    [PreserveSig] void DrawInstanced(uint vertexCount, uint instanceCount, uint startVertex, uint startInstance);
    [PreserveSig] void GSSetConstantBuffers();
    [PreserveSig] void GSSetShader();
    [PreserveSig] void IASetPrimitiveTopology(uint topology);
    [PreserveSig] void VSSetShaderResources();
    [PreserveSig] void VSSetSamplers();
    [PreserveSig] void Begin();
    [PreserveSig] void End();
    [PreserveSig] void GetData();
    [PreserveSig] void SetPredication();
    [PreserveSig] void GSSetShaderResources();
    [PreserveSig] void GSSetSamplers();
    [PreserveSig] void OMSetRenderTargets(
        uint count,
        [MarshalAs(UnmanagedType.LPArray)] ID3D11RenderTargetView[]? views,
        ID3D11DepthStencilView? depth);
    [PreserveSig] void OMSetRenderTargetsAndUnorderedAccessViews();
    [PreserveSig] void OMSetBlendState(ID3D11BlendState? state, [In, MarshalAs(UnmanagedType.LPArray)] float[] factor, uint sampleMask);
    [PreserveSig] void OMSetDepthStencilState(ID3D11DepthStencilState state, uint stencilRef);
    [PreserveSig] void SOSetTargets();
    [PreserveSig] void DrawAuto();
    [PreserveSig] void DrawIndexedInstancedIndirect();
    [PreserveSig] void DrawInstancedIndirect();
    [PreserveSig] void Dispatch();
    [PreserveSig] void DispatchIndirect();
    [PreserveSig] void RSSetState(ID3D11RasterizerState state);
    [PreserveSig] void RSSetViewports(uint count, [In, MarshalAs(UnmanagedType.LPArray)] Viewport[] viewports);
    [PreserveSig] void RSSetScissorRects();
    [PreserveSig] void CopySubresourceRegion();
    [PreserveSig] void CopyResource(ID3D11Resource destination, ID3D11Resource source);
    [PreserveSig] void UpdateSubresource(ID3D11Resource resource, uint subresource, IntPtr box, IntPtr data, uint rowPitch, uint depthPitch);
    [PreserveSig] void CopyStructureCount();
    [PreserveSig] void ClearRenderTargetView(ID3D11RenderTargetView view, [In, MarshalAs(UnmanagedType.LPArray)] float[] color);
    [PreserveSig] void ClearUnorderedAccessViewUint();
    [PreserveSig] void ClearUnorderedAccessViewFloat();
    [PreserveSig] void ClearDepthStencilView(ID3D11DepthStencilView view, uint flags, float depth, byte stencil);
    [PreserveSig] void GenerateMips();
    [PreserveSig] void SetResourceMinLOD();
    [PreserveSig] void GetResourceMinLOD();
    [PreserveSig] void ResolveSubresource(ID3D11Resource destination, uint destinationSubresource, ID3D11Resource source, uint sourceSubresource, int format);
}

[ComImport, Guid("310d36a0-d2e7-4c0a-aa04-6a9d23b8886a"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDXGISwapChain
{
    [PreserveSig] void SetPrivateData();
    [PreserveSig] void SetPrivateDataInterface();
    [PreserveSig] void GetPrivateData();
    [PreserveSig] void GetParent();
    [PreserveSig] void GetDevice();
    [PreserveSig] int Present(uint syncInterval, uint flags);
    [PreserveSig] int GetBuffer(uint buffer, ref Guid iid, out ID3D11Texture2D surface);
    [PreserveSig] void SetFullscreenState();
    [PreserveSig] void GetFullscreenState();
    [PreserveSig] void GetDesc();
    [PreserveSig] int ResizeBuffers(uint bufferCount, uint width, uint height, int format, uint flags);
}
