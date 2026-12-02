// GhostContentBrowser.cs — bottom panel: texture thumbnails, Explorer drop, drag-onto-object
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;
using System.Diagnostics;
using VbFs = Microsoft.VisualBasic.FileIO.FileSystem;
using VbUI = Microsoft.VisualBasic.FileIO.UIOption;
using VbRecycle = Microsoft.VisualBasic.FileIO.RecycleOption;

namespace GhostShell
{
    internal class GhostContentBrowser : Panel
    {
        private static readonly Color Bg = Color.FromArgb(0x25, 0x25, 0x28);
        private static readonly Color Bg2 = Color.FromArgb(0x1E, 0x1E, 0x1E);
        private static readonly Color Fg = Color.FromArgb(0xF2, 0xF2, 0xF2);
        private static readonly Color SelColor = Color.FromArgb(0x5A, 0x42, 0x1E);

        private readonly FlowLayoutPanel _flow;
        private readonly ToolTip _tip = new();
        private readonly Dictionary<string, Panel> _tiles = new();
        private string _selectedKey = "";
        private string _pressKey = "";
        private string? _folder;                  // current folder in project mode (null = no project)
        private Label _hint = null!;
        private Button _up = null!;
        private FileSystemWatcher? _watch;
        private bool _rebuildQueued, _inDrag, _pending;
        private static readonly Dictionary<string, Bitmap> ThumbCache = new(StringComparer.OrdinalIgnoreCase);
        private static Bitmap? _folderIcon, _sceneIcon, _blankIcon, _uiIcon, _animIcon, _modelIcon, _audioIcon;
        private Point _pressPoint;
        private List<Entry> _entries = new();

        public event Action<int>? ApplyRequested;
        public event Action<string>? OpenSceneRequested;
        public event Action<string>? OpenUIRequested;
        public event Action<string>? OpenAnimRequested;
        public event Action<int>? AddModelRequested;           // double-click on a model tile
        public event Action<string[]>? ModelFilesDropped;      // model files dragged in from Explorer


        public GhostContentBrowser()
        {
            BackColor = Bg;
            SetStyle(ControlStyles.Selectable, true);     // so the Delete key reaches the browser
            TabStop = true;

            var bar = new Panel { Dock = DockStyle.Top, Height = 30, BackColor = Bg };
            _hint = new Label
            {
                Dock = DockStyle.Fill,
                ForeColor = Color.Gray,
                TextAlign = ContentAlignment.MiddleLeft,
                AutoEllipsis = true,
                Padding = new Padding(8, 0, 0, 0),
                Text = "Drop image files here (PNG, JPG, BMP)  -  drag a tile onto an object to texture it (Shift = one face)  -  double-click applies to the selection",
            };
            var import = new Button
            {
                Dock = DockStyle.Left,
                Width = 100,
                Text = "Import...",
                FlatStyle = FlatStyle.Flat,
                ForeColor = Fg,
                BackColor = Bg2,
            };
            import.FlatAppearance.BorderColor = Color.FromArgb(0x3A, 0x3A, 0x40);
            import.Click += (s, e) => ImportDialog();
            bar.Controls.Add(_hint);       // Fill first, then Left
            bar.Controls.Add(import);
            _up = new Button
            {
                Dock = DockStyle.Left,
                Width = 56,
                Text = "Up",
                FlatStyle = FlatStyle.Flat,
                ForeColor = Fg,
                BackColor = Bg2,
                Visible = false,
            };
            _up.FlatAppearance.BorderColor = Color.FromArgb(0x3A, 0x3A, 0x40);
            _up.Click += (s, e) => GoUp();
            bar.Controls.Add(_up);
            _flow = new FlowLayoutPanel
            {
                Dock = DockStyle.Fill,
                AutoScroll = true,
                BackColor = Bg2,
                Padding = new Padding(6),
            };

            Controls.Add(_flow);          // Fill first, then Top
            Controls.Add(bar);

            foreach (Control c in new Control[] { this, bar, _hint, import, _flow })
                WireFileDrop(c);

            GhostAssets.Changed += QueueRebuild;
            GhostProject.Changed += OnProjectChanged;
            Disposed += (s, e) =>
            {
                GhostAssets.Changed -= QueueRebuild;
                GhostProject.Changed -= OnProjectChanged;
                _watch?.Dispose();
            };
            OnProjectChanged();
        }

        // -------------------------------------------------------
        //  Import
        // -------------------------------------------------------
        private void ImportDialog()
        {
            using var dlg = new OpenFileDialog
            {
                Title = "Import Textures",
                Filter = "Images and models|*.png;*.jpg;*.jpeg;*.bmp;*.fbx;*.obj;*.gltf;*.glb;*.dae;*.3ds;*.stl;*.ply;*.wav;*.mp3;*.flac|All files (*.*)|*.*",
                Multiselect = true,
            };
            if (dlg.ShowDialog(FindForm()) == DialogResult.OK) ImportFiles(dlg.FileNames);
        }

        public void ImportFiles(IEnumerable<string> files)
        {
            var all = files.ToList();
            var failed = new List<string>();
            foreach (string f in all)
            {
                if (!GhostAssets.IsImage(f)) continue;
                try
                {
                    string local = GhostProject.EnsureInContent(f, _folder);   // copied into Content/ when a project is open
                    if (GhostAssets.ImportOrGet(local) < 0)
                        failed.Add($"{Path.GetFileName(f)}: the engine refused it (texture limit reached?)");
                }
                catch (Exception ex) { failed.Add($"{Path.GetFileName(f)}: {ex.Message}"); }
            }
            if (all.Any(IsAudioFile))
            {
                if (GhostProject.ContentDir == null) failed.Add("Open a project first: audio files are copied into Content/Audio.");
                else
                    foreach (string f in all.Where(IsAudioFile))
                    {
                        try
                        {
                            string audioDir = Path.Combine(GhostProject.ContentDir, "Audio");
                            Directory.CreateDirectory(audioDir);
                            GhostProject.EnsureInContent(f, audioDir);
                        }
                        catch (Exception ex) { failed.Add($"{Path.GetFileName(f)}: {ex.Message}"); }
                    }
            }
            if (failed.Count > 0)
                MessageBox.Show(string.Join("\n", failed), "Import failed", MessageBoxButtons.OK, MessageBoxIcon.Warning);

            string[] models = all.Where(GhostModels.IsModelFile).ToArray();
            if (models.Length > 0)                                             // after the drop finishes, so Explorer isn't held up by the dialog
                BeginInvoke(new Action(() => ModelFilesDropped?.Invoke(models)));
        }
        private void ReimportTile(Entry e, bool ask)
        {
            int mid = GhostModels.LoadFile(e.Path!);
            if (mid >= 0) BeginInvoke(new Action(() => GhostModels.Reimport(FindForm()!, mid, ask)));
        }
        // -------------------------------------------------------
        //  Explorer drop (files)
        // -------------------------------------------------------
        private void WireFileDrop(Control c)
        {
            c.AllowDrop = true;
            c.DragEnter += OnFileDrag;
            c.DragOver += OnFileDrag;
            c.DragDrop += OnFileDrop;
        }

        private static bool HasImageFiles(DragEventArgs e)
       => e.Data?.GetData(DataFormats.FileDrop) is string[] f &&
              f.Any(x => GhostAssets.IsImage(x) || GhostModels.IsModelFile(x) || IsAudioFile(x));

        private void OnFileDrag(object? sender, DragEventArgs e)
            => e.Effect = HasImageFiles(e) ? DragDropEffects.Copy : DragDropEffects.None;

        private void OnFileDrop(object? sender, DragEventArgs e)
        {
            if (e.Data?.GetData(DataFormats.FileDrop) is string[] files) ImportFiles(files);
        }

        // -------------------------------------------------------
        //  Tiles
        // -------------------------------------------------------


        // -------------------------------------------------------
        //  Tiles
        // -------------------------------------------------------
        private sealed class Entry
        {
            public string Key = "", Label = "", Tip = "";
            public Bitmap Thumb = null!;
            public int TexId = -1;          // built-in or already-loaded texture
            public string? Path;            // file or folder on disk
            public bool IsFolder, IsScene, IsUI, IsAnim, IsModel, IsAudio;
        }

        // Rebuilding while a tile is being clicked or dragged would dispose that tile, so it's deferred
        private void QueueRebuild()
        {
            if (!IsHandleCreated) { Rebuild(); return; }
            if (_rebuildQueued) return;
            _rebuildQueued = true;
            try
            {
                BeginInvoke(new Action(() =>
                {
                    _rebuildQueued = false;
                    if (_inDrag) { _pending = true; return; }
                    Rebuild();
                }));
            }
            catch { _rebuildQueued = false; }
        }

        private void OnProjectChanged()
        {
            _watch?.Dispose();
            _watch = null;
            _folder = GhostProject.ContentDir;

            if (_folder != null && Directory.Exists(_folder))
            {
                _watch = new FileSystemWatcher(_folder)
                {
                    IncludeSubdirectories = true,
                    NotifyFilter = NotifyFilters.FileName | NotifyFilters.DirectoryName,
                    EnableRaisingEvents = true,
                };
                FileSystemEventHandler h = (s, e) => QueueRebuild();
                _watch.Created += h;
                _watch.Deleted += h;
                _watch.Renamed += (s, e) => QueueRebuild();
            }
            Rebuild();
        }

        private bool AtRoot()
        {
            string? root = GhostProject.ContentDir;
            return _folder == null || root == null || string.Equals(
                Path.TrimEndingDirectorySeparator(_folder), Path.TrimEndingDirectorySeparator(root),
                StringComparison.OrdinalIgnoreCase);
        }

        private void GoUp()
        {
            if (_folder == null) return;
            string? parent = Path.GetDirectoryName(Path.TrimEndingDirectorySeparator(_folder));
            string? root = GhostProject.ContentDir;
            _folder = (parent != null && root != null &&
                       parent.Length >= Path.TrimEndingDirectorySeparator(root).Length) ? parent : root;
            Rebuild();
        }

        private static Entry FromAsset(TextureAsset a) => new Entry
        {
            Key = "t:" + a.Id,
            Label = a.Name,
            Tip = a.Path ?? $"{a.Name} (built-in)",
            Thumb = a.Thumb,
            TexId = a.Id,
        };

        private void Rebuild()
        {
            string? root = GhostProject.ContentDir;
            if (_folder != null && !Directory.Exists(_folder)) _folder = root;

            var entries = new List<Entry>();
            bool atRoot = AtRoot();

            if (_folder == null)
            {
                foreach (TextureAsset a in GhostAssets.All) entries.Add(FromAsset(a));       // no project: every loaded texture
            }
            else
            {
                if (atRoot)
                    foreach (TextureAsset a in GhostAssets.All.Where(x => x.Id <= 2)) entries.Add(FromAsset(a));   // built-ins

                try
                {
                    foreach (string d in Directory.GetDirectories(_folder).OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
                        entries.Add(new Entry
                        {
                            Key = "d:" + d,
                            Label = Path.GetFileName(d),
                            Tip = d,
                            Thumb = FolderIcon(),
                            Path = d,
                            IsFolder = true
                        });

                    foreach (string f in Directory.GetFiles(_folder).OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
                    {
                        if (GhostAssets.IsImage(f))
                            entries.Add(new Entry
                            {
                                Key = "f:" + f,
                                Label = Path.GetFileName(f),
                                Tip = f,
                                Thumb = ThumbFor(f),
                                Path = f
                            });
                        else if (f.EndsWith(".ghostscene", StringComparison.OrdinalIgnoreCase))
                            entries.Add(new Entry
                            {
                                Key = "f:" + f,
                                Label = Path.GetFileNameWithoutExtension(f),
                                Tip = f,
                                Thumb = SceneIcon(),
                                Path = f,
                                IsScene = true
                            });
                        else if (f.EndsWith(".ghostui", StringComparison.OrdinalIgnoreCase))
                            entries.Add(new Entry
                            {
                                Key = "f:" + f,
                                Label = Path.GetFileNameWithoutExtension(f),
                                Tip = f,
                                Thumb = UiIcon(),
                                Path = f,
                                IsUI = true
                            });
                        else if (f.EndsWith(".ghostanim", StringComparison.OrdinalIgnoreCase))
                            entries.Add(new Entry
                            {
                                Key = "f:" + f,
                                Label = Path.GetFileNameWithoutExtension(f),
                                Tip = f,
                                Thumb = AnimIcon(),
                                Path = f,
                                IsAnim = true
                            });
                        else if (f.EndsWith(GhostModels.MeshExt, StringComparison.OrdinalIgnoreCase))
                            entries.Add(new Entry
                            {
                                Key = "f:" + f,
                                Label = Path.GetFileNameWithoutExtension(f),
                                Tip = f,
                                Thumb = ModelIcon(),
                                Path = f,
                                IsModel = true
                            });
                        else if (IsAudioFile(f))
                            entries.Add(new Entry
                            {
                                Key = "f:" + f,
                                Label = Path.GetFileName(f),
                                Tip = f,
                                Thumb = AudioIcon(),
                                Path = f,
                                IsAudio = true
                            });
                    }
                }
                catch { /* folder vanished or is unreadable: show what we have */ }

                string rel = Path.GetRelativePath(root ?? _folder, _folder);
                rel = rel == "." ? "" : "/" + rel.Replace('\\', '/');
                _hint.Text = "Content" + rel + "   -   drop images or 3D models here to import   -   double-click a scene to open it   -   drag a tile onto an object (Shift = one face)";
            }
            _up.Visible = _folder != null && !atRoot;
            _entries = entries;
            _flow.SuspendLayout();
            var old = _flow.Controls.Cast<Control>().ToArray();
            _flow.Controls.Clear();
            foreach (Control c in old) c.Dispose();
            _tiles.Clear();

            foreach (Entry e in entries)
            {
                Panel tile = MakeTile(e);
                _flow.Controls.Add(tile);
                _tiles[e.Key] = tile;
            }
            _flow.ResumeLayout();
            Highlight();
        }

        private void Highlight()
        {
            foreach (var kv in _tiles)
                kv.Value.BackColor = (kv.Key == _selectedKey) ? SelColor : Bg;
        }

        // Built-in / loaded textures already have an id; a file on disk is imported the first time it's used
        private static int ResolveTexture(Entry e)
        {
            if (e.TexId >= 0) return e.TexId;
            try
            {
                int id = GhostAssets.ImportOrGet(e.Path!);
                if (id < 0)
                    MessageBox.Show("The engine could not create the texture (too large, or the texture limit was reached).",
                        "Import failed", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return id;
            }
            catch (Exception ex)
            {
                MessageBox.Show(ex.Message, "Import failed", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return -1;
            }
        }

        private Panel MakeTile(Entry e)
        {
            var tile = new Panel { Width = 108, Height = 130, Margin = new Padding(4), BackColor = Bg, Cursor = Cursors.Hand };
            var pic = new PictureBox
            {
                Image = e.Thumb,
                SizeMode = PictureBoxSizeMode.Zoom,
                Location = new Point(6, 6),
                Size = new Size(96, 96),
                BackColor = Color.Black,
            };
            var lbl = new Label
            {
                Text = e.Label,
                AutoEllipsis = true,
                Location = new Point(2, 106),
                Size = new Size(104, 20),
                TextAlign = ContentAlignment.MiddleCenter,
                ForeColor = Fg,
            };
            tile.Controls.Add(pic);
            tile.Controls.Add(lbl);
            ContextMenuStrip ctx = BuildTileMenu(e);
            tile.Disposed += (s, ev) => ctx.Dispose();
            foreach (Control c in new Control[] { tile, pic, lbl })
            {
                c.ContextMenuStrip = ctx;
                _tip.SetToolTip(c, e.Tip);
                WireFileDrop(c);                                   // dropping files on a tile still imports them

                c.MouseDown += (s, ev) =>
                {
                    Focus();                                               // keyboard focus for the Delete key
                    if (ev.Button == MouseButtons.Right) { _selectedKey = e.Key; Highlight(); return; }
                    if (ev.Button != MouseButtons.Left) return;
                    _pressKey = e.Key;
                    _pressPoint = Control.MousePosition;
                    _selectedKey = e.Key;
                    Highlight();
                };
                c.MouseMove += (s, ev) =>
                {
                    if (ev.Button != MouseButtons.Left || _pressKey != e.Key || e.IsFolder || e.IsScene || e.IsUI || e.IsAnim || e.IsAudio) return;
                    Size d = SystemInformation.DragSize;
                    Point p = Control.MousePosition;
                    if (Math.Abs(p.X - _pressPoint.X) < d.Width && Math.Abs(p.Y - _pressPoint.Y) < d.Height) return;
                    _pressKey = "";

                    string payload;
                    if (e.IsModel)
                    {
                        int mid = GhostModels.LoadFile(e.Path!);
                        if (mid < 0) return;
                        payload = $"ghost:obj:{mid}";                      // a model drops like a primitive
                    }
                    else
                    {
                        int id = ResolveTexture(e);
                        if (id < 0) return;
                        payload = $"ghost:tex:{id}";
                    }

                    _inDrag = true;
                    try { DoDragDrop(payload, DragDropEffects.Copy); }
                    finally
                    {
                        _inDrag = false;
                        if (_pending) { _pending = false; QueueRebuild(); }
                    }

                };
                c.DoubleClick += (s, ev) =>
                {
                    if (e.IsFolder)
                        BeginInvoke(new Action(() => { _folder = e.Path; Rebuild(); }));
                    else if (e.IsScene)
                        BeginInvoke(new Action(() => OpenSceneRequested?.Invoke(e.Path!)));
                    else if (e.IsUI)
                        BeginInvoke(new Action(() => OpenUIRequested?.Invoke(e.Path!)));
                    else if (e.IsAnim)
                        BeginInvoke(new Action(() => OpenAnimRequested?.Invoke(e.Path!)));
                    else if (e.IsAudio)
                        GhostEngine.GhostEngine_PreviewFile(e.Path!);
                    else if (e.IsModel)
                    {
                        int mid = GhostModels.LoadFile(e.Path!);
                        if (mid >= 0) BeginInvoke(new Action(() => AddModelRequested?.Invoke(mid)));
                    }
                    else
                    {
                        int id = ResolveTexture(e);
                        if (id >= 0) ApplyRequested?.Invoke(id);
                    }
                };
            }
            return tile;
        }
        // ---------------- right-click menu + delete ----------------
        private ContextMenuStrip BuildTileMenu(Entry e)
        {
            var m = new ContextMenuStrip { BackColor = Bg2, ForeColor = Fg, ShowImageMargin = false };
            if (e.IsFolder || e.IsScene || e.IsUI || e.IsAnim) m.Items.Add("Open", null, (s, ev) => OpenEntry(e));
            if (e.IsModel)
            {
                m.Items.Add("Re-import from source", null, (s, ev) => ReimportTile(e, false));
                m.Items.Add("Re-import with settings...", null, (s, ev) => ReimportTile(e, true));
            }
            if (e.Path != null) m.Items.Add("Show in Explorer", null, (s, ev) => ShowInExplorer(e));
            if (m.Items.Count > 0) m.Items.Add(new ToolStripSeparator());
            var del = new ToolStripMenuItem("Delete...")
            {
                Enabled = e.Path != null,                                     // built-in textures have no file
                ShortcutKeyDisplayString = GhostKeyBinds.Text(KeyIds.CbDelete),
            };
            del.Click += (s, ev) => BeginInvoke(new Action(() => DeleteEntry(e)));    // after the menu closes: the rebuild disposes the tile
            m.Items.Add(del);
            return m;
        }

        private void OpenEntry(Entry e) => BeginInvoke(new Action(() =>
        {
            if (e.IsFolder) { _folder = e.Path; Rebuild(); }
            else if (e.IsScene) OpenSceneRequested?.Invoke(e.Path!);
            else if (e.IsUI) OpenUIRequested?.Invoke(e.Path!);
            else if (e.IsAnim) OpenAnimRequested?.Invoke(e.Path!);
        }));

        private static void ShowInExplorer(Entry e)
        {
            try
            {
                string args = e.IsFolder ? $"\"{e.Path}\"" : $"/select,\"{e.Path}\"";
                Process.Start(new ProcessStartInfo("explorer.exe", args) { UseShellExecute = true });
            }
            catch { }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            if (GhostKeyBinds.Normalize(e.KeyData) != GhostKeyBinds.Get(KeyIds.CbDelete)) return;
            Entry? sel = _entries.FirstOrDefault(x => x.Key == _selectedKey);
            if (sel == null || sel.Path == null) System.Media.SystemSounds.Beep.Play();
            else DeleteEntry(sel);
            e.Handled = true;
        }

        private static bool SamePath(string a, string b) =>
            string.Equals(Path.TrimEndingDirectorySeparator(Path.GetFullPath(a)),
                          Path.TrimEndingDirectorySeparator(Path.GetFullPath(b)), StringComparison.OrdinalIgnoreCase);

        private static bool IsInside(string file, string folder) =>
            Path.GetFullPath(file).StartsWith(Path.TrimEndingDirectorySeparator(Path.GetFullPath(folder)) + Path.DirectorySeparatorChar,
                StringComparison.OrdinalIgnoreCase);

        // null = fine to delete, otherwise why not
        private static string? DeleteBlocker(Entry e)
        {
            if (GhostPlay.State != 0) return "Stop playing first.";
            string path = e.Path!;
            string? open = GhostSceneFile.CurrentPath, root = GhostProject.Root, start = GhostProject.Current?.StartScene;
            string? startAbs = (root != null && !string.IsNullOrEmpty(start)) ? Path.Combine(root, start) : null;

            if (e.IsScene)
            {
                if (open != null && SamePath(open, path)) return "This scene is open in the editor. Open another scene first.";
                if (startAbs != null && SamePath(startAbs, path)) return "This is the project's Start Scene. Choose another one first (File > Set Current Scene as Start Scene).";
            }
            if (e.IsFolder)
            {
                if (open != null && IsInside(open, path)) return "The scene that is open in the editor is inside this folder.";
                if (startAbs != null && IsInside(startAbs, path)) return "The project's Start Scene is inside this folder.";
            }
            return null;
        }

        private void DeleteEntry(Entry e)
        {
            if (e.Path == null) { System.Media.SystemSounds.Beep.Play(); return; }
            string path = e.Path;
            string? why = DeleteBlocker(e);
            if (why != null) { MessageBox.Show(FindForm(), why, "Delete", MessageBoxButtons.OK, MessageBoxIcon.Information); return; }

            string kind, note;
            if (e.IsFolder)
            {
                int n = 0;
                try { n = Directory.GetFiles(path, "*", SearchOption.AllDirectories).Length; } catch { }
                kind = "folder";
                note = $"It holds {n} file(s). Anything that uses them will show as missing.";
            }
            else if (e.IsScene) { kind = "scene"; note = "Levels or portals that load this scene will fail to find it."; }
            else if (e.IsModel) { kind = "model"; note = "Scenes that place this model will show a red placeholder cube. Its skeleton file is deleted too. Restart the editor to unload it from memory."; }
            else if (e.IsAnim) { kind = "animation"; note = "Sprites and models that use it will lose their animation."; }
            else if (e.IsUI) { kind = "UI"; note = "Game code that loads this UI will fail to find it."; }
            else if (e.IsAudio) { kind = "audio file"; note = "Sounds in the Audio Mixer that point to it will be reported missing."; }
            else { kind = "image"; note = "Objects that use it will show it as missing the next time their scene loads (it stays in memory until then)."; }

            if (MessageBox.Show(FindForm(), $"Move the {kind} \"{e.Label}\" to the Recycle Bin?\n\n{note}", "Delete",
                    MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;

            try
            {
                if (e.IsFolder) VbFs.DeleteDirectory(path, VbUI.OnlyErrorDialogs, VbRecycle.SendToRecycleBin);
                else
                {
                    VbFs.DeleteFile(path, VbUI.OnlyErrorDialogs, VbRecycle.SendToRecycleBin);
                    if (e.IsModel)
                    {
                        string skin = Path.ChangeExtension(path, ".ghostskin");
                        if (File.Exists(skin)) VbFs.DeleteFile(skin, VbUI.OnlyErrorDialogs, VbRecycle.SendToRecycleBin);
                    }
                }
            }
            catch (Exception ex)
            {
                MessageBox.Show(FindForm(), ex.Message, "Delete failed", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }

            var dead = new List<Bitmap>();                                     // thumbnails of what is gone
            foreach (string k in ThumbCache.Keys.ToList())
                if (SamePath(k, path) || (e.IsFolder && IsInside(k, path))) { dead.Add(ThumbCache[k]); ThumbCache.Remove(k); }

            _selectedKey = "";
            QueueRebuild();
            BeginInvoke(new Action(() => { foreach (Bitmap b in dead) b.Dispose(); }));   // after the rebuild has dropped the tiles
        }
        // ---------------- thumbnails and icons ----------------
        private static Bitmap ThumbFor(string path)
        {
            if (ThumbCache.TryGetValue(path, out Bitmap? b)) return b;
            Bitmap? t = GhostAssets.TryMakeThumb(path);       // null while the file is still being copied: not cached
            if (t == null) return BlankIcon();
            ThumbCache[path] = t;
            return t;
        }

        private static Bitmap FolderIcon() => _folderIcon ??= DrawIcon(0);
        private static Bitmap SceneIcon() => _sceneIcon ??= DrawIcon(1);
        private static Bitmap BlankIcon() => _blankIcon ??= DrawIcon(2);
        private static Bitmap UiIcon() => _uiIcon ??= DrawIcon(3);
        private static Bitmap AnimIcon() => _animIcon ??= DrawIcon(4);
        private static Bitmap ModelIcon() => _modelIcon ??= DrawIcon(5);
        private static Bitmap AudioIcon() => _audioIcon ??= DrawIcon(6);
        private static readonly string[] AudioExts = { ".wav", ".mp3", ".flac" };
        private static bool IsAudioFile(string f) => AudioExts.Any(x => f.EndsWith(x, StringComparison.OrdinalIgnoreCase));


        private static Bitmap DrawIcon(int kind)
        {
            var b = new Bitmap(96, 96);
            using var g = Graphics.FromImage(b);
            g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            g.Clear(Color.FromArgb(0x2A, 0x2A, 0x30));
            if (kind == 0)                                    // folder
            {
                using var br = new SolidBrush(Color.FromArgb(0xE0, 0xB0, 0x40));
                g.FillRectangle(br, 14, 26, 32, 14);
                g.FillRectangle(br, 14, 36, 68, 40);
            }
            else if (kind == 1)                               // scene
            {
                using var br = new SolidBrush(Color.FromArgb(0x5A, 0x9B, 0xE6));
                g.FillRectangle(br, 18, 22, 60, 52);
                using var f = new Font("Segoe UI", 10f, FontStyle.Bold);
                g.DrawString("SCENE", f, Brushes.White, 22, 40);
            }
            else if (kind == 3)                               // UI
            {
                using var br = new SolidBrush(Color.FromArgb(0xA0, 0x6C, 0xD8));
                g.FillRectangle(br, 18, 22, 60, 52);
                using var f = new Font("Segoe UI", 12f, FontStyle.Bold);
                g.DrawString("UI", f, Brushes.White, 34, 36);
            }
            else if (kind == 4)                               // animation
            {
                using var br = new SolidBrush(Color.FromArgb(0x30, 0xB0, 0xA0));
                g.FillRectangle(br, 18, 22, 60, 52);
                using var f = new Font("Segoe UI", 10f, FontStyle.Bold);
                g.DrawString("ANIM", f, Brushes.White, 22, 40);
            }
            else if (kind == 5)                               // model
            {
                using var br = new SolidBrush(Color.FromArgb(0xD8, 0x8A, 0x3C));
                g.FillPolygon(br, new[] { new Point(48, 14), new Point(80, 32), new Point(80, 64), new Point(48, 82), new Point(16, 64), new Point(16, 32) });
                using var f = new Font("Segoe UI", 10f, FontStyle.Bold);
                g.DrawString("MESH", f, Brushes.White, 26, 38);
            }
            else if (kind == 6)                               // audio
            {
                using var br = new SolidBrush(Color.FromArgb(0xC0, 0x4A, 0x6A));
                g.FillRectangle(br, 18, 22, 60, 52);
                using var f = new Font("Segoe UI", 10f, FontStyle.Bold);
                g.DrawString("AUDIO", f, Brushes.White, 22, 40);
            }
            else                                              // unreadable image
            {
                using var br = new SolidBrush(Color.FromArgb(0x55, 0x55, 0x5A));
                g.FillRectangle(br, 22, 22, 52, 52);
            }
            return b;
        }







    }
}