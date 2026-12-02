#pragma once
#include "GhostRoleParams.h"
// GhostGameAPI.h: the interface between the GhostX engine and a game module (GhostGame.dll).
// Plain C, so the DLL doesn't depend on how the engine was compiled.
// The struct only ever grows at the END. `version` changes only if an existing field changes meaning.
//
// World: left-handed, Y up, +Z forward, +X right. Rotation is in degrees. Colors are 0..1.
// Hidden objects (SetVisible 0) are skipped by QueryBox. Colliders ignore rotation (axis-aligned boxes).

#ifdef __cplusplus
extern "C" {
#endif

#define GHOST_GAME_API_VERSION 3

#ifdef __cplusplus
#define GHOST_GAME_EXPORT extern "C" __declspec(dllexport)
#else
#define GHOST_GAME_EXPORT __declspec(dllexport)
#endif

    // Mesh ids for Spawn
#define GHOST_API_MESH_CUBE     0
#define GHOST_API_MESH_TRIANGLE 1
#define GHOST_API_MESH_SHIP     2
#define GHOST_API_MESH_SQUARE   3
#define GHOST_API_MESH_QUAD 4
    // Gamepad buttons and axes (GhostGameAPI Pad* calls)
#define GHOST_PAD_A 0
#define GHOST_PAD_B 1
#define GHOST_PAD_X 2
#define GHOST_PAD_Y 3
#define GHOST_PAD_LB 4
#define GHOST_PAD_RB 5
#define GHOST_PAD_BACK 6
#define GHOST_PAD_START 7
#define GHOST_PAD_LSTICK 8
#define GHOST_PAD_RSTICK 9
#define GHOST_PAD_UP 10
#define GHOST_PAD_DOWN 11
#define GHOST_PAD_LEFT 12
#define GHOST_PAD_RIGHT 13
#define GHOST_PAD_BUTTON_COUNT 14
#define GHOST_PAD_AXIS_LX 0
#define GHOST_PAD_AXIS_LY 1
#define GHOST_PAD_AXIS_RX 2
#define GHOST_PAD_AXIS_RY 3
#define GHOST_PAD_AXIS_LT 4
#define GHOST_PAD_AXIS_RT 5
#define GHOST_PAD_AXIS_COUNT 6
    // Audio buses (SetBusVolume / SetBusEnabled)
#define GHOST_API_BUS_MASTER 0
#define GHOST_API_BUS_MUSIC 1
#define GHOST_API_BUS_SFX 2
#define GHOST_API_BUS_AMBIENCE 3

    // Settings from Details > Gameplay > Behavior
    typedef struct GhostObjectProps
    {
        char  link[64];
        float pathOffset[3];
        float moveSpeed, movePause;
        int   pathMode;        // 0 ping-pong, 1 restart at A, 2 once
        int   breakEffect;     // 0 vanish, 1 play "Break" then vanish, 2 play "Break" and leave rubble
        int   contents;        // 0 role default, 1 nothing, 2 coin, 3 power-up
        int   portalTrigger;   // 0 touch, 1 press Down
        int   locked;
        int   powerType, itemMoves, coinCount;
        int   enemyPathMode;   // enemies: 0 ping-pong, 1 ping-pong + turn at ledges, 2 once, 3 stand still
        int flying;   // 1 = not affected by gravity
        int enemyDeathEffect;
        float timeOffset;   // Timed Elevator (pathMode 3)
        GhostPlayerParams player;   // Role = Player settings (Details > Gameplay > Behavior)
        GhostEnemyParams  enemy;    // Role = Enemy settings
        GhostBossParams   boss;     // Role = Boss settings
        GhostPathParams   path;     // Pathway marker settings
    } GhostObjectProps;

    typedef struct GhostGameAPI
    {
        int version;                                       // GHOST_GAME_API_VERSION
        int size;                                          // sizeof(GhostGameAPI) as the engine built it

        // ---- core ----
        void   (*Log)(const char* utf8);                   // shows in the Visual Studio Output window
        double (*GetTime)(void);                           // seconds since Play started
        float  (*GetFixedDeltaTime)(void);                 // 1/60
        void   (*SetHudText)(const char* utf8);            // shown in the title bar until Phase 5 adds real text

        // ---- input (Windows virtual-key codes; letters are uppercase ASCII, e.g. 'W') ----
        int (*KeyDown)(int vk);
        int (*KeyPressed)(int vk);                         // true for the first step after the key goes down
        int (*KeyReleased)(int vk);

        // ---- finding objects (ids are valid until the object is destroyed) ----
        int (*FindByTag)(const char* tag);                 // first match, 0 = none. Tag = the Role name, or the Custom tag
        int (*FindAllByTag)(const char* tag, int* outIds, int maxCount);   // returns how many were written
        int (*GetTag)(int id, char* buf, int bufSize);
        int (*SetTag)(int id, const char* tag);

        // ---- object properties (return 1 on success, 0 if the id doesn't exist) ----
        int (*GetPosition)(int id, float* xyz);
        int (*SetPosition)(int id, const float* xyz);
        int (*GetRotation)(int id, float* xyzDeg);
        int (*SetRotation)(int id, const float* xyzDeg);
        int (*GetScale)(int id, float* xyz);
        int (*SetScale)(int id, const float* xyz);
        int (*GetColor)(int id, float* rgb);               // tint of the object's faces
        int (*SetColor)(int id, const float* rgb);         // sets every face's tint
        int (*GetVisible)(int id);
        int (*SetVisible)(int id, int visible);

        // ---- collision ----
        int (*GetBounds)(int id, float* outMin3, float* outMax3);   // world box of the collider; 0 if the object has no collider
        // Colliders overlapping the box. Touching faces don't count, so grow the box a little to detect contact.
        int (*QueryBox)(const float* boxMin3, const float* boxMax3, int* outIds, int maxCount);

        // ---- spawning ----
        int (*Spawn)(int meshId, const float* position3);  // new id, 0 = failed (object limit)
        int (*Destroy)(int id);

        // ---- cameras (a null pointer means "leave unchanged") ----
        int (*GetActiveCamera)(void);                      // the main view camera
        int (*SetActiveCamera)(int cameraId);
        int (*GetCamera)(int cameraId, float* outPos3, float* outYawPitchDeg2, float* outFovDeg);
        int (*SetCamera)(int cameraId, const float* pos3, const float* yawPitchDeg2, const float* fovDeg);
        // ---- mouse (while the right button is held during Play, the cursor is captured and these report its movement) ----
        void  (*GetMouseDelta)(float* outDxDy2);          // pixels moved since the previous step
        float (*GetMouseWheel)(void);                     // wheel notches since the previous step (+ = away from you)

        // ---- orbit cameras (the engine moves them: right-drag orbits, wheel zooms) ----
        int (*GetCameraMode)(int cameraId);               // 0 = free, 1 = orbit, -1 = no such camera
        int (*GetCameraTarget)(int cameraId);             // orbit target object id, 0 = none
        int (*SetCameraTarget)(int cameraId, int objectId);   // 0 clears it
        // ---- 2D drawing (reference space: 1080 units tall, origin top-left, y down) ----
// Call these from every GhostGame_Update. The list is rebuilt each step and drawn over the main view while playing.
// rgba4 = four floats 0..1 (null = white). Drawing order = call order.
        void  (*UIRect)(float x, float y, float w, float h, const float* rgba4);
        void  (*UIImage)(int textureId, float x, float y, float w, float h, const float* rgba4);
        void  (*UIText)(float x, float y, float size, const char* utf8, const float* rgba4);   // size = line height; ASCII only, '\n' = new line
        float (*UIMeasureText)(const char* utf8, float size);                                   // width of the widest line
        void  (*UIGetScreenSize)(float* outWH2);          // width follows the window's aspect ratio, height is always 1080
        int   (*LoadTexture)(const char* projectRelativePath);   // PNG / JPG / BMP, returns a texture id, 0 = failed. Call it in Init
        // ---- retained UI (.ghostui files, see Content/UI) ----
// Widgets are found by name (first match). Loaded UIs start shown, draw under the UIRect / UIText calls,
// and are reloaded from disk every time Play starts.
        int   (*UILoad)(const char* projectRelativePath);      // handle > 0, 0 = failed (see the Output window). Call in Init
        void  (*UIShow)(int ui, int visible);
        int   (*UISetText)(int ui, const char* widget, const char* utf8);
        int   (*UISetProgress)(int ui, const char* widget, float value01);
        int   (*UISetVisible)(int ui, const char* widget, int visible);
        int   (*UISetColor)(int ui, const char* widget, const float* rgba4);
        int   (*UIButtonClicked)(int ui, const char* widget); // 1 once per click, then 0 until the next one
        int   (*UIButtonDown)(int ui, const char* widget);    // 1 while the mouse is held on it
        int   (*UIGetMouse)(float* outXY2);                   // cursor in UIRect units, returns 1 if it is over the view
        // ---- sky ----
        float (*SkyGetTime)(void);                        // hours 0..24 (0 if the scene has no Sky Sphere)
        void  (*SkySetTime)(float hours);
        // ---- sprites (objects made from the Sprite Actor) ----
        int (*SpriteSetClip)(int id, const char* clipName);        // restarts only if the clip changed. 0 = no such clip / not a sprite
        int (*SpriteSetFlip)(int id, int flipX);                   // 1 = mirrored (face left)
        int (*SpriteSetFrame)(int id, int frame);                  // manual frame, used when no animation is assigned
        int (*SpriteSetAnim)(int id, const char* projectRelativePath);   // "" clears it
        int (*SpriteSetSpeed)(int id, float speed);                // 1 = normal, 0 = frozen
        // ---- levels and quitting ----
        int  (*LoadScene)(const char* projectRelativePath);   // switches scene after the current step. 1 = queued, 0 = file not found
        int  (*GetSceneName)(char* buf, int bufSize);         // file name of the running scene, e.g. "Level1.ghostscene" (0 = untitled)
        void (*Quit)(void);                                   // packaged game: closes it. In the editor: stops Play

        int (*GetObjectProps)(int id, GhostObjectProps* out);
        int (*SpriteSetState)(int id, const char* stateName);      // plays the clip the animation maps this state to (or a clip with the same name)

        // ---- gamepad (XInput). Buttons also arrive as keys: see GhostPad.cpp ----
        int   (*PadConnected)(void);
        int   (*PadButtonDown)(int button);
        int   (*PadButtonPressed)(int button);
        int   (*PadButtonReleased)(int button);
        float (*PadAxis)(int axis);                        // sticks -1..1 (deadzone applied), triggers 0..1
        void  (*PadRumble)(float strong, float weak, float seconds);   // 0..1 each
        int   (*PadActive)(void);                          // 1 if the pad was the last device used

        // ---- audio (names come from Content/Audio/Sounds.ghostaudio: see the Audio Mixer) ----
        int   (*PlaySfx)(const char* name);                        // one-shot. 1 = played, 0 = unknown / disabled / file missing
        int   (*PlayMusic)(const char* name, float fadeSeconds);   // looping + crossfade. Safe to call every frame with the same name
        int   (*PlayAmbience)(const char* name, float fadeSeconds);
        void  (*StopMusic)(float fadeSeconds);
        void  (*StopAmbience)(float fadeSeconds);
        void  (*PlaySceneAudio)(float fadeSeconds);                // the Music / Ambience chosen in Scene Settings
        void  (*SetBusVolume)(int bus, float volume01);
        float (*GetBusVolume)(int bus);
        void  (*SetBusEnabled)(int bus, int enabled);              // 0 = muted
        int   (*GetBusEnabled)(int bus);
        void  (*SetSoundEnabled)(const char* name, int enabled);   // runtime only: Stop reloads the bank from disk
        int   (*GetSoundEnabled)(const char* name);

        // ---- textures (cube meshes and sprites) ----
        int   (*GetTextureId)(int id);                     // texture on the object's first face (0 = none)
        int   (*SetTextureId)(int id, int textureId);      // every face; use LoadTexture() to get an id
        // ---- oriented colliders ----
// Returns 0 = no collider, 1 = axis-aligned, 2 = rotated. axes9 = the box's three world axes (x, y, z), 3 floats each.
        int   (*GetCollider)(int id, float* outCenter3, float* outHalf3, float* outAxes9);

        // ---- video (render size of the main view, window mode) ----
        int   (*SetResolution)(int width, int height);          // 0, 0 = match the window. 1 = applied, 0 = rejected (16..4096)
        void  (*GetResolution)(int* outWH2);                    // render size in use right now
        int   (*GetResolutionList)(int* outWH, int maxPairs);   // presets + monitor modes, ascending. Returns the pair count
        void  (*SetFullscreen)(int mode);                       // 0 windowed, 1 borderless window, 2 fullscreen
        int   (*GetFullscreen)(void);
        void  (*SetScaleFilter)(int filter);                    // 0 linear, 1 point

        // ---- 3D models ----
        // The Sprite* calls above also drive an animated model (SpriteSetState / Clip / Anim / Speed).
        int   (*IsModel)(int id);                               // 1 if the object is an imported 3D model (not a primitive or sprite)
        float (*ModelClipLength)(int id, const char* clip);     // seconds a model's 3D clip lasts (0 = not a model, or no such clip)

        // ---- terrain (Tile Maps) ----
        int   (*IsTerrain)(int id);                                          // 1 if the object is a Tile Map
        int   (*GetTerrainHeight)(int id, float worldX, float worldZ, float* outWorldY);   // 0 = outside the grid / not a floor map

        // ---- project files ----
// Absolute path of a project-relative file (the file need not exist). 1 = ok.
        int   (*ResolvePath)(const char* projectRelativePath, char* outAbsolute, int bufSize);

    } GhostGameAPI;

    // A game module must export:
    //   int  GhostGame_Init(const GhostGameAPI* api);   // return 1 = ok, 0 = failed (Play is cancelled)
    //   void GhostGame_Update(float dt);                // fixed 1/60 s step, only while playing (not paused)
    //   void GhostGame_Shutdown(void);                  // optional

#ifdef __cplusplus
}
#endif