using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class ClipboardApi
{
    private readonly Engine engine;

    public ClipboardApi(Engine engine)
    {
        this.engine = engine;
    }

    public ClipboardThenable write() =>
        Failed("clipboard.write requires a string.");

    public ClipboardThenable write(JsValue text)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        if (!text.IsString())
        {
            return ClipboardThenable.Failed(engine, "clipboard.write requires a string.", context);
        }
        string value = text.AsString();
        return ClipboardThenable.FromTask(engine, Run(context, () =>
        {
            if (value.Length == 0) Clipboard.Clear();
            else Clipboard.SetText(value);
            return JsValue.Undefined;
        }, "clipboard.write is unavailable.", useExceptionMessage: true), context);
    }

    public ClipboardThenable read()
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        return ClipboardThenable.FromTask(engine, Run(context, () =>
        {
            string value = Clipboard.GetText();
            return new JsString(value ?? "");
        }, "clipboard.read is unavailable.", useExceptionMessage: false), context);
    }

    private ClipboardThenable Failed(string message) =>
        ClipboardThenable.Failed(engine, message, SynchronizationContext.Current);

    private static Task<JsValue> Run(
        SynchronizationContext? context,
        Func<JsValue> action,
        string unavailable,
        bool useExceptionMessage)
    {
        var source = new TaskCompletionSource<JsValue>();
        void Go()
        {
            try
            {
                source.TrySetResult(action());
            }
            catch (Exception exception)
            {
                string message = unavailable;
                if (useExceptionMessage && !string.IsNullOrWhiteSpace(exception.Message))
                {
                    message = exception.Message;
                }
                source.TrySetException(new InvalidOperationException(message));
            }
        }
        if (context != null) context.Post(_ => Go(), null);
        else Go();
        return source.Task;
    }
}

public sealed class ClipboardThenable
{
    private readonly Engine engine;
    private readonly Task<JsValue> task;
    private readonly SynchronizationContext? context;

    private ClipboardThenable(Engine engine, Task<JsValue> task, SynchronizationContext? context)
    {
        this.engine = engine;
        this.task = task;
        this.context = context;
    }

    public static ClipboardThenable FromTask(
        Engine engine,
        Task<JsValue> task,
        SynchronizationContext? context) =>
        new(engine, task, context);

    public static ClipboardThenable Failed(
        Engine engine,
        string message,
        SynchronizationContext? context) =>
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
                        string error = completed.Exception?.GetBaseException().Message
                            ?? "clipboard.write is unavailable.";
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
