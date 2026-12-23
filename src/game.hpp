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

// Looking up and down: what the camera's input handler (0x4e85f0) stores.
constexpr size_t kCameraInputYaw = 0x64;             // right stick or mouse, sideways
constexpr size_t kCameraInputZoom = 0x68;            // right stick or mouse, for the distance
constexpr size_t kCameraInputPitch = 0x6c;           // the same for first person
constexpr uintptr_t kInvertPitch = 0x7c2fe3;         // byte, the game's option; when set, up is negative there
constexpr size_t kCameraInputReturn = 0x78;          // 1 while "camera behind the character" is held
constexpr uintptr_t kStickDirectionReturn = 0x4e8d0f; // after the calls that turn the left stick
constexpr uintptr_t kStickStoredReturn = 0x429282;    // into a direction, the second after a camera cut

// Aiming skills (see docs/TECHNICAL.md).
constexpr uintptr_t kPadControl = 0x808da4;          // CGamePadControlComponent*
constexpr uintptr_t kPadControlTable = 0x6c9f5c;
constexpr uintptr_t kPadControlUpdate = 0x427cf0;    // place 1; thiscall, stack: the state of this frame
constexpr uintptr_t kFirstPerson = 0x808da8;         // object, +0xa0 bit 0: first person
constexpr size_t kPadStickX = 0x50, kPadStickY = 0x68;  // last events of the left stick, repeated each frame
constexpr size_t kPadMode = 0x80;                    // 1: the character is controlled
constexpr size_t kPadTargetTime = 0x1d8;             // seconds left for aiming a skill
constexpr size_t kPadEntity = 0x248;
constexpr size_t kEntityName = 0x38;                 // counted name, +4: the characters
constexpr size_t kEntityNode = 0x44;
constexpr size_t kEntityTurning = 0x8c;              // CTurnController*
constexpr size_t kEntityArbiter = 0x90;
constexpr size_t kEntityTargeter = 0xac;
constexpr size_t kNodeFacing = 0x50;                 // the way the character faces
constexpr size_t kTargeterDirection = 0x48;
constexpr uintptr_t kFace = 0x4b6e50;                // edi = turning, eax = direction, stack: 1 at once, 0 bit by bit
constexpr size_t kEntitySkill = 0xd8;                // CSkill*
constexpr uint32_t kArbiterStrafes = 0x400000;       // in its flags at +0x50
constexpr size_t kSkillInfo = 0x3c;                  // one pointer per skill
constexpr int kSkillSlots = 12;
constexpr size_t kSkillActive = 0x6c;
constexpr size_t kSkillIndex = 0x70;
constexpr size_t kSkillInfoNumber = 0xc;             // the number in the script's name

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
constexpr Signature kSkillAimSignatures[] = {
    {0x427cf0, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec}, 8, 0},
    {0x427f8b, {0xd8, 0x93, 0xd8, 0x01, 0x00, 0x00, 0xdf, 0xe0}, 8, 0},        // the time left for aiming
    {0x427fdd, {0xd9, 0x43, 0x5c}, 3, 0},                                      // stops turning when both
    {0x427feb, {0xd9, 0x43, 0x74}, 3, 0},                                      // values are 0
    {0x428114, {0x8b, 0x17, 0x8b, 0x12, 0x8d, 0x43, 0x50, 0x50}, 8, 0},        // repeats the two events
    {0x428124, {0x8d, 0x4b, 0x68}, 3, 0},
    {0x4278fc, {0x83, 0xf8, 0x29, 0x75, 0x14}, 5, 0},                          // sideways
    {0x427915, {0x83, 0xf8, 0x28}, 3, 0},                                      // forwards
    {0x428b4b, {0xd9, 0x83, 0xa0, 0x01, 0x00, 0x00, 0xd9, 0xe1}, 8, 0},        // walks and turns with them
    {0x428bc2, {0xe8, 0xa9, 0x24, 0x0b, 0x00}, 5, 0},                          // or stands still
    {0x42800a, {0x8b, 0xba, 0x8c, 0x00, 0x00, 0x00}, 6, 0},                    // the turning of the character
    {0x4b6e50, {0x83, 0xec, 0x1c, 0x80, 0x7f, 0x4a, 0x06, 0x56}, 8, 0},
    {0x4b6efd, {0x80, 0x7c, 0x24, 0x24, 0x00}, 5, 0},                          // at once or not
    {0x42906d, {0x8b, 0x83, 0xac, 0x00, 0x00, 0x00, 0x8b, 0x5b}, 8, 0},        // the targeter gets the facing
    {0x429097, {0x89, 0x48, 0x48}, 3, 0},
    {0x42959f, {0xd9, 0x99, 0xd8, 0x01, 0x00, 0x00}, 6, 0},                    // starts aiming
    {0x40a190, {0xa1, 0xa4, 0x8d, 0x80, 0x00}, 5, 1},                          // mov eax, the controls
    {0x4282ec, {0xa1, 0xa8, 0x8d, 0x80, 0x00}, 5, 1},                          // and first person
    {0x4282f1, {0xf6, 0x80, 0xa0, 0x00, 0x00, 0x00, 0x01}, 7, 0},
    {0x4b4f81, {0x8b, 0x57, 0x70, 0x89, 0x74, 0x24, 0x1c, 0x89}, 8, 0},        // the skill in use
    {0x4b4f8c, {0x8b, 0x44, 0x97, 0x3c, 0x8b, 0x48, 0x0c, 0x51}, 8, 0},        // and its number
    {0x43ae3d, {0x8b, 0x49, 0x0c, 0x81, 0xe6, 0xff, 0x1f, 0x00}, 8, 0},        // the character's name
    {0x47cd01, {0xd8, 0x4f, 0x64}, 3, 0},                                      // the camera turns with its input
};

}  // namespace sfx::game
