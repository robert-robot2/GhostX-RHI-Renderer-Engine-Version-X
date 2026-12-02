using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Text;
using System.Windows.Forms;

namespace GhostShell
{
    // Docked profiler: every object that drew last frame, ranked by GPU time
    internal sealed class GhostStatsPanel : UserControl
    {
        private readonly DataGridView _grid = new();
        private readonly Label _head = new();
        private readonly CheckBox _prof = new() { Text = "Profile objects", AutoSize = true, ForeColor = Color.FromArgb(0xF2, 0xF2, 0xF2) };
        private readonly System.Windows.Forms.Timer _t = new() { Interval = 500 };
        private readonly GhostObjTimeInfo[] _buf = new GhostObjTimeInfo[512];
        private readonly float[] _bk = new float[16];
        private bool _loading;

        public GhostStatsPanel()
        {
            BackColor = Color.FromArgb(0x25, 0x25, 0x28);
            var bar = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 34, Padding = new Padding(4, 4, 4, 0) };
            _head.Dock = DockStyle.Top; _head.Height = 38; _head.ForeColor = Color.FromArgb(0xFF, 0xC8, 0x6E);
            _head.Padding = new Padding(6, 2, 0, 0);

            Button B(string t, Action a) { var b = new Button { Text = t, AutoSize = true, FlatStyle = FlatStyle.Flat, ForeColor = Color.FromArgb(0xF2, 0xF2, 0xF2), BackColor = Color.FromArgb(0x2A, 0x2A, 0x30) }; b.Click += (s, e) => a(); return b; }
            _prof.CheckedChanged += (s, e) => { if (_loading) return; GhostEngine.GhostEngine_GetStatsSettings(out var st); st.profObjects = _prof.Checked ? 1 : 0; GhostEngine.GhostEngine_SetStatsSettings(ref st); };
            bar.Controls.AddRange(new Control[] {
                _prof,
                B("Select", () => { int id = SelId(); if (id != 0) GhostEngine.GhostEngine_SelectEntity(id); }),
                B("Cast Shadows Off", () => { int id = SelId(); if (id != 0) GhostShadowUI.SetCast(id, GhostShadowUI.Off); }),
                B("Cast Shadows On", () => { int id = SelId(); if (id != 0) GhostShadowUI.SetCast(id, GhostShadowUI.All); }),
                B("Receive Off", () => { int id = SelId(); if (id != 0) GhostShadowUI.SetReceive(id, false); }),
                B("Receive On", () => { int id = SelId(); if (id != 0) GhostShadowUI.SetReceive(id, true); }),
                B("Export CSV...", ExportCsv) });

            _grid.Dock = DockStyle.Fill; _grid.ReadOnly = true; _grid.AllowUserToAddRows = false; _grid.RowHeadersVisible = false;
            _grid.SelectionMode = DataGridViewSelectionMode.FullRowSelect; _grid.MultiSelect = false;
            _grid.BackgroundColor = Color.FromArgb(0x1E, 0x1E, 0x1E); _grid.GridColor = Color.FromArgb(0x3A, 0x3A, 0x40);
            _grid.DefaultCellStyle.BackColor = Color.FromArgb(0x1E, 0x1E, 0x1E); _grid.DefaultCellStyle.ForeColor = Color.FromArgb(0xF2, 0xF2, 0xF2);
            _grid.DefaultCellStyle.SelectionBackColor = Color.FromArgb(0x5A, 0x42, 0x1E);
            _grid.EnableHeadersVisualStyles = false;
            _grid.ColumnHeadersDefaultCellStyle.BackColor = Color.FromArgb(0x2A, 0x2A, 0x30);
            _grid.ColumnHeadersDefaultCellStyle.ForeColor = Color.FromArgb(0xF2, 0xF2, 0xF2);
            _grid.AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill;
            foreach (string c in new[] { "Id", "Name", "Total ms", "Draw ms", "Shadow ms", "Tris", "Draw calls", "Type" }) _grid.Columns.Add(c, c);
            _grid.Columns[0].FillWeight = 30; _grid.Columns[1].FillWeight = 130;
            _grid.CellDoubleClick += (s, e) => { int id = SelId(); if (id != 0) GhostEngine.GhostEngine_SelectEntity(id); };

            Controls.Add(_grid); Controls.Add(_head); Controls.Add(bar);   // Fill first, then the top strips
            _t.Tick += (s, e) => Refresh2();
            _t.Start();
        }

        private int SelId() => _grid.CurrentRow != null && int.TryParse(_grid.CurrentRow.Cells[0].Value?.ToString(), out int id) ? id : 0;

        private void Refresh2()
        {
            if (!Visible || !IsHandleCreated) return;
            GhostEngine.GhostEngine_GetStatsSettings(out var st);
            _loading = true; _prof.Checked = st.profObjects != 0; _loading = false;
            if (st.profObjects == 0) { _head.Text = "Tick \"Profile objects\" (or Stats > Profile per-object GPU time) to start."; _grid.Rows.Clear(); return; }

            int n = GhostEngine.GhostEngine_GetObjectTimes(_buf, _buf.Length);
            GhostEngine.GhostEngine_GetBucketTimes(_bk, _bk.Length);
            float land = 0, obj = 0;
            for (int i = 0; i < n; i++) { if (_buf[i].isLand != 0) land += _buf[i].drawMs; else obj += _buf[i].drawMs; }
            _head.Text = $"shadows {_bk[1] + _bk[2] + _bk[3]:0.00}   sky {_bk[4]:0.00}   objects {obj:0.00}   land {land:0.00}   foliage {_bk[6]:0.00}   translucent {_bk[7]:0.00}   particles {_bk[8]:0.00}   (ms)";

            int keep = SelId(), top = _grid.FirstDisplayedScrollingRowIndex;
            _grid.Rows.Clear();
            string[] kinds = { "Mesh", "Sprite", "Landscape", "Animated" };
            for (int i = 0; i < n; i++)
            {
                var t = _buf[i];
                _grid.Rows.Add(t.id, GhostNames.Of(t.id), t.totalMs.ToString("0.00"), t.drawMs.ToString("0.00"), t.shadowMs.ToString("0.00"),
                    t.tris.ToString("N0"), t.slots, kinds[Math.Clamp(t.kind, 0, 3)]);
                if (t.id == keep) _grid.Rows[_grid.Rows.Count - 1].Selected = true;
            }
            if (top >= 0 && top < _grid.Rows.Count) _grid.FirstDisplayedScrollingRowIndex = top;
        }

        private void ExportCsv()
        {
            using var dlg = new SaveFileDialog { Filter = "CSV (*.csv)|*.csv", FileName = "ghost_profile.csv" };
            if (dlg.ShowDialog(this) != DialogResult.OK) return;
            var sb = new StringBuilder("id,name,total_ms,draw_ms,shadow_ms,tris,draw_calls,type\n");
            foreach (DataGridViewRow r in _grid.Rows)
                sb.AppendLine(string.Join(",", r.Cells[0].Value, "\"" + r.Cells[1].Value + "\"", r.Cells[2].Value, r.Cells[3].Value, r.Cells[4].Value,
                    r.Cells[5].Value?.ToString()?.Replace(",", ""), r.Cells[6].Value, r.Cells[7].Value));
            File.WriteAllText(dlg.FileName, sb.ToString());
        }
    }
}