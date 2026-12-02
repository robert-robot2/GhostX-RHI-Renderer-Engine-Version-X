// GhostGameKeyBinds.cs — Phase 2: the project's default game keys (Content/Input/GameControls.cfg) + the editor dialog
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace GhostShell
{
    internal sealed class GameKeyAction
    {
        public string Id = "", Category = "", Name = "", Note = "";   // Id = the name used in the file (the game reads these)
        public int Default;                                           // Windows virtual-key code
    }

    internal static class GhostGameKeyBinds
    {
        public const int VkLButton = 0x01, VkShift = 0x10, VkControl = 0x11, VkMenu = 0x12;

        public static readonly string[] Categories = { "Movement", "Combat", "Camera", "Interaction", "System" };

        private static GameKeyAction A(string id, string cat, string name, int def, string note) =>
            new GameKeyAction { Id = id, Category = cat, Name = name, Default = def, Note = note };

        // SAME IDS as kName[] in Bindings.cpp
        public static readonly GameKeyAction[] All =
        {
            A("Left",     "Movement",    "Move Left",              'A',        "Arrow Left always works too"),
            A("Right",    "Movement",    "Move Right",             'D',        "Arrow Right always works too"),
            A("Forward",  "Movement",    "Move Forward",           'W',        ""),
            A("Back",     "Movement",    "Move Back / Crouch",     'S',        "Also moves down in menus"),
            A("Sprint",   "Movement",    "Sprint / Hold Shell",    VkShift,    "Hold to run; hold near a shell to grab it"),
            A("Jump",     "Movement",    "Jump",                   0x20,       ""),
            A("Attack",   "Combat",      "Attack / Fireball",      VkLButton,  "Left Mouse by default"),
            A("CamLeft",  "Camera",      "Camera Left",            'Q',        "Non-orbit camera"),
            A("CamRight", "Camera",      "Camera Right",           'E',        "Non-orbit camera"),
            A("CamReset", "Camera",      "Camera Reset",           'Z',        "Swings the camera behind the player"),
            A("Interact", "Interaction", "Interact / Enter Pipe",  'F',        "Portals set to Press F"),
            A("Pause",    "System",      "Pause / Options",        0x79,       "Opens the in-game options menu"),
        };

        private static readonly Dictionary<string, GameKeyAction> ById = All.ToDictionary(a => a.Id);
        private static readonly Dictionary<string, int> Cur = new();
        public static event Action? Changed;

        public static string? FilePath
        {
            get { string? c = GhostProject.ContentDir; return c == null ? null : Path.Combine(c, "Input", "GameControls.cfg"); }
        }

        static GhostGameKeyBinds()
        {
            GhostProject.Changed += Reload;
            Reload();
        }

        public static int Get(string id) => Cur.TryGetValue(id, out int v) ? v : ById[id].Default;

        public static void Reload()
        {
            foreach (GameKeyAction a in All) Cur[a.Id] = a.Default;
            string? p = FilePath;
            try
            {
                if (p != null && File.Exists(p))
                    foreach (string raw in File.ReadAllLines(p))
                    {
                        int eq = raw.IndexOf('=');
                        if (eq <= 0 || raw.TrimStart().StartsWith("#")) continue;
                        string name = raw.Substring(0, eq).Trim();
                        if (ById.ContainsKey(name) && int.TryParse(raw.Substring(eq + 1).Trim(), out int vk) && Validate(vk) == null)
                            Cur[name] = vk;
                    }
            }
            catch { /* unreadable file: defaults */ }
            Changed?.Invoke();
        }

        private static void Save()
        {
            string? p = FilePath;
            if (p == null) return;
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(p)!);
                var sb = new StringBuilder();
                sb.AppendLine("# GhostX game controls: the project's default keys (Windows virtual-key codes).");
                sb.AppendLine("# Edit them in the editor: Settings > Key Binds > Game Controls...");
                foreach (GameKeyAction a in All) sb.AppendLine($"{a.Id}={Get(a.Id)}");
                File.WriteAllText(p, sb.ToString());
            }
            catch (Exception ex) { MessageBox.Show(ex.Message, "Could not save the game controls", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        }

        // the action (other than exceptId) that currently has this key
        public static GameKeyAction? Using(int vk, string exceptId) =>
            All.FirstOrDefault(a => a.Id != exceptId && Get(a.Id) == vk);

        // gives vk to id; if another action had it, that one gets id's old key (same swap as the in-game Options screen)
        public static GameKeyAction? Assign(string id, int vk)
        {
            GameKeyAction? other = Using(vk, id);
            if (other != null) Cur[other.Id] = Get(id);
            Cur[id] = vk;
            Save();
            Changed?.Invoke();
            return other;
        }

        public static void ResetAll()
        {
            foreach (GameKeyAction a in All) Cur[a.Id] = a.Default;
            Save();
            Changed?.Invoke();
        }

        // null = fine
        public static string? Validate(int vk)
        {
            if (vk == VkLButton) return null;
            if (vk == 0x1B) return "Esc is reserved (it closes menus).";
            if (vk == 0x08) return "Backspace is reserved (menu Back).";
            if (vk >= 0x25 && vk <= 0x28) return "The arrow keys are reserved (they always move, aim and crouch).";
            if (vk == 0x7A) return "F11 is reserved (fullscreen).";
            if (vk >= 0x5B && vk <= 0x5D) return "Windows / menu keys can't be used.";
            if (vk < 8 || vk > 254) return "That key can't be used.";
            return null;
        }

        public static string VkName(int vk)
        {
            switch (vk)
            {
                case VkLButton: return "Left Mouse";
                case VkShift: return "Shift";
                case VkControl: return "Ctrl";
                case VkMenu: return "Alt";
                case 0x20: return "Space";
                case 0x0D: return "Enter";
                case 0x09: return "Tab";
                case 0xDB: return "[";
                case 0xDD: return "]";
                case 0xBA: return ";";
                case 0xDE: return "'";
                case 0xBC: return ",";
                case 0xBE: return ".";
                case 0xBF: return "/";
                case 0xDC: return "\\";
                case 0xC0: return "`";
                case 0xBD: return "-";
                case 0xBB: return "=";
            }
            if (vk >= 0x30 && vk <= 0x39) return ((char)vk).ToString();
            if (vk >= 0x41 && vk <= 0x5A) return ((char)vk).ToString();
            if (vk >= 0x60 && vk <= 0x69) return "Num " + (vk - 0x60);
            return ((Keys)vk).ToString();
        }
    }

    // ============================================================
    //  The dialog
    // ============================================================
    internal sealed class GhostGameKeyDialog : Form
    {
        private static readonly Color Bg = Color.FromArgb(0x25, 0x25, 0x28);
        private static readonly Color Bg2 = Color.FromArgb(0x1E, 0x1E, 0x1E);
        private static readonly Color Fg = Color.FromArgb(0xF2, 0xF2, 0xF2);
        private static readonly Color Accent = Color.FromArgb(0xFF, 0xC8, 0x6E);
        private static readonly Color Warn = Color.FromArgb(0xFF, 0x7A, 0x6E);
        private const string Hint = "Double-click an action (or select it and press Enter), then press the new key. Shift, Ctrl and Alt can be bound on their own.";

        private readonly ListView _list = new();
        private readonly Label _status = new();
        private GameKeyAction? _listening;

        public static void Open(IWin32Window owner)
        {
            if (!GhostProject.IsOpen)
            {
                MessageBox.Show(owner, "Open a project first: the default game keys are saved inside it (Content/Input/GameControls.cfg).",
                    "Game Controls", MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }
            GhostGameKeyBinds.Reload();
            using var d = new GhostGameKeyDialog();
            d.ShowDialog(owner);
        }

        public GhostGameKeyDialog()
        {
            Text = "Game Controls Key Binds";
            StartPosition = FormStartPosition.CenterParent;
            ShowInTaskbar = false; MinimizeBox = false;
            ClientSize = new Size(760, 600);
            MinimumSize = new Size(620, 420);
            BackColor = Bg; ForeColor = Fg;

            _list.Dock = DockStyle.Fill;
            _list.View = View.Details; _list.FullRowSelect = true; _list.HideSelection = false;
            _list.MultiSelect = false; _list.ShowGroups = true; _list.BorderStyle = BorderStyle.None;
            _list.BackColor = Bg2; _list.ForeColor = Fg; _list.Font = new Font("Segoe UI", 10f);
            _list.Columns.Add("Action", 220);
            _list.Columns.Add("Key", 120);
            _list.Columns.Add("Default", 100);
            _list.Columns.Add("Notes", 290);
            _list.DoubleClick += (s, e) => BeginListen();
            _list.KeyDown += (s, e) => { if (e.KeyCode == Keys.Enter) { BeginListen(); e.Handled = e.SuppressKeyPress = true; } };
            Controls.Add(_list);

            var bottom = new Panel { Dock = DockStyle.Bottom, Height = 96, BackColor = Bg, Padding = new Padding(10, 6, 10, 8) };
            var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.LeftToRight, WrapContents = true, BackColor = Bg };
            var close = Btn("Close", 80, (s, e) => Close());
            buttons.Controls.Add(Btn("Set Key...", 100, (s, e) => BeginListen()));
            buttons.Controls.Add(Btn("Left Mouse", 100, (s, e) => { if (Selected is GameKeyAction a) AssignWithPrompt(a, GhostGameKeyBinds.VkLButton); }));
            buttons.Controls.Add(Btn("Reset", 70, (s, e) => { if (Selected is GameKeyAction a) AssignWithPrompt(a, a.Default); }));
            buttons.Controls.Add(Btn("Reset All", 90, (s, e) => ResetAll()));
            buttons.Controls.Add(Btn("Clear My Saved Keys", 160, (s, e) => ClearPlayerFile()));
            buttons.Controls.Add(close);
            _status.Dock = DockStyle.Top; _status.Height = 34; _status.ForeColor = Color.Gray;
            _status.TextAlign = ContentAlignment.MiddleLeft; _status.Text = Hint;
            bottom.Controls.Add(buttons);
            bottom.Controls.Add(_status);
            Controls.Add(bottom);

            var top = new Label
            {
                Dock = DockStyle.Top,
                Height = 52,
                ForeColor = Color.Gray,
                Padding = new Padding(10, 6, 10, 0),
                Text = "The project's DEFAULT keys. Players can still change theirs on the game's Options screen.\n" +
                       "Saved in Content/Input/GameControls.cfg. Changes apply the next time you press Play.",
            };
            Controls.Add(top);

            CancelButton = close;
            Fill();
        }

        private Button Btn(string text, int w, EventHandler click)
        {
            var b = new Button { Text = text, Width = w, Height = 30, FlatStyle = FlatStyle.Flat, BackColor = Bg2, ForeColor = Fg, Margin = new Padding(0, 0, 8, 4) };
            b.FlatAppearance.BorderColor = Color.FromArgb(0x3A, 0x3A, 0x40);
            b.Click += click;
            return b;
        }

        private GameKeyAction? Selected => _list.SelectedItems.Count > 0 ? _list.SelectedItems[0].Tag as GameKeyAction : null;

        private void Fill(string? keepId = null)
        {
            keepId ??= Selected?.Id;
            _list.BeginUpdate();
            _list.Items.Clear();
            _list.Groups.Clear();
            foreach (string cat in GhostGameKeyBinds.Categories)
            {
                var g = new ListViewGroup(cat);
                _list.Groups.Add(g);
                foreach (GameKeyAction a in GhostGameKeyBinds.All.Where(x => x.Category == cat))
                {
                    int cur = GhostGameKeyBinds.Get(a.Id);
                    var item = new ListViewItem(a.Name, g) { Tag = a, UseItemStyleForSubItems = false, ForeColor = Fg };
                    var key = item.SubItems.Add(GhostGameKeyBinds.VkName(cur));
                    key.ForeColor = cur != a.Default ? Accent : Fg;
                    item.SubItems.Add(GhostGameKeyBinds.VkName(a.Default)).ForeColor = Color.Gray;
                    item.SubItems.Add(a.Note).ForeColor = Color.Gray;
                    _list.Items.Add(item);
                    if (a.Id == keepId) { item.Selected = true; item.EnsureVisible(); }
                }
            }
            _list.EndUpdate();
        }

        // ---------------- capture ----------------
        private void BeginListen()
        {
            if (Selected is not GameKeyAction a) return;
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

        private static int ToVk(Keys code) => code switch
        {
            Keys.LShiftKey or Keys.RShiftKey or Keys.ShiftKey => GhostGameKeyBinds.VkShift,
            Keys.LControlKey or Keys.RControlKey or Keys.ControlKey => GhostGameKeyBinds.VkControl,
            Keys.LMenu or Keys.RMenu or Keys.Menu => GhostGameKeyBinds.VkMenu,
            _ => (int)code,
        };

        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            if (_listening == null) return base.ProcessCmdKey(ref msg, keyData);

            Keys code = keyData & Keys.KeyCode;
            if (code == Keys.Escape) { EndListen(Hint); return true; }

            GameKeyAction a = _listening;
            int vk = ToVk(code);
            string? err = GhostGameKeyBinds.Validate(vk);
            if (err != null) { _status.ForeColor = Warn; _status.Text = err + "   (press another key, or Esc)"; return true; }

            _listening = null;
            AssignWithPrompt(a, vk);
            return true;
        }

        private void AssignWithPrompt(GameKeyAction a, int vk)
        {
            string? err = GhostGameKeyBinds.Validate(vk);
            if (err != null) { EndListen(err, true); return; }
            if (GhostGameKeyBinds.Get(a.Id) == vk) { EndListen(Hint); return; }

            GameKeyAction? other = GhostGameKeyBinds.Using(vk, a.Id);
            if (other != null)
            {
                string mine = GhostGameKeyBinds.VkName(GhostGameKeyBinds.Get(a.Id));
                var r = MessageBox.Show(this,
                    $"{GhostGameKeyBinds.VkName(vk)} is already used by \"{other.Name}\".\n\n" +
                    $"Swap? \"{other.Name}\" will get {mine} and \"{a.Name}\" will get {GhostGameKeyBinds.VkName(vk)}.",
                    "Key already in use", MessageBoxButtons.YesNo, MessageBoxIcon.Question);
                if (r != DialogResult.Yes) { EndListen(Hint); return; }
            }
            GhostGameKeyBinds.Assign(a.Id, vk);
            Fill(a.Id);
            EndListen($"\"{a.Name}\" = {GhostGameKeyBinds.VkName(vk)}.  Saved: applies the next time you press Play.");
        }

        private void ResetAll()
        {
            if (MessageBox.Show(this, "Reset every game key to the built-in defaults?", "Reset All",
                    MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
            GhostGameKeyBinds.ResetAll();
            Fill();
            EndListen("All game keys were reset.");
        }

        // The keys a player picks on the game's Options screen are saved per PC and override these defaults while testing
        private void ClearPlayerFile()
        {
            string p = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "AdventuresOfCube", "keybinds.txt");
            if (!File.Exists(p)) { EndListen("This PC has no saved in-game key changes."); return; }
            if (MessageBox.Show(this,
                    "Delete this PC's saved in-game key changes (made on the game's Options screen)?\nThen the defaults above apply when you test.",
                    "Clear My Saved Keys", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
            try { File.Delete(p); EndListen("Saved in-game key changes deleted."); }
            catch (Exception ex) { EndListen(ex.Message, true); }
        }
    }
}