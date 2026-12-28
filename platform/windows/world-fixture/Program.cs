using System.Globalization;
using System.Text.Json;
using Jint.Runtime;

namespace Marino.Windows;

internal static class Program
{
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
        var calls = new List<string>();
        DefineSprites(world, fixture);
        foreach (KeyValuePair<string, string> file in files)
        {
            if (file.Key.EndsWith(".clip.json", StringComparison.Ordinal)) world.DefineClip(file.Key, file.Value);
        }
        LoadedScene loaded = GraphicsWorld.LoadText(sceneText, scenePath);
        PlaceLoaded(world, loaded, calls);
        if (hasSteps)
        {
            foreach (JsonElement step in steps.EnumerateArray())
            {
                if (step.ValueKind != JsonValueKind.Object)
                {
                    throw new InvalidOperationException("A fixture step must be an object.");
                }
                ApplyStep(world, files, scenePath, step, calls);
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
                if (!world.TryActionReading(name, out bool button, out double x, out double y, out double value)) continue;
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
            if (loaded.Camera != null) world.CommitCamera(world.PeekCamera(loaded.Camera));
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
        world.StepTimers(call => calls.Add(FormatCall(call)));
    }

    static void ApplyStep(GraphicsWorld world, Dictionary<string, string> files, string scenePath, JsonElement step, List<string> calls)
    {
        if (!step.TryGetProperty("op", out JsonElement opElement) || opElement.ValueKind != JsonValueKind.String)
        {
            throw new InvalidOperationException("Unknown fixture op ''.");
        }
        string op = opElement.GetString() ?? "";
        switch (op)
        {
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
                world.OfferPointer(StepString(step, "type"), pointerX, pointerY, (int)pointerNumber);
                return;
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
}
