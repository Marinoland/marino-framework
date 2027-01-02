using System.Diagnostics;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Native.Array;
using Jint.Native.Object;

namespace Marino.Windows;

public sealed partial class WorkspaceApi
{
    public WorkspaceThenable projects() => Run(ListProjects);
    public WorkspaceThenable list(JsValue project) => list(project, JsValue.Undefined);
    public WorkspaceThenable list(JsValue project, JsValue path) =>
        list(project, path, JsValue.Undefined);
    public WorkspaceThenable list(JsValue project, JsValue path, JsValue hidden) =>
        Run(() => ListDirectory(Text(project), Text(path), HiddenFlag(hidden)));
    public WorkspaceThenable read(JsValue project, JsValue path) => Run(() => ReadText(Text(project), Text(path)));
    public WorkspaceThenable readBytes(JsValue project, JsValue path) => Run(() => ReadBytes(Text(project), Text(path)));
    public WorkspaceThenable write(JsValue project, JsValue path, JsValue text) =>
        Run(() => WriteText(Text(project), Text(path), Text(text)));
    public WorkspaceThenable writeBytes(JsValue project, JsValue path, JsValue data) =>
        Run(() => WriteBytes(Text(project), Text(path), Text(data)));
    public WorkspaceThenable remove(JsValue project, JsValue path) => Run(() => RemoveEntry(Text(project), Text(path)));
    public WorkspaceThenable mkdir(JsValue project, JsValue path) => Run(() => MakeDirectory(Text(project), Text(path)));
    public WorkspaceThenable rename(JsValue project, JsValue from, JsValue to) =>
        Run(() => RenameEntry(Text(project), Text(from), Text(to)));
    public WorkspaceThenable create(JsValue name) => Run(() => CreateProject(Text(name)));
    private JsValue ListProjects()
    {
        string root = RequireRoot();
        var names = new List<string>();
        foreach (string dir in Directory.GetDirectories(root))
        {
            string name = Path.GetFileName(dir);
            if (!NamePattern.IsMatch(name)) continue;
            if (File.Exists(Path.Combine(dir, name + ".mfproj"))) names.Add(Path.GetFullPath(dir));
        }
        names.Sort(StringComparer.Ordinal);
        var array = new JsArray(engine);
        foreach (string name in names) array.Push(new JsString(name));
        return array;
    }
    private static bool HiddenFlag(JsValue hidden)
    {
        if (hidden.IsUndefined()) return false;
        if (!hidden.IsBoolean())
        {
            throw new InvalidOperationException("list hidden must be a boolean.");
        }
        return hidden.AsBoolean();
    }
    private JsValue ListDirectory(string project, string relative, bool hidden)
    {
        string full = Child(ProjectDir(project), relative, true);
        if (!Directory.Exists(full)) throw new InvalidOperationException("File not found.");
        var entries = new List<(string Name, bool Directory, long Size)>();
        foreach (string child in Directory.GetFileSystemEntries(full))
        {
            string name = Path.GetFileName(child);
            if (string.IsNullOrEmpty(name) || name is "." or "..") continue;
            if (!hidden && name.StartsWith('.')) continue;
            if (Directory.Exists(child)) entries.Add((name, true, 0));
            else if (File.Exists(child)) entries.Add((name, false, new FileInfo(child).Length));
        }
        entries.Sort((left, right) =>
        {
            if (left.Directory != right.Directory) return left.Directory ? -1 : 1;
            return string.Compare(left.Name, right.Name, StringComparison.Ordinal);
        });
        var array = new JsArray(engine);
        foreach ((string name, bool directory, long size) in entries)
        {
            var item = new JsObject(engine);
            item.Set("name", name);
            item.Set("directory", directory);
            item.Set("size", (double) size);
            array.Push(item);
        }
        return array;
    }
    private JsValue ReadText(string project, string relative)
    {
        string full = Child(ProjectDir(project), relative, false);
        if (!File.Exists(full) || Directory.Exists(full)) throw new InvalidOperationException("File not found.");
        AssertSize(new FileInfo(full).Length, false);
        return new JsString(File.ReadAllText(full));
    }
    private JsValue ReadBytes(string project, string relative)
    {
        string full = Child(ProjectDir(project), relative, false);
        if (!File.Exists(full) || Directory.Exists(full)) throw new InvalidOperationException("File not found.");
        byte[] data = File.ReadAllBytes(full);
        AssertSize(data.Length, true);
        return new JsString(Convert.ToBase64String(data));
    }
    private string PrepareWrite(string project, string relative)
    {
        string full = Child(ProjectDir(project), relative, false);
        if (Directory.Exists(full)) throw new InvalidOperationException("That path is a directory.");
        string? parent = Path.GetDirectoryName(full);
        if (!string.IsNullOrEmpty(parent)) Directory.CreateDirectory(parent);
        return full;
    }
    private JsValue WriteText(string project, string relative, string text)
    {
        AssertSize(Encoding.UTF8.GetByteCount(text), false);
        string full = PrepareWrite(project, relative);
        File.WriteAllText(full, text);
        return Status(Relative(relative, false));
    }
    private JsValue WriteBytes(string project, string relative, string data)
    {
        byte[] bytes = DecodeBase64(data);
        string full = PrepareWrite(project, relative);
        File.WriteAllBytes(full, bytes);
        return Status(Relative(relative, false));
    }
    private JsValue RenameEntry(string project, string fromRelative, string toRelative)
    {
        string root = ProjectDir(project);
        string fromRel = Relative(fromRelative, false);
        string toRel = Relative(toRelative, false);
        string fromFull = Child(root, fromRel, false);
        string toFull = Child(root, toRel, false);
        bool fromExists = File.Exists(fromFull) || Directory.Exists(fromFull);
        if (!fromExists) throw new InvalidOperationException("File not found.");
        bool sameFile = string.Equals(Path.GetFullPath(fromFull), Path.GetFullPath(toFull), StringComparison.OrdinalIgnoreCase);
        if (sameFile && string.Equals(fromRel, toRel, StringComparison.Ordinal)) return Status(toRel);
        if (!sameFile && (File.Exists(toFull) || Directory.Exists(toFull)))
        {
            throw new InvalidOperationException("That file already exists.");
        }
        string fromPrefix = fromFull.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
            + Path.DirectorySeparatorChar;
        if (!sameFile && toFull.StartsWith(fromPrefix, StringComparison.OrdinalIgnoreCase))
        {
            throw new InvalidOperationException("The new path is inside the old path.");
        }
        string? parent = Path.GetDirectoryName(toFull);
        if (!string.IsNullOrEmpty(parent)) Directory.CreateDirectory(parent);
        bool directory = Directory.Exists(fromFull);
        if (sameFile)
        {
            string temp = toFull + ".marino-rename";
            if (directory) Directory.Move(fromFull, temp);
            else File.Move(fromFull, temp);
            if (directory) Directory.Move(temp, toFull);
            else File.Move(temp, toFull);
        }
        else if (directory)
        {
            Directory.Move(fromFull, toFull);
        }
        else
        {
            File.Move(fromFull, toFull);
        }
        return Status(toRel);
    }
    private JsValue MakeDirectory(string project, string relative)
    {
        string rel = Relative(relative, false);
        string full = Child(ProjectDir(project), rel, false);
        if (File.Exists(full) || Directory.Exists(full))
        {
            throw new InvalidOperationException("That file already exists.");
        }
        Directory.CreateDirectory(full);
        return Status(rel);
    }
    private JsValue RemoveEntry(string project, string relative)
    {
        string full = Child(ProjectDir(project), relative, false);
        if (!File.Exists(full) && !Directory.Exists(full)) throw new InvalidOperationException("File not found.");
        FileAttributes attributes = File.GetAttributes(full);
        if (attributes.HasFlag(FileAttributes.ReparsePoint))
        {
            File.Delete(full);
        }
        else if (attributes.HasFlag(FileAttributes.Directory))
        {
            if (Directory.EnumerateFileSystemEntries(full).Any())
            {
                throw new InvalidOperationException("Directory is not empty.");
            }
            Directory.Delete(full);
        }
        else
        {
            File.Delete(full);
        }
        var result = new JsObject(engine);
        result.Set("ok", true);
        return result;
    }
    private JsValue CreateProject(string name)
    {
        string project = RequireName(name);
        string root = RequireRoot();
        string dir = Path.GetFullPath(Path.Combine(root, project));
        if (!Inside(root, dir)) throw new InvalidOperationException("Path escapes the workspace.");
        if (Directory.Exists(dir) || File.Exists(dir)) throw new InvalidOperationException("Project already exists.");
        Directory.CreateDirectory(dir);
        Directory.CreateDirectory(Path.Combine(dir, "ui", project));
        Directory.CreateDirectory(Path.Combine(dir, "assets"));
        File.WriteAllText(Path.Combine(dir, project + ".mfproj"), StarterProject(project));
        File.WriteAllText(Path.Combine(dir, "ui", project, project + ".ui"), StarterUi(project));
        File.WriteAllText(Path.Combine(dir, "ui", project, project + ".js"), StarterScript());
        File.WriteAllText(Path.Combine(dir, "README.md"), StarterReadme(project));
        return Status(dir);
    }
    private static string StarterScript()
    {
        return "var app = new function() {\n" +
               "  this.start = function() {\n" +
               "  };\n" +
               "}();\n" +
               "\n" +
               "api.onReady(function() {\n" +
               "  app.start();\n" +
               "});\n";
    }
    private static string StarterReadme(string name)
    {
        return "# " + name + "\n" +
               "\n" +
               name + " is a Marino Framework application. The window is `ui/" + name + "/" + name + ".ui` " +
               "and its behavior starts in `ui/" + name + "/" + name + ".js`.\n" +
               "\n" +
               "## Building\n" +
               "\n" +
               "This repository describes the application. It does not contain a native " +
               "toolkit. [Marino Framework](https://github.com/Marinoland/marino-framework) " +
               "reads `" + name + ".mfproj` and builds the Linux, Windows, Android, and Web " +
               "applications from these files. Clone that repository and set " +
               "`MARINO_FRAMEWORK_HOME` to it.\n" +
               "\n" +
               "From the framework directory:\n" +
               "\n" +
               "```sh\n" +
               "./bin/marino build \"$HOME/code/marino_apps/" + name + "\" linux\n" +
               "./bin/marino run \"$HOME/code/marino_apps/" + name + "\" linux\n" +
               "```\n" +
               "\n" +
               "Use `windows`, `android`, or `web` in place of `linux`. On Windows, run " +
               "`bin\\marino.bat build` and `bin\\marino.bat run` the same way.\n";
    }
    private static string StarterProject(string name)
    {
        return "{\n" +
               "  \"application\": {\n" +
               "    \"id\": \"org.marino." + name + "\",\n" +
               "    \"name\": \"" + name + "\"\n" +
               "  },\n" +
               "  \"platforms\": [\n" +
               "    \"linux\",\n" +
               "    \"windows\",\n" +
               "    \"android\",\n" +
               "    \"web\"\n" +
               "  ],\n" +
               "  \"includes\": [\n" +
               "    \"ui/" + name + "/" + name + ".ui\"\n" +
               "  ]\n" +
               "}\n";
    }
    private static string StarterUi(string name)
    {
        return "{\n" +
               "  \"ui\": {\n" +
               "    \"window\": {\n" +
               "      \"title\": \"" + name + "\",\n" +
               "      \"width\": 800,\n" +
               "      \"height\": 600,\n" +
               "      \"layout\": {\n" +
               "        \"type\": \"vertical\",\n" +
               "        \"spread\": false,\n" +
               "        \"children\": [\n" +
               "          {\n" +
               "            \"id\": \"title\",\n" +
               "            \"type\": \"label\",\n" +
               "            \"text\": \"" + name + "\"\n" +
               "          }\n" +
               "        ]\n" +
               "      }\n" +
               "    },\n" +
               "    \"menus\": []\n" +
               "  }\n" +
               "}\n";
    }
}
