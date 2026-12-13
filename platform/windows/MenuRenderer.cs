using System.Text.Json;
using System.Windows.Forms;

namespace Marino.Windows;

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
            AddItems(topLevel.DropDownItems, UiDefinition.GetArray(menu, "items"), status, actions, dom);
            menuStrip.Items.Add(topLevel);
        }
        return menuStrip;
    }

    private static void AddItems(
        ToolStripItemCollection parent,
        JsonElement items,
        ToolStripStatusLabel? status,
        JavaScriptActionRuntime actions,
        UiDom dom)
    {
        foreach (JsonElement item in items.EnumerateArray())
        {
            string text = UiDefinition.GetString(item, "text");
            if (item.TryGetProperty("items", out JsonElement children))
            {
                var submenu = new ToolStripMenuItem(text);
                AddItems(submenu.DropDownItems, children, status, actions, dom);
                parent.Add(submenu);
                continue;
            }
            string message = UiDefinition.GetString(item, "message");
            string? file = null;
            string? function = null;
            if (item.TryGetProperty("action", out JsonElement action))
            {
                file = UiDefinition.GetString(action, "file");
                function = UiDefinition.GetString(action, "function");
            }
            string? group = item.TryGetProperty("group", out _)
                ? UiDefinition.GetString(item, "group")
                : null;
            var menuItem = new ToolStripMenuItem(text);
            if (group != null) dom.RegisterMenuItem(group, menuItem);
            string? capturedGroup = group;
            string? capturedFile = file;
            string? capturedFunction = function;
            menuItem.Click += (_, _) =>
            {
                if (capturedGroup != null) dom.setMenuChoice(capturedGroup, text);
                if (status != null) status.Text = message;
                if (capturedFile != null && capturedFunction != null)
                {
                    actions.InvokeAction(capturedFile, capturedFunction);
                }
            };
            parent.Add(menuItem);
        }
    }
}
