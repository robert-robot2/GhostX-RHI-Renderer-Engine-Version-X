// GhostKeyBinds.cs — editor key bind registry (Phase 1). Game key binds come in Phase 2.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace GhostShell
{
    internal enum KeyRoute { Editor, Menu, Engine }          // who reacts to the key
    internal enum KeyScope { Global, Scene, Viewport }       // where the editor must have focus for it to fire
    internal static class KeyCtx
    {
        public const string Main = "", Window = "Window", UiDesigner = "UiDesigner", Anim = "AnimEditor",
                            Particle = "ParticleEditor", Content = "ContentBrowser";
    }
    internal static class KeyIds
    {
        // Viewport camera (fly cam, read by the engine)
        public const string FlyForward = "cam.forward", FlyBack = "cam.back", FlyLeft = "cam.left", FlyRight = "cam.right",
                            FlyUp = "cam.up", FlyUpAlt = "cam.up2", FlyDown = "cam.down";
        // Viewport
        public const string ViewGrid = "view.grid", ViewFocus = "view.focus";
        // Windows & interface
        public const string UiToggle = "ui.toggle", UiFullscreen = "ui.fullscreen";
        // Editing tools
        public const string ToolSelect = "tool.select", ToolMove = "tool.move", ToolRotate = "tool.rotate",
                            ToolScale = "tool.scale", ToolDimension = "tool.dimension",
                            ToolSpace = "tool.space", ToolSnap = "tool.snap",
                            ToolFaceMode = "tool.face", ToolColliderMode = "tool.collider";
        // Selection & editing
        public const string EditDelete = "edit.delete", EditDuplicate = "edit.duplicate", EditArray = "edit.array",
                            EditCopy = "edit.copy", EditPaste = "edit.paste", EditRename = "edit.rename",
                            EditUndo = "edit.undo", EditRedo = "edit.redo", EditRedoAlt = "edit.redo2";
        // Landscape / foliage
        public const string LandPaint = "land.paint", LandBrushDown = "land.brushdown", LandBrushUp = "land.brushup";
        public const string FoliPaint = "foli.paint";
        // File / play (menu shortcuts)
        public const string FileNewProject = "file.newproject", FileOpenProject = "file.openproject",
                            FileNewScene = "file.newscene", FileOpenScene = "file.openscene",
                            FileSaveScene = "file.savescene", FileSaveSceneAs = "file.savesceneas",
                            FileSaveProject = "file.saveproject";
        public const string PlayPlay = "play.play", PlayPause = "play.pause", PlayStop = "play.stop";
        public const string WinFullscreen = "win.fullscreen";
        public const string UdUndo = "ud.undo", UdRedo = "ud.redo", UdDup = "ud.dup", UdDelete = "ud.delete",
                            UdLeft = "ud.left", UdRight = "ud.right", UdUp = "ud.up", UdDown = "ud.down";
        public const string AnimRemoveFrames = "anim.removeframes";
        public const string PeRemove = "pe.remove";
        public const string CbDelete = "cb.delete";
    }

    internal sealed class KeyAction
    {
        public string Id = "", Category = "", Name = "", Context = "";   // Context "" = main editor; otherwise the window that reads its own keys
        public Keys Default;
        public KeyRoute Route;
        public KeyScope Scope;
        public bool EditOnly;      // ignored while a game is playing
        public bool SingleKey;     // no Ctrl / Shift / Alt allowed (fly cam)
    }

    internal static class GhostKeyBinds
    {
        public const string CatCamera = "Viewport Camera", CatViewport = "Viewport", CatTools = "Editing Tools",
                            CatEdit = "Selection & Editing", CatLandscape = "Landscape", CatFoliage = "Foliage",
                            CatWindows = "Windows & Interface", CatFile = "File", CatPlay = "Play";

        public const string CatUiDesigner = "UI Designer", CatAnim = "Animation Editor",
                      CatParticle = "Particle Editor", CatContent = "Content Browser";

        public static readonly string[] Categories =
            { CatCamera, CatViewport, CatTools, CatEdit, CatLandscape, CatFoliage, CatWindows, CatFile, CatPlay,
      CatUiDesigner, CatAnim, CatParticle, CatContent };

        public static readonly IReadOnlyList<KeyAction> All = BuildAll();
        private static readonly Dictionary<string, KeyAction> ById = All.ToDictionary(a => a.Id);
        private static readonly Dictionary<string, Keys> Cur = new();
        private static Dictionary<(string, Keys), KeyAction> _lookup = new();

        public static event Action? Changed;

        private static KeyAction A(string id, string cat, string name, Keys def, KeyRoute route,
         KeyScope scope = KeyScope.Global, bool editOnly = false, bool single = false, string ctx = "") =>
         new KeyAction
         {
             Id = id,
             Category = cat,
             Name = name,
             Default = def,
             Route = route,
             Scope = scope,
             EditOnly = editOnly,
             SingleKey = single,
             Context = ctx
         };

        private static IReadOnlyList<KeyAction> BuildAll()
        {
            const KeyRoute E = KeyRoute.Editor, M = KeyRoute.Menu, G = KeyRoute.Engine;
            const KeyScope V = KeyScope.Viewport, S = KeyScope.Scene;
            const Keys C = Keys.Control, Sh = Keys.Shift, Al = Keys.Alt;
            return new List<KeyAction>
            {
                // ---- Viewport Camera ----
                A(KeyIds.FlyForward, CatCamera, "Move Forward",           Keys.W,     G, single: true),
                A(KeyIds.FlyBack,    CatCamera, "Move Back",              Keys.S,     G, single: true),
                A(KeyIds.FlyLeft,    CatCamera, "Move Left",              Keys.A,     G, single: true),
                A(KeyIds.FlyRight,   CatCamera, "Move Right",             Keys.D,     G, single: true),
                A(KeyIds.FlyUp,      CatCamera, "Move Up",                Keys.E,     G, single: true),
                A(KeyIds.FlyUpAlt,   CatCamera, "Move Up (second key)",   Keys.Space, G, single: true),
                A(KeyIds.FlyDown,    CatCamera, "Move Down",              Keys.Q,     G, single: true),

                // ---- Viewport ----
                A(KeyIds.ViewGrid,   CatViewport, "Toggle Grid",                  Keys.G, E, V, true),
                A(KeyIds.ViewFocus,  CatViewport, "Jump Camera To Selection",     Keys.Z, E, V, true),

                // ---- Editing Tools ----
                A(KeyIds.ToolSelect,       CatTools, "Select Tool",                 Keys.None, E, V, true),
                A(KeyIds.ToolMove,         CatTools, "Move Tool",                   Keys.None, E, V, true),
                A(KeyIds.ToolRotate,       CatTools, "Rotate Tool",                 Keys.None, E, V, true),
                A(KeyIds.ToolScale,        CatTools, "Scale Tool",                  Keys.None, E, V, true),
                A(KeyIds.ToolDimension,    CatTools, "Dimension Tool",              Keys.None, E, V, true),
                A(KeyIds.ToolSpace,        CatTools, "Toggle World / Local Space",  Keys.None, E, V, true),
                A(KeyIds.ToolSnap,         CatTools, "Toggle Snapping",             Keys.None, E, V, true),
                A(KeyIds.ToolFaceMode,     CatTools, "Face Pick Mode",              Keys.F,    E, V, true),
                A(KeyIds.ToolColliderMode, CatTools, "Collider Edit Mode",          Keys.H,    E, V, true),

                // ---- Selection & Editing ----
                A(KeyIds.EditDelete,    CatEdit, "Delete",                    Keys.Delete,         E, S),
                A(KeyIds.EditDuplicate, CatEdit, "Duplicate",                 C | Keys.D,          E, S),
                A(KeyIds.EditArray,     CatEdit, "Array Duplicate...",        C | Keys.F,          E, S),
                A(KeyIds.EditCopy,      CatEdit, "Copy",                      C | Keys.C,          E, S),
                A(KeyIds.EditPaste,     CatEdit, "Paste",                     C | Keys.V,          E, S),
                A(KeyIds.EditRename,    CatEdit, "Rename...",                 Keys.F2,             E, S, true),
                A(KeyIds.EditUndo,      CatEdit, "Undo",                      C | Keys.Z,          E),
                A(KeyIds.EditRedo,      CatEdit, "Redo",                      C | Keys.Y,          E),
                A(KeyIds.EditRedoAlt,   CatEdit, "Redo (second key)",         C | Sh | Keys.Z,    E),

                // ---- Landscape ----
                A(KeyIds.LandPaint,     CatLandscape, "Paint Mode (sculpt / paint Tile Map)", Keys.P,                 E, V, true),
                A(KeyIds.LandBrushDown, CatLandscape, "Brush Smaller (landscape + foliage)",  Keys.OemOpenBrackets,   E, V, true),
                A(KeyIds.LandBrushUp,   CatLandscape, "Brush Larger (landscape + foliage)",   Keys.OemCloseBrackets,  E, V, true),

                // ---- Foliage ----
                A(KeyIds.FoliPaint,     CatFoliage, "Foliage Paint Mode",     Keys.O, E, V, true),

                // ---- Windows & Interface ----
                A(KeyIds.UiToggle,      CatWindows, "Toggle Engine UI (hide / show panels)", Keys.D4,  E),
                A(KeyIds.UiFullscreen,  CatWindows, "Fullscreen Editor Window (UI Designer, Animation, Mixer)", Keys.F11, E),

                // ---- File ----
                A(KeyIds.FileNewProject,  CatFile, "New Project...",         C | Sh | Keys.N, M),
                A(KeyIds.FileOpenProject, CatFile, "Open Project...",        C | Sh | Keys.O, M),
                A(KeyIds.FileNewScene,    CatFile, "New Scene",              C | Keys.N,      M),
                A(KeyIds.FileOpenScene,   CatFile, "Open Scene...",          C | Keys.O,      M),
                A(KeyIds.FileSaveScene,   CatFile, "Save Scene",             C | Keys.S,      M),
                A(KeyIds.FileSaveSceneAs, CatFile, "Save Scene As...",       C | Sh | Keys.S, M),
                A(KeyIds.FileSaveProject, CatFile, "Save Project",           C | Al | Keys.S, M),

                // ---- Play ----
                A(KeyIds.PlayPlay,  CatPlay, "Play",            C | Keys.P,        M),
                A(KeyIds.PlayPause, CatPlay, "Pause / Resume",  C | Sh | Keys.P,   M),
                A(KeyIds.PlayStop,  CatPlay, "Stop",            Sh | Keys.F5,      M),
                // ---- the window itself (GhostForm reads this one) ----
A(KeyIds.WinFullscreen, CatWindows, "Toggle Window Fullscreen (Alt+Enter always works too)", Keys.F11, E, ctx: KeyCtx.Window),

// ---- UI Designer ----
A(KeyIds.UdUndo,   CatUiDesigner, "Undo",                       C | Keys.Z, E, ctx: KeyCtx.UiDesigner),
A(KeyIds.UdRedo,   CatUiDesigner, "Redo",                       C | Keys.Y, E, ctx: KeyCtx.UiDesigner),
A(KeyIds.UdDup,    CatUiDesigner, "Duplicate Widget",           C | Keys.D, E, ctx: KeyCtx.UiDesigner),
A(KeyIds.UdDelete, CatUiDesigner, "Delete Widget",              Keys.Delete, E, ctx: KeyCtx.UiDesigner),
A(KeyIds.UdLeft,   CatUiDesigner, "Nudge Left (Shift = x10)",   Keys.Left,  E, single: true, ctx: KeyCtx.UiDesigner),
A(KeyIds.UdRight,  CatUiDesigner, "Nudge Right (Shift = x10)",  Keys.Right, E, single: true, ctx: KeyCtx.UiDesigner),
A(KeyIds.UdUp,     CatUiDesigner, "Nudge Up (Shift = x10)",     Keys.Up,    E, single: true, ctx: KeyCtx.UiDesigner),
A(KeyIds.UdDown,   CatUiDesigner, "Nudge Down (Shift = x10)",   Keys.Down,  E, single: true, ctx: KeyCtx.UiDesigner),

// ---- Animation Editor / Particle Editor / Content Browser ----
A(KeyIds.AnimRemoveFrames, CatAnim,     "Remove Selected Frames", Keys.Delete, E, ctx: KeyCtx.Anim),
A(KeyIds.PeRemove,         CatParticle, "Remove Emitter",         Keys.Delete, E, ctx: KeyCtx.Particle),
A(KeyIds.CbDelete,         CatContent,  "Delete Selected Asset",  Keys.Delete, E, ctx: KeyCtx.Content),

            };
        }

        static GhostKeyBinds()
        {
            foreach (KeyAction a in All) Cur[a.Id] = a.Default;
            foreach (var kv in GhostSettings.Data.EditorKeys)
                if (ById.TryGetValue(kv.Key, out KeyAction? a))
                {
                    Keys k = Normalize((Keys)kv.Value);
                    if (k == Keys.None || Validate(a, k) == null) Cur[a.Id] = k;     // a hand-edited bad value falls back to the default
                }
            Rebuild();
        }

 

   

        private static void Rebuild()
        {
            _lookup = new Dictionary<(string, Keys), KeyAction>();
            foreach (KeyAction a in All)
            {
                Keys k = Cur[a.Id];
                if (k != Keys.None) _lookup.TryAdd((a.Context, k), a);
            }
        }

      

        // ---------------- queries ----------------
        public static Keys Get(string id) => Cur.TryGetValue(id, out Keys k) ? k : Keys.None;
        public static string Text(string id) => Format(Get(id));
        public static KeyAction? Find(Keys chord, string context = "") =>
                 _lookup.TryGetValue((context, chord), out KeyAction? a) ? a : null;
        public static KeyAction? ActionById(string id) => ById.TryGetValue(id, out KeyAction? a) ? a : null;

        // The key that was just pressed + the modifiers held right now, in the form used by the registry
        public static Keys Chord(Keys key) => Normalize((key & Keys.KeyCode) | Control.ModifierKeys);

        // Numpad digits count as the top-row digit
        public static Keys Normalize(Keys keyData)
        {
            Keys code = keyData & Keys.KeyCode;
            if (code >= Keys.NumPad0 && code <= Keys.NumPad9)
                code = (Keys)((int)Keys.D0 + (int)code - (int)Keys.NumPad0);
            return code | (keyData & Keys.Modifiers);
        }

        // ---------------- changes ----------------
        public static void Set(string id, Keys chord)
        {
            if (!ById.TryGetValue(id, out KeyAction? a)) return;
            Cur[id] = chord;
            if (chord == a.Default) GhostSettings.Data.EditorKeys.Remove(id);
            else GhostSettings.Data.EditorKeys[id] = (int)chord;
            GhostSettings.Save();
            Rebuild();
            PushToEngine();
            Changed?.Invoke();
        }

        public static void ResetAll()
        {
            foreach (KeyAction a in All) Cur[a.Id] = a.Default;
            GhostSettings.Data.EditorKeys.Clear();
            GhostSettings.Save();
            Rebuild();
            PushToEngine();
            Changed?.Invoke();
        }

        // The fly camera lives in the engine: send it the current keys (call once after GhostEngine_Init, and it re-sends on every change)
        public static void PushToEngine()
        {
            string[] ids = { KeyIds.FlyForward, KeyIds.FlyBack, KeyIds.FlyLeft, KeyIds.FlyRight, KeyIds.FlyUp, KeyIds.FlyUpAlt, KeyIds.FlyDown };
            var vks = new int[ids.Length];
            for (int i = 0; i < ids.Length; i++) vks[i] = (int)(Get(ids[i]) & Keys.KeyCode);
            try { GhostEngine.GhostEngine_SetFlyKeys(vks, vks.Length); } catch { /* engine DLL not rebuilt yet */ }
        }

        // ---------------- validation ----------------
        public static bool IsModifierOnly(Keys code) =>
            code == Keys.ControlKey || code == Keys.ShiftKey || code == Keys.Menu ||
            code == Keys.LControlKey || code == Keys.RControlKey || code == Keys.LShiftKey || code == Keys.RShiftKey ||
            code == Keys.LMenu || code == Keys.RMenu || code == Keys.LWin || code == Keys.RWin;

        // Menu items only accept: an F key, Delete / Insert, or any key held with Ctrl or Alt
        public static bool IsValidMenuShortcut(Keys chord)
        {
            Keys code = chord & Keys.KeyCode;
            if (code == Keys.None || IsModifierOnly(code)) return false;
            if (code == Keys.Delete || code == Keys.Insert || (code >= Keys.F1 && code <= Keys.F24)) return true;
            return (chord & (Keys.Control | Keys.Alt)) != 0;
        }

        // null = fine, otherwise the reason it can't be used
        public static string? Validate(KeyAction a, Keys chord)
        {
            Keys code = chord & Keys.KeyCode, mods = chord & Keys.Modifiers;
            if (code == Keys.None || IsModifierOnly(code)) return "That is only a modifier. Press a normal key (you can hold Ctrl / Shift / Alt with it).";
            if (code == Keys.Escape) return "Esc is reserved (it cancels drags and dialogs).";
            if (code == Keys.F4 && (mods & Keys.Alt) != 0) return "Alt+F4 is reserved by Windows.";
            if (a.SingleKey && mods != Keys.None) return "This action takes a single key: Ctrl, Shift and Alt can't be part of it.";
            if (a.Route == KeyRoute.Menu && !IsValidMenuShortcut(chord)) return "Menu commands need Ctrl or Alt held with the key (or an F key / Delete / Insert).";
            return null;
        }

        // ---------------- display ----------------
        public static string Format(Keys chord)
        {
            if (chord == Keys.None) return "";
            var sb = new StringBuilder();
            if ((chord & Keys.Control) != 0) sb.Append("Ctrl+");
            if ((chord & Keys.Alt) != 0) sb.Append("Alt+");
            if ((chord & Keys.Shift) != 0) sb.Append("Shift+");
            sb.Append(KeyName(chord & Keys.KeyCode));
            return sb.ToString();
        }

        private static string KeyName(Keys k)
        {
            if (k >= Keys.D0 && k <= Keys.D9) return ((int)k - (int)Keys.D0).ToString();
            return k switch
            {
                Keys.OemOpenBrackets => "[",
                Keys.OemCloseBrackets => "]",
                Keys.OemMinus => "-",
                Keys.Oemplus => "=",
                Keys.Oemcomma => ",",
                Keys.OemPeriod => ".",
                Keys.OemSemicolon => ";",
                Keys.OemQuotes => "'",
                Keys.OemQuestion => "/",
                Keys.OemPipe => "\\",
                Keys.Oemtilde => "`",
                Keys.Return => "Enter",
                Keys.Back => "Backspace",
                Keys.Next => "Page Down",
                Keys.Prior => "Page Up",
                _ => k.ToString(),
            };
        }
    }
}