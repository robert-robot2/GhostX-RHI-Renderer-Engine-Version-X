// GhostKeyBindDialog.cs — "Editor Controls Key Binds" window
using System;
using System.Drawing;
using System.Windows.Forms;

namespace GhostShell
{
    internal sealed class GhostKeyBindDialog : Form
    {
        private static readonly Color Bg = Color.FromArgb(0x25, 0x25, 0x28);
        private static readonly Color Bg2 = Color.FromArgb(0x1E, 0x1E, 0x1E);
        private static readonly Color Fg = Color.FromArgb(0xF2, 0xF2, 0xF2);
        private static readonly Color Accent = Color.FromArgb(0xFF, 0xC8, 0x6E);
        private static readonly Color Warn = Color.FromArgb(0xFF, 0x7A, 0x6E);
        private const string Hint = "Double-click an action (or select it and press Enter), then press the new key.";

        private readonly ListView _list = new();
        private readonly TextBox _search = new();
        private readonly Label _status = new();
        private KeyAction? _listening;

        public static void ShowEditor(IWin32Window owner)
        {
            using var d = new GhostKeyBindDialog();
            d.ShowDialog(owner);
        }

        public GhostKeyBindDialog()
        {
            Text = "Editor Controls Key Binds";
            StartPosition = FormStartPosition.CenterParent;
            ShowInTaskbar = false;
            MinimizeBox = false;
            ClientSize = new Size(680, 640);
            MinimumSize = new Size(560, 420);
            BackColor = Bg; ForeColor = Fg;

            // list (Fill is added first, then Bottom, then Top)
            _list.Dock = DockStyle.Fill;
            _list.View = View.Details;
            _list.FullRowSelect = true;
            _list.HideSelection = false;
            _list.MultiSelect = false;
            _list.ShowGroups = true;
            _list.BorderStyle = BorderStyle.None;
            _list.BackColor = Bg2; _list.ForeColor = Fg;
            _list.Font = new Font("Segoe UI", 10f);
            _list.Columns.Add("Action", 330);
            _list.Columns.Add("Key", 170);
            _list.Columns.Add("Default", 150);
            _list.DoubleClick += (s, e) => BeginListen();
            _list.KeyDown += (s, e) => { if (e.KeyCode == Keys.Enter) { BeginListen(); e.Handled = e.SuppressKeyPress = true; } };
            Controls.Add(_list);

            // bottom: status + buttons
            var bottom = new Panel { Dock = DockStyle.Bottom, Height = 82, BackColor = Bg, Padding = new Padding(10, 6, 10, 8) };
            var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.LeftToRight, WrapContents = false, BackColor = Bg };
            var close = Btn("Close", 90, (s, e) => Close());
            buttons.Controls.Add(Btn("Set Key...", 100, (s, e) => BeginListen()));
            buttons.Controls.Add(Btn("Clear", 80, (s, e) => ClearSelected()));
            buttons.Controls.Add(Btn("Reset", 80, (s, e) => ResetSelected()));
            buttons.Controls.Add(Btn("Reset All", 90, (s, e) => ResetAll()));
            buttons.Controls.Add(close);
            _status.Dock = DockStyle.Top; _status.Height = 30; _status.ForeColor = Color.Gray;
            _status.TextAlign = ContentAlignment.MiddleLeft; _status.Text = Hint;
            bottom.Controls.Add(buttons);
            bottom.Controls.Add(_status);
            Controls.Add(bottom);

            // top: search
            var top = new Panel { Dock = DockStyle.Top, Height = 40, BackColor = Bg, Padding = new Padding(10, 8, 10, 4) };
            _search.Dock = DockStyle.Fill; _search.BackColor = Bg2; _search.ForeColor = Fg; _search.BorderStyle = BorderStyle.FixedSingle;
            _search.TextChanged += (s, e) => Fill();
            top.Controls.Add(_search);
            top.Controls.Add(new Label { Dock = DockStyle.Left, Width = 60, Text = "Search", ForeColor = Color.Gray, TextAlign = ContentAlignment.MiddleLeft });
            Controls.Add(top);

            CancelButton = close;          // Esc closes (while listening, Esc cancels the capture instead)
            Fill();
        }

        private Button Btn(string text, int w, EventHandler click)
        {
            var b = new Button
            {
                Text = text,
                Width = w,
                Height = 30,
                FlatStyle = FlatStyle.Flat,
                BackColor = Bg2,
                ForeColor = Fg,
                Margin = new Padding(0, 0, 8, 0),
            };
            b.FlatAppearance.BorderColor = Color.FromArgb(0x3A, 0x3A, 0x40);
            b.Click += click;
            return b;
        }

        // ---------------- list ----------------
        private KeyAction? Selected => _list.SelectedItems.Count > 0 ? _list.SelectedItems[0].Tag as KeyAction : null;

        private void Fill(string? keepId = null)
        {
            keepId ??= Selected?.Id;
            string filter = _search.Text.Trim();
            _list.BeginUpdate();
            _list.Items.Clear();
            _list.Groups.Clear();
            var groups = new System.Collections.Generic.Dictionary<string, ListViewGroup>();

            foreach (string cat in GhostKeyBinds.Categories)
                foreach (KeyAction a in GhostKeyBinds.All)
                {
                    if (a.Category != cat) continue;
                    string cur = GhostKeyBinds.Text(a.Id);
                    if (filter.Length > 0 &&
                        (a.Name + " " + a.Category + " " + cur).IndexOf(filter, StringComparison.OrdinalIgnoreCase) < 0) continue;

                    if (!groups.TryGetValue(cat, out ListViewGroup? g))
                    {
                        g = new ListViewGroup(cat);
                        groups[cat] = g;
                        _list.Groups.Add(g);
                    }
                    bool changed = GhostKeyBinds.Get(a.Id) != a.Default;
                    var item = new ListViewItem(a.Name, g) { Tag = a, UseItemStyleForSubItems = false, ForeColor = Fg };
                    var key = item.SubItems.Add(cur.Length > 0 ? cur : "(unbound)");
                    key.ForeColor = cur.Length == 0 ? Color.Gray : (changed ? Accent : Fg);
                    var def = item.SubItems.Add(a.Default == Keys.None ? "(none)" : GhostKeyBinds.Format(a.Default));
                    def.ForeColor = Color.Gray;
                    _list.Items.Add(item);
                    if (a.Id == keepId) { item.Selected = true; item.EnsureVisible(); }
                }
            _list.EndUpdate();
        }

        // ---------------- capture ----------------
        private void BeginListen()
        {
            KeyAction? a = Selected;
            if (a == null) return;
            _listening = a;
            _status.ForeColor = Accent;
            _status.Text = $"Press the new key for \"{a.Name}\"...   (Esc cancels)";
        }

        private void EndListen(string text, bool warn = false)
        {
            _listening = null;
            _status.ForeColor = warn ? Warn : Color.Gray;
            _status.Text = text;
        }

        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            if (_listening == null) return base.ProcessCmdKey(ref msg, keyData);

            Keys code = keyData & Keys.KeyCode;
            if (GhostKeyBinds.IsModifierOnly(code)) return true;                       // wait for the real key
            if (code == Keys.Escape && (keyData & Keys.Modifiers) == 0) { EndListen(Hint); return true; }

            KeyAction a = _listening;
            Keys chord = GhostKeyBinds.Normalize(keyData);
            string? err = GhostKeyBinds.Validate(a, chord);
            if (err != null) { _status.ForeColor = Warn; _status.Text = err + "   (press another key, or Esc)"; return true; }

            _listening = null;
            Assign(a, chord);
            return true;
        }

        // ---------------- assign / clear / reset ----------------
        private void Assign(KeyAction a, Keys chord)
        {
            if (chord != Keys.None)
            {
                KeyAction? other = GhostKeyBinds.Find(chord, a.Context);
                if (other != null && other.Id != a.Id)
                {
                    var r = MessageBox.Show(this,
                        $"{GhostKeyBinds.Format(chord)} is already used by \"{other.Category} > {other.Name}\".\n\n" +
                        $"Give it to \"{a.Name}\" instead? ({other.Name} will become unbound.)",
                        "Key already in use", MessageBoxButtons.YesNo, MessageBoxIcon.Question);
                    if (r != DialogResult.Yes) { EndListen(Hint); return; }
                    GhostKeyBinds.Set(other.Id, Keys.None);
                }
            }
            GhostKeyBinds.Set(a.Id, chord);
            Fill(a.Id);
            EndListen(chord == Keys.None ? $"\"{a.Name}\" is now unbound." : $"\"{a.Name}\" = {GhostKeyBinds.Format(chord)}");
        }

        private void ClearSelected()
        {
            KeyAction? a = Selected;
            if (a != null) Assign(a, Keys.None);
        }

        private void ResetSelected()
        {
            KeyAction? a = Selected;
            if (a != null) Assign(a, a.Default);
        }

        private void ResetAll()
        {
            if (MessageBox.Show(this, "Reset every editor key bind to its default?", "Reset All",
                    MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
            GhostKeyBinds.ResetAll();
            Fill();
            EndListen("All editor key binds were reset.");
        }
    }
}