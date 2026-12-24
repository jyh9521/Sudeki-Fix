// Addresses in the GOG SUDEKI.exe (English, sha256 8ceb1d3c...bb94).
// Every address used here is listed in docs/TECHNICAL.md with its evidence.
#pragma once
#include <cstdint>

namespace sfx::game {

// Preferred image base. SUDEKI.exe is linked with /DYNAMICBASE and keeps its
// .reloc section, so ASLR loads it at a random base. Every address in this
// file is a preferred-base VA: pass it through sfx::GameAddr() before use.
constexpr uintptr_t kImageBase = 0x400000;

// Video options block filled from PlayerOptions.xml / command line (0x68c5d0)
// and copied to 0x74ec98 by the renderer init (0x5dc9d0).
constexpr uintptr_t kOptFlags = 0x74e670;    // bit 0x100000: full screen
constexpr uintptr_t kOptWidth = 0x74e674;
constexpr uintptr_t kOptHeight = 0x74e678;
constexpr uintptr_t kOptRefresh = 0x74e688;
constexpr uintptr_t kOptAntiAlias = 0x74e68c; // MSAA sample count
constexpr uint32_t kFlagFullScreen = 0x100000;

// Set by the "-relax_audio_cap" command-line switch (0x68bce6).
constexpr uintptr_t kRelaxAudioCap = 0x7c37e0;

// Native options menu, class UILayerOptionsMenu (see docs/TECHNICAL.md).
constexpr uintptr_t kOptionsVtable = 0x6d1cb4;
constexpr uintptr_t kOptionsFillList = 0x51d9a0;   // stdcall(menu)
constexpr uintptr_t kOptionsRefresh = 0x51e4a0;    // stdcall(menu)
constexpr uintptr_t kListSelect = 0x57d3c0;        // thiscall(list, index)
constexpr uintptr_t kListClear = 0x57d720;         // esi = list
constexpr uintptr_t kListAdd = 0x57d7a0;           // stdcall(list, id, string*, -1, colour)
constexpr uintptr_t kListColour = 0x73542c;        // colour of an entry that is not selected
constexpr uintptr_t kWideAssign = 0x5b9fc0;        // edi = string, stack: const wchar_t*
constexpr uintptr_t kPlaySound = 0x40b140;         // eax = name, esi = out, stack: sound manager
constexpr uintptr_t kSoundManager = 0x808d1c;
constexpr uintptr_t kSoundMute = 0x7c30ec;
constexpr uintptr_t kSndTick = 0x6ca748;           // "ui_tick"
constexpr uintptr_t kSndFail = 0x6c6894;           // "UIQuickmenuFail"
constexpr uintptr_t kSndUp = 0x6c67dc;             // "UINavigateUp"
constexpr uintptr_t kSndDown = 0x6c67fc;           // "UINavigateDown"
constexpr uintptr_t kSndEnter = 0x6ca7f4;          // "uimain_submenuenter"
constexpr uintptr_t kSndLeave = 0x6ca734;          // "uimain_submenuleave"

// Controller and button icons (see docs/TECHNICAL.md).
constexpr uintptr_t kPadIconCheck = 0x68d3c0;      // return address of the XInputGetState call that picks the icon set
constexpr uintptr_t kTextureChains = 0x763f68;     // 32 chains of texture records
constexpr uintptr_t kTextureLock = 0x764018;       // CRITICAL_SECTION guarding them

// Quit screen, class CPCQuitScreen (see docs/TECHNICAL.md).
constexpr uintptr_t kQuitScreen = 0x808d68;        // its only instance
constexpr uintptr_t kQuitScreenShow = 0x41dbe0;    // cdecl(bool), exported as CPCQuitScreenShow
constexpr uintptr_t kQuitScreenAllowed = 0x41d8b0; // cdecl, returns bool

// Interface drawing (see docs/TECHNICAL.md).
constexpr uintptr_t kScreenWidth = 0x74ec9c;       // size the renderer runs at
constexpr uintptr_t kScreenHeight = 0x74eca0;
constexpr uintptr_t kLayoutWidth = 0x74eca4;       // 640x480, what the interface is laid out on
constexpr uintptr_t kLayoutHeight = 0x74eca8;
constexpr uintptr_t kCameraInUse = 0x7c3628;       // cRenderCamera*
constexpr uintptr_t kMovie = 0x7c30ec;             // Bink record of the movie being played
constexpr uintptr_t kQuadBatches = 0x80dae8;       // what 0x5da9b0 is drawing
constexpr uintptr_t kQuadBatchesEnd = 0x80e6e8;
constexpr uintptr_t kQuadDrawReturn = 0x5db336;    // after its DrawPrimitive
constexpr uintptr_t kModelDraw = 0x5e4a50;         // draws the parts of a model
constexpr uintptr_t kModelDrawEnd = 0x5e5230;
constexpr uintptr_t kMatrixReturn = 0x5e4001;      // after the upload of a model's matrix

// Shadow maps (see docs/TECHNICAL.md).
constexpr uintptr_t kShadowPool = 0x7add64;          // the 1024 map, followed by the 512 ones
constexpr uintptr_t kShadowPoolCount = 0x7add80;     // number of 512 maps
constexpr uintptr_t kShadowPoolUsers = 0x7addd0;     // lights using the pool, 0: not created
constexpr uintptr_t kShadowMapConstruct = 0x62cda0;
constexpr uintptr_t kShadowMapDestroy = 0x62ceb0;

// Pictures in text.
// Entry 1 returns the size. Pictures come as cResidentD3DTexture, made by
// 0x5d6a90; the second is its base class. Each class has its own table.
constexpr uintptr_t kTextureVtables[] = {0x6dd80c, 0x6dd7bc};
constexpr uintptr_t kTextureSize = 0x5d6780;
constexpr uintptr_t kTextImageSizeReturn = 0x522b71; // after the call that draws <img>

// What decides whether the player is in control (see docs/TECHNICAL.md).
constexpr uintptr_t kPlayers = 0x808d94;             // CGroupPlayers*
constexpr uintptr_t kUi = 0x808d1c;
constexpr uintptr_t kIngameMenus = 0x7c2f88;         // UILayerIngameMenus*
constexpr uintptr_t kGameSpeed = 0x808da0;           // CGameSpeed*
constexpr uintptr_t kWorld = 0x808d10;               // CWorld*
constexpr uintptr_t kMainLoopPeek = 0x68dbf1;        // after the first PeekMessageA of a frame

// Cameras (see docs/TECHNICAL.md).
constexpr uintptr_t kCameraManager = 0x7c2f30;       // CCameraManager*
constexpr uintptr_t kCameraSets = 0x7c3018;          // list of the sets read from camera.cfg
constexpr uintptr_t kCameraFile = 0x7c3020;          // camera.cfg in memory, the sets are in it
constexpr uintptr_t kCameraUseSet = 0x4e8360;        // eax = camera, stack: counted reference
// Methods of the sound banks: 1 number of a cue by name, 5 play, 6 stop.
constexpr uintptr_t kSoundBankTable = 0x6e1f68;
// The cameras that follow the player: exploration, combat, boss combat, climbing.
constexpr uintptr_t kFollowCameras[] = {0x6d9854, 0x6d98e4, 0x6d9984, 0x6d9d44};
constexpr int kFollowCameraStep = 20;                // place in those tables
constexpr uintptr_t kFollowCameraStepCode = 0x47b6e0;  // thiscall, stack: the state of this frame
constexpr size_t kStateSpringTime = 0xc;             // seconds, squared by the three springs
// Keeping those cameras out of walls and floors.
constexpr int kFollowCameraUpdate = 3;               // thiscall, stack: camera, counted data, seconds
constexpr uintptr_t kFollowCameraUpdateCode[] = {0x47c190, 0x59daf0, 0x5a2f00, 0x47c190};
constexpr uintptr_t kCameraSweep = 0x4e8a90;         // eax = camera, stack: to, from, float* part; al: hit
constexpr uintptr_t kReleaseCounted = 0x534540;      // edx = counted object no longer used
constexpr size_t kCameraNode = 0x34;                 // the scene node that is drawn from
constexpr size_t kNodeMatrix = 0x90;                 // its rows: right, up, forward, position
constexpr size_t kNodePosition = 0xc0;               // last row of the node's matrix
constexpr size_t kNodeChanges = 0x2c;                // word, counted up when the matrix changes
constexpr size_t kDataTarget = 0x70;                 // position of the followed character

// Climbing and falling (see docs/TECHNICAL.md).
constexpr uintptr_t kClimbFrame = 0x7c2fd4;          // CClimbingFrame* somebody is at, or null
constexpr size_t kClimbEntity = 0x10;
constexpr size_t kClimbState = 0x68;
constexpr int kClimbAligns = 1, kClimbStays = 5, kClimbDown = 10, kClimbLeft = 0xd;
constexpr size_t kClimbMounts = 0x64;                // a bit for each cell where people get on and off
constexpr size_t kClimbWidth = 0x70;                 // bytes: columns, rows, then place on the wall
constexpr size_t kClimbHeight = 0x71;
constexpr size_t kClimbColumn = 0x72;
constexpr size_t kClimbRow = 0x73;
constexpr size_t kClimbKind = 0x74;                  // bit 0x40: a wall, otherwise a ladder
constexpr uintptr_t kClimbExit = 0x4d6870;           // stdcall: frame, float[3] result, 1 getting off
constexpr uintptr_t kNodeSetPlace = 0x403050;        // ecx = node, edx = float[3]
constexpr uintptr_t kNodeUpdate = 0x510f90;          // stdcall: node
constexpr size_t kEntityNode = 0x44;
constexpr size_t kEntityCollision = 0x60;
constexpr size_t kEntityMovement = 0x80;             // CMovementController*
constexpr size_t kEntityPlace = 0x18;                // in the node: position of the feet
constexpr size_t kCollisionFlags = 0x2c;             // bit 0 walls, 1 ground, 2 characters, 3 any at all
constexpr size_t kMoveGround = 0x20;                 // ground touched in the last step, or null
constexpr size_t kMoveStepY = 0x38;                  // height of this frame's movement
constexpr size_t kMoveWeight = 0xbf;                 // byte, bit 1

// Looking up and down: what the camera's input handler (0x4e85f0) stores.
constexpr size_t kCameraInputZoom = 0x68;            // right stick or mouse, for the distance
constexpr size_t kCameraInputPitch = 0x6c;           // the same for first person
constexpr uintptr_t kInvertPitch = 0x7c2fe3;         // byte, the game's option; when set, up is negative there
constexpr size_t kCameraInputReturn = 0x78;          // 1 while "camera behind the character" is held
constexpr size_t kCameraInputYaw = 0x64;             // left and right, for every camera
constexpr size_t kCameraRecord = 0x38;               // the set it uses
constexpr uintptr_t kCameraValue = 0x518580;         // eax = number, ecx = set
constexpr uintptr_t kStickDirectionReturn = 0x4e8d0f; // after the calls that turn the left stick
constexpr uintptr_t kStickStoredReturn = 0x429282;    // into a direction, the second after a camera cut

// Aiming in first person (see docs/TECHNICAL.md).
constexpr uintptr_t kSensitivity = 0x739598;         // float, the game's option, 1 at first, 0.4 after restoring the defaults
constexpr uintptr_t kAutoAimPitch = 0x7c2f2e;        // byte, the game's option "First Person Y Auto Target"
constexpr uintptr_t kPadControl = 0x808da4;          // CGamePadControlComponent*
constexpr size_t kPadCharacter = 0x248;              // the character it controls
constexpr size_t kPadStickPitch = 0x1b4;             // right stick, up and down
constexpr size_t kCharacterTurn = 0x8c;              // CTurnController*
constexpr size_t kCharacterArbiter = 0x90;           // CCharacterArbiter*
constexpr uint32_t kFirstPersonTurning = 0x400000;   // its +0x50: the right stick turns the character
constexpr uintptr_t kTurnTable = 0x6d48d4;           // CTurnController
constexpr int kTurnUpdate = 15;                      // thiscall, stack: the time, seconds at +0xc
constexpr uintptr_t kTurnUpdateCode = 0x4b7000;
constexpr size_t kTurnDirection = 0x3c;
constexpr uintptr_t kFirstPersonCameras[] = {0x6db5dc, 0x6db78c};  // combat, exploration
constexpr uintptr_t kFirstPersonUpdateCode[] = {0x5a0260, 0x5a5290};

// Window class the renderer creates (0x68d970).
constexpr const char* kRenderWindowClass = "Render Window";

// Code bytes that must match before anything is patched.
struct Signature {
    uintptr_t address;
    unsigned char bytes[8];
    size_t size;
    size_t reloc;  // offset of an absolute imm32 the loader relocates; 0: none
};
constexpr Signature kSignatures[] = {
    {0x68c7dd, {0x68, 0x8c, 0x23, 0x6c, 0x00}, 5, 1},     // push "Resolution"
    {0x68da62, {0xff, 0x15, 0x20, 0xa2, 0x69, 0x00}, 6, 2},  // call CreateWindowExA
    {0x5dca2f, {0xff, 0x15, 0xa0, 0xa2, 0x69, 0x00}, 6, 2},  // call Direct3DCreate9
    {0x68bcd4, {0x68, 0x1c, 0x22, 0x6c, 0x00}, 5, 1},     // push "relax_audio_cap"
};
// Only the in-game settings pages need these.
constexpr Signature kMenuSignatures[] = {
    {0x51d9a0, {0x83, 0xec, 0x40, 0x53, 0x55, 0x8b, 0x6c, 0x24}, 8, 0},
    {0x51e4a0, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec}, 8, 0},
    {0x57d3c0, {0x53, 0x55, 0x56, 0x8b, 0xf1, 0x8b, 0x96, 0xb4}, 8, 0},
    {0x57d720, {0x53, 0x55, 0x8d, 0x86, 0xb0, 0x00, 0x00, 0x00}, 8, 0},
    {0x57d7a0, {0x83, 0xec, 0x08, 0x53, 0x8b, 0x5c, 0x24, 0x10}, 8, 0},
    {0x5b9fc0, {0x55, 0x8b, 0x6c, 0x24, 0x08, 0x85, 0xed, 0x0f}, 8, 0},
    {0x40b140, {0xc7, 0x06, 0x00, 0x00, 0x00, 0x00, 0x85, 0xc0}, 8, 0},
    {0x51d0a0, {0x53, 0x8b, 0xd9, 0x8b, 0x4c, 0x24, 0x08, 0x83}, 8, 0},
};
// Only controller hot-plugging and icons need these.
constexpr Signature kPadSignatures[] = {
    {0x68d3ba, {0xff, 0x15, 0x68, 0xa2, 0x69, 0x00}, 6, 2},        // call XInputGetState
    {0x5c6dd0, {0xff, 0x15, 0x68, 0xa2, 0x69, 0x00}, 6, 2},        // call XInputGetState
    {0x5d84e0, {0x56, 0x68, 0x18, 0x40, 0x76, 0x00}, 6, 2},        // push &texture lock
    {0x5d84f8, {0x8b, 0x34, 0x85, 0x68, 0x3f, 0x76, 0x00}, 7, 3},  // mov esi, texture chains[eax]
};
// Only the Alt+F4 question needs these.
constexpr Signature kQuitSignatures[] = {
    {0x41dbe0, {0x56, 0x8b, 0x35, 0x68, 0x8d, 0x80, 0x00}, 7, 3},  // mov esi, quit screen
    {0x41d8b0, {0xa1, 0x8c, 0x2f, 0x7c, 0x00, 0x85, 0xc0}, 7, 1},
    {0x41d700, {0x53, 0x8b, 0x5c, 0x24, 0x08, 0x57, 0x8b, 0x3d}, 8, 0},
    {0x41d780, {0x8b, 0x46, 0x10, 0xb9, 0x01, 0x00, 0x00, 0x00}, 8, 0},  // confirm: switch on the state
};
// Only the shadow size needs these.
constexpr Signature kShadowSignatures[] = {
    {0x62cda0, {0x33, 0xc0, 0x53, 0x55, 0x8b, 0x6c, 0x24, 0x0c}, 8, 0},
    {0x62ceb0, {0x8b, 0x4e, 0x04, 0x85, 0xc9, 0x74, 0x08, 0x8b}, 8, 0},
    {0x6124cc, {0x68, 0x00, 0x04, 0x00, 0x00, 0xbf, 0x00, 0x04}, 8, 0},  // the 1024 map
    {0x612518, {0xbd, 0x00, 0x02, 0x00, 0x00}, 5, 0},                    // the 512 maps
    {0x6124dd, {0xa3, 0x64, 0xdd, 0x7a, 0x00}, 5, 1},
};

// Only the pictures in text need these.
constexpr Signature kTextImageSignatures[] = {
    {0x522b68, {0x8d, 0x44, 0x24, 0x5c, 0x50, 0x8b, 0xce, 0xff}, 8, 0},
    {0x522b6f, {0xff, 0xd2, 0xd9, 0x44, 0x24, 0x10}, 6, 0},
    {0x522bbe, {0xd9, 0x47, 0x30}, 3, 0},                                // edi is the <img> node
    {0x5d6780, {0x53, 0x56, 0x57, 0x8b, 0xf9, 0x8b, 0x77, 0x04}, 8, 0},  // the size function
};

// The main loop and what decides whether the player is in control.
constexpr Signature kMainLoopSignatures[] = {
    {0x68dbea, {0x8d, 0x44, 0x24, 0x5c, 0x50, 0xff, 0xd7, 0x85}, 8, 0},  // call PeekMessageA
    {0x41d8b0, {0xa1, 0x8c, 0x2f, 0x7c, 0x00, 0x85, 0xc0}, 7, 1},
    {0x49cb4d, {0x83, 0x7d, 0x44, 0x00}, 4, 0},                          // main menu enabled
    {0x427480, {0x8a, 0x41, 0x28, 0xc3}, 4, 0},                          // CGameSpeed::IsGamePaused
};
// Falls out of the level.
constexpr Signature kRecoverySignatures[] = {
    {0x403050, {0xd9, 0x41, 0x18, 0xd9, 0x02, 0xda, 0xe9}, 7, 0},
    {0x510f90, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0, 0x81, 0xec}, 8, 0},
    {0x4d6879, {0x53, 0x8b, 0x5c, 0x24, 0x3c, 0x55, 0x8b, 0x6c}, 8, 0},              // the place to get off
    {0x4d5e9e, {0xc7, 0x46, 0x68, 0x0d, 0x00, 0x00, 0x00}, 7, 0},              // the animation of getting off has ended
    {0x4d5ec2, {0x83, 0xc9, 0x02, 0x89, 0x48, 0x2c}, 6, 0},                    // the ground is solid again
    {0x4d5ece, {0x80, 0x88, 0xbf, 0x00, 0x00, 0x00, 0x02}, 7, 0},              // and the weight is back
    {0x4d5297, {0x83, 0x48, 0x2c, 0x07}, 4, 0},                                // the end of a climb
    {0x4c480c, {0x89, 0x43, 0x20}, 3, 0},                                      // the ground touched
};
// Only the view angle and the camera distance need these.
constexpr Signature kCameraSignatures[] = {
    {0x4e8360, {0x51, 0x53, 0x56, 0x8b, 0xf0, 0x83, 0x7e, 0x3c}, 8, 0},
    {0x436900, {0xa3, 0x30, 0x2f, 0x7c, 0x00, 0xc3}, 6, 1},                    // the manager's constructor
    {0x518938, {0x8b, 0x35, 0x18, 0x30, 0x7c, 0x00}, 6, 2},                    // mov esi, first set
    {0x519e51, {0x8b, 0x1d, 0x20, 0x30, 0x7c, 0x00}, 6, 2},                    // mov ebx, the file
    {0x51935d, {0x83, 0x4b, 0x10, 0x02}, 4, 0},                                // the mark of a temporary set
    {0x518850, {0x33, 0xc0, 0x33, 0xc9, 0x53, 0x8d, 0x50, 0x01}, 8, 0},        // place of a value in a set
    {0x5185b6, {0xe8, 0x95, 0x02, 0x00, 0x00, 0x8b, 0x57, 0x44}, 8, 0},
};
// Only the proportions and size of the interface need these.
constexpr Signature kUiSignatures[] = {
    {0x5daad3, {0xa1, 0xa4, 0xec, 0x74, 0x00, 0xd1, 0xf8}, 7, 1},              // mov eax, layout width
    {0x5daaf4, {0xbf, 0xe8, 0xda, 0x80, 0x00}, 5, 1},                          // mov edi, batches
    {0x5db334, {0xff, 0xd2, 0x83, 0xc6, 0x0c, 0x3b, 0xf7, 0x72}, 8, 0},        // call DrawPrimitive
    {0x5d3a43, {0xdb, 0x05, 0x9c, 0xec, 0x74, 0x00}, 6, 2},                    // fild width
    {0x5d3a62, {0x80, 0xbf, 0xe4, 0x00, 0x00, 0x00, 0x00}, 7, 0},              // camera without perspective
    {0x5e3e56, {0xa1, 0x28, 0x36, 0x7c, 0x00, 0x81, 0xec}, 7, 1},              // mov eax, camera in use
    {0x5e3fff, {0xff, 0xd0, 0x33, 0xf6}, 4, 0},                                // call SetVertexShaderConstantF
    {0x5e4a50, {0x83, 0xec, 0x38, 0x53, 0x8b, 0xd9, 0x0f, 0xb6}, 8, 0},
    {0x40a5f8, {0x8b, 0x57, 0x78}, 3, 0},                                      // the markers' scene
    {0x40a5ff, {0x89, 0x42, 0x7c}, 3, 0},                                      // gets the world's camera
    {0x5bf3cf, {0xa3, 0xec, 0x30, 0x7c, 0x00}, 5, 1},                          // the movie
};
constexpr Signature kVoiceSignatures[] = {
    {0x680b90, {0x8b, 0x44, 0x24, 0x04, 0x53, 0x8b, 0x58, 0x1c}, 8, 0},        // number of a cue by name
    {0x681610, {0x8b, 0x44, 0x24, 0x08, 0x85, 0xc0, 0x74, 0x21}, 8, 0},        // play a cue
    {0x680c30, {0x83, 0x7c, 0x24, 0x08, 0xff, 0x56, 0x75, 0x44}, 8, 0},        // stop a cue
    {0x68af0d, {0x8b, 0x10, 0x8b, 0x52, 0x04}, 5, 0},                          // the game calls by table
};
constexpr Signature kCameraSpringSignatures[] = {
    {0x47b6e0, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0, 0x81, 0xec}, 8, 0},
    {0x47d5b7, {0xd8, 0x4e, 0x0c, 0xd8, 0x4e, 0x0c}, 6, 0},                    // height: the time, twice
    {0x47cae0, {0xd9, 0x46, 0x0c}, 3, 0},                                      // distance
    {0x47caeb, {0xd9, 0x46, 0x0c, 0xde, 0xca}, 5, 0},
};
constexpr Signature kCameraCollisionSignatures[] = {
    {0x4e8a90, {0x51, 0x53, 0x55, 0x56, 0x8b, 0x74, 0x24, 0x1c}, 8, 0},        // the camera's sweep
    {0x4e8b5c, {0xa1, 0x6c, 0xf7, 0x80, 0x00, 0x8b, 0x08, 0xd9}, 8, 1},        // reads the part of the way
    {0x534540, {0x85, 0xd2, 0x74, 0x31, 0x8b, 0x42, 0x08, 0x83}, 8, 0},
    {0x53461a, {0x8b, 0x40, 0x34, 0xd9, 0x98, 0xc0, 0x00, 0x00}, 8, 0},        // sets the node's position
    {0x556efb, {0x8b, 0x88, 0xc0, 0x00, 0x00, 0x00, 0x89, 0x4b}, 8, 0},        // the frame starts from it
    {0x47bd27, {0x8b, 0x46, 0x04, 0xb9, 0x10, 0x00, 0x00, 0x00}, 8, 0},        // the character into the data
    {0x47c190, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x8b, 0x45}, 8, 0},
    {0x59daf0, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0, 0x8b, 0x45}, 8, 0},
    {0x5a2f00, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0, 0x8b, 0x45}, 8, 0},
};

constexpr Signature kCameraTiltSignatures[] = {
    {0x4e86de, {0x80, 0x3d, 0xe3, 0x2f, 0x7c, 0x00, 0x00}, 7, 2},              // compares the option for inverting
    {0x4e871c, {0xd9, 0x56, 0x6c, 0x74, 0x0a}, 5, 0},                          // the input for first person
    {0x4e873b, {0xd9, 0x5e, 0x68, 0x84, 0xc0}, 5, 0},                          // the input for the distance
    {0x4e88aa, {0xd9, 0x5e, 0x78, 0xc6, 0x86, 0x06, 0x01}, 7, 0},              // the button for the return
    {0x47cbc1, {0xd9, 0x42, 0x68, 0xd8, 0x88, 0xd8, 0x04, 0x00}, 8, 0},        // the distance reads its input
    {0x59dd1d, {0xd9, 0x46, 0x68}, 3, 0},                                      // also in combat
    {0x5346fd, {0x8d, 0xb8, 0x90, 0x00, 0x00, 0x00, 0xb9, 0x10}, 8, 0},        // sets the node's matrix
    {0x55874b, {0xd9, 0x80, 0xb0, 0x00, 0x00, 0x00}, 6, 0},                    // its third row is the view
    {0x4e8d09, {0xff, 0x15, 0xb4, 0xa2, 0x69, 0x00}, 6, 2},                    // call D3DXVec3TransformCoord
    {0x42927c, {0xff, 0x15, 0xb4, 0xa2, 0x69, 0x00}, 6, 2},
};
constexpr Signature kCameraTurnSignatures[] = {
    {0x47cd01, {0xd8, 0x4f, 0x64, 0xd9, 0x5c, 0x24, 0x14, 0xd9}, 8, 0},        // the third-person cameras turn by their input
    {0x47cd61, {0xd9, 0x47, 0x64}, 3, 0},
};
constexpr Signature kAimSignatures[] = {
    {0x428f75, {0xd9, 0x05, 0x98, 0x95, 0x73, 0x00}, 6, 2},                    // the option for the sensitivity
    {0x428f8f, {0xd8, 0x8b, 0xb0, 0x01, 0x00, 0x00}, 6, 0},                    // times the stick
    {0x429014, {0xdc, 0x0d, 0xa0, 0x3c, 0x6e, 0x00}, 6, 2},                    // times 0.03, no time
    {0x42904b, {0xd9, 0x5e, 0x3c, 0xd9, 0xee, 0xd9, 0x5e, 0x40}, 8, 0},        // the direction to turn to
    {0x427998, {0xd9, 0x45, 0x0c, 0xd9, 0x9f, 0x88, 0x01, 0x00}, 8, 0},        // the stick, up and down
    {0x4b7000, {0x83, 0xec, 0x14, 0x55, 0x57, 0x8b, 0xf9, 0xd9}, 8, 0},
    {0x4b78b0, {0xf7, 0x40, 0x50, 0x00, 0x00, 0x40, 0x00, 0x57}, 8, 0},        // turning in first person
    {0x4b7193, {0xd9, 0x42, 0x0c, 0x51, 0xd9, 0x1c, 0x24, 0x57}, 8, 0},        // the seconds
    {0x4e8658, {0xd9, 0x05, 0x98, 0x95, 0x73, 0x00}, 6, 2},                    // the cameras' input has it too
    {0x5a0260, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec}, 8, 0},
    {0x5a03a7, {0xd9, 0x47, 0x6c}, 3, 0},                                      // combat: up and down
    {0x5a03c0, {0xd9, 0x47, 0x64}, 3, 0},                                      // compared with left and right
    {0x5a03e8, {0xd9, 0x47, 0x6c, 0x68, 0x94, 0x00, 0x00, 0x00}, 8, 0},        // squared, times value 0x94
    {0x5a0436, {0x80, 0x3d, 0x2e, 0x2f, 0x7c, 0x00, 0x00}, 7, 2},              // the option for auto-aim
    {0x5a5290, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec}, 8, 0},
    {0x5a53d0, {0xd9, 0x47, 0x64, 0xd9, 0x5c, 0x24, 0x0c, 0xd9}, 8, 0},        // exploration: both
    {0x5a53d7, {0xd9, 0x47, 0x6c, 0xd9, 0x5c, 0x24, 0x10}, 7, 0},
    {0x518580, {0x56, 0x8b, 0xf0, 0x57, 0x8b, 0xf9, 0x8b, 0xce}, 8, 0},
};

}  // namespace sfx::game
