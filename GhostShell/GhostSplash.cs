// GhostSplash.cs: splash / loading overlay on its own thread, so it keeps animating while the engine blocks the UI thread
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Threading;
using System.Windows.Forms;

namespace GhostShell
{
    internal sealed class GhostSplash : Form
    {
        // ---------------- startup milestones (bar jumps to the value, then creeps toward the next) ----------------
        private static readonly (string name, float pct)[] Milestones =
        {
            ("Building interface",         3f),
            ("Restoring layout",           6f),
            ("Creating DirectX 12 device", 9f),
            ("Compiling core shaders",    12f),
            ("Uploading meshes",          46f),
            ("Antialiasing",              50f),
            ("Post processing",           54f),
            ("Reflection probes",         78f),
            ("Light shafts",              81f),
            ("Audio",                     84f),
            ("Textures",                  88f),
            ("Fonts",                     91f),
            ("Loading game",              93f),   // standalone player: scene load + Play happen here
            ("Warming up",                96f),
        };

        private static GhostSplash? _inst;
        private static Thread? _thread;
        private static readonly ManualResetEventSlim _ready = new(false);
        private static readonly ManualResetEventSlim _closed = new(true);
        private static GhostLoadProgressFn? _cb;                 // keeps the native callback delegate alive

        private static volatile float _floor, _ceil = 99f;       // written by the calling thread, read by the splash thread
        private static volatile string _title = "Starting...";
        private static volatile string _detail = "";
        private static volatile bool _wantClose;

        // counted mode (project / scene loading): progress follows the number of items reported
        private static bool _counted;
        private static int _n, _plan = 10;
        private static float _base;
        private static long _showAt;                              // TickCount64 when a delayed splash becomes visible

        // ---------------- start / finish ----------------
        public static void Begin(Rectangle bounds, string title = "Starting...", int delayMs = 0, bool counted = false, int plan = 0)
        {
            if (_inst != null || _thread != null) return;
            _closed.Reset();
            _wantClose = false;
            _counted = counted; _n = 0; _plan = plan > 0 ? plan : 10; _base = 0f;
            _floor = 0f; _ceil = counted ? 4f : Milestones[0].pct;
            _title = title; _detail = "";
            _showAt = Environment.TickCount64 + delayMs;
            _ready.Reset();

            bool delayed = delayMs > 0;
            _thread = new Thread(() =>
            {
                try
                {
                    _inst = new GhostSplash(bounds, delayed);
                    _ready.Set();
                    Application.Run(_inst);
                }
                finally { _inst = null; _thread = null; _closed.Set(); _ready.Set(); }
            })
            { IsBackground = true, Name = "GhostSplash" };
            _thread.SetApartmentState(ApartmentState.STA);
            _thread.Start();
            _ready.Wait(2000);
            if (!counted) Step("Building interface");
        }

        // Hooks the engine's LoadNote callback
        public static void HookEngine()
        {
            _cb = new GhostLoadProgressFn((kind, name) =>
            {
                if (_inst == null) return;
                if (kind == "Step") Step(name); else Note(kind, name);
            });
            GhostEngine.GhostEngine_SetLoadProgress(_cb);
        }

        // Fills the bar, fades out, closes
        public static void Finish()
        {
            if (_inst == null) return;
            if (_cb != null) { GhostEngine.GhostEngine_SetLoadProgress(null); _cb = null; }
            _floor = 100f; _ceil = 100f; _title = "Ready"; _detail = "";
            _wantClose = true;
        }

        // Keeps the splash over the main window if it resizes / changes display mode
        public static void Follow(Rectangle b)
        {
            var s = _inst;
            if (s == null || !s.IsHandleCreated) return;
            try { s.BeginInvoke(new Action(() => s.Bounds = b)); } catch { }
        }

        // ---------------- progress ----------------
        public static void Step(string name)                       // startup milestones only
        {
            if (_inst == null || _counted) return;
            for (int i = 0; i < Milestones.Length; i++)
                if (Milestones[i].name == name)
                {
                    _title = name + "...";
                    _detail = "";
                    if (Milestones[i].pct > _floor) _floor = Milestones[i].pct;
                    _ceil = i + 1 < Milestones.Length ? Milestones[i + 1].pct - 1f : 99f;
                    return;
                }
        }

        // Engine note ("Texture: grass.png", "Shader: GhostPS.hlsl : PSMain" ...)
        public static void Note(string kind, string name)
        {
            if (_inst == null) return;
            _detail = kind + ": " + name;
            Advance();
        }

        // A named stage from C# loading code (replaces GhostLoad.Stage)
        public static void Stage(string text)
        {
            if (_inst == null) return;
            _detail = text;
            Advance();
        }

        private static void Advance()
        {
            if (_counted)
            {
                _n++;
                float p = _base + (98f - _base) * (1f - MathF.Exp(-2.2f * _n / _plan));   // saturates: never stalls, never overshoots
                if (p > _floor) _floor = p;
                _ceil = Math.Min(99f, _floor + 3f);
            }
            else _floor = _floor + (_ceil - _floor) * 0.18f;
        }

        // ---------------- Run: wraps any loading work in the splash (replaces GhostLoad.Run) ----------------
        // plan   = rough item count (0 = unknown). ticks = engine ticks to run behind the splash afterwards
        // delayMs = only show the splash if the work takes longer than this
        public static void Run(IWin32Window? owner, string title, int plan, Action work, int ticks = 2, int delayMs = 0)
        {
            bool owns = _inst == null;
            if (owns) Begin(BoundsOf(owner), title, delayMs, true, plan);
            else                                                    // the startup splash is still up (standalone player): continue its bar
            {
                _counted = true; _n = 0; _plan = plan > 0 ? plan : 10; _base = _floor;
                _title = title; _detail = "";
                _ceil = Math.Min(99f, _floor + 3f);
            }
            if (_cb == null) HookEngine();

            try
            {
                work();
                if (ticks > 0)
                {
                    _detail = "Building world...";
                    for (int i = 0; i < ticks; i++) GhostEngine.GhostEngine_Tick();   // terrain streaming / collider fitting settle behind the splash
                }
            }
            finally
            {
                if (owns) { Finish(); _closed.Wait(1500); }        // wait, so later message boxes are never hidden under the splash
                else { _counted = false; _ceil = 99f; }
            }
        }

        private static Rectangle BoundsOf(IWin32Window? owner)
        {
            Form? f = owner as Form;
            if (f == null) foreach (Form x in Application.OpenForms) if (x is GhostForm) { f = x; break; }
            if (f == null && Application.OpenForms.Count > 0) f = Application.OpenForms[0];
            if (f == null) return Screen.PrimaryScreen!.WorkingArea;
            if (f.WindowState == FormWindowState.Minimized) return Screen.FromControl(f).WorkingArea;
            return f.Bounds;
        }

        // ---------------- the form ----------------
        private static readonly Color Accent = Color.FromArgb(0xFF, 0xC8, 0x6E);
        private readonly Image? _img;
        private readonly System.Windows.Forms.Timer _timer;
        private readonly Font _fTitle = new("Segoe UI Semibold", 14f), _fPct = new("Segoe UI Semibold", 12f), _fDetail = new("Segoe UI", 9f);
        private float _target, _shown;
        private bool _closing;
        private string _lastTitle = "", _lastDetail = "";

        private GhostSplash(Rectangle bounds, bool delayed)
        {
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.Manual;
            Bounds = bounds;
            ShowInTaskbar = false;
            TopMost = true;
            Opacity = delayed ? 0 : 1;
            BackColor = Color.FromArgb(0x12, 0x12, 0x14);
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);

            foreach (string ext in new[] { "png", "jpg", "jpeg" })
            {
                string p = Path.Combine(AppContext.BaseDirectory, "Splash", "GhostSplash001." + ext);
                if (!File.Exists(p)) continue;
                try { using var fs = File.OpenRead(p); using var tmp = Image.FromStream(fs); _img = new Bitmap(tmp); break; }
                catch { }
            }

            _timer = new System.Windows.Forms.Timer { Interval = 16 };
            _timer.Tick += (s, e) => OnTick();
            _timer.Start();
        }

        protected override bool ShowWithoutActivation => true;
        protected override CreateParams CreateParams { get { var cp = base.CreateParams; cp.ExStyle |= 0x80; return cp; } }   // WS_EX_TOOLWINDOW

        private void OnTick()
        {
            if (_wantClose) _closing = true;
            if (_closing && Opacity < 0.01) { _timer.Stop(); Close(); return; }          // never became visible: just go away
            if (!_closing && Opacity < 1 && Environment.TickCount64 >= _showAt) Opacity = 1;   // delayed splash appears now

            float floor = _floor, ceil = _ceil;
            if (_target < floor) _target = floor;
            else if (_target < ceil) _target += (ceil - _target) * 0.003f;               // slow creep so the bar never looks dead

            float before = _shown;
            _shown += (_target - _shown) * (_closing ? 0.35f : 0.15f);
            if (Math.Abs(_target - _shown) < 0.05f) _shown = _target;

            if (_closing && _shown >= 99.5f)
            {
                Opacity -= 0.1;
                if (Opacity <= 0.05) { _timer.Stop(); Close(); return; }
            }
            if (_shown != before || _title != _lastTitle || _detail != _lastDetail)
            {
                _lastTitle = _title; _lastDetail = _detail;
                Invalidate();
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;
            int w = ClientSize.Width, h = ClientSize.Height;
            if (w < 2 || h < 2) return;

            if (_img != null)                                         // "cover" fit
            {
                float s = Math.Max((float)w / _img.Width, (float)h / _img.Height);
                float dw = _img.Width * s, dh = _img.Height * s;
                g.DrawImage(_img, (w - dw) / 2f, (h - dh) / 2f, dw, dh);
            }
            else
                using (var br = new LinearGradientBrush(ClientRectangle, Color.FromArgb(0x2A, 0x2A, 0x32), Color.FromArgb(0x0E, 0x0E, 0x10), 90f))
                    g.FillRectangle(br, ClientRectangle);

            var band = new Rectangle(0, h - 200, w, 200);             // dark fade so the text reads over any image
            using (var br = new LinearGradientBrush(band, Color.FromArgb(0, 0, 0, 0), Color.FromArgb(225, 0, 0, 0), 90f))
                g.FillRectangle(br, band);

            const int M = 48;
            int barY = h - 64, barW = w - M * 2;
            using (var tr = new SolidBrush(Color.FromArgb(70, 255, 255, 255))) g.FillRectangle(tr, M, barY, barW, 6);
            int fw = (int)(barW * Math.Clamp(_shown, 0f, 100f) / 100f);
            if (fw > 0) using (var fb = new SolidBrush(Accent)) g.FillRectangle(fb, M, barY, fw, 6);

            using (var white = new SolidBrush(Color.FromArgb(0xF2, 0xF2, 0xF2)))
            using (var grey = new SolidBrush(Color.FromArgb(0xA8, 0xA8, 0xB0)))
            using (var right = new StringFormat { Alignment = StringAlignment.Far })
            {
                g.DrawString(_title, _fTitle, white, M, barY - 38);
                g.DrawString($"{(int)_shown}%", _fPct, white, new RectangleF(M, barY - 36, barW, 30), right);
                g.DrawString(_detail, _fDetail, grey, M, barY + 14);
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) { _timer.Dispose(); _img?.Dispose(); _fTitle.Dispose(); _fPct.Dispose(); _fDetail.Dispose(); }
            base.Dispose(disposing);
        }
    }
}