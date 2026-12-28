using System.Text;
using Jint.Native;
using Jint.Runtime;

namespace Marino.Windows;

public sealed class NetApi
{
    const int Limit = 64 * 1024;

    public void host(JsValue port)
    {
        Url = "ws://127.0.0.1:" + port;
    }

    public void join(JsValue url)
    {
        Url = url.IsString() ? url.AsString() : "";
    }

    public void send(JsValue text)
    {
        if (!text.IsString())
        {
            throw new JavaScriptException(new JsString("Net message must be a string."));
        }
        if (Encoding.UTF8.GetByteCount(text.AsString()) > Limit)
        {
            throw new JavaScriptException(new JsString("Net message exceeds 64 KB."));
        }
    }

    public void onMessage(JsValue handler)
    {
        MessageHandler = handler;
    }

    public void onClose(JsValue handler)
    {
        CloseHandler = handler;
    }

    public string Url { get; private set; } = "";
    public JsValue MessageHandler { get; private set; } = JsValue.Undefined;
    public JsValue CloseHandler { get; private set; } = JsValue.Undefined;
}
