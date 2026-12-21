using System.Text.Json;
using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Native.Object;
using Jint.Runtime;

namespace Marino.Windows;

internal sealed class MenuEntry
{
    internal MenuEntry(
        string text,
        string message,
        string? function,
        string? group,
        IReadOnlyList<MenuEntry>? items)
    {
        Text = text;
        Message = message;
        Function = function;
        Group = group;
        Items = items;
    }

    internal string Text { get; }
    internal string Message { get; }
    internal string? Function { get; }
    internal string? Group { get; }
    internal IReadOnlyList<MenuEntry>? Items { get; }
}

internal static class MenuRenderer
{
    internal static MenuStrip Create(
        JsonElement menus,
        ToolStripStatusLabel? status,
        JavaScriptActionRuntime actions,
        UiDom dom)
    {
        var menuStrip = new MenuStrip();
        foreach (JsonElement menu in menus.EnumerateArray())
        {
            var topLevel = new ToolStripMenuItem(UiDefinition.GetString(menu, "label"));
            AddItems(
                topLevel.DropDownItems,
                FromJson(UiDefinition.GetArray(menu, "items")),
                status,
                actions,
                dom,
                true);
            menuStrip.Items.Add(topLevel);
        }
        return menuStrip;
    }

    internal static ContextMenuStrip CreateContext(
        JsonElement items,
        ToolStripStatusLabel? status,
        JavaScriptActionRuntime actions,
        UiDom dom)
    {
        var menu = new ContextMenuStrip();
        AddItems(menu.Items, FromJson(items), status, actions, dom, false);
        return menu;
    }

    internal static void Rebuild(
        ContextMenuStrip menu,
        IReadOnlyList<MenuEntry> items,
        ToolStripStatusLabel? status,
        JavaScriptActionRuntime actions,
        UiDom dom)
    {
        Release(menu.Items, dom);
        AddItems(menu.Items, items, status, actions, dom, false);
        dom.ApplyMenuChoices();
    }

    internal static List<MenuEntry> FromJson(JsonElement items)
    {
        var parsed = new List<MenuEntry>();
        foreach (JsonElement item in items.EnumerateArray())
        {
            string text = UiDefinition.GetString(item, "text");
            if (item.TryGetProperty("items", out JsonElement children))
            {
                string message = item.TryGetProperty("message", out _)
                    ? UiDefinition.GetString(item, "message")
                    : "";
                parsed.Add(new MenuEntry(text, message, null, null, FromJson(children)));
                continue;
            }
            string? function = item.TryGetProperty("action", out JsonElement action)
                ? UiDefinition.GetString(action, "function")
                : null;
            string? group = item.TryGetProperty("group", out _)
                ? UiDefinition.GetString(item, "group")
                : null;
            parsed.Add(new MenuEntry(
                text,
                UiDefinition.GetString(item, "message"),
                function,
                group,
                null));
        }
        return parsed;
    }

    internal static List<MenuEntry> ParseScript(JsValue items) =>
        ParseItems(items, false, new Dictionary<string, HashSet<string>>(StringComparer.Ordinal));

    private static void Release(ToolStripItemCollection parent, UiDom dom)
    {
        var pending = new List<ToolStripItem>();
        foreach (ToolStripItem item in parent) pending.Add(item);
        foreach (ToolStripItem item in pending)
        {
            if (item is ToolStripMenuItem menuItem)
            {
                Release(menuItem.DropDownItems, dom);
                dom.ReleaseMenuItem(menuItem);
            }
        }
        parent.Clear();
        foreach (ToolStripItem item in pending) item.Dispose();
    }

    private static void AddItems(
        ToolStripItemCollection parent,
        IReadOnlyList<MenuEntry> items,
        ToolStripStatusLabel? status,
        JavaScriptActionRuntime actions,
        UiDom dom,
        bool commands)
    {
        foreach (MenuEntry entry in items)
        {
            IReadOnlyList<MenuEntry>? children = entry.Items;
            if (children != null)
            {
                var submenu = new ToolStripMenuItem(entry.Text);
                AddItems(submenu.DropDownItems, children, status, actions, dom, commands);
                parent.Add(submenu);
                continue;
            }
            string text = entry.Text;
            string message = entry.Message;
            string? function = entry.Function;
            string? group = entry.Group;
            var menuItem = new ToolStripMenuItem(text);
            if (group != null) dom.RegisterMenuItem(group, menuItem);
            else if (commands) dom.RegisterMenuCommand(text, menuItem);
            menuItem.Click += (_, _) =>
            {
                if (group != null) dom.setMenuChoice(group, text);
                if (status != null) status.Text = message;
                if (function != null) actions.InvokeAction(function);
            };
            parent.Add(menuItem);
        }
    }

    private static List<MenuEntry> ParseItems(
        JsValue items,
        bool nested,
        Dictionary<string, HashSet<string>> groups)
    {
        if (!items.IsArray())
        {
            throw Fail(nested
                ? "menu.items must contain at least one item."
                : "setContextMenu requires an array of menu items.");
        }
        JsArray array = items.AsArray();
        if (nested && array.Length == 0)
        {
            throw Fail("menu.items must contain at least one item.");
        }
        var parsed = new List<MenuEntry>();
        for (uint index = 0; index < array.Length; index++)
        {
            parsed.Add(ParseItem(array.Get(index), groups));
        }
        return parsed;
    }

    private static MenuEntry ParseItem(JsValue item, Dictionary<string, HashSet<string>> groups)
    {
        if (item.IsNull() || item.IsUndefined() || item.IsArray() || !item.IsObject())
        {
            throw Fail("menu item must be an object.");
        }
        ObjectInstance obj = item.AsObject();
        string text = RequireText(obj.Get("text"), "menu item.text");
        JsValue children = obj.Get("items");
        if (!children.IsUndefined())
        {
            if (!obj.Get("action").IsUndefined() || !obj.Get("group").IsUndefined())
            {
                throw Fail("A submenu cannot have an action or a group.");
            }
            JsValue message = obj.Get("message");
            if (!message.IsUndefined()) RequireText(message, "menu item.message");
            return new MenuEntry(
                text,
                message.IsString() ? message.AsString() : "",
                null,
                null,
                ParseItems(children, true, groups));
        }
        string leafMessage = RequireText(obj.Get("message"), "menu item.message");
        string? function = null;
        JsValue action = obj.Get("action");
        if (!action.IsUndefined())
        {
            if (action.IsNull() || action.IsArray() || !action.IsObject())
            {
                throw Fail("menu action must specify a function.");
            }
            function = RequireText(action.AsObject().Get("function"), "menu action.function");
        }
        string? group = null;
        JsValue groupValue = obj.Get("group");
        if (!groupValue.IsUndefined())
        {
            group = RequireText(groupValue, "menu item.group");
            if (!groups.TryGetValue(group, out HashSet<string>? seen))
            {
                seen = new HashSet<string>(StringComparer.Ordinal);
                groups[group] = seen;
            }
            if (!seen.Add(text))
            {
                throw Fail($"Menu group '{group}' repeats '{text}'.");
            }
        }
        return new MenuEntry(text, leafMessage, function, group, null);
    }

    private static string RequireText(JsValue value, string name)
    {
        if (!value.IsString() || string.IsNullOrWhiteSpace(value.AsString()))
        {
            throw Fail($"{name} must be a non-empty string.");
        }
        return value.AsString();
    }

    private static JavaScriptException Fail(string message) => new(new JsString(message));
}
