using System.Runtime.InteropServices;
using System.Text.Json;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

internal readonly record struct ControlActionReading(bool Button, bool Active, double X, double Y, double Value);

/* Frame snapshot of keys, pointers, the wheel, and named actions.
 * Events queue until BeginFrame, which runs only after PrepareFrame. */
public sealed class InputSnapshot
{
    const string Button = "button";
    const string Axis2 = "axis2";

    readonly Engine engine;
    internal Func<string, ControlActionReading?>? ControlReading { get; set; }
    readonly List<InputEvent> pending = new();
    readonly HashSet<string> visibleDown = new();
    readonly HashSet<string> rawDown = new();
    readonly HashSet<string> pressedCodes = new();
    readonly HashSet<string> releasedCodes = new();
    readonly Dictionary<int, PointerSample> pointers = new();
    readonly Dictionary<string, bool> actionWas = new();
    readonly HashSet<string> actionPressed = new();
    readonly HashSet<string> actionReleased = new();
    readonly HashSet<string> pendingControlPress = new();
    List<InputMap> maps = new();
    int active;
    double wheelX;
    double wheelY;
    bool opened = true;
    bool padConnected;
    string padName = "";
    readonly Dictionary<string, double> padAxes = new();
    readonly Dictionary<string, double> padRaw = new();
    readonly Dictionary<string, bool> padLevel = new();
    static readonly string[] PadButtons =
    {
        "PadA", "PadB", "PadX", "PadY", "PadLeft", "PadRight", "PadUp", "PadDown",
        "PadStart", "PadBack", "PadLeftShoulder", "PadRightShoulder",
    };

    public InputSnapshot(Engine engine)
    {
        this.engine = engine;
    }

    internal void PrepareFrame()
    {
        opened = false;
    }

    internal void NoteControlPress(string name)
    {
        if (!string.IsNullOrEmpty(name)) pendingControlPress.Add(name);
    }

    internal void BeginFrame()
    {
        if (opened) return;
        opened = true;
        pressedCodes.Clear();
        releasedCodes.Clear();
        wheelX = 0;
        wheelY = 0;
        foreach (InputEvent item in pending)
        {
            if (item.Kind == EventKind.Key)
            {
                if (item.Down)
                {
                    rawDown.Add(item.Code);
                    if (item.Visible && !visibleDown.Contains(item.Code)) pressedCodes.Add(item.Code);
                    if (item.Visible) visibleDown.Add(item.Code);
                }
                else
                {
                    if (visibleDown.Contains(item.Code)) releasedCodes.Add(item.Code);
                    visibleDown.Remove(item.Code);
                    rawDown.Remove(item.Code);
                }
            }
            else if (item.Kind == EventKind.Wheel)
            {
                wheelX += item.X;
                wheelY += item.Y;
            }
            else if (item.Kind == EventKind.Pointer)
            {
                pointers[item.Index] = new PointerSample(item.X, item.Y, item.Down);
            }
        }
        pending.Clear();
        ApplyPad();
        NoteEdges();
    }

    public JsValue gamepad()
    {
        PollXInput();
        var result = new JsObject(engine);
        result.Set("connected", padConnected);
        result.Set("name", padName);
        return result;
    }

    internal void NoteKey(string code, bool isDown, bool visible)
    {
        if (string.IsNullOrEmpty(code)) return;
        for (int index = pending.Count - 1; index >= 0; index--)
        {
            InputEvent prior = pending[index];
            if (prior.Kind != EventKind.Key || prior.Code != code) continue;
            if (prior.Down == isDown && prior.Visible == visible) return;
            break;
        }
        pending.Add(new InputEvent
        {
            Kind = EventKind.Key,
            Code = code,
            Down = isDown,
            Visible = visible,
        });
    }

    internal void NotePointer(int index, double x, double y, bool isDown)
    {
        if (index < 0) return;
        double px = double.IsFinite(x) ? x : 0;
        double py = double.IsFinite(y) ? y : 0;
        for (int slot = 0; slot < pending.Count; slot++)
        {
            InputEvent prior = pending[slot];
            if (prior.Kind != EventKind.Pointer || prior.Index != index) continue;
            prior.X = px;
            prior.Y = py;
            prior.Down = isDown;
            return;
        }
        pending.Add(new InputEvent
        {
            Kind = EventKind.Pointer,
            Index = index,
            X = px,
            Y = py,
            Down = isDown,
        });
    }

    internal void NoteWheel(double x, double y)
    {
        double wx = double.IsFinite(x) ? x : 0;
        double wy = double.IsFinite(y) ? y : 0;
        for (int index = 0; index < pending.Count; index++)
        {
            InputEvent prior = pending[index];
            if (prior.Kind != EventKind.Wheel) continue;
            prior.X += wx;
            prior.Y += wy;
            return;
        }
        pending.Add(new InputEvent
        {
            Kind = EventKind.Wheel,
            X = wx,
            Y = wy,
        });
    }

    internal void LoadText(string json)
    {
        using JsonDocument document = JsonDocument.Parse(json);
        Replace(ReadJson(document.RootElement));
    }

    public void load(JsValue document)
    {
        try
        {
            if (document.IsString()) LoadText(document.AsString());
            else Replace(ReadJs(document));
        }
        catch (Exception error) when (error is InvalidDataException or JsonException)
        {
            throw new JavaScriptException(new JsString(error.Message));
        }
    }

    public bool down(JsValue code)
    {
        string name = CodeOf(code);
        return name.Length > 0 && visibleDown.Contains(name);
    }

    public bool pressed(JsValue name)
    {
        string text = CodeOf(name);
        if (IsAction(text)) return actionPressed.Contains(text);
        return text.Length > 0 && pressedCodes.Contains(text);
    }

    public bool released(JsValue name)
    {
        string text = CodeOf(name);
        if (IsAction(text)) return actionReleased.Contains(text);
        return text.Length > 0 && releasedCodes.Contains(text);
    }

    public JsValue pointer(JsValue index)
    {
        if (!index.IsNumber()) return PointObject(0, 0, false);
        double raw = index.AsNumber();
        if (raw < 0 || raw != Math.Truncate(raw) || raw > int.MaxValue) return PointObject(0, 0, false);
        if (!pointers.TryGetValue((int)raw, out PointerSample sample)) return PointObject(0, 0, false);
        return PointObject(sample.X, sample.Y, sample.Down);
    }

    public JsValue wheel()
    {
        var result = new JsObject(engine);
        result.Set("x", wheelX);
        result.Set("y", wheelY);
        return result;
    }

    public JsValue action(JsValue name)
    {
        string text = CodeOf(name);
        ControlActionReading? virtualAction = ControlReading?.Invoke(text);
        InputAction? found = active >= 0 && active < maps.Count
            ? maps[active].Actions.FirstOrDefault(item => item.Name == text) : null;
        if (virtualAction is { Active: true } driven)
        {
            var result = new JsObject(engine);
            if (driven.Button) result.Set("value", driven.Value != 0 ? 1.0 : 0.0);
            else
            {
                result.Set("x", Math.Clamp(driven.X, -1, 1));
                result.Set("y", Math.Clamp(driven.Y, -1, 1));
            }
            return result;
        }
        if (found == null && virtualAction == null)
            throw new JavaScriptException(new JsString($"Unknown action '{text}'."));
        if (found?.Kind == Button || (found == null && virtualAction!.Value.Button))
        {
            var result = new JsObject(engine);
            result.Set("value", found == null ? 0.0 : (double)ButtonValue(found));
            return result;
        }
        (double x, double y) = found == null ? (0.0, 0.0) : AxisValue(found);
        var axis = new JsObject(engine);
        axis.Set("x", x);
        axis.Set("y", y);
        return axis;
    }

    public void map(JsValue name)
    {
        string text = CodeOf(name);
        int index = maps.FindIndex(item => item.Name == text);
        if (index < 0) throw new JavaScriptException(new JsString($"Unknown map '{text}'."));
        active = index;
        actionWas.Clear();
    }

    void Replace(List<InputMap> next)
    {
        maps = next;
        active = 0;
        actionWas.Clear();
    }

    bool IsAction(string name)
    {
        if (active < 0 || active >= maps.Count) return false;
        return maps[active].Actions.Any(item => item.Name == name);
    }

    bool Held(string code, bool global)
    {
        if (string.IsNullOrEmpty(code)) return false;
        return (global ? rawDown : visibleDown).Contains(code);
    }

    int ButtonValue(InputAction action)
    {
        foreach (InputBinding binding in action.Bindings)
        {
            if (Held(binding.Code, binding.Global)) return 1;
        }
        return 0;
    }

    double SideValue(string code, int sign, bool global)
    {
        if (string.IsNullOrEmpty(code)) return 0;
        if (padAxes.TryGetValue(code, out double axis))
        {
            return sign < 0 ? Math.Max(0, -axis) : Math.Max(0, axis);
        }
        return Held(code, global) ? 1 : 0;
    }

    /* Windows has no accelerometer object, so a valid binding contributes 0. */
    static double SensorValue(InputBinding binding)
    {
        if (binding.Sensor.Length == 0) return 0;
        return 0;
    }

    (double X, double Y) AxisValue(InputAction action)
    {
        double x = 0;
        double y = 0;
        foreach (InputBinding binding in action.Bindings)
        {
            x -= SideValue(binding.NegativeX, -1, binding.Global);
            x += SideValue(binding.PositiveX, 1, binding.Global);
            y -= SideValue(binding.NegativeY, -1, binding.Global);
            y += SideValue(binding.PositiveY, 1, binding.Global);
            double sample = SensorValue(binding);
            if (binding.SensorAxis == "y") y += sample;
            else if (binding.Sensor.Length > 0) x += sample;
        }
        return (ClampAxis(x), ClampAxis(y));
    }

    void ApplyPad()
    {
        PollXInput();
        padAxes.Clear();
        if (padConnected)
        {
            foreach (KeyValuePair<string, double> pair in padRaw)
            {
                padAxes[pair.Key] = pair.Key.EndsWith("Trigger", StringComparison.Ordinal)
                    ? ClampTrigger(pair.Value)
                    : DeadZone(pair.Value);
            }
        }
        foreach (string code in PadButtons)
        {
            bool now = padConnected && padLevel.TryGetValue(code, out bool down) && down;
            bool was = visibleDown.Contains(code);
            if (now && !was) pressedCodes.Add(code);
            if (!now && was) releasedCodes.Add(code);
            if (now)
            {
                visibleDown.Add(code);
                rawDown.Add(code);
            }
            else
            {
                visibleDown.Remove(code);
                rawDown.Remove(code);
            }
        }
    }

    void PollXInput()
    {
        padLevel.Clear();
        padRaw.Clear();
        if (!XInputReader.TryRead(out XInputReader.Pad pad))
        {
            padConnected = false;
            padName = "";
            return;
        }
        padConnected = true;
        padName = "XInput";
        padLevel["PadA"] = pad.A;
        padLevel["PadB"] = pad.B;
        padLevel["PadX"] = pad.X;
        padLevel["PadY"] = pad.Y;
        padLevel["PadLeft"] = pad.Left;
        padLevel["PadRight"] = pad.Right;
        padLevel["PadUp"] = pad.Up;
        padLevel["PadDown"] = pad.Down;
        padLevel["PadStart"] = pad.Start;
        padLevel["PadBack"] = pad.Back;
        padLevel["PadLeftShoulder"] = pad.LeftShoulder;
        padLevel["PadRightShoulder"] = pad.RightShoulder;
        padRaw["PadLeftX"] = pad.LeftX;
        padRaw["PadLeftY"] = pad.LeftY;
        padRaw["PadRightX"] = pad.RightX;
        padRaw["PadRightY"] = pad.RightY;
        padRaw["PadLeftTrigger"] = pad.LeftTrigger;
        padRaw["PadRightTrigger"] = pad.RightTrigger;
    }

    static double DeadZone(double value)
    {
        if (double.IsNaN(value) || double.IsInfinity(value)) return 0;
        double clamped = ClampAxis(value);
        if (Math.Abs(clamped) < 0.15) return 0;
        return clamped;
    }

    static double ClampTrigger(double value)
    {
        if (double.IsNaN(value) || double.IsInfinity(value)) return 0;
        if (value < 0) return 0;
        if (value > 1) return 1;
        return value;
    }

    void NoteEdges()
    {
        actionPressed.Clear();
        actionReleased.Clear();
        if (active < 0 || active >= maps.Count)
        {
            pendingControlPress.Clear();
            return;
        }
        foreach (InputAction action in maps[active].Actions)
        {
            if (action.Kind != Button) continue;
            ControlActionReading? virtualAction = ControlReading?.Invoke(action.Name);
            bool now = virtualAction is { Active: true, Button: true } driven
                ? driven.Value != 0 : ButtonValue(action) == 1;
            bool was = actionWas.TryGetValue(action.Name, out bool previous) && previous;
            if (now && !was) actionPressed.Add(action.Name);
            if (!now && was) actionReleased.Add(action.Name);
            if (!now && !was && pendingControlPress.Contains(action.Name))
            {
                actionPressed.Add(action.Name);
                actionReleased.Add(action.Name);
            }
            actionWas[action.Name] = now;
        }
        pendingControlPress.Clear();
    }

    JsObject PointObject(double x, double y, bool isDown)
    {
        var result = new JsObject(engine);
        result.Set("x", x);
        result.Set("y", y);
        if (isDown) result.Set("down", true);
        else result.Set("down", false);
        return result;
    }

    static string CodeOf(JsValue value) => value.IsString() ? value.AsString() : "";

    static double ClampAxis(double value)
    {
        if (value > 1) return 1;
        if (value < -1) return -1;
        return value;
    }

    static List<InputMap> ReadJson(JsonElement root)
    {
        if (root.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException("input must be an object.");
        }
        if (!root.TryGetProperty("maps", out JsonElement mapsElement) ||
            mapsElement.ValueKind != JsonValueKind.Array ||
            mapsElement.GetArrayLength() == 0)
        {
            throw new InvalidDataException("input maps must be an array.");
        }
        var parsed = new List<InputMap>();
        var seenMaps = new HashSet<string>();
        foreach (JsonElement map in mapsElement.EnumerateArray())
        {
            if (map.ValueKind != JsonValueKind.Object)
            {
                throw new InvalidDataException("an input map must be an object.");
            }
            if (!map.TryGetProperty("name", out JsonElement nameElement) ||
                nameElement.ValueKind != JsonValueKind.String ||
                string.IsNullOrEmpty(nameElement.GetString()))
            {
                throw new InvalidDataException("an input map needs a name.");
            }
            string mapName = nameElement.GetString()!;
            if (!seenMaps.Add(mapName))
            {
                throw new InvalidDataException($"input map '{mapName}' is listed twice.");
            }
            if (!map.TryGetProperty("actions", out JsonElement actionsElement) ||
                actionsElement.ValueKind != JsonValueKind.Array)
            {
                throw new InvalidDataException("input actions must be an array.");
            }
            var actions = new List<InputAction>();
            var seenActions = new HashSet<string>();
            foreach (JsonElement action in actionsElement.EnumerateArray())
            {
                actions.Add(ReadJsonAction(action, seenActions));
            }
            parsed.Add(new InputMap(mapName, actions));
        }
        return parsed;
    }

    static InputAction ReadJsonAction(JsonElement action, HashSet<string> seenActions)
    {
        if (action.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException("an input action must be an object.");
        }
        if (!action.TryGetProperty("name", out JsonElement nameElement) ||
            nameElement.ValueKind != JsonValueKind.String ||
            string.IsNullOrEmpty(nameElement.GetString()))
        {
            throw new InvalidDataException("an input action needs a name.");
        }
        string actionName = nameElement.GetString()!;
        if (!seenActions.Add(actionName))
        {
            throw new InvalidDataException($"action '{actionName}' is listed twice.");
        }
        string kind = action.TryGetProperty("kind", out JsonElement kindElement) &&
            kindElement.ValueKind == JsonValueKind.String
            ? kindElement.GetString() ?? ""
            : "";
        if (kind != Button && kind != Axis2)
        {
            throw new InvalidDataException("an action kind must be button or axis2.");
        }
        if (!action.TryGetProperty("bindings", out JsonElement bindingsElement) ||
            bindingsElement.ValueKind != JsonValueKind.Array ||
            bindingsElement.GetArrayLength() == 0)
        {
            throw new InvalidDataException("an action needs bindings.");
        }
        var bindings = new List<InputBinding>();
        foreach (JsonElement binding in bindingsElement.EnumerateArray())
        {
            bindings.Add(ReadJsonBinding(binding, kind));
        }
        return new InputAction(actionName, kind, bindings);
    }

    static InputBinding ReadJsonBinding(JsonElement binding, string kind)
    {
        if (binding.ValueKind != JsonValueKind.Object)
        {
            throw new InvalidDataException("a binding must be an object.");
        }
        bool global = binding.TryGetProperty("global", out JsonElement globalElement) &&
            globalElement.ValueKind == JsonValueKind.True;
        if (kind == Button)
        {
            if (!binding.TryGetProperty("code", out JsonElement codeElement) ||
                codeElement.ValueKind != JsonValueKind.String ||
                string.IsNullOrEmpty(codeElement.GetString()))
            {
                throw new InvalidDataException("a button binding needs a code.");
            }
            return new InputBinding(global, codeElement.GetString()!, "", "", "", "", "", "");
        }
        ReadSensor(binding, out string sensor, out string sensorAxis);
        return new InputBinding(
            global,
            "",
            JsonAxis(binding, "negativeX"),
            JsonAxis(binding, "positiveX"),
            JsonAxis(binding, "negativeY"),
            JsonAxis(binding, "positiveY"),
            sensor,
            sensorAxis);
    }

    static void ReadSensor(JsonElement binding, out string sensor, out string sensorAxis)
    {
        sensor = "";
        sensorAxis = "";
        bool hasSensor = binding.TryGetProperty("sensor", out _);
        bool hasAxis = binding.TryGetProperty("axis", out _);
        if (!hasSensor && !hasAxis) return;
        if (!binding.TryGetProperty("sensor", out JsonElement sensorElement) ||
            sensorElement.ValueKind != JsonValueKind.String ||
            sensorElement.GetString() != "accelerometer")
        {
            throw new InvalidDataException("a sensor binding must be accelerometer.");
        }
        if (!binding.TryGetProperty("axis", out JsonElement axisElement) ||
            axisElement.ValueKind != JsonValueKind.String ||
            axisElement.GetString() is not ("x" or "y" or "z"))
        {
            throw new InvalidDataException("a sensor axis must be x, y, or z.");
        }
        sensor = "accelerometer";
        sensorAxis = axisElement.GetString()!;
    }

    static string JsonAxis(JsonElement binding, string name)
    {
        if (!binding.TryGetProperty(name, out JsonElement value)) return "";
        if (value.ValueKind != JsonValueKind.String)
        {
            throw new InvalidDataException($"{name} must be a string.");
        }
        return value.GetString() ?? "";
    }

    static List<InputMap> ReadJs(JsValue root)
    {
        JsObject document = RequireObject(root, "input must be an object.");
        if (!TryOwn(document, "maps", out JsValue mapsValue) ||
            !JsValueExtensions.IsArray(mapsValue) ||
            mapsValue.AsArray().Length == 0)
        {
            throw new InvalidDataException("input maps must be an array.");
        }
        JsArray mapArray = mapsValue.AsArray();
        var parsed = new List<InputMap>();
        var seenMaps = new HashSet<string>();
        for (uint index = 0; index < mapArray.Length; index++)
        {
            JsObject map = RequireObject(mapArray[index], "an input map must be an object.");
            if (!TryOwn(map, "name", out JsValue nameValue) ||
                !nameValue.IsString() ||
                nameValue.AsString().Length == 0)
            {
                throw new InvalidDataException("an input map needs a name.");
            }
            string mapName = nameValue.AsString();
            if (!seenMaps.Add(mapName))
            {
                throw new InvalidDataException($"input map '{mapName}' is listed twice.");
            }
            if (!TryOwn(map, "actions", out JsValue actionsValue) || !JsValueExtensions.IsArray(actionsValue))
            {
                throw new InvalidDataException("input actions must be an array.");
            }
            JsArray actionArray = actionsValue.AsArray();
            var actions = new List<InputAction>();
            var seenActions = new HashSet<string>();
            for (uint actionIndex = 0; actionIndex < actionArray.Length; actionIndex++)
            {
                actions.Add(ReadJsAction(actionArray[actionIndex], seenActions));
            }
            parsed.Add(new InputMap(mapName, actions));
        }
        return parsed;
    }

    static InputAction ReadJsAction(JsValue value, HashSet<string> seenActions)
    {
        JsObject action = RequireObject(value, "an input action must be an object.");
        if (!TryOwn(action, "name", out JsValue nameValue) ||
            !nameValue.IsString() ||
            nameValue.AsString().Length == 0)
        {
            throw new InvalidDataException("an input action needs a name.");
        }
        string actionName = nameValue.AsString();
        if (!seenActions.Add(actionName))
        {
            throw new InvalidDataException($"action '{actionName}' is listed twice.");
        }
        string kind = TryOwn(action, "kind", out JsValue kindValue) && kindValue.IsString()
            ? kindValue.AsString()
            : "";
        if (kind != Button && kind != Axis2)
        {
            throw new InvalidDataException("an action kind must be button or axis2.");
        }
        if (!TryOwn(action, "bindings", out JsValue bindingsValue) ||
            !JsValueExtensions.IsArray(bindingsValue) ||
            bindingsValue.AsArray().Length == 0)
        {
            throw new InvalidDataException("an action needs bindings.");
        }
        JsArray bindingArray = bindingsValue.AsArray();
        var bindings = new List<InputBinding>();
        for (uint index = 0; index < bindingArray.Length; index++)
        {
            bindings.Add(ReadJsBinding(bindingArray[index], kind));
        }
        return new InputAction(actionName, kind, bindings);
    }

    static InputBinding ReadJsBinding(JsValue value, string kind)
    {
        JsObject binding = RequireObject(value, "a binding must be an object.");
        bool global = TryOwn(binding, "global", out JsValue globalValue) &&
            globalValue.IsBoolean() &&
            globalValue.AsBoolean();
        if (kind == Button)
        {
            if (!TryOwn(binding, "code", out JsValue codeValue) ||
                !codeValue.IsString() ||
                codeValue.AsString().Length == 0)
            {
                throw new InvalidDataException("a button binding needs a code.");
            }
            return new InputBinding(global, codeValue.AsString(), "", "", "", "", "", "");
        }
        ReadJsSensor(binding, out string sensor, out string sensorAxis);
        return new InputBinding(
            global,
            "",
            JsAxis(binding, "negativeX"),
            JsAxis(binding, "positiveX"),
            JsAxis(binding, "negativeY"),
            JsAxis(binding, "positiveY"),
            sensor,
            sensorAxis);
    }

    static void ReadJsSensor(JsObject binding, out string sensor, out string sensorAxis)
    {
        sensor = "";
        sensorAxis = "";
        bool hasSensor = TryOwn(binding, "sensor", out _);
        bool hasAxis = TryOwn(binding, "axis", out _);
        if (!hasSensor && !hasAxis) return;
        if (!TryOwn(binding, "sensor", out JsValue sensorValue) ||
            !sensorValue.IsString() ||
            sensorValue.AsString() != "accelerometer")
        {
            throw new InvalidDataException("a sensor binding must be accelerometer.");
        }
        if (!TryOwn(binding, "axis", out JsValue axisValue) ||
            !axisValue.IsString() ||
            axisValue.AsString() is not ("x" or "y" or "z"))
        {
            throw new InvalidDataException("a sensor axis must be x, y, or z.");
        }
        sensor = "accelerometer";
        sensorAxis = axisValue.AsString();
    }

    static string JsAxis(JsObject binding, string name)
    {
        if (!TryOwn(binding, name, out JsValue value)) return "";
        if (!value.IsString()) throw new InvalidDataException($"{name} must be a string.");
        return value.AsString();
    }

    static JsObject RequireObject(JsValue value, string message)
    {
        if (value.IsNull() || value.IsUndefined() || !value.IsObject() ||
            JsValueExtensions.IsArray(value) || value.AsObject() is not JsObject source)
        {
            throw new InvalidDataException(message);
        }
        return source;
    }

    static bool TryOwn(JsObject source, string name, out JsValue value)
    {
        value = JsValue.Undefined;
        bool found = false;
        foreach (var pair in source.GetOwnProperties())
        {
            if (pair.Key.IsString() && pair.Key.AsString() == name)
            {
                found = true;
                break;
            }
        }
        if (!found) return false;
        value = source.Get(name);
        return !value.IsUndefined();
    }

    enum EventKind
    {
        Key,
        Wheel,
        Pointer,
    }

    sealed class InputEvent
    {
        internal EventKind Kind;
        internal string Code = "";
        internal bool Down;
        internal bool Visible;
        internal int Index;
        internal double X;
        internal double Y;
    }

    readonly record struct PointerSample(double X, double Y, bool Down);

    sealed class InputMap
    {
        internal InputMap(string name, List<InputAction> actions)
        {
            Name = name;
            Actions = actions;
        }

        internal string Name { get; }
        internal List<InputAction> Actions { get; }
    }

    sealed class InputAction
    {
        internal InputAction(string name, string kind, List<InputBinding> bindings)
        {
            Name = name;
            Kind = kind;
            Bindings = bindings;
        }

        internal string Name { get; }
        internal string Kind { get; }
        internal List<InputBinding> Bindings { get; }
    }

    readonly record struct InputBinding(
        bool Global,
        string Code,
        string NegativeX,
        string PositiveX,
        string NegativeY,
        string PositiveY,
        string Sensor,
        string SensorAxis);

    static class XInputReader
    {
        const int A = 0x1000;
        const int B = 0x2000;
        const int X = 0x4000;
        const int Y = 0x8000;
        const int LeftShoulder = 0x0100;
        const int RightShoulder = 0x0200;
        const int Back = 0x0020;
        const int Start = 0x0010;
        const int Up = 0x0001;
        const int Down = 0x0002;
        const int Left = 0x0004;
        const int Right = 0x0008;

        [StructLayout(LayoutKind.Sequential)]
        struct XInputGamepad
        {
            public ushort Buttons;
            public byte LeftTrigger;
            public byte RightTrigger;
            public short ThumbLX;
            public short ThumbLY;
            public short ThumbRX;
            public short ThumbRY;
        }

        [StructLayout(LayoutKind.Sequential)]
        struct XInputState
        {
            public uint Packet;
            public XInputGamepad Gamepad;
        }

        [DllImport("xinput1_4.dll", EntryPoint = "XInputGetState")]
        static extern int XInputGetState(int userIndex, out XInputState state);

        [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")]
        static extern int XInputGetState9(int userIndex, out XInputState state);

        internal struct Pad
        {
            internal bool A, B, X, Y, Left, Right, Up, Down, Start, Back, LeftShoulder, RightShoulder;
            internal double LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger;
        }

        internal static bool TryRead(out Pad pad)
        {
            pad = default;
            if (!TryState(out XInputState state)) return false;
            XInputGamepad gamepad = state.Gamepad;
            pad.A = (gamepad.Buttons & A) != 0;
            pad.B = (gamepad.Buttons & B) != 0;
            pad.X = (gamepad.Buttons & X) != 0;
            pad.Y = (gamepad.Buttons & Y) != 0;
            pad.LeftShoulder = (gamepad.Buttons & LeftShoulder) != 0;
            pad.RightShoulder = (gamepad.Buttons & RightShoulder) != 0;
            pad.Back = (gamepad.Buttons & Back) != 0;
            pad.Start = (gamepad.Buttons & Start) != 0;
            pad.Up = (gamepad.Buttons & Up) != 0;
            pad.Down = (gamepad.Buttons & Down) != 0;
            pad.Left = (gamepad.Buttons & Left) != 0;
            pad.Right = (gamepad.Buttons & Right) != 0;
            pad.LeftX = Stick(gamepad.ThumbLX);
            pad.LeftY = Stick(gamepad.ThumbLY);
            pad.RightX = Stick(gamepad.ThumbRX);
            pad.RightY = Stick(gamepad.ThumbRY);
            pad.LeftTrigger = gamepad.LeftTrigger / 255.0;
            pad.RightTrigger = gamepad.RightTrigger / 255.0;
            return true;
        }

        static bool TryState(out XInputState state)
        {
            state = default;
            try
            {
                return XInputGetState(0, out state) == 0;
            }
            catch (DllNotFoundException)
            {
            }
            catch (EntryPointNotFoundException)
            {
            }
            try
            {
                return XInputGetState9(0, out state) == 0;
            }
            catch (DllNotFoundException)
            {
                return false;
            }
            catch (EntryPointNotFoundException)
            {
                return false;
            }
        }

        static double Stick(short value)
        {
            double scaled = value / 32767.0;
            if (scaled > 1) return 1;
            if (scaled < -1) return -1;
            return scaled;
        }
    }
}
