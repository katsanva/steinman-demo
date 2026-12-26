#pragma once
// BioShock Remastered (BioshockHD.exe, md5 2fa2b8826c28b7b186013acd918630d1, Steam appid 409710) addresses this plugin
// uses, as RVAs from the exe's base, and the bytes engine::is_supported_build() checks before the hook goes in. Each
// comment says how the address was found. Another build of the exe moves them: the check then fails and logs which one.

#include <cstdint>

namespace patterns {

// eventPlayerCalcView: thiscall(APlayerController*, AActor** viewActor, FVector* camLoc, FRotator* camRot), ret 0xC.
// The address the FName chain of the event's name resolves to, and the one UCameraDamageFactory::CalculatePhoto
// (+0x26A070) calls for the view it projects a photo with. The scene build calls it once a frame on the game thread.
// Prologue: push ebp / mov ebp,esp / and esp,-8 / sub esp,24h.
inline constexpr uint32_t kPlayerCalcViewRva = 0x1C37D0;
inline constexpr uint8_t kPlayerCalcViewPrologue[9] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x24};

// The FName constructor: thiscall(this = the FName to fill, const TCHAR* text, int findType, int 1), ret 0xC.
// findType 1 adds a name that is not in GNames yet. Its head holds absolute addresses, which change when Windows loads
// the exe at another base, so the check starts after them, at +0x1E: push esi; mov [ebp-10h],eax; mov esi,ecx;
// add eax,4; push eax; call [import].
inline constexpr uint32_t kFNameCtorRva = 0x6FCF70;
inline constexpr uint32_t kFNameCtorBodyOffset = 0x1E;
inline constexpr uint8_t kFNameCtorBody[12] = {0x56, 0x89, 0x45, 0xF0, 0x8B, 0xF1, 0x83, 0xC0, 0x04, 0x50, 0xFF, 0x15};

// UObject::FindFunction(FName name /* by value, 8 bytes */, UBOOL global), ret 0xC. Found by its shape: the `ret 0xC`
// callee followed within a few instructions by `call [reg+0xC]` (ProcessEvent) at 70 sites. Null for a name the class
// lacks, and until the engine's two script-ready globals are set. Head: push ebp; mov ebp,esp; and esp,-8; cmp [g],0.
inline constexpr uint32_t kFindFunctionRva = 0x6E5820;
inline constexpr uint8_t kFindFunctionPrologue[8] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0x3D};

// AActor::ProcessEvent(UFunction*, void* parms, void* result), ret 0xC, vtable slot 3. It returns without calling
// unless the actor's level (+0xF8) has begun play. Head: push ebp; mov ebp,esp; mov eax,[ecx+0xF8].
inline constexpr uint32_t kProcessEventRva = 0x380350;
inline constexpr uint8_t kProcessEventPrologue[9] = {0x55, 0x8B, 0xEC, 0x8B, 0x81, 0xF8, 0x00, 0x00, 0x00};
inline constexpr uint32_t kProcessEventVtableSlot = 3;
// UFunction::iNative (uint16), the N of a script declaration `native(N)`. UObject::ProcessEvent (+0x725EF0, where the
// one above ends up) returns without calling when it is not 0. UFunction::Bind (+0x706030) gives such a function its
// code from the table of numbered natives, so only that test keeps it from running.
inline constexpr uint32_t kFunctionNativeNumberOffset = 0xB4;

// FindField(UStruct*, const TCHAR* name) -> UProperty*, __fastcall: the console's GET/SET look a property up with it
// (the function that logs "Unrecognized property %s", +0x6FAC20). It walks the struct's fields up the super chain and
// returns only properties. Body at +0x18: sub esp,20h; mov [ebp-18h],ecx; push ebx; mov ebx,edx.
inline constexpr uint32_t kFindFieldRva = 0x1B35E0;
inline constexpr uint32_t kFindFieldBodyOffset = 0x18;
inline constexpr uint8_t kFindFieldBody[9] = {0x83, 0xEC, 0x20, 0x89, 0x4D, 0xE8, 0x53, 0x8B, 0xDA};
inline constexpr uint32_t kPropertyOffsetOffset = 0x74; // UProperty::Offset: SET passes it on as the value's offset

// StaticFindObject(UClass*, UObject* outer, const TCHAR* name, BOOL exactClass), cdecl: the console's SET finds its
// class with it (the call before "Unrecognized class %s", +0x6EA910). The head is checked after the relocated SEH push.
inline constexpr uint32_t kStaticFindObjectRva = 0x6E7520;
inline constexpr uint8_t kStaticFindObjectHead[10] = {0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25};
inline constexpr uint32_t kStaticFindObjectHeadAt = 0xA;

// UObject::StaticLoadObject(UClass*, UObject* outer, const TCHAR* name, const TCHAR* file, DWORD flags, UPackageMap*,
// ?), cdecl, called from execDynamicLoadObject (+0x724810). In the seek-free build it throws ObjectNotFound (+0x6EC422)
// unless flags & 0xA0000 skip that find. Head as StaticFindObject's.
inline constexpr uint32_t kStaticLoadObjectRva = 0x6EC3A0;
// The BeginLoad depth: StaticLoadObject adds one; EndLoad runs the PostLoads when it drops back from 1.
inline constexpr uint32_t kLoadDepthRva = 0x187D88C;
inline constexpr uint32_t kEndLoadRva = 0x6EC9A0;
// GObjLoaders, the open linkers (TArray<ULinkerLoad*>: data, then count), as GetPackageLinker (+0x6EBAF0) walks it;
// a linker's file name (FString) is at +0xAC.
inline constexpr uint32_t kObjLoadersRva = 0x1897E74;
inline constexpr uint32_t kLinkerFilenameOffset = 0xAC;

// AActor::Spawn, the C++ behind Actor.Spawn: the native table entry "intAActorexecSpawn" gets its exec thunk
// (+0x55AA10) from a static initializer, and the thunk unpacks the script's parameters and calls this.
// thiscall(this = the spawning actor, UClass*, AActor* owner, const FVector* location, const FRotator* rotation,
// int bNoCollisionFail, FName spawnTag by value, FName spawnLabel by value), ret 0x24: the new actor or null.
inline constexpr uint32_t kActorSpawnRva = 0x55A920;
inline constexpr uint8_t kActorSpawnPrologue[16] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x83, 0x7D,
                                                    0x08, 0x00, 0x53, 0x56, 0x57, 0x89, 0x4D, 0xFC};

// UGameEngine and its console: [kGameEnginePtrRva] is the engine, whose vtable is the one RTTI names UGameEngine.
// UGameEngine::Exec (found from the SERVERTRAVEL / SAVEGAME ParseCommand cluster, ret 8) takes `this` as its FExec
// subobject at +0x40: (const TCHAR* cmd, FOutputDevice& ar).
inline constexpr uint32_t kGameEnginePtrRva = 0x1885DE4;
inline constexpr uint32_t kEngineVtableRva = 0x1186F18;
inline constexpr uint32_t kEngineExecRva = 0x4D3A10;
inline constexpr uint32_t kEngineExecThisOffset = 0x40;

// Object and actor layout.
inline constexpr uint32_t kUObjectClassOffset = 0x30; // UClass*
inline constexpr uint32_t kActorLocOffset = 0x1D8;    // AActor::Location (FVector), from APawn::GetViewPoint

} // namespace patterns
