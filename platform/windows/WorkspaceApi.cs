using System.Diagnostics;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Native.Array;
using Jint.Native.Object;

namespace Marino.Windows;

public sealed class WorkspaceApi
{
    private const long TextMaxBytes = 8 * 1024 * 1024;
    private const long BinaryMaxBytes = 64 * 1024 * 1024;
    private static readonly Regex NamePattern = new("^[A-Za-z0-9][A-Za-z0-9._-]*$", RegexOptions.CultureInvariant);
    private static readonly HashSet<string> ImportExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        "png", "jpg", "jpeg", "gif", "wav", "js", "json", "scene", "component"
    };

    private readonly Engine engine;
    private readonly string? appsRoot;
    private readonly string? frameworkRoot;
    private int buildRunning;

    private readonly record struct BuildOutcome(string Project, string Platform, string Output);

    public WorkspaceApi(Engine engine)
    {
        this.engine = engine;
        appsRoot = FindAppsRoot();
        frameworkRoot = FindFrameworkRoot();
    }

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

    public WorkspaceThenable importFile(JsValue project, JsValue directory)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        string projectText = Text(project);
        string directoryText = Text(directory);
        try
        {
            ProjectDir(projectText);
            Relative(directoryText, true);
            RequireRoot();
        }
        catch (Exception ex)
        {
            return WorkspaceThenable.Failed(engine, ex.Message, context);
        }

        var tcs = new TaskCompletionSource<JsValue>();
        void ShowDialog()
        {
            try
            {
                using var dialog = new OpenFileDialog
                {
                    Title = "Import asset",
                    Filter = "Assets|*.png;*.jpg;*.jpeg;*.gif;*.wav;*.js;*.json;*.mfproj;*.ui;*.scene;*.component",
                    CheckFileExists = true,
                    Multiselect = false
                };
                if (dialog.ShowDialog() != DialogResult.OK)
                {
                    var canceled = new JsObject(engine);
                    canceled.Set("ok", false);
                    canceled.Set("canceled", true);
                    tcs.SetResult(canceled);
                    return;
                }

                tcs.SetResult(ImportFrom(projectText, directoryText, dialog.FileName));
            }
            catch (Exception ex)
            {
                tcs.SetException(ex);
            }
        }

        if (context != null) context.Post(_ => ShowDialog(), null);
        else ShowDialog();
        return WorkspaceThenable.FromTask(engine, tcs.Task, context);
    }

    public WorkspaceThenable build(JsValue project, JsValue platform) =>
        build(project, platform, JsValue.Undefined);

    public WorkspaceThenable build(JsValue project, JsValue platform, JsValue onOutput)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        Action<string>? report = OutputReporter(onOutput, context);
        string projectText;
        string platformText;
        string script;
        string repo;
        try
        {
            projectText = ProjectDir(Text(project));
            platformText = RequirePlatform(Text(platform));
            repo = RequireFrameworkRoot();
            script = MarinoScript(repo, "Build is unavailable.");
            if (Interlocked.CompareExchange(ref buildRunning, 1, 0) != 0)
            {
                throw new InvalidOperationException("A build is already running.");
            }
        }
        catch (Exception ex)
        {
            return WorkspaceThenable.Failed(engine, ex.Message, context);
        }

        var tcs = new TaskCompletionSource<JsValue>();
        Task.Run(() => RunBuild(repo, script, projectText, platformText, report)).ContinueWith(completed =>
        {
            void Deliver()
            {
                Interlocked.Exchange(ref buildRunning, 0);
                if (completed.IsFaulted || completed.IsCanceled)
                {
                    string message = completed.Exception?.GetBaseException().Message ?? "Build failed.";
                    tcs.TrySetException(new InvalidOperationException(message));
                    return;
                }
                BuildOutcome outcome = completed.Result;
                var result = new JsObject(engine);
                result.Set("ok", true);
                result.Set("project", outcome.Project);
                result.Set("platform", outcome.Platform);
                result.Set("output", outcome.Output);
                tcs.TrySetResult(result);
            }

            if (context != null) context.Post(_ => Deliver(), null);
            else Deliver();
        });
        return WorkspaceThenable.FromTask(engine, tcs.Task, context);
    }

    public WorkspaceThenable run(JsValue project, JsValue platform) =>
        run(project, platform, JsValue.Undefined);

    public WorkspaceThenable run(JsValue project, JsValue platform, JsValue onOutput)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        Action<string>? report = OutputReporter(onOutput, context);
        string projectText;
        string platformText;
        string script;
        string repo;
        try
        {
            projectText = ProjectDir(Text(project));
            platformText = RequirePlatform(Text(platform));
            repo = RequireFrameworkRoot();
            script = MarinoScript(repo, "Build is unavailable.");
            if (Interlocked.CompareExchange(ref buildRunning, 1, 0) != 0)
            {
                throw new InvalidOperationException("A build is already running.");
            }
        }
        catch (Exception ex)
        {
            return WorkspaceThenable.Failed(engine, ex.Message, context);
        }

        var tcs = new TaskCompletionSource<JsValue>();
        Task.Run(() =>
        {
            BuildOutcome built = RunCommand(repo, script, "build", projectText, platformText, "--no-serve", "Build failed.", "Build is unavailable.", report);
            BuildOutcome launched = RunCommand(repo, script, "run", projectText, platformText, "--detach", "Run failed.", "Run is unavailable.", report);
            return new BuildOutcome(projectText, platformText, Tail(MergeOutput(built.Output, launched.Output), 8000));
        }).ContinueWith(completed =>
        {
            void Deliver()
            {
                Interlocked.Exchange(ref buildRunning, 0);
                if (completed.IsFaulted || completed.IsCanceled)
                {
                    string message = completed.Exception?.GetBaseException().Message ?? "Run failed.";
                    tcs.TrySetException(new InvalidOperationException(message));
                    return;
                }
                BuildOutcome outcome = completed.Result;
                var result = new JsObject(engine);
                result.Set("ok", true);
                result.Set("project", outcome.Project);
                result.Set("platform", outcome.Platform);
                result.Set("output", outcome.Output);
                tcs.TrySetResult(result);
            }

            if (context != null) context.Post(_ => Deliver(), null);
            else Deliver();
        });
        return WorkspaceThenable.FromTask(engine, tcs.Task, context);
    }

    public WorkspaceThenable stop(JsValue project, JsValue platform) =>
        stop(project, platform, JsValue.Undefined);

    public WorkspaceThenable stop(JsValue project, JsValue platform, JsValue onOutput)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        Action<string>? report = OutputReporter(onOutput, context);
        string projectText;
        string platformText;
        string script;
        string repo;
        try
        {
            projectText = ProjectDir(Text(project));
            platformText = RequirePlatform(Text(platform));
            repo = RequireFrameworkRoot();
            script = MarinoScript(repo, "Run is unavailable.");
            if (Interlocked.CompareExchange(ref buildRunning, 1, 0) != 0)
            {
                throw new InvalidOperationException("A build is already running.");
            }
        }
        catch (Exception ex)
        {
            return WorkspaceThenable.Failed(engine, ex.Message, context);
        }

        var tcs = new TaskCompletionSource<JsValue>();
        Task.Run(() => RunCommand(repo, script, "run", projectText, platformText, "--stop", "Stop failed.", "Run is unavailable.", report))
            .ContinueWith(completed =>
        {
            void Deliver()
            {
                Interlocked.Exchange(ref buildRunning, 0);
                if (completed.IsFaulted || completed.IsCanceled)
                {
                    string message = completed.Exception?.GetBaseException().Message ?? "Stop failed.";
                    tcs.TrySetException(new InvalidOperationException(message));
                    return;
                }
                BuildOutcome outcome = completed.Result;
                var result = new JsObject(engine);
                result.Set("ok", true);
                result.Set("project", outcome.Project);
                result.Set("platform", outcome.Platform);
                result.Set("output", outcome.Output);
                tcs.TrySetResult(result);
            }

            if (context != null) context.Post(_ => Deliver(), null);
            else Deliver();
        });
        return WorkspaceThenable.FromTask(engine, tcs.Task, context);
    }

    public WorkspaceThenable preview(JsValue project, JsValue uiPath) =>
        preview(project, uiPath, JsValue.Undefined);

    public WorkspaceThenable preview(JsValue project, JsValue uiPath, JsValue onOutput)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        Action<string>? report = OutputReporter(onOutput, context);
        string projectText;
        string relative;
        string script;
        string repo;
        try
        {
            projectText = ProjectDir(Text(project));
            relative = Relative(Text(uiPath), false);
            if (!relative.EndsWith(".ui", StringComparison.OrdinalIgnoreCase))
            {
                throw new InvalidOperationException("Select an interface.");
            }
            repo = RequireFrameworkRoot();
            script = MarinoScript(repo, "Preview is unavailable.");
            if (Interlocked.CompareExchange(ref buildRunning, 1, 0) != 0)
            {
                throw new InvalidOperationException("A build is already running.");
            }
        }
        catch (Exception ex)
        {
            return WorkspaceThenable.Failed(engine, ex.Message, context);
        }

        var tcs = new TaskCompletionSource<JsValue>();
        Task.Run(() => RunCommand(repo, script, "preview", projectText, "windows", relative, "Preview failed.", "Preview is unavailable.", report))
            .ContinueWith(completed =>
        {
            void Deliver()
            {
                Interlocked.Exchange(ref buildRunning, 0);
                if (completed.IsFaulted || completed.IsCanceled)
                {
                    string message = completed.Exception?.GetBaseException().Message ?? "Preview failed.";
                    tcs.TrySetException(new InvalidOperationException(message));
                    return;
                }
                BuildOutcome outcome = completed.Result;
                var result = new JsObject(engine);
                result.Set("ok", true);
                result.Set("project", outcome.Project);
                result.Set("platform", "windows");
                result.Set("output", outcome.Output);
                tcs.TrySetResult(result);
            }

            if (context != null) context.Post(_ => Deliver(), null);
            else Deliver();
        });
        return WorkspaceThenable.FromTask(engine, tcs.Task, context);
    }

    private static string MarinoScript(string repo, string missing)
    {
        if (OperatingSystem.IsWindows())
        {
            string batch = Path.Combine(repo, "bin", "marino.bat");
            if (File.Exists(batch)) return batch;
        }
        string shell = Path.Combine(repo, "bin", "marino");
        if (!File.Exists(shell)) throw new InvalidOperationException(missing);
        return shell;
    }

    private static string RequirePlatform(string platform)
    {
        string name = platform.Trim();
        if (name.Length == 0) throw new InvalidOperationException("A platform is required.");
        if (name != "linux" && name != "windows" && name != "android" && name != "web")
        {
            throw new InvalidOperationException("Platform must be linux, windows, android, or web.");
        }
        return name;
    }

    private static string Tail(string text, int limit)
    {
        if (text.Length <= limit) return text;
        return text.Substring(text.Length - limit);
    }

    private static string CommandFailure(string label, string output)
    {
        string trimmed = output.Trim();
        if (trimmed.Length == 0) return label;
        return label + "\n" + Tail(trimmed, 1500);
    }

    private static string MergeOutput(string first, string second)
    {
        if (string.IsNullOrEmpty(first)) return second ?? "";
        if (string.IsNullOrEmpty(second)) return first;
        if (first.EndsWith("\n", StringComparison.Ordinal)) return first + second;
        return first + "\n" + second;
    }

    private Action<string>? OutputReporter(JsValue onOutput, SynchronizationContext? context)
    {
        if (onOutput.IsUndefined() || onOutput.IsNull() || context == null) return null;
        if (!onOutput.IsObject() || onOutput.AsObject() is not Jint.Native.Function.Function)
        {
            return null;
        }
        return text =>
        {
            context.Post(_ =>
            {
                try
                {
                    engine.Invoke(onOutput, text);
                }
                catch (Exception)
                {
                    // A listener must not fail the build.
                }
            }, null);
        };
    }

    private static BuildOutcome RunBuild(string repo, string script, string project, string platform, Action<string>? report)
    {
        return RunCommand(repo, script, "build", project, platform, "--no-serve", "Build failed.", "Build is unavailable.", report);
    }

    private static BuildOutcome RunCommand(string repo, string script, string action, string project, string platform, string flag, string failedLabel, string unavailable, Action<string>? report)
    {
        bool batch = script.EndsWith(".bat", StringComparison.OrdinalIgnoreCase);
        var start = new ProcessStartInfo
        {
            FileName = batch ? "cmd.exe" : script,
            WorkingDirectory = repo,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
            CreateNoWindow = true
        };
        if (batch)
        {
            start.ArgumentList.Add("/d");
            start.ArgumentList.Add("/c");
            start.ArgumentList.Add(script);
        }
        start.ArgumentList.Add(action);
        start.ArgumentList.Add(platform);
        start.ArgumentList.Add(project);
        start.ArgumentList.Add(flag);
        string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        if (!string.IsNullOrEmpty(home))
        {
            string dotnet = Path.Combine(home, ".dotnet");
            if (Directory.Exists(dotnet))
            {
                string current = Environment.GetEnvironmentVariable("PATH") ?? "";
                start.Environment["PATH"] = current.Length == 0
                    ? dotnet
                    : dotnet + Path.PathSeparator + current;
            }
        }

        using var process = new Process { StartInfo = start };
        var builder = new StringBuilder();
        var gate = new object();
        void Take(string? data)
        {
            if (data == null) return;
            string line = data + "\n";
            lock (gate)
            {
                builder.Append(line);
                if (builder.Length > 200000) builder.Remove(0, builder.Length - 200000);
            }
            try
            {
                report?.Invoke(line);
            }
            catch (Exception)
            {
                // A listener must not fail the build.
            }
        }
        process.OutputDataReceived += (_, e) => Take(e.Data);
        process.ErrorDataReceived += (_, e) => Take(e.Data);
        try
        {
            process.Start();
        }
        catch (Exception)
        {
            throw new InvalidOperationException(unavailable);
        }
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        process.WaitForExit();
        string output;
        lock (gate) output = builder.ToString();
        if (process.ExitCode != 0) throw new InvalidOperationException(CommandFailure(failedLabel, output));
        return new BuildOutcome(project, platform, Tail(output, 8000));
    }

    private WorkspaceThenable Run(Func<JsValue> action)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        try
        {
            return WorkspaceThenable.Resolved(engine, action(), context);
        }
        catch (Exception ex)
        {
            return WorkspaceThenable.Failed(engine, ex.Message, context);
        }
    }

    private string RequireRoot()
    {
        if (string.IsNullOrEmpty(appsRoot) || !Directory.Exists(appsRoot))
        {
            throw new InvalidOperationException("Workspace is unavailable.");
        }
        return appsRoot;
    }

    private string RequireFrameworkRoot()
    {
        if (string.IsNullOrEmpty(frameworkRoot) || !Directory.Exists(frameworkRoot))
        {
            throw new InvalidOperationException("Marino Framework is unavailable. Set MARINO_FRAMEWORK_HOME.");
        }
        return frameworkRoot;
    }

    private static string? FindAppsRoot()
    {
        string? env = Environment.GetEnvironmentVariable("MARINO_APPS");
        if (!string.IsNullOrWhiteSpace(env))
        {
            return Directory.Exists(env) ? Path.GetFullPath(env) : null;
        }

        string fallback = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "code", "marino_apps");
        try
        {
            Directory.CreateDirectory(fallback);
            return fallback;
        }
        catch
        {
            return null;
        }
    }

    private static string? FindFrameworkRoot()
    {
        string? configured = Environment.GetEnvironmentVariable("MARINO_FRAMEWORK_HOME");
        if (!string.IsNullOrWhiteSpace(configured))
        {
            string path = Path.GetFullPath(configured);
            return File.Exists(Path.Combine(path, "bin", "marino")) ||
                   File.Exists(Path.Combine(path, "bin", "marino.bat"))
                ? path
                : null;
        }

        foreach (string start in new[] { AppContext.BaseDirectory, Environment.CurrentDirectory })
        {
            DirectoryInfo? dir = new DirectoryInfo(start);
            for (int depth = 0; depth < 10 && dir != null; depth++)
            {
                if ((File.Exists(Path.Combine(dir.FullName, "bin", "marino")) ||
                     File.Exists(Path.Combine(dir.FullName, "bin", "marino.bat"))) &&
                    Directory.Exists(Path.Combine(dir.FullName, "platform")))
                {
                    return dir.FullName;
                }
                dir = dir.Parent;
            }
        }
        return null;
    }

    private static string RequireName(string name)
    {
        if (string.IsNullOrWhiteSpace(name)) throw new InvalidOperationException("A project name is required.");
        if (!NamePattern.IsMatch(name.Trim())) throw new InvalidOperationException("Project name must be a single path segment.");
        return name.Trim();
    }

    private static string Relative(string? input, bool allowEmpty)
    {
        string raw = (input ?? "").Trim();
        if (raw.Length == 0)
        {
            if (allowEmpty) return "";
            throw new InvalidOperationException("A file path is required.");
        }
        if (Path.IsPathRooted(raw)) throw new InvalidOperationException("Path escapes the workspace.");
        var parts = new List<string>();
        foreach (string segment in raw.Replace('\\', '/').Split('/'))
        {
            if (segment.Length == 0 || segment == ".") continue;
            if (segment == "..") throw new InvalidOperationException("Path escapes the workspace.");
            parts.Add(segment);
        }
        if (parts.Count == 0)
        {
            if (allowEmpty) return "";
            throw new InvalidOperationException("A file path is required.");
        }
        return string.Join("/", parts);
    }

    private static string Real(string path)
    {
        string full = Path.GetFullPath(path);
        string root = Path.GetPathRoot(full) ?? "";
        string current = root;
        string rest = full.Length > root.Length ? full[root.Length..] : "";
        foreach (string part in rest.Split(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar, StringSplitOptions.RemoveEmptyEntries))
        {
            current = Path.Combine(current, part);
            if (!File.Exists(current) && !Directory.Exists(current)) continue;
            FileSystemInfo info = Directory.Exists(current) ? new DirectoryInfo(current) : new FileInfo(current);
            FileSystemInfo? target = info.ResolveLinkTarget(true);
            if (target != null) current = target.FullName;
        }
        return current;
    }

    private static bool Inside(string root, string candidate)
    {
        string left = Real(root).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
        string right = Real(candidate);
        return right.Equals(left, StringComparison.OrdinalIgnoreCase) ||
               right.StartsWith(left + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
    }

    private string ProjectDir(string name)
    {
        string input = name.Trim();
        if (input.Length == 0) throw new InvalidOperationException("A project path is required.");
        string dir;
        if (Path.IsPathRooted(input) || input.Contains(Path.DirectorySeparatorChar) ||
            input.Contains(Path.AltDirectorySeparatorChar))
        {
            dir = Path.GetFullPath(input);
        }
        else
        {
            string root = RequireRoot();
            dir = Path.GetFullPath(Path.Combine(root, RequireName(input)));
            if (!Inside(root, dir)) throw new InvalidOperationException("Path escapes the workspace.");
        }
        string projectName = Path.GetFileName(dir.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        if (!NamePattern.IsMatch(projectName) || !Directory.Exists(dir) ||
            !File.Exists(Path.Combine(dir, projectName + ".mfproj")))
        {
            throw new InvalidOperationException($"Unknown project '{input}'.");
        }
        return dir;
    }

    private string Child(string project, string relative, bool allowEmpty)
    {
        string rel = Relative(relative, allowEmpty);
        string full = rel.Length == 0
            ? project
            : Path.Combine(project, rel.Replace('/', Path.DirectorySeparatorChar));
        if (!Inside(project, full)) throw new InvalidOperationException("Path escapes the workspace.");
        return full;
    }

    private static void AssertSize(long size, bool binary)
    {
        long cap = binary ? BinaryMaxBytes : TextMaxBytes;
        if (size > cap)
        {
            throw new InvalidOperationException(binary
                ? "File is larger than 64 MB."
                : "File is larger than 8 MB.");
        }
    }

    private static byte[] DecodeBase64(string data)
    {
        string clean = Regex.Replace(data ?? "", "\\s+", "");
        if (clean.Length % 4 == 1 || !Regex.IsMatch(clean, "^[A-Za-z0-9+/]*={0,2}$"))
        {
            throw new InvalidOperationException("The file data is not valid base64.");
        }
        try
        {
            byte[] bytes = Convert.FromBase64String(clean);
            AssertSize(bytes.Length, true);
            return bytes;
        }
        catch (FormatException)
        {
            throw new InvalidOperationException("The file data is not valid base64.");
        }
    }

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

    private JsValue ImportFrom(string project, string directory, string source)
    {
        string name = Path.GetFileName(source);
        if (string.IsNullOrEmpty(name) || name.StartsWith('.') || name.IndexOfAny(new[] { '/', '\\' }) >= 0)
        {
            throw new InvalidOperationException("Path escapes the workspace.");
        }
        string extension = Path.GetExtension(name).TrimStart('.').ToLowerInvariant();
        if (!ImportExtensions.Contains(extension)) throw new InvalidOperationException("That file type cannot be imported.");
        byte[] bytes = File.ReadAllBytes(source);
        AssertSize(bytes.Length, true);
        string folderRel = Relative(directory, true);
        string folder = Child(ProjectDir(project), folderRel, true);
        if (File.Exists(folder) && !Directory.Exists(folder)) throw new InvalidOperationException("File not found.");
        Directory.CreateDirectory(folder);
        string dest = Path.Combine(folder, name);
        if (!Inside(ProjectDir(project), dest)) throw new InvalidOperationException("Path escapes the workspace.");
        if (File.Exists(dest)) throw new InvalidOperationException("Asset already exists.");
        File.WriteAllBytes(dest, bytes);
        string stored = folderRel.Length == 0 ? name : folderRel + "/" + name;
        var result = new JsObject(engine);
        result.Set("ok", true);
        result.Set("canceled", false);
        result.Set("name", name);
        result.Set("path", stored);
        return result;
    }

    private JsObject Status(string path)
    {
        var result = new JsObject(engine);
        result.Set("ok", true);
        result.Set("path", path);
        return result;
    }

    private static string Text(JsValue value)
    {
        if (value.IsUndefined() || value.IsNull()) return "";
        return value.IsString() ? value.AsString() : value.ToString();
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

public sealed class WorkspaceThenable
{
    private readonly Engine engine;
    private readonly Task<JsValue> task;
    private readonly SynchronizationContext? context;

    private WorkspaceThenable(Engine engine, Task<JsValue> task, SynchronizationContext? context)
    {
        this.engine = engine;
        this.task = task;
        this.context = context;
    }

    public static WorkspaceThenable FromTask(Engine engine, Task<JsValue> task, SynchronizationContext? context) =>
        new(engine, task, context);

    public static WorkspaceThenable Resolved(Engine engine, JsValue value, SynchronizationContext? context) =>
        new(engine, Task.FromResult(value), context);

    public static WorkspaceThenable Failed(Engine engine, string message, SynchronizationContext? context) =>
        new(engine, Task.FromException<JsValue>(new InvalidOperationException(message)), context);

    public void then(JsValue onFulfilled) => Arm(onFulfilled, JsValue.Undefined);
    public void then(JsValue onFulfilled, JsValue onRejected) => Arm(onFulfilled, onRejected);

    private void Arm(JsValue onFulfilled, JsValue onRejected)
    {
        task.ContinueWith(completed =>
        {
            void Deliver()
            {
                try
                {
                    if (completed.IsFaulted || completed.IsCanceled)
                    {
                        string error = completed.Exception?.GetBaseException().Message ?? "Workspace is unavailable.";
                        Invoke(onRejected, error);
                        return;
                    }
                    Invoke(onFulfilled, completed.Result);
                }
                catch (Jint.Runtime.JavaScriptException)
                {
                }
            }

            if (context != null) context.Post(_ => Deliver(), null);
            else Deliver();
        }, TaskScheduler.Default);
    }

    private void Invoke(JsValue callback, object argument)
    {
        if (callback.IsUndefined() || callback.IsNull()) return;
        engine.Invoke(callback, argument);
    }
}
