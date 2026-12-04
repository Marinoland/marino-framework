using System.Diagnostics;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Allwhither.Windows;

public sealed class OauthApi
{
    private readonly Engine engine;
    private readonly object gate = new();
    private TcpListener? listener;

    public OauthApi(Engine engine)
    {
        this.engine = engine;
    }

    public string random(JsValue size)
    {
        int count = size.IsNumber() ? (int)size.AsNumber() : 32;
        if (count < 32) count = 32;
        if (count > 64) count = 64;
        return Base64Url(RandomNumberGenerator.GetBytes(count));
    }

    public OauthThenable begin()
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        try
        {
            lock (gate)
            {
                StopListener();
                listener = new TcpListener(IPAddress.Loopback, 0);
                listener.Start();
                int port = ((IPEndPoint)listener.LocalEndpoint).Port;
                return OauthThenable.Text(engine, $"http://127.0.0.1:{port}/", context);
            }
        }
        catch (Exception exception)
        {
            return OauthThenable.Failed(engine, exception.Message, context);
        }
    }

    public OauthThenable finish(JsValue url) => finish(url, JsValue.Undefined);

    public OauthThenable finish(JsValue url, JsValue pending)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        _ = pending;
        if (!url.IsString() || string.IsNullOrWhiteSpace(url.AsString()))
        {
            return OauthThenable.Failed(engine, "Google sign-in is not ready.", context);
        }
        TcpListener? current;
        lock (gate) current = listener;
        if (current == null)
        {
            return OauthThenable.Failed(engine, "Google sign-in is not ready.", context);
        }
        return OauthThenable.Running(engine, AcceptAsync(current, url.AsString()), context);
    }

    public OauthThenable takeResult() => OauthThenable.Empty(engine, SynchronizationContext.Current);

    private async Task<OauthCallback> AcceptAsync(TcpListener current, string address)
    {
        try
        {
            Process.Start(new ProcessStartInfo(address) { UseShellExecute = true });
        }
        catch (Exception)
        {
            StopListener();
            throw new InvalidOperationException("Could not open the browser for Google sign-in.");
        }
        using var cancel = new CancellationTokenSource(TimeSpan.FromMinutes(3));
        try
        {
            using TcpClient client = await current.AcceptTcpClientAsync(cancel.Token);
            if (client.Client.RemoteEndPoint is IPEndPoint remote && !IPAddress.IsLoopback(remote.Address))
            {
                throw new InvalidOperationException("Google sign-in was canceled or timed out.");
            }
            client.ReceiveTimeout = 10000;
            using NetworkStream stream = client.GetStream();
            using var reader = new StreamReader(stream, Encoding.Latin1, false, 1024, leaveOpen: true);
            string? request = await reader.ReadLineAsync(cancel.Token);
            if (string.IsNullOrEmpty(request))
            {
                throw new InvalidOperationException("Google sign-in was canceled or timed out.");
            }
            string path = request.Split(' ') is { Length: > 1 } parts ? parts[1] : "/";
            var parameters = new Dictionary<string, string>(StringComparer.Ordinal);
            int queryAt = path.IndexOf('?');
            if (queryAt >= 0 && queryAt + 1 < path.Length)
            {
                foreach (string pair in path[(queryAt + 1)..].Split('&'))
                {
                    string[] bits = pair.Split('=', 2);
                    if (bits.Length == 2)
                    {
                        parameters[Uri.UnescapeDataString(bits[0])] = Uri.UnescapeDataString(bits[1]);
                    }
                }
            }
            const string page = "<!DOCTYPE html><html><body><p>Key Viper is signed in. You can close this window.</p></body></html>";
            byte[] body = Encoding.UTF8.GetBytes(page);
            string headers = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " + body.Length + "\r\n\r\n";
            await stream.WriteAsync(Encoding.UTF8.GetBytes(headers + page), cancel.Token);
            parameters.TryGetValue("code", out string? code);
            parameters.TryGetValue("state", out string? state);
            parameters.TryGetValue("error", out string? error);
            parameters.TryGetValue("picked_file_ids", out string? picked);
            return new OauthCallback(code ?? "", state ?? "", error ?? "", picked ?? "");
        }
        catch (OperationCanceledException)
        {
            throw new InvalidOperationException("Google sign-in was canceled or timed out.");
        }
        finally
        {
            StopListener();
        }
    }

    private void StopListener()
    {
        lock (gate)
        {
            if (listener == null) return;
            try { listener.Stop(); } catch (Exception) { }
            listener = null;
        }
    }

    private static string Base64Url(byte[] bytes) =>
        Convert.ToBase64String(bytes).TrimEnd('=').Replace('+', '-').Replace('/', '_');

    internal sealed class OauthCallback
    {
        public OauthCallback(string code, string state, string error, string pickedFileIds)
        {
            Code = code;
            State = state;
            Error = error;
            PickedFileIds = pickedFileIds;
        }

        public string Code { get; }
        public string State { get; }
        public string Error { get; }
        public string PickedFileIds { get; }
    }
}

public sealed class OauthThenable
{
    private readonly Engine engine;
    private readonly Task<JsValue> task;
    private readonly SynchronizationContext? context;

    private OauthThenable(Engine engine, Task<JsValue> task, SynchronizationContext? context)
    {
        this.engine = engine;
        this.task = task;
        this.context = context;
    }

    public static OauthThenable Text(Engine engine, string value, SynchronizationContext? context) =>
        new(engine, Task.FromResult<JsValue>(new JsString(value)), context);

    public static OauthThenable Empty(Engine engine, SynchronizationContext? context) =>
        new(engine, Task.FromResult(JsValue.Null), context);

    public static OauthThenable Failed(Engine engine, string message, SynchronizationContext? context) =>
        new(engine, Task.FromException<JsValue>(new InvalidOperationException(message)), context);

    public static OauthThenable Running(Engine engine, Task<OauthApi.OauthCallback> task, SynchronizationContext? context)
    {
        var source = new TaskCompletionSource<JsValue>();
        task.ContinueWith(completed =>
        {
            void Publish()
            {
                if (completed.IsFaulted || completed.IsCanceled)
                {
                    source.SetException(completed.Exception?.GetBaseException() ?? new InvalidOperationException("Google sign-in failed."));
                    return;
                }
                var callback = completed.Result;
                var result = new JsObject(engine);
                result.Set("code", callback.Code);
                result.Set("state", callback.State);
                result.Set("error", callback.Error);
                result.Set("pickedFileIds", callback.PickedFileIds);
                source.SetResult(result);
            }

            if (context != null) context.Post(_ => Publish(), null);
            else Publish();
        }, TaskScheduler.Default);
        return new OauthThenable(engine, source.Task, context);
    }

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
                        string error = completed.Exception?.GetBaseException().Message ?? "Google sign-in failed.";
                        Invoke(onRejected, error);
                        return;
                    }
                    Invoke(onFulfilled, completed.Result);
                }
                catch (JavaScriptException)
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
