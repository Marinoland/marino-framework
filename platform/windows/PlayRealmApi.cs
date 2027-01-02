#if MARINO_CAP_WORKSPACE && MARINO_CAP_GRAPHICS
using System.Text.Json;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class PlayRealmApi
{
    readonly GraphicsApi graphics;

    internal PlayRealmApi(GraphicsApi graphics)
    {
        this.graphics = graphics;
    }

    public PlayRealmHandle create(JsValue sceneText, JsValue viewId, JsValue components)
    {
        if (!sceneText.IsString())
        {
            throw new JavaScriptException(new JsString("playRealm requires scene text."));
        }
        string id = viewId.IsString() && viewId.AsString().Length > 0 ? viewId.AsString() : "scene-stage";
        GraphicsStage? editor = graphics.EditorStage(id);
        if (editor == null)
        {
            throw new JavaScriptException(new JsString("No graphics control with id '" + id + "'."));
        }
        return new PlayRealmHandle(graphics, editor, id, components);
    }
}

public sealed class PlayGraphics
{
    readonly GraphicsStage stage;
    readonly string viewId;

    internal PlayGraphics(GraphicsStage stage, string viewId)
    {
        this.stage = stage;
        this.viewId = viewId;
    }

    public GraphicsStage view(JsValue id)
    {
        if (!id.IsString() || id.AsString().Length == 0)
        {
            throw new JavaScriptException(new JsString("view requires a graphics control id."));
        }
        string name = id.AsString();
        if (name != viewId)
        {
            throw new JavaScriptException(new JsString(
                $"No graphics control with id '{name}'. Call api.graphics.view from onReady."));
        }
        return stage;
    }
}

public sealed class PlayRealmHandle
{
    readonly GraphicsControl control;
    readonly GraphicsStage stage;
    readonly Engine child;
    JsValue apiObject = JsValue.Undefined;
    bool destroyed;

    internal PlayRealmHandle(GraphicsApi graphics, GraphicsStage editor, string viewId, JsValue components)
    {
        control = editor.Control;
        child = new Engine();
        var playApi = new GraphicsApi(child, graphics.SharedControls);
        stage = editor.CreatePlayStage(playApi);
        control.BeginPlay(stage);
        var api = new JsObject(child);
        api.Set("graphics", JsValue.FromObject(child, new PlayGraphics(stage, viewId)));
        api.Set("sound", child.Evaluate("({ play: function() {} })"));
        api.Set("input", new JsObject(child));
        api.Set("file", new JsObject(child));
        api.Set("platform", child.Evaluate("(function() { return 'windows'; })"));
        api.Set("log", child.Evaluate("(function(message) {})"));
        api.Set("onReady", child.Evaluate("(function(fn) { if (typeof fn === 'function') fn(); })"));
        if (components.IsArray())
        {
            JsArray listed = components.AsArray();
            for (uint index = 0; index < listed.Length; index++)
            {
                JsValue item = listed.Get(index);
                if (!item.IsString()) continue;
                string name = item.AsString();
                if (name is "accelerometer" or "http" or "net")
                {
                    api.Set(name, new JsObject(child));
                }
            }
        }
        apiObject = api;
        child.SetValue("api", api);
        child.Execute("var dom = { setText: function() {}, setStatus: function() {} };");
    }

    public string eval(string source)
    {
        if (destroyed)
        {
            return "Play realm is not active.";
        }
        if (source == null)
        {
            return "Script must be a string.";
        }
        try
        {
            child.Execute(source);
            return "";
        }
        catch (Exception error)
        {
            return error.Message;
        }
    }

    public void advance(double dt, bool force)
    {
    }

    public void pause(bool paused)
    {
        if (destroyed) return;
        stage.World.SetPause(paused);
        stage.RefreshAnimation();
    }

    public void timeScale(double scale)
    {
        if (destroyed) return;
        if (double.IsFinite(scale) && scale >= 0)
        {
            stage.World.SetTimeScale(scale);
        }
    }

    public string? query(string id)
    {
        if (destroyed || string.IsNullOrEmpty(id)) return null;
        try
        {
            VisualSnapshot visual = stage.World.Visual(id);
            return "{\"id\":" + JsonSerializer.Serialize(id) +
                ",\"x\":" + JsonSerializer.Serialize(visual.X) +
                ",\"y\":" + JsonSerializer.Serialize(visual.Y) +
                ",\"z\":" + JsonSerializer.Serialize(visual.Z) +
                ",\"width\":" + JsonSerializer.Serialize(visual.Width) +
                ",\"height\":" + JsonSerializer.Serialize(visual.Height) +
                ",\"rotation\":" + JsonSerializer.Serialize(visual.Rotation) + "}";
        }
        catch (Exception)
        {
            return null;
        }
    }

    public string set(string id, string fieldsJson)
    {
        if (destroyed)
        {
            return "Play realm is not active.";
        }
        try
        {
            JsValue parsed = child.Evaluate(
                "JSON.parse(" + JsonSerializer.Serialize(fieldsJson ?? "{}") + ")");
            if (!parsed.IsObject() || parsed.AsObject() is not JsObject fields)
            {
                return "Fields must be an object.";
            }
            stage.World.SetFromJs(id ?? "", fields);
            stage.FinishWorldEdit();
            return "";
        }
        catch (Exception error)
        {
            return error.Message;
        }
    }

    public string stats()
    {
        if (destroyed) return "{}";
        var visuals = stage.World.Visuals();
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
        return "{\"frameMs\":0,\"scriptMs\":0,\"fixedSteps\":0" +
            ",\"nodes\":" + stage.World.OrderIds().Count +
            ",\"drawCalls\":" + (meshCalls + spriteBatches) +
            ",\"batches\":" + spriteBatches + "}";
    }

    public void destroy()
    {
        if (destroyed) return;
        destroyed = true;
        control.EndPlay(stage);
        stage.RetirePlay();
        apiObject = JsValue.Undefined;
    }
}
#endif
