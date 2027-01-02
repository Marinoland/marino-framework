using System.Text.Json;
using System.Windows.Forms;
using Jint;
using Jint.Native;
using Jint.Native.Array;
using Jint.Native.Object;
using Jint.Runtime;

namespace Marino.Windows;

public sealed partial class FileApi
{
    private FileThenable Open(JsValue options)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        var tcs = new TaskCompletionSource<JsValue>();

        void ShowDialog()
        {
            try
            {
                using var dialog = new OpenFileDialog();
                ApplyOptions(dialog, options);

                if (dialog.ShowDialog() == DialogResult.OK)
                {
                    string content = File.ReadAllText(dialog.FileName);
                    var result = new JsObject(engine);
                    result.Set("ok", true);
                    result.Set("canceled", false);
                    result.Set("name", Path.GetFileName(dialog.FileName));
                    result.Set("content", content);
                    result.Set("path", dialog.FileName);
                    tcs.SetResult(result);
                }
                else
                {
                    var result = new JsObject(engine);
                    result.Set("ok", false);
                    result.Set("canceled", true);
                    tcs.SetResult(result);
                }
            }
            catch (Exception ex)
            {
                tcs.SetException(ex);
            }
        }

        if (context != null)
        {
            context.Post(_ => ShowDialog(), null);
        }
        else
        {
            ShowDialog();
        }

        return FileThenable.FromTask(engine, tcs.Task, context);
    }
    private FileThenable Save(JsValue options, bool forceSaveAs)
    {
        SynchronizationContext? context = SynchronizationContext.Current;
        var tcs = new TaskCompletionSource<JsValue>();

        string content = "";
        string? targetPath = null;
        string suggestedName = "untitled.txt";

        if (options.IsObject())
        {
            var obj = options.AsObject();
            if (obj.HasProperty("content"))
            {
                content = obj.Get("content").AsString();
            }
            if (obj.HasProperty("path") && !obj.Get("path").IsNull() && !obj.Get("path").IsUndefined())
            {
                targetPath = obj.Get("path").AsString();
            }
            if (obj.HasProperty("name") && !obj.Get("name").IsNull() && !obj.Get("name").IsUndefined())
            {
                suggestedName = obj.Get("name").AsString();
            }
        }

        void PerformSave()
        {
            try
            {
                if (!forceSaveAs && !string.IsNullOrEmpty(targetPath))
                {
                    File.WriteAllText(targetPath, content);
                    var result = new JsObject(engine);
                    result.Set("ok", true);
                    result.Set("canceled", false);
                    result.Set("name", Path.GetFileName(targetPath));
                    result.Set("path", targetPath);
                    tcs.SetResult(result);
                    return;
                }

                using var dialog = new SaveFileDialog();
                dialog.FileName = suggestedName;
                ApplyOptions(dialog, options);

                if (dialog.ShowDialog() == DialogResult.OK)
                {
                    File.WriteAllText(dialog.FileName, content);
                    var result = new JsObject(engine);
                    result.Set("ok", true);
                    result.Set("canceled", false);
                    result.Set("name", Path.GetFileName(dialog.FileName));
                    result.Set("path", dialog.FileName);
                    tcs.SetResult(result);
                }
                else
                {
                    var result = new JsObject(engine);
                    result.Set("ok", false);
                    result.Set("canceled", true);
                    tcs.SetResult(result);
                }
            }
            catch (Exception ex)
            {
                tcs.SetException(ex);
            }
        }

        if (context != null)
        {
            context.Post(_ => PerformSave(), null);
        }
        else
        {
            PerformSave();
        }

        return FileThenable.FromTask(engine, tcs.Task, context);
    }
    private static void ApplyOptions(FileDialog dialog, JsValue options)
    {
        if (!options.IsObject()) return;
        var obj = options.AsObject();

        if (obj.HasProperty("title") && obj.Get("title").IsString())
        {
            dialog.Title = obj.Get("title").AsString();
        }

        if (obj.HasProperty("filters") && obj.Get("filters").IsArray())
        {
            var filtersArray = obj.Get("filters").AsArray();
            var filterParts = new List<string>();
            for (uint i = 0; i < filtersArray.Length; i++)
            {
                var filterItem = filtersArray.Get(i);
                if (filterItem.IsObject())
                {
                    var fObj = filterItem.AsObject();
                    string name = fObj.HasProperty("name") ? fObj.Get("name").AsString() : "Files";
                    var extList = new List<string>();
                    if (fObj.HasProperty("extensions") && fObj.Get("extensions").IsArray())
                    {
                        var exts = fObj.Get("extensions").AsArray();
                        for (uint j = 0; j < exts.Length; j++)
                        {
                            string ext = exts.Get(j).AsString();
                            extList.Add(ext.StartsWith('*') ? ext : (ext.StartsWith('.') ? $"*{ext}" : $"*.{ext}"));
                        }
                    }
                    string pattern = extList.Count > 0 ? string.Join(";", extList) : "*.*";
                    filterParts.Add($"{name}|{pattern}");
                }
            }
            if (filterParts.Count > 0)
            {
                filterParts.Add("All Files (*.*)|*.*");
                dialog.Filter = string.Join("|", filterParts);
            }
        }
    }
}
