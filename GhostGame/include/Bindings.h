#pragma once
// Bindings.h: rebindable keyboard actions

enum Action
{
    ACT_LEFT = 0, ACT_RIGHT, ACT_FORWARD, ACT_BACK, ACT_SPRINT, ACT_JUMP, ACT_ATTACK,
    ACT_PLAYER_COUNT,                      // everything above can also be bound to a gamepad button
    ACT_CAM_LEFT = ACT_PLAYER_COUNT, ACT_CAM_RIGHT, ACT_CAM_RESET, ACT_INTERACT, ACT_PAUSE,
    ACT_COUNT
};

void Bind_Init();                         // built-in defaults, project defaults (Content/Input/GameControls.cfg), then this player's changes
void Bind_Reset();                        // back to the project defaults (and saves)
bool Bind_Down(int act);
bool Bind_Pressed(int act);
bool Bind_Released(int act);
void Bind_Name(int act, char* out, int n);   // "A", "Shift", "Left Mouse"...

// Options screen, Keyboard tab
void Keys_Update(int ui);                 // call every frame while the Keyboard tab is showing
bool Keys_Listening();                    // true while waiting for a key
void Keys_CancelListen();

// Gamepad tab
void Pad_Name(int act, char* out, int n);   // "A", "D-Pad Left"...
void Pad_Update(int ui);                    // call every frame while the Gamepad tab is showing
bool Pad_Listening();
void Pad_CancelListen();