// GhostViewportUI.cs — the two dropdowns floating over the viewport: tool (left) and view options (right)
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Windows.Forms;
using System.Text.RegularExpressions;

namespace GhostShell
{
    // A button that never takes keyboard focus, so WASD keeps working after a click
    internal sealed class OverlayButton : Button
    {
        public OverlayButton()
        {
            SetStyle(ControlStyles.Selectable, false);
            TabStop = false;
            FlatStyle = FlatStyle.Flat;
            BackColor = Color.FromArgb(0x2A, 0x2A, 0x30);
            ForeColor = Color.FromArgb(0xF2, 0xF2, 0xF2);
            Font = new Font("Segoe UI", 9f);
            Size = new Size(118, 26);
            Cursor = Cursors.Hand;
            FlatAppearance.BorderColor = Color.FromArgb(0x55, 0x55, 0x5E);
        }
    }

    internal sealed class GhostViewportBar
    {
        private delegate void Change(ref GhostViewSettings s);

        private static readonly string[] Tools = { "Select", "Translate", "Rotate", "Scale", "Dimension" };

        private readonly Control _host;
        private readonly OverlayButton _toolBtn = new(), _viewBtn = new();
        private readonly ContextMenuStrip _toolMenu = new(), _viewMenu = new();
        private readonly List<(ToolStripMenuItem item, Func<GhostViewSettings, bool> on)> _marks = new();

        private delegate void ChangeG(ref GhostGizmoSettings g);
        private readonly List<(ToolStripMenuItem item, Func<GhostGizmoSettings, bool> on)> _marksG = new();
        private readonly List<(ToolStripMenuItem item, int samples)> _marksAA = new();
        private ToolStripMenuItem _taaItem = null!;
        private readonly List<(ToolStripMenuItem item, float speed)> _marksJit = new();

        private ToolStripMenuItem _smaaItem = null!;
        private readonly List<(ToolStripMenuItem item, int q)> _marksSmaaQ = new();
        private ToolStripMenuItem _fxaaItem = null!;
        private readonly List<(ToolStripMenuItem item, int q)> _marksFxaaQ = new();
        private readonly OverlayButton _paintBtn = new();
        private readonly ContextMenuStrip _paintMenu = new();
        private delegate void ChangeP(ref GhostPaintInfo p);
        private readonly List<(ToolStripMenuItem item, Func<GhostPaintInfo, bool> on)> _marksP = new();
        private ToolStripMenuItem _paintModeItem = null!, _layerMenu = null!;

        private readonly OverlayButton _statsBtn = new();
        private readonly ContextMenuStrip _statsMenu = new();
        private delegate void ChangeS(ref GhostStatsSettings s);
        private readonly List<(ToolStripMenuItem item, Func<GhostStatsSettings, bool> on)> _marksS = new();

        private readonly ToolStripMenuItem[] _toolItems = new ToolStripMenuItem[5];
        private ToolStripMenuItem _folItem = null!, _sizeItem = null!;

        public GhostViewportBar(Control host)
        {
            _host = host;
            Color bg = Color.FromArgb(0x26, 0x26, 0x2A), fg = Color.FromArgb(0xF2, 0xF2, 0xF2);
            foreach (ContextMenuStrip m in new[] { _toolMenu, _viewMenu, _paintMenu,_statsMenu })
            {
                m.Renderer = new GhostMenuRenderer(bg, fg);
                m.ShowImageMargin = false;
                m.ShowCheckMargin = true;
                m.Font = new Font("Segoe UI", 9.5f);
                m.Opening += (s, e) => Mark();
                m.Closed += (s, e) => _host.Select();               // keyboard focus goes back to the viewport
            }

            BuildToolMenu();
            BuildViewMenu();
            BuildPaintMenu();
            BuildStatsMenu();
            _statsBtn.BringToFront();
            _toolBtn.Click += (s, e) => _toolMenu.Show(_toolBtn, new Point(0, _toolBtn.Height));
            _viewBtn.Click += (s, e) => _viewMenu.Show(_viewBtn, new Point(0, _viewBtn.Height));
            _paintBtn.Click += (s, e) => _paintMenu.Show(_paintBtn, new Point(0, _paintBtn.Height));
            _statsBtn.Click += (s, e) => _statsMenu.Show(_statsBtn, new Point(0, _statsBtn.Height));
            host.Controls.Add(_toolBtn);
            host.Controls.Add(_viewBtn);
            host.Controls.Add(_paintBtn);
            host.Controls.Add(_statsBtn);
            _toolBtn.BringToFront();
            _viewBtn.BringToFront();
            _paintBtn.BringToFront();
            host.Resize += (s, e) => Place();
            Place();
            var paintTimer = new System.Windows.Forms.Timer { Interval = 150 };     // follows the P key
            paintTimer.Tick += (s, e) => SyncPaint();
            paintTimer.Start();
            Sync();
        }

        private delegate void ChangeV(ref GhostVideoSettings v);
        private readonly List<(ToolStripMenuItem item, Func<GhostVideoSettings, bool> on)> _marksV = new();
        private ToolStripMenuItem _customRes = null!;

        private ToolStripMenuItem AddV(ToolStripItemCollection into, string text, Func<GhostVideoSettings, bool> on, ChangeV apply)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) => EditV(apply);
            into.Add(it);
            _marksV.Add((it, on));
            return it;
        }

        // The engine stores it; the form's video timer applies the window part and saves it
        private static void EditV(ChangeV c)
        {
            GhostEngine.GhostEngine_GetVideoSettings(out GhostVideoSettings v);
            c(ref v);
            GhostEngine.GhostEngine_SetVideoSettings(ref v);
        }

        private void PromptCustomResolution()
        {
            GhostEngine.GhostEngine_GetVideoSettings(out GhostVideoSettings cur);
            string def = cur.resW > 0 ? $"{cur.resW} x {cur.resH}" : "1600 x 900";
            string? text = GhostPrompt.Ask(_host.FindForm()!, "Custom Resolution", "Width x Height (16 - 4096):", def);
            if (string.IsNullOrWhiteSpace(text)) return;

            Match m = Regex.Match(text, @"^\s*(\d+)\s*[xX\u00D7*,]\s*(\d+)\s*$");
            if (!m.Success || !int.TryParse(m.Groups[1].Value, out int w) || !int.TryParse(m.Groups[2].Value, out int h) ||
                w < 16 || h < 16 || w > 4096 || h > 4096)
            {
                MessageBox.Show("Enter it like 1600 x 900 (each side 16 - 4096).", "Custom Resolution",
                    MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }
            EditV((ref GhostVideoSettings v) => { v.resW = w; v.resH = h; });
        }

        private void Place()
        {
            _toolBtn.Location = new Point(10, 10);
            _paintBtn.Location = new Point(_toolBtn.Right + 8, 10);
            _statsBtn.Location = new Point(_paintBtn.Right + 8, 10);
            _viewBtn.Location = new Point(Math.Max(_host.ClientSize.Width - _viewBtn.Width - 10, _statsBtn.Right + 8), 10);
        }

        // ---------------- menus ----------------
        private ToolStripMenuItem Add(ToolStripItemCollection into, string text, Func<GhostViewSettings, bool> on, Change apply)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) => Edit(apply);
            into.Add(it);
            _marks.Add((it, on));
            return it;
        }

        private static ToolStripMenuItem Sub(ToolStripItemCollection into, string text)
        {
            var it = new ToolStripMenuItem(text);
            into.Add(it);
            return it;
        }

        private ToolStripMenuItem AddG(ToolStripItemCollection into, string text, Func<GhostGizmoSettings, bool> on, ChangeG apply)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) => EditG(apply);
            into.Add(it);
            _marksG.Add((it, on));
            return it;
        }

        private void AddAA(ToolStripItemCollection into, string text, int samples)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) =>
            {
                GhostEngine.GhostEngine_SetFXAA(0);                   // MSAA, TAA, SMAA and FXAA are exclusive
                GhostEngine.GhostEngine_SetSMAA(0);
                GhostEngine.GhostEngine_SetTAA(0);
                GhostEngine.GhostEngine_SetMSAA(samples);
                GhostSettings.Data.FxaaEnabled = 0;
                GhostSettings.Data.SmaaEnabled = 0;
                GhostSettings.Data.TaaEnabled = 0;
                GhostSettings.Data.MsaaSamples = samples;
                GhostSettings.Save();
            };
            into.Add(it);
            _marksAA.Add((it, samples));
        }

        private static void SelectTAA()
        {
            GhostEngine.GhostEngine_SetFXAA(0);
            GhostSettings.Data.FxaaEnabled = 0;
            GhostEngine.GhostEngine_SetSMAA(0);
            GhostEngine.GhostEngine_SetMSAA(1);
            GhostEngine.GhostEngine_SetTAA(1);
            GhostSettings.Data.SmaaEnabled = 0;
            GhostSettings.Data.MsaaSamples = 1;
            GhostSettings.Data.TaaEnabled = 1;
            GhostSettings.Save();
        }

        private static void SelectSMAA()
        {
            GhostEngine.GhostEngine_SetFXAA(0);
            GhostSettings.Data.FxaaEnabled = 0;
            GhostEngine.GhostEngine_SetTAA(0);
            GhostEngine.GhostEngine_SetMSAA(1);
            GhostEngine.GhostEngine_SetSMAA(1);
            GhostSettings.Data.MsaaSamples = 1;
            GhostSettings.Data.TaaEnabled = 0;
            GhostSettings.Data.SmaaEnabled = 1;
            GhostSettings.Save();
        }

        private static void SelectFXAA()
        {
            GhostEngine.GhostEngine_SetTAA(0);
            GhostEngine.GhostEngine_SetSMAA(0);
            GhostEngine.GhostEngine_SetMSAA(1);
            GhostEngine.GhostEngine_SetFXAA(1);
            GhostSettings.Data.MsaaSamples = 1;
            GhostSettings.Data.TaaEnabled = 0;
            GhostSettings.Data.SmaaEnabled = 0;
            GhostSettings.Data.FxaaEnabled = 1;
            GhostSettings.Save();
        }

        private void AddFxaaQ(ToolStripItemCollection into, string text, int q)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) =>
            {
                GhostEngine.GhostEngine_SetFXAAQuality(q);
                GhostSettings.Data.FxaaQuality = q;
                GhostSettings.Save();
            };
            into.Add(it);
            _marksFxaaQ.Add((it, q));
        }

        private void AddSmaaQ(ToolStripItemCollection into, string text, int q)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) =>
            {
                GhostEngine.GhostEngine_SetSMAAQuality(q);
                GhostSettings.Data.SmaaQuality = q;
                GhostSettings.Save();
            };
            into.Add(it);
            _marksSmaaQ.Add((it, q));
        }



        private void AddJit(ToolStripItemCollection into, string text, float speed)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) =>
            {
                GhostEngine.GhostEngine_SetTAAJitterSpeed(speed);
                GhostSettings.Data.TaaJitterSpeed = GhostEngine.GhostEngine_GetTAAJitterSpeed();
                GhostSettings.Save();
            };
            into.Add(it);
            _marksJit.Add((it, speed));
        }

        private void EditG(ChangeG c)
        {
            GhostEngine.GhostEngine_GetGizmoSettings(out GhostGizmoSettings g);
            c(ref g);
            GhostEngine.GhostEngine_SetGizmoSettings(ref g);
            PersistG();
        }

        private static void PersistG()
        {
            GhostEngine.GhostEngine_GetGizmoSettings(out GhostGizmoSettings g);        // read back the clamped values
            CultureInfo I = CultureInfo.InvariantCulture;
            GhostSettings.Data.GizmoSettings = string.Join(",",
                g.snap.ToString(I), g.moveStep.ToString("R", I), g.rotStep.ToString("R", I), g.scaleStep.ToString("R", I));
            GhostSettings.Save();
        }
        private ToolStripMenuItem AddS(ToolStripItemCollection into, string text, Func<GhostStatsSettings, bool> on, ChangeS apply)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) =>
            {
                GhostEngine.GhostEngine_GetStatsSettings(out GhostStatsSettings st);
                apply(ref st);
                GhostEngine.GhostEngine_SetStatsSettings(ref st);
                SyncStats();
            };
            into.Add(it);
            _marksS.Add((it, on));
            return it;
        }

        private void BuildStatsMenu()
        {
            ToolStripItemCollection it = _statsMenu.Items;
            AddS(it, "Scene totals (draws, tris, shadows, culling, textures)", s => s.showScene != 0, (ref GhostStatsSettings s) => s.showScene ^= 1);
            AddS(it, "Selected object (verts, tris, quads, edges, materials, lights)", s => s.showObject != 0, (ref GhostStatsSettings s) => s.showObject ^= 1);
            AddS(it, "Optimization hints for the selected object", s => s.showHints != 0, (ref GhostStatsSettings s) => s.showHints ^= 1);
            AddS(it, "Profile per-object GPU time (adds overhead)", s => s.profObjects != 0, (ref GhostStatsSettings s) => s.profObjects ^= 1);
            it.Add(new ToolStripSeparator());
            //set to zero for all off?
            AddS(it, "All on", s => false, (ref GhostStatsSettings s) => { s.showScene = s.showObject = s.showHints = s.profObjects=0; });
            AddS(it, "All off", s => false, (ref GhostStatsSettings s) => { s.showScene = s.showObject = s.showHints = s.profObjects= 0; });
        }

        private void SyncStats()
        {
            GhostEngine.GhostEngine_GetStatsSettings(out GhostStatsSettings ss);
            bool on = ss.showScene != 0 || ss.showObject != 0 || ss.showHints != 0;
            string t = on ? "Stats \u25CF  \u25BE" : "Stats  \u25BE";
            if (_statsBtn.Text != t) _statsBtn.Text = t;
            Color c = on ? Color.FromArgb(0x5A, 0x42, 0x1E) : Color.FromArgb(0x2A, 0x2A, 0x30);
            if (_statsBtn.BackColor != c) _statsBtn.BackColor = c;
        }
        private void BuildToolMenu()
        {
            string[] names = { "Select", "Translate (move)", "Rotate", "Scale", "Dimension" };
            for (int i = 0; i < names.Length; i++)
            {
                int t = i;
                _toolItems[i] = Add(_toolMenu.Items, names[i], s => s.tool == t, (ref GhostViewSettings s) => s.tool = t);
            }
            _toolMenu.Items.Add(new ToolStripSeparator());
            Add(_toolMenu.Items, "Gizmo space: World", s => s.space == 0, (ref GhostViewSettings s) => s.space = 0);
            Add(_toolMenu.Items, "Gizmo space: Local", s => s.space == 1, (ref GhostViewSettings s) => s.space = 1);
            _toolMenu.Items.Add(new ToolStripSeparator());
            AddG(_toolMenu.Items, "Snapping  (hold Shift while dragging to flip it)", g => g.snap != 0, (ref GhostGizmoSettings g) => g.snap ^= 1);

            ToolStripMenuItem mv = Sub(_toolMenu.Items, "Move snap");
            AddG(mv.DropDownItems, "Grid size", g => g.moveStep <= 0f, (ref GhostGizmoSettings g) => g.moveStep = 0f);
            foreach (float sz in new[] { 0.01f, 0.1f, 0.25f, 0.5f, 1f, 5f })
            {
                float v = sz;
                AddG(mv.DropDownItems, v.ToString("0.##", CultureInfo.InvariantCulture),
                    g => Math.Abs(g.moveStep - v) < 1e-4f, (ref GhostGizmoSettings g) => g.moveStep = v);
            }

            ToolStripMenuItem rt = Sub(_toolMenu.Items, "Rotate snap (degrees)");
            foreach (float deg in new[] { 1f, 5f, 15f, 45f, 90f })
            {
                float v = deg;
                AddG(rt.DropDownItems, v.ToString("0.##", CultureInfo.InvariantCulture),
                    g => Math.Abs(g.rotStep - v) < 1e-4f, (ref GhostGizmoSettings g) => g.rotStep = v);
            }

            ToolStripMenuItem sc = Sub(_toolMenu.Items, "Scale snap");
            foreach (float st in new[] { 0.01f, 0.05f, 0.1f, 0.25f, 0.5f })
            {
                float v = st;
                AddG(sc.DropDownItems, v.ToString("0.##", CultureInfo.InvariantCulture),
                    g => Math.Abs(g.scaleStep - v) < 1e-4f, (ref GhostGizmoSettings g) => g.scaleStep = v);
            }
        }

        private void BuildViewMenu()
        {
            ToolStripItemCollection it = _viewMenu.Items;
            Add(it, "Selection (origin, axes, bounds)", s => s.showSelection != 0, (ref GhostViewSettings s) => s.showSelection ^= 1);
            Add(it, "FPS", s => s.showFps != 0, (ref GhostViewSettings s) => s.showFps ^= 1);
            Add(it, "Grid", s => s.showGrid != 0, (ref GhostViewSettings s) => s.showGrid ^= 1);
            Add(it, "World axes", s => s.showWorldAxes != 0, (ref GhostViewSettings s) => s.showWorldAxes ^= 1);
            it.Add(new ToolStripSeparator());

            ToolStripMenuItem dims = Sub(it, "Dimensions");
            Add(dims.DropDownItems, "Show dimensions", s => s.showDims != 0, (ref GhostViewSettings s) => s.showDims ^= 1);
            Add(dims.DropDownItems, "X axis", s => (s.dimAxes & 1) != 0, (ref GhostViewSettings s) => s.dimAxes ^= 1);
            Add(dims.DropDownItems, "Y axis", s => (s.dimAxes & 2) != 0, (ref GhostViewSettings s) => s.dimAxes ^= 2);
            Add(dims.DropDownItems, "Z axis", s => (s.dimAxes & 4) != 0, (ref GhostViewSettings s) => s.dimAxes ^= 4);
            Add(dims.DropDownItems, "Polygon edge labels (A, B, C...)", s => s.edgeLabels != 0, (ref GhostViewSettings s) => s.edgeLabels ^= 1);

            ToolStripMenuItem size = Sub(it, "Grid size");
            foreach (float sz in new[] { 0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1f, 2f, 5f, 10f, 25f, 50f, 100f })
            {
                float v = sz;
                Add(size.DropDownItems, v.ToString("0.##", CultureInfo.InvariantCulture),
                    s => Math.Abs(s.gridSize - v) < 1e-4f, (ref GhostViewSettings s) => s.gridSize = v);
            }

            ToolStripMenuItem plane = Sub(it, "Grid plane (axis)");
            Add(plane.DropDownItems, "XZ  (floor)", s => s.gridPlane == 0, (ref GhostViewSettings s) => s.gridPlane = 0);
            Add(plane.DropDownItems, "XY  (front wall)", s => s.gridPlane == 1, (ref GhostViewSettings s) => s.gridPlane = 1);
            Add(plane.DropDownItems, "YZ  (side wall)", s => s.gridPlane == 2, (ref GhostViewSettings s) => s.gridPlane = 2);

            ToolStripMenuItem ext = Sub(it, "Grid extent (lines each side)");
            foreach (int n in new[] { 10, 20, 50, 100 })
            {
                int v = n;
                Add(ext.DropDownItems, v.ToString(CultureInfo.InvariantCulture), s => s.gridExtent == v, (ref GhostViewSettings s) => s.gridExtent = v);
            }

            ToolStripMenuItem style = Sub(it, "Grid style");
            Add(style.DropDownItems, "Standard", s => s.gridStyle == 0, (ref GhostViewSettings s) => s.gridStyle = 0);
            Add(style.DropDownItems, "Blueprint (CAD)", s => s.gridStyle == 1, (ref GhostViewSettings s) => s.gridStyle = 1);

            ToolStripMenuItem units = Sub(it, "Units  (1 engine unit = 1 metre)");
            string[] un = { "Millimetres (mm)", "Centimetres (cm)", "Metres (m)", "Inches (in)", "Feet (ft)" };
            for (int i = 0; i < un.Length; i++)
            {
                int v = i;
                Add(units.DropDownItems, un[i], s => s.unit == v, (ref GhostViewSettings s) => s.unit = v);
            }

            ToolStripMenuItem dec = Sub(it, "Decimals");
            for (int i = 0; i <= 3; i++)
            {
                int v = i;
                Add(dec.DropDownItems, v.ToString(CultureInfo.InvariantCulture), s => s.decimals == v, (ref GhostViewSettings s) => s.decimals = v);
            }
            ToolStripMenuItem cv = Sub(it, "Camera view  (numpad)");
            void AddCmd(string text, int cmd)
            {
                var m = new ToolStripMenuItem(text);
                m.Click += (s, e) => GhostEngine.GhostEngine_ViewCommand(cmd);
                cv.DropDownItems.Add(m);
            }
            AddCmd("Front  (Num 1)", 1); AddCmd("Back  (Ctrl+Num 1)", 2);
            AddCmd("Right  (Num 3)", 3); AddCmd("Left  (Ctrl+Num 3)", 4);
            AddCmd("Top  (Num 7)", 5); AddCmd("Bottom  (Ctrl+Num 7)", 6);
            cv.DropDownItems.Add(new ToolStripSeparator());
            AddCmd("Perspective / Ortho  (Num 5)", 7);
            AddCmd("Opposite view  (Num 9)", 12);
            AddCmd("Orbit left / right  (Num 4 / 6)", 8);


            it.Add(new ToolStripSeparator());
            ToolStripMenuItem aa = Sub(it, "Antialiasing");
            AddAA(aa.DropDownItems, "Off", 1);
            AddAA(aa.DropDownItems, "MSAA 2x", 2);
            AddAA(aa.DropDownItems, "MSAA 4x", 4);
            AddAA(aa.DropDownItems, "MSAA 8x", 8);
            _taaItem = new ToolStripMenuItem("TAA  (soft, RE-style)");
            _taaItem.Click += (s, e) => SelectTAA();
            aa.DropDownItems.Add(_taaItem);
            aa.DropDownItems.Add(new ToolStripSeparator());
            ToolStripMenuItem jit = Sub(aa.DropDownItems, "TAA jitter speed");
            AddJit(jit.DropDownItems, "Very slow (0.25x)", 0.25f);
            AddJit(jit.DropDownItems, "Slow (0.5x)", 0.5f);
            AddJit(jit.DropDownItems, "Normal (1x)  default", 1.0f);
            AddJit(jit.DropDownItems, "Fast (2x)", 2.0f);
            AddJit(jit.DropDownItems, "Very fast (3x)", 3.0f);

            _smaaItem = new ToolStripMenuItem("SMAA  (sharp edges, post-process)");
            _smaaItem.Click += (s, e) => SelectSMAA();
            aa.DropDownItems.Add(_smaaItem);
            ToolStripMenuItem sq = Sub(aa.DropDownItems, "SMAA quality");
            AddSmaaQ(sq.DropDownItems, "Low", 0);
            AddSmaaQ(sq.DropDownItems, "Medium", 1);
            AddSmaaQ(sq.DropDownItems, "High  default", 2);
            AddSmaaQ(sq.DropDownItems, "Ultra", 3);

            _fxaaItem = new ToolStripMenuItem("FXAA  (fastest, softest)");
            _fxaaItem.Click += (s, e) => SelectFXAA();
            aa.DropDownItems.Add(_fxaaItem);
            ToolStripMenuItem fq = Sub(aa.DropDownItems, "FXAA quality");
            AddFxaaQ(fq.DropDownItems, "Low", 0);
            AddFxaaQ(fq.DropDownItems, "Default", 1);
            AddFxaaQ(fq.DropDownItems, "High", 2);

            it.Add(new ToolStripSeparator());

            ToolStripMenuItem resMenu = Sub(it, "Resolution (main view)");
            for (int i = 0; i < ResolutionConverter.Sizes.Length; i++)
            {
                var (rw, rh) = ResolutionConverter.Sizes[i];
                AddV(resMenu.DropDownItems, ResolutionConverter.Names[i],
                    v => v.resW == rw && v.resH == rh,
                    (ref GhostVideoSettings v) => { v.resW = rw; v.resH = rh; });
            }
            resMenu.DropDownItems.Add(new ToolStripSeparator());
            _customRes = new ToolStripMenuItem("Custom...");
            _customRes.Click += (s, e) => PromptCustomResolution();
            resMenu.DropDownItems.Add(_customRes);

            ToolStripMenuItem fitMenu = Sub(it, "Resolution fit");
            AddV(fitMenu.DropDownItems, "Letterbox (keep aspect)", v => v.fit == 0, (ref GhostVideoSettings v) => v.fit = 0);
            AddV(fitMenu.DropDownItems, "Integer scale (pixel perfect)", v => v.fit == 1, (ref GhostVideoSettings v) => v.fit = 1);
            AddV(fitMenu.DropDownItems, "Stretch to window", v => v.fit == 2, (ref GhostVideoSettings v) => v.fit = 2);

            ToolStripMenuItem fltMenu = Sub(it, "Scaling filter");
            AddV(fltMenu.DropDownItems, "Linear (smooth)", v => v.scaleFilter == 0, (ref GhostVideoSettings v) => v.scaleFilter = 0);
            AddV(fltMenu.DropDownItems, "Point (sharp pixels)", v => v.scaleFilter == 1, (ref GhostVideoSettings v) => v.scaleFilter = 1);

            ToolStripMenuItem winMenu = Sub(it, "Window mode  (F11 toggles)");
            AddV(winMenu.DropDownItems, "Windowed", v => v.displayMode == 0, (ref GhostVideoSettings v) => v.displayMode = 0);
            AddV(winMenu.DropDownItems, "Borderless window", v => v.displayMode == 1, (ref GhostVideoSettings v) => v.displayMode = 1);
            AddV(winMenu.DropDownItems, "Fullscreen", v => v.displayMode == 2, (ref GhostVideoSettings v) => v.displayMode = 2);

            var reset = new ToolStripMenuItem("Reset view settings");
            reset.Click += (s, e) =>
            {
                var d = new GhostViewSettings
                {
                    showSelection = 1,
                    showGrid = 1,
                    showWorldAxes = 1,
                    dimAxes = 7,
                    edgeLabels = 1,
                    gridSize = 1f,
                    gridExtent = 20,
                    unit = 2,
                    decimals = 2,
                };
                GhostEngine.GhostEngine_SetViewSettings(ref d);
                Persist();
                Sync();
            };
            it.Add(reset);
        }

        // ---------------- state ----------------
        private void Edit(Change c)
        {
            GhostEngine.GhostEngine_GetViewSettings(out GhostViewSettings s);
            c(ref s);
            GhostEngine.GhostEngine_SetViewSettings(ref s);
            Persist();
            Sync();
        }

        private void Mark()
        {
            GhostEngine.GhostEngine_GetViewSettings(out GhostViewSettings s);
            foreach (var (item, on) in _marks) item.Checked = on(s);
            GhostEngine.GhostEngine_GetGizmoSettings(out GhostGizmoSettings gs);
            foreach (var (item, on) in _marksG) item.Checked = on(gs);
            int aaMax = GhostEngine.GhostEngine_GetMSAAMax();
            int aaNow = GhostEngine.GhostEngine_GetMSAA();

            bool taaNow = GhostEngine.GhostEngine_GetTAA() != 0;

            bool smaaNow = GhostEngine.GhostEngine_GetSMAA() != 0;
            bool fxaaNow = GhostEngine.GhostEngine_GetFXAA() != 0;
            foreach (var (item, n) in _marksAA)
            {
                item.Checked = !taaNow && !smaaNow && !fxaaNow && n == aaNow;
                item.Enabled = (n <= aaMax);
            }
            _taaItem.Checked = taaNow;
            _smaaItem.Checked = smaaNow;
            _smaaItem.Enabled = GhostEngine.GhostEngine_GetSMAAAvailable() != 0;
            int sqNow = GhostEngine.GhostEngine_GetSMAAQuality();
            foreach (var (item, q) in _marksSmaaQ) item.Checked = q == sqNow;
            _fxaaItem.Checked = fxaaNow;
            _fxaaItem.Enabled = GhostEngine.GhostEngine_GetFXAAAvailable() != 0;
            int fqNow = GhostEngine.GhostEngine_GetFXAAQuality();
            foreach (var (item, q) in _marksFxaaQ) item.Checked = q == fqNow;

            float js = GhostEngine.GhostEngine_GetTAAJitterSpeed();
            foreach (var (item, v) in _marksJit) item.Checked = Math.Abs(v - js) < 1e-3f;
            GhostEngine.GhostEngine_GetVideoSettings(out GhostVideoSettings vs);
            foreach (var (item, on) in _marksV) item.Checked = on(vs);
            bool isPreset = vs.resW == 0 || Array.Exists(ResolutionConverter.Sizes, z => z.w == vs.resW && z.h == vs.resH);
            _customRes.Checked = !isPreset;
            GhostEngine.GhostEngine_GetPaintSettings(out GhostPaintInfo pi);
            foreach (var (item, on) in _marksP) item.Checked = on(pi);
            _paintModeItem.Checked = pi.active != 0;
            GhostEngine.GhostEngine_GetStatsSettings(out GhostStatsSettings ss);
            foreach (var (item, on) in _marksS) item.Checked = on(ss);
            RebuildLayerMenu(pi);
            static string K(string id) { string t = GhostKeyBinds.Text(id); return t.Length > 0 ? "   (" + t + ")" : ""; }
            string[] tk = { KeyIds.ToolSelect, KeyIds.ToolMove, KeyIds.ToolRotate, KeyIds.ToolScale, KeyIds.ToolDimension };
            for (int i = 0; i < _toolItems.Length; i++) _toolItems[i].ShortcutKeyDisplayString = GhostKeyBinds.Text(tk[i]);
            _paintModeItem.Text = "Paint Mode" + K(KeyIds.LandPaint);
            _folItem.Text = "Foliage Paint Mode" + K(KeyIds.FoliPaint);
            _sizeItem.Text = "Brush Size (units)" + K(KeyIds.LandBrushDown) + K(KeyIds.LandBrushUp);
        }

        private void Sync()
        {
            GhostEngine.GhostEngine_GetViewSettings(out GhostViewSettings s);
            _toolBtn.Text = Tools[Math.Clamp(s.tool, 0, Tools.Length - 1)] + "  \u25BE";
            _viewBtn.Text = "View  \u25BE";
            SyncPaint();
        }

        // ---------------- saved with the user's settings ----------------
        private static void Persist()
        {
            GhostEngine.GhostEngine_GetViewSettings(out GhostViewSettings s);          // read back, so the saved values are the clamped ones
            CultureInfo I = CultureInfo.InvariantCulture;
            GhostSettings.Data.ViewSettings = string.Join(",",
                s.showSelection.ToString(I), s.showFps.ToString(I), s.showGrid.ToString(I), s.showWorldAxes.ToString(I),
                s.showDims.ToString(I), s.dimAxes.ToString(I), s.edgeLabels.ToString(I),
                s.gridPlane.ToString(I), s.gridStyle.ToString(I), s.gridSize.ToString("R", I), s.gridExtent.ToString(I),
                s.tool.ToString(I), s.space.ToString(I), s.unit.ToString(I), s.decimals.ToString(I));
            GhostSettings.Save();
        }

        private static bool TryParse(string text, out GhostViewSettings s)
        {
            s = default;
            string[] p = (text ?? "").Split(',');
            if (p.Length != 15) return false;
            CultureInfo I = CultureInfo.InvariantCulture;
            var v = new int[15];
            for (int i = 0; i < 15; i++)
            {
                if (i == 9) continue;
                if (!int.TryParse(p[i], NumberStyles.Integer, I, out v[i])) return false;
            }
            if (!float.TryParse(p[9], NumberStyles.Float, I, out float size)) return false;
            s = new GhostViewSettings
            {
                showSelection = v[0],
                showFps = v[1],
                showGrid = v[2],
                showWorldAxes = v[3],
                showDims = v[4],
                dimAxes = v[5],
                edgeLabels = v[6],
                gridPlane = v[7],
                gridStyle = v[8],
                gridSize = size,
                gridExtent = v[10],
                tool = v[11],
                space = v[12],
                unit = v[13],
                decimals = v[14],
            };
            return true;
        }

        // Called once the engine is running
        public void ApplyStartup()
        {
            if (TryParse(GhostSettings.Data.ViewSettings, out GhostViewSettings s))
                GhostEngine.GhostEngine_SetViewSettings(ref s);
            string[] gp = (GhostSettings.Data.GizmoSettings ?? "").Split(',');
            CultureInfo ci = CultureInfo.InvariantCulture;
            if (gp.Length == 4 &&
                int.TryParse(gp[0], NumberStyles.Integer, ci, out int gSnap) &&
                float.TryParse(gp[1], NumberStyles.Float, ci, out float gMove) &&
                float.TryParse(gp[2], NumberStyles.Float, ci, out float gRot) &&
                float.TryParse(gp[3], NumberStyles.Float, ci, out float gScale))
            {
                var g = new GhostGizmoSettings { snap = gSnap, moveStep = gMove, rotStep = gRot, scaleStep = gScale };
                GhostEngine.GhostEngine_SetGizmoSettings(ref g);
            }
            GhostEngine.GhostEngine_SetMSAA(GhostSettings.Data.MsaaSamples);
            GhostEngine.GhostEngine_SetTAAJitterSpeed(GhostSettings.Data.TaaJitterSpeed);
            GhostEngine.GhostEngine_SetTAA(GhostSettings.Data.TaaEnabled);
            GhostEngine.GhostEngine_SetSMAAQuality(GhostSettings.Data.SmaaQuality);
            if (GhostSettings.Data.SmaaEnabled != 0) GhostEngine.GhostEngine_SetSMAA(1);
            GhostEngine.GhostEngine_SetFXAAQuality(GhostSettings.Data.FxaaQuality);
            if (GhostSettings.Data.FxaaEnabled != 0) GhostEngine.GhostEngine_SetFXAA(1);
            Sync();
        }

        // ---------------- paint menu ----------------
        private ToolStripMenuItem AddP(ToolStripItemCollection into, string text, Func<GhostPaintInfo, bool> on, ChangeP apply)
        {
            var it = new ToolStripMenuItem(text);
            it.Click += (s, e) => EditP(apply);
            into.Add(it);
            _marksP.Add((it, on));
            return it;
        }

        private static void EditP(ChangeP c)
        {
            GhostEngine.GhostEngine_GetPaintSettings(out GhostPaintInfo p);
            c(ref p);
            GhostEngine.GhostEngine_SetPaintSettings(ref p);
        }

        private void BuildPaintMenu()
        {
            ToolStripItemCollection it = _paintMenu.Items;
            CultureInfo ci = CultureInfo.InvariantCulture;

            _paintModeItem = new ToolStripMenuItem("Paint Mode   (P)");
            _paintModeItem.Click += (s, e) => GhostEngine.GhostEngine_SetPaintMode(GhostEngine.GhostEngine_GetPaintMode() == 0 ? 1 : 0);
            it.Add(_paintModeItem);
            it.Add(new ToolStripSeparator());

            string[] topo = { "Raise", "Lower", "Smooth", "Flatten (to the height you click)", "Set Height (to the value below)" };
            ToolStripMenuItem topoMenu = Sub(it, "Topology Tools");
            for (int i = 0; i < topo.Length; i++)
            {
                int v = i;
                AddP(topoMenu.DropDownItems, topo[i], p => p.tool == v, (ref GhostPaintInfo p) => p.tool = v);
            }
            ToolStripMenuItem paintMenu = Sub(it, "Paint Tools");
            AddP(paintMenu.DropDownItems, "Paint Layer", p => p.tool == 5, (ref GhostPaintInfo p) => p.tool = 5);
            AddP(paintMenu.DropDownItems, "Erase Layer (weight returns to Layer 0)", p => p.tool == 6, (ref GhostPaintInfo p) => p.tool = 6);
            _layerMenu = Sub(it, "Active Layer (paint)");
            it.Add(new ToolStripSeparator());
            _folItem = new ToolStripMenuItem("Foliage Paint Mode");
            _folItem.Click += (s, e) => GhostFoliageModel.PaintMode = !GhostFoliageModel.PaintMode;
            it.Add(_folItem);

            ToolStripMenuItem size = Sub(it, "Brush Size (units)");
            _sizeItem = size;
            foreach (float s0 in new[] { 0.25f, 0.5f, 1f, 2f, 3f, 5f, 8f, 12f, 20f, 40f })
            {
                float r = s0;
                AddP(size.DropDownItems, r.ToString("0.##", ci), p => Math.Abs(p.radius - r) < 0.01f, (ref GhostPaintInfo p) => p.radius = r);
            }
            ToolStripMenuItem str = Sub(it, "Strength");
            foreach (float s0 in new[] { 0.05f, 0.1f, 0.25f, 0.5f, 0.75f, 1f })
            {
                float r = s0;
                AddP(str.DropDownItems, $"{(int)(r * 100)}%", p => Math.Abs(p.strength - r) < 0.01f, (ref GhostPaintInfo p) => p.strength = r);
            }
            ToolStripMenuItem fade = Sub(it, "Fade Out (soft edge)");
            foreach (float s0 in new[] { 0f, 0.25f, 0.5f, 0.6f, 0.75f, 1f })
            {
                float r = s0;
                AddP(fade.DropDownItems, r <= 0f ? "0% (hard edge)" : $"{(int)(r * 100)}%",
                    p => Math.Abs(p.fade - r) < 0.01f, (ref GhostPaintInfo p) => p.fade = r);
            }

            ToolStripMenuItem sh = Sub(it, "Set Height value (units)");
            foreach (float s0 in new[] { -5f, -2f, -1f, -0.5f, 0f, 0.5f, 1f, 2f, 5f, 10f })
            {
                float r = s0;
                AddP(sh.DropDownItems, r.ToString("0.##", ci), p => Math.Abs(p.setHeight - r) < 0.01f, (ref GhostPaintInfo p) => p.setHeight = r);
            }

            it.Add(new ToolStripSeparator());
            var reset = new ToolStripMenuItem("Reset brush");
            reset.Click += (s, e) => EditP((ref GhostPaintInfo p) =>
            {
                p.tool = 0; p.radius = 2f; p.strength = 0.5f; p.fade = 0.6f; p.setHeight = 0f;
            });
            it.Add(reset);
        }

        // The layer list follows the selected Tile Map (rebuilt each time the menu opens)
        private void RebuildLayerMenu(GhostPaintInfo pi)
        {
            _layerMenu.DropDownItems.Clear();
            if (pi.hasTileMap == 0 || pi.layerCount == 0)
            {
                _layerMenu.DropDownItems.Add(new ToolStripMenuItem("(select a Tile Map with layers)") { Enabled = false });
                return;
            }
            for (int l = 0; l < pi.layerCount; l++)
            {
                int layer = l;
                var item = new ToolStripMenuItem($"Layer {l}") { Checked = pi.layer == l };
                item.Click += (s, e) => EditP((ref GhostPaintInfo p) => p.layer = layer);
                _layerMenu.DropDownItems.Add(item);
            }
        }

        // The Paint button lights up while paint mode is on (also follows the P key)
        private void SyncPaint()
        {
            GhostEngine.GhostEngine_GetPaintSettings(out GhostPaintInfo pi);
            bool on = pi.active != 0;
            string t = on ? "Paint \u25CF  \u25BE" : "Paint  \u25BE";
            if (_paintBtn.Text != t) _paintBtn.Text = t;
            Color c = on ? Color.FromArgb(0x5A, 0x42, 0x1E) : Color.FromArgb(0x2A, 0x2A, 0x30);
            if (_paintBtn.BackColor != c) _paintBtn.BackColor = c;
            SyncStats();
        }


    }
}