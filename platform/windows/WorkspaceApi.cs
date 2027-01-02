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
    private const long TextMaxBytes = 8 * 1024 * 1024;
    private const long BinaryMaxBytes = 64 * 1024 * 1024;
    private static readonly Regex NamePattern = new("^[A-Za-z0-9][A-Za-z0-9._-]*$", RegexOptions.CultureInvariant);

    private readonly Engine engine;
    private readonly string? appsRoot;
    private readonly string? frameworkRoot;

#if MARINO_CAP_WORKSPACE_EDITOR || MARINO_CAP_WORKSPACE_TRANSPORT
    private readonly record struct BuildOutcome(string Project, string Platform, string Output);
#endif

    public WorkspaceApi(Engine engine)
    {
        this.engine = engine;
        appsRoot = FindAppsRoot();
        frameworkRoot = FindFrameworkRoot();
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






    private static string Tail(string text, int limit)
    {
        if (text.Length <= limit) return text;
        return text.Substring(text.Length - limit);
    }

    private static string MergeOutput(string first, string second)
    {
        if (string.IsNullOrEmpty(first)) return second ?? "";
        if (string.IsNullOrEmpty(second)) return first;
        if (first.EndsWith("\n", StringComparison.Ordinal)) return first + second;
        return first + "\n" + second;
    }

#if !MARINO_CAP_WORKSPACE_CORE
    private WorkspaceThenable MissingDocuments() =>
        WorkspaceThenable.Failed(engine, "Workspace documents are not in this build.", SynchronizationContext.Current);

    public WorkspaceThenable projects() => MissingDocuments();
    public WorkspaceThenable list(JsValue project) => MissingDocuments();
    public WorkspaceThenable list(JsValue project, JsValue path) => MissingDocuments();
    public WorkspaceThenable list(JsValue project, JsValue path, JsValue hidden) => MissingDocuments();
    public WorkspaceThenable read(JsValue project, JsValue path) => MissingDocuments();
    public WorkspaceThenable readBytes(JsValue project, JsValue path) => MissingDocuments();
    public WorkspaceThenable write(JsValue project, JsValue path, JsValue text) => MissingDocuments();
    public WorkspaceThenable writeBytes(JsValue project, JsValue path, JsValue data) => MissingDocuments();
    public WorkspaceThenable remove(JsValue project, JsValue path) => MissingDocuments();
    public WorkspaceThenable mkdir(JsValue project, JsValue path) => MissingDocuments();
    public WorkspaceThenable rename(JsValue project, JsValue from, JsValue to) => MissingDocuments();
    public WorkspaceThenable create(JsValue name) => MissingDocuments();
#endif

#if MARINO_CAP_WORKSPACE_EDITOR && !MARINO_CAP_WORKSPACE_TRANSPORT
    private static string MarinoScript(string repo, string missing) =>
        throw new InvalidOperationException("Workspace transport is not in this build.");

    private static BuildOutcome RunBuild(string repo, string script, string project, string platform, Action<string>? report) =>
        throw new InvalidOperationException("Workspace transport is not in this build.");

    private static BuildOutcome RunCommand(string repo, string script, string action, string project, string platform, string flag, string failedLabel, string unavailable, Action<string>? report) =>
        throw new InvalidOperationException("Workspace transport is not in this build.");
#endif

#if !MARINO_CAP_WORKSPACE_EDITOR
    private WorkspaceThenable MissingEditor() =>
        WorkspaceThenable.Failed(engine, "Workspace editor is not in this build.", SynchronizationContext.Current);

    public WorkspaceThenable importFile(JsValue project, JsValue directory) => MissingEditor();
    public WorkspaceThenable build(JsValue project, JsValue platform) => MissingEditor();
    public WorkspaceThenable build(JsValue project, JsValue platform, JsValue onOutput) => MissingEditor();
    public WorkspaceThenable run(JsValue project, JsValue platform) => MissingEditor();
    public WorkspaceThenable run(JsValue project, JsValue platform, JsValue onOutput) => MissingEditor();
    public WorkspaceThenable stop(JsValue project, JsValue platform) => MissingEditor();
    public WorkspaceThenable stop(JsValue project, JsValue platform, JsValue onOutput) => MissingEditor();
    public WorkspaceThenable preview(JsValue project, JsValue uiPath) => MissingEditor();
    public WorkspaceThenable preview(JsValue project, JsValue uiPath, JsValue onOutput) => MissingEditor();
#endif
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
