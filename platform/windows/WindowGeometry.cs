using System.Globalization;

namespace Marino.Windows;

internal static class WindowGeometry
{
    private const int MinimumWidth = 200;
    private const int MinimumHeight = 120;
    private const int MaximumEdge = 16000;
    private const int TitleStrip = 32;
    private const int MinimumOverlapWidth = 80;
    private const int MinimumOverlapHeight = 8;

    private sealed class Placement
    {
        public int X;
        public int Y;
        public int Width;
        public int Height;
        public bool Maximized;
        public bool HasPosition;
    }

    public static void Attach(Form form, int defaultWidth, int defaultHeight)
    {
        string path = GeometryPath();
        int savedX = -1;
        int savedY = -1;
        int savedWidth = defaultWidth;
        int savedHeight = defaultHeight;
        bool savedMaximized = false;
        bool loaded = TryRead(path, ref savedX, ref savedY, ref savedWidth, ref savedHeight, ref savedMaximized);
        Placement placement = Place(
            loaded ? savedX : -1,
            loaded ? savedY : -1,
            loaded ? savedWidth : defaultWidth,
            loaded ? savedHeight : defaultHeight,
            loaded && savedMaximized,
            Monitors(),
            defaultWidth,
            defaultHeight);

        var state = new Tracker(form, path, placement);
        state.Apply();
    }

    private static Placement Place(
        int savedX, int savedY, int savedWidth, int savedHeight, bool savedMaximized,
        Rectangle[] monitors, int fallbackWidth, int fallbackHeight)
    {
        int capWidth = DimensionCap(monitors, true);
        int capHeight = DimensionCap(monitors, false);
        bool known = !(savedX == -1 && savedY == -1);
        var placed = new Placement
        {
            Maximized = savedMaximized,
            Width = savedWidth >= MinimumWidth && savedHeight >= MinimumHeight &&
                    savedWidth <= capWidth && savedHeight <= capHeight
                ? savedWidth
                : fallbackWidth,
            Height = savedWidth >= MinimumWidth && savedHeight >= MinimumHeight &&
                     savedWidth <= capWidth && savedHeight <= capHeight
                ? savedHeight
                : fallbackHeight
        };
        if (!known)
        {
            return placed;
        }
        if (monitors.Length == 0)
        {
            placed.X = savedX;
            placed.Y = savedY;
            placed.HasPosition = true;
            return placed;
        }
        int strip = Math.Min(TitleStrip, placed.Height);
        int best = -1;
        long bestArea = -1;
        for (int index = 0; index < monitors.Length; index++)
        {
            if (monitors[index].Width <= 0 || monitors[index].Height <= 0)
            {
                continue;
            }
            if (!Overlap(savedX, savedY, placed.Width, strip,
                    monitors[index].X, monitors[index].Y, monitors[index].Width, monitors[index].Height,
                    out int overlapWidth, out int overlapHeight))
            {
                continue;
            }
            if (overlapWidth < MinimumOverlapWidth || overlapHeight < MinimumOverlapHeight)
            {
                continue;
            }
            long area = (long)overlapWidth * overlapHeight;
            if (area > bestArea)
            {
                bestArea = area;
                best = index;
            }
        }
        if (best < 0)
        {
            return placed;
        }
        placed.X = savedX;
        placed.Y = savedY;
        Fit(ref placed.X, ref placed.Width, monitors[best].X, monitors[best].Width);
        Fit(ref placed.Y, ref placed.Height, monitors[best].Y, monitors[best].Height);
        placed.HasPosition = true;
        return placed;
    }

    private static int DimensionCap(Rectangle[] monitors, bool useWidth)
    {
        if (monitors.Length == 0)
        {
            return MaximumEdge;
        }
        long sum = 0;
        foreach (Rectangle monitor in monitors)
        {
            int length = useWidth ? monitor.Width : monitor.Height;
            if (length > 0)
            {
                sum += length;
            }
        }
        if (sum <= 0 || sum > MaximumEdge)
        {
            return MaximumEdge;
        }
        return (int)sum;
    }

    private static bool Overlap(
        int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh,
        out int overlapWidth, out int overlapHeight)
    {
        long ax2 = (long)ax + aw;
        long ay2 = (long)ay + ah;
        long bx2 = (long)bx + bw;
        long by2 = (long)by + bh;
        long x1 = Math.Max(ax, bx);
        long y1 = Math.Max(ay, by);
        long x2 = Math.Min(ax2, bx2);
        long y2 = Math.Min(ay2, by2);
        if (aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0 || x2 <= x1 || y2 <= y1)
        {
            overlapWidth = 0;
            overlapHeight = 0;
            return false;
        }
        overlapWidth = (int)(x2 - x1);
        overlapHeight = (int)(y2 - y1);
        return true;
    }

    private static void Fit(ref int origin, ref int length, int monitorOrigin, int monitorLength)
    {
        if (length > monitorLength)
        {
            origin = monitorOrigin;
            length = monitorLength;
            return;
        }
        if (origin < monitorOrigin)
        {
            origin = monitorOrigin;
        }
        else if ((long)origin + length > (long)monitorOrigin + monitorLength)
        {
            origin = monitorOrigin + monitorLength - length;
        }
    }

    private static Rectangle[] Monitors()
    {
        try
        {
            Screen[] screens = Screen.AllScreens;
            var monitors = new Rectangle[screens.Length];
            for (int index = 0; index < screens.Length; index++)
            {
                monitors[index] = screens[index].Bounds;
            }
            return monitors;
        }
        catch (SystemException)
        {
            return Array.Empty<Rectangle>();
        }
    }

    private static string GeometryPath()
    {
        string appData = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
        return Path.GetFullPath(Path.Combine(
            appData, "marino", EmbeddedResourceData.ProjectName, "window-geometry"));
    }

    private static bool TryRead(
        string path, ref int x, ref int y, ref int width, ref int height, ref bool maximized)
    {
        try
        {
            if (!File.Exists(path))
            {
                return false;
            }
            string[] lines = File.ReadAllLines(path);
            if (lines.Length < 2 || lines[0].Trim() != "1")
            {
                return false;
            }
            string[] parts = lines[1].Trim().Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length != 5)
            {
                return false;
            }
            int[] numbers = new int[5];
            for (int index = 0; index < 5; index++)
            {
                if (!int.TryParse(parts[index], NumberStyles.Integer, CultureInfo.InvariantCulture, out numbers[index]))
                {
                    return false;
                }
            }
            if (numbers[4] != 0 && numbers[4] != 1)
            {
                return false;
            }
            x = numbers[0];
            y = numbers[1];
            width = numbers[2];
            height = numbers[3];
            maximized = numbers[4] == 1;
            return true;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            return false;
        }
    }

    private sealed class Tracker
    {
        private readonly Form form;
        private readonly string path;
        private readonly System.Windows.Forms.Timer timer;
        private int normalX;
        private int normalY;
        private int normalWidth;
        private int normalHeight;
        private bool positioned;
        private bool maximized;
        private bool applying = true;

        public Tracker(Form form, string path, Placement placement)
        {
            this.form = form;
            this.path = path;
            normalX = placement.HasPosition ? placement.X : -1;
            normalY = placement.HasPosition ? placement.Y : -1;
            normalWidth = placement.Width;
            normalHeight = placement.Height;
            positioned = placement.HasPosition;
            maximized = placement.Maximized;
            timer = new System.Windows.Forms.Timer { Interval = 400 };
            timer.Tick += (_, _) =>
            {
                timer.Stop();
                Write();
            };
            form.LocationChanged += (_, _) => Changed();
            form.SizeChanged += (_, _) => Changed();
            form.FormClosing += (_, _) =>
            {
                applying = false;
                timer.Stop();
                Remember();
                Write();
            };
            form.Shown += (_, _) =>
            {
                applying = false;
                Changed();
            };
        }

        public void Apply()
        {
            form.StartPosition = positioned ? FormStartPosition.Manual : FormStartPosition.CenterScreen;
            form.ClientSize = new Size(normalWidth, normalHeight);
            if (positioned)
            {
                form.Location = new Point(normalX, normalY);
            }
            if (maximized)
            {
                form.WindowState = FormWindowState.Maximized;
            }
        }

        private void Changed()
        {
            if (!Remember())
            {
                return;
            }
            Schedule();
        }

        private bool Remember()
        {
            if (applying || form.IsDisposed || form.WindowState == FormWindowState.Minimized)
            {
                return false;
            }
            if (form.WindowState == FormWindowState.Normal &&
                form.ClientSize.Width >= MinimumWidth &&
                form.ClientSize.Height >= MinimumHeight)
            {
                normalWidth = form.ClientSize.Width;
                normalHeight = form.ClientSize.Height;
                normalX = form.Location.X;
                normalY = form.Location.Y;
                positioned = true;
            }
            maximized = form.WindowState == FormWindowState.Maximized;
            return true;
        }

        private void Schedule()
        {
            if (applying)
            {
                return;
            }
            timer.Stop();
            timer.Start();
        }

        private void Write()
        {
            if (normalWidth < MinimumWidth || normalHeight < MinimumHeight)
            {
                return;
            }
            try
            {
                string? directory = Path.GetDirectoryName(path);
                if (!string.IsNullOrEmpty(directory))
                {
                    Directory.CreateDirectory(directory);
                }
                string text = string.Format(
                    CultureInfo.InvariantCulture,
                    "1\n{0} {1} {2} {3} {4}\n-\n",
                    positioned ? normalX : -1,
                    positioned ? normalY : -1,
                    normalWidth,
                    normalHeight,
                    maximized ? 1 : 0);
                string temporary = path + ".tmp";
                File.WriteAllText(temporary, text);
                if (File.Exists(path))
                {
                    File.Replace(temporary, path, null);
                }
                else
                {
                    File.Move(temporary, path);
                }
            }
            catch (Exception exception) when (
                exception is IOException or UnauthorizedAccessException)
            {
            }
        }
    }
}
