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
    private static readonly HashSet<string> ImportExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        "png", "jpg", "jpeg", "gif", "wav", "js", "json", "scene", "component"
    };

    private int buildRunning;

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
}
