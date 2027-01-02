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
    private static string CommandFailure(string label, string output)
    {
        string trimmed = output.Trim();
        if (trimmed.Length == 0) return label;
        return label + "\n" + Tail(trimmed, 1500);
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
}
