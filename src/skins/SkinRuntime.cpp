#include <windows.h>
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void WINAPI ArcticDiagStr(const char* text);
extern "C" void WINAPI ArcticDiag(const char* fmt, ...);
#include "src/visuals/esp/SoundEsp.hpp"
#include "src/skins/SkinRuntime.hpp"
#include "src/visuals/environment/NightMode.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/visuals/esp/NativeRadar.hpp"
#include "src/misc/NativeUtilityEffects.hpp"
#include "src/skins/SkinApplyCore.hpp"
#include "src/skins/SkinRefreshBindings.hpp"
#include "src/runtime/Performance.hpp"
#include "src/runtime/XorStr.hpp"
#include "src/skins/MusicKits.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/rage/RageBot.hpp"
#include "src/settings/AppConfig.hpp"
#include "third_party/lootline/ArcticLootlineAdapter.hpp"
#include "third_party/lootline/game_inventory.h"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>
#include <cstddef>
#include <deque>
#include <map>
#include <mutex>
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr XorArr<11, 'a'> kClientDll{"client.dll"};
constexpr XorArr<12, 'b'> kEngineDll{"engine2.dll"};
constexpr XorArr<17, 'c'> kSchemaDll{"schemasystem.dll"};
constexpr XorArr<10, 'd'> kTier0Dll{"tier0.dll"};
constexpr XorArr<16, 'e'> kCreateInterface{"CreateInterface"};
constexpr XorArr<17, 'f'> kClientV2{"Source2Client002"};
constexpr XorArr<19, 'g'> kMemAlloc{"MemAlloc_AllocFunc"};
constexpr XorArr<18, 'h'> kMemFree{"MemAlloc_FreeFunc"};
constexpr XorArr<19, 'i'> kHudSelection{"HudWeaponSelection"};
constexpr XorWArr<11, 'j'> kClientDllW{L"client.dll"};
constexpr XorWArr<12, 'k'> kEngineDllW{L"engine2.dll"};
constexpr XorWArr<17, 'l'> kSchemaDllW{L"schemasystem.dll"};
constexpr XorWArr<10, 'm'> kTier0DllW{L"tier0.dll"};

// Status corpus. One static buffer per constant, sized exactly; only one is
// live per expression.
constexpr XorArr<sizeof("Select a finish, then add it to your local inventory."), 'n'> kStIdle{
    "Select a finish, then add it to your local inventory."};
constexpr XorArr<sizeof("Skins: "), 'o'> kStSkins{"Skins: "};
constexpr XorArr<sizeof("Skins: created inventory item cannot be read back; finish not applied."), 'p'> kStUnreadable{
    "Skins: created inventory item cannot be read back; finish not applied."};
constexpr XorArr<sizeof("Skins: item paint mismatch (requested kit "), 'q'> kStMismatch{
    "Skins: item paint mismatch (requested kit "};
constexpr XorArr<sizeof(", inventory kit "), 'r'> kStInvKit{", inventory kit "};
constexpr XorArr<sizeof(", seed "), 's'> kStSeed{", seed "};
constexpr XorArr<sizeof(", wear "), 't'> kStWear{", wear "};
constexpr XorArr<sizeof("). Finish not applied."), 'u'> kStNotApplied{"). Finish not applied."};
constexpr XorArr<sizeof("Local item created, but the inventory file could not be saved."), 'v'> kStSaveFail{
    "Local item created, but the inventory file could not be saved."};
constexpr XorArr<sizeof("knife subclass field unresolved."), 'w'> kStSubclassField{"knife subclass field unresolved."};
constexpr XorArr<sizeof("knife subclass update failed."), 'x'> kStSubclassFail{"knife subclass update failed."};
constexpr XorArr<sizeof("paint-kit metadata unavailable or mismatched; finish reverted."), 'y'> kStPaintMeta{
    "paint-kit metadata unavailable or mismatched; finish reverted."};
constexpr XorArr<sizeof("mesh schema or scene node unavailable; finish reverted."), 'z'> kStMeshSchema{
    "mesh schema or scene node unavailable; finish reverted."};
constexpr XorArr<sizeof("knife model update failed; finish reverted."), 'A'> kStModelFail{
    "knife model update failed; finish reverted."};
constexpr XorArr<sizeof("subclass or mesh update failed; finish reverted."), 'B'> kStMeshFail{
    "subclass or mesh update failed; finish reverted."};
constexpr XorArr<sizeof("material builder failed; finish reverted."), 'C'> kStBuildFail{
    "material builder failed; finish reverted."};
constexpr XorArr<sizeof("rebuilt mesh mask unavailable; finish reverted."), 'D'> kStMaskFail{
    "rebuilt mesh mask unavailable; finish reverted."};
constexpr XorArr<sizeof("Skins: waiting to detach owned attributes before cleanup."), 'E'> kStDetachWait{
    "Skins: waiting to detach owned attributes before cleanup."};
constexpr XorArr<sizeof("Skins: knife model path unavailable."), 'F'> kStKnifePath{
    "Skins: knife model path unavailable."};
constexpr XorArr<sizeof("Skins: item identity changed; pending attribute cleanup."), 'G'> kStIdentity{
    "Skins: item identity changed; pending attribute cleanup."};
constexpr XorArr<sizeof("Skins: mesh group refresh failed."), 'H'> kStMeshRefresh{"Skins: mesh group refresh failed."};
constexpr XorArr<sizeof("Skins: a finish write failed; restoring original item before freeing attributes."), 'I'>
    kStWriteFail{"Skins: a finish write failed; restoring original item before freeing attributes."};
constexpr XorArr<sizeof("Skins: finish, model and mesh group applied; verify appearance in game."), 'J'> kStApplied{
    "Skins: finish, model and mesh group applied; verify appearance in game."};
constexpr XorArr<sizeof("Waiting for CS2's local inventory."), 'K'> kStInvWait{"Waiting for CS2's local inventory."};
constexpr XorArr<sizeof("Music kit: unknown kit ID."), 'L'> kStKitUnknown{"Music kit: unknown kit ID."};
constexpr XorArr<sizeof("Music kit removed from local inventory."), 'M'> kStKitRemoved{
    "Music kit removed from local inventory."};
constexpr XorArr<sizeof("Music kit not found in local inventory."), 'N'> kStKitMissing{
    "Music kit not found in local inventory."};
constexpr XorArr<sizeof("Music kit creation failed: "), 'O'> kStKitCreate{"Music kit creation failed: "};
constexpr XorArr<sizeof("Music kit added, but automatic equipping failed. Try the main-menu loadout."), 'P'>
    kStKitEquipFail{"Music kit added, but automatic equipping failed. Try the main-menu loadout."};
constexpr XorArr<sizeof("Music kit added and equipped locally."), 'Q'> kStKitEquipped{
    "Music kit added and equipped locally."};
constexpr XorArr<sizeof("Music kit added to local inventory."), 'R'> kStKitAdded{"Music kit added to local inventory."};
constexpr XorArr<sizeof("This catalogue item does not yet have a verified item definition."), 'S'> kStNoDefinition{
    "This catalogue item does not yet have a verified item definition."};
constexpr XorArr<sizeof("Live finish override cleared."), 'T'> kStCleared{"Live finish override cleared."};
constexpr XorArr<sizeof("Removed matching local inventory copies."), 'U'> kStRemoved{
    "Removed matching local inventory copies."};
constexpr XorArr<sizeof("Finish could not be created: "), 'V'> kStSelectFail{"Finish could not be created: "};
constexpr XorArr<sizeof("Live finish selected; matching finish and knife model queued."), 'W'> kStSelected{
    "Live finish selected; matching finish and knife model queued."};
constexpr XorArr<sizeof("Item creation failed: "), 'X'> kStCreateFail{"Item creation failed: "};
constexpr XorArr<sizeof("Item added. CS2 could not equip it in this loadout; try from the main menu."), 'Y'>
    kStEquipFail{"Item added. CS2 could not equip it in this loadout; try from the main menu."};
constexpr XorArr<sizeof("Added to your local CS2 inventory."), 'Z'> kStAdded{"Added to your local CS2 inventory."};
constexpr XorArr<sizeof("Invalid finish, wear or team selection."), '1'> kStInvalid{
    "Invalid finish, wear or team selection."};
constexpr XorArr<sizeof("Please wait for the pending items to finish."), '2'> kStPending{
    "Please wait for the pending items to finish."};
constexpr XorArr<sizeof("Queued for the game's inventory update."), '3'> kStQueued{
    "Queued for the game's inventory update."};
constexpr XorArr<sizeof("Inventory unavailable: "), '4'> kStInvUnavailable{"Inventory unavailable: "};
constexpr XorArr<sizeof("Skins: waiting for a matching item schema and runtime offsets."), '5'> kStSchemaWait{
    "Skins: waiting for a matching item schema and runtime offsets."};
constexpr XorArr<sizeof("Skins: unsupported game build or runtime offsets still loading."), '6'> kStUnsupported{
    "Skins: unsupported game build or runtime offsets still loading."};
constexpr XorArr<sizeof("Night Mode: unsupported frame-stage entry."), '7'> kStFrameEntry{
    "Night Mode: unsupported frame-stage entry."};
constexpr XorArr<sizeof("Skins: game-thread hook could not be created."), '8'> kStHookCreate{
    "Skins: game-thread hook could not be created."};
constexpr XorArr<sizeof("Skins: game-thread hook could not be enabled."), '9'> kStHookEnable{
    "Skins: game-thread hook could not be enabled."};
constexpr XorArr<sizeof("Skins: Source2Client interface unavailable."), '!'> kStInterface{
    "Skins: Source2Client interface unavailable."};
constexpr XorArr<sizeof("Skins: material rebuild signature did not match uniquely."), '@'> kStBuildSig{
    "Skins: material rebuild signature did not match uniquely."};
constexpr XorArr<sizeof("Skins: model/subclass/mesh/paint-kit binding did not match uniquely."), '#'> kStBindings{
    "Skins: model/subclass/mesh/paint-kit binding did not match uniquely."};
constexpr XorArr<sizeof("Skins: an engine pointer became unavailable; update skipped."), '$'> kStPointer{
    "Skins: an engine pointer became unavailable; update skipped."};
constexpr XorArr<sizeof("Skins: material update failed at the game frame stage."), '%'> kStApplyFail{
    "Skins: material update failed at the game frame stage."};
constexpr XorArr<sizeof("Skins: glove item view field unresolved."), '&'> kStGloveField{
    "Skins: glove item view field unresolved."};

template <class A> const char* Lit(const A& a) {
    static char buffer[sizeof(a.d)];
    Dec(a, buffer);
    return buffer;
}

using FrameFn = void(__fastcall*)(void*, int);
using BuildFn = void(__fastcall*)(void*, void*, std::int64_t, int, char, char, void*);
FrameFn original = nullptr;
using EquipFn = bool(__fastcall*)(void*, const char*, const char*, const char*);
EquipFn originalEquip = nullptr;
void* equipAddress = nullptr;
bool equipHookInstalled = false;
struct EquipEvent {
    int team;
    std::uint64_t id;
    std::string slot;
};
std::deque<EquipEvent> equipEvents;
std::map<std::pair<int, std::string>, std::uint64_t> equippedSlots;
BuildFn buildSkin = nullptr;
using SetModelFn = void(__fastcall*)(void*, const char*);
using SubclassFn = void(__fastcall*)(void*);
using MeshFn = void(__fastcall*)(void*, std::uint64_t);
using PaintKitFn = uintptr_t(__fastcall*)(void*);
using FreeFn = void(__cdecl*)(void*);
SetModelFn setModel = nullptr;
SubclassFn updateSubclass = nullptr;
MeshFn setMesh = nullptr;
PaintKitFn itemPaintKit = nullptr;
PaintKitFn originalItemPaintKit = nullptr;
bool paintKitHookInstalled = false;
std::atomic<uintptr_t> gloveView{0};
std::atomic<int> glovePaint{0};
using ItemRefreshFn = void(__fastcall*)(void*);
using CompositeRefreshFn = void(__fastcall*)(void*, bool);
ItemRefreshFn invalidateItem = nullptr;
CompositeRefreshFn updateCompositeOwner = nullptr;
CompositeRefreshFn updateCompositeSet = nullptr;
using FindHudFn = uintptr_t(__fastcall*)(const char*);
using ClearHudFn = void(__fastcall*)(uintptr_t, std::int32_t, std::int64_t);
FindHudFn findHud = nullptr;
ClearHudFn clearHud = nullptr;
void* frameAddress = nullptr;
bool frameAddressResolved = false;
ULONGLONG nextSetupAttempt = 0;
int skinSetupAttempts = 0;
constexpr int kMaxSkinSetupAttempts = 3;
// Guns apply before the original callback rebuilds the render model; knives
// have to apply after it. Each stage keeps its own throttle so both run.
ULONGLONG nextApplyGun = 0, nextApplyKnife = 0;
std::atomic<bool> applyRequested{false};
constexpr ULONGLONG kApplyIntervalMs = 250;
// Diagnostics: how far the last apply pass reached. Examined counts weapons the
// loop actually looked at, chosen counts those that resolved a selection.
std::atomic<std::uint32_t> applyExamined{0}, applyChosen{0};
bool inventoryWaitReported = false;
std::recursive_mutex mutex;
std::deque<skin_runtime::ItemRequest> pending;
// [PERF] Counters let the frame hook test for work without taking `mutex`.
std::atomic<std::size_t> pendingCount{0};
std::atomic<std::size_t> equipCount{0};
std::string status = Lit(kStIdle);
// [PERF] Change detection so the render thread can skip the lock and the copy.
std::atomic<std::uint64_t> currentVersion{0};
std::atomic<std::uint64_t> statusVersion{0};
bool installed = false, attempted = false, inventoryLoaded = false;
std::atomic<bool> inventoryInitialized{false};
ULONGLONG inventoryRetryAt = 0;
std::atomic<bool> stopping{false}, cleaned{false};
std::atomic<bool> inspectRequested{false}, skinBindingsReady{false};
skin_runtime::CurrentItem currentItem;
struct LocalItem {
    GameInv::NewItem data;
    int team = 2;
    bool equip = false;
};
std::map<std::pair<int, std::uint16_t>, GameInv::NewItem> liveSelections;
std::map<std::uint64_t, LocalItem> localItems; // Accessed only on the game thread.
using AttributeVector = skin_core::AttributeVector;
struct Attribute {
    std::byte pad[48]{};
    std::uint16_t definition = 0;
    std::uint16_t reserved = 0;
    float value = 0, initial = 0;
    int currency = 0;
    bool bonus = false;
    std::byte tail[7]{};
};
static_assert(sizeof(Attribute) == 72 && sizeof(AttributeVector) == 24);
using AllocFn = void*(__cdecl*)(std::size_t);
// [PERF] tier0 allocators are resolved once instead of per allocation/free.
struct Tier0Mem {
    AllocFn alloc = nullptr;
    FreeFn free = nullptr;
    bool resolved = false;
};
Tier0Mem tier0;
bool EnsureTier0() {
    if (tier0.resolved)
        return tier0.alloc && tier0.free;
    tier0.resolved = true;
    wchar_t wide[10];
    Dec(kTier0DllW, wide);
    const auto module = GetModuleHandleW(wide);
    if (!module)
        return false;
    char allocName[19], freeName[18];
    Dec(kMemAlloc, allocName);
    Dec(kMemFree, freeName);
    tier0.alloc = reinterpret_cast<AllocFn>(GetProcAddress(module, allocName));
    tier0.free = reinterpret_cast<FreeFn>(GetProcAddress(module, freeName));
    return tier0.alloc && tier0.free;
}
struct WeaponBackup {
    uintptr_t item = 0;
    std::uint16_t definition = 0, appliedDefinition = 0;
    std::uint64_t id = 0, applied = 0, previousApplied = 0;
    std::uint32_t account = 0, high = 0, low = 0;
    std::int32_t quality = 0;
    std::uint64_t appliedMesh = 1;
    std::uint16_t modeledDefinition = 0;
    uintptr_t modeledHud = 0;
    uintptr_t subclassOffset = 0;
    std::uint32_t originalSubclass = 0, appliedSubclass = 0;
    AttributeVector attributes{}, networked{};
    uintptr_t customAttributes = 0, originalCustomData = 0, lastHud = 0;
    std::map<uintptr_t, std::uint64_t> meshMasks;
    std::byte fallback[16]{}, name[161]{};
    bool initialized = false, disallow = false, restoreMaterial = false;
    bool materialReady = false;
    ULONGLONG nextMaterialAttempt = 0;
};
std::map<uintptr_t, WeaponBackup> backups;
std::map<uintptr_t, std::pair<std::uint64_t, ULONGLONG>> materialRetries;
constexpr std::uint64_t IdBase = 0x0000710000000000ull;
std::uint64_t nextId = IdBase;

template <class T> bool Read(uintptr_t at, T& value) {
    return local_memory::Read(at, &value, sizeof(value));
}
template <class T> bool Write(uintptr_t at, const T& value) {
    return local_memory::Write(at, &value, sizeof(value));
}
// Assumes `mutex` is already held.
void SetStatusLocked(std::string text) {
    status = std::move(text);
    statusVersion.fetch_add(1, std::memory_order_relaxed);
}
void SetStatus(std::string text) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    SetStatusLocked(std::move(text));
}

std::uint16_t Definition(std::string id) {
    if (id.rfind("weapon_", 0) == 0)
        id.erase(0, 7);
    if (id == "base_weapon-weapon_knife")
        id = "knife";
    static std::map<std::string, std::uint16_t>* idsPtr = nullptr;
    if (!idsPtr)
        idsPtr = new std::map<std::string, std::uint16_t>{{"deagle", 1},
                                                          {"elite", 2},
                                                          {"fiveseven", 3},
                                                          {"glock", 4},
                                                          {"ak47", 7},
                                                          {"aug", 8},
                                                          {"awp", 9},
                                                          {"famas", 10},
                                                          {"g3sg1", 11},
                                                          {"galilar", 13},
                                                          {"m249", 14},
                                                          {"m4a1", 16},
                                                          {"mac10", 17},
                                                          {"p90", 19},
                                                          {"mp5sd", 23},
                                                          {"ump45", 24},
                                                          {"xm1014", 25},
                                                          {"bizon", 26},
                                                          {"mag7", 27},
                                                          {"negev", 28},
                                                          {"sawedoff", 29},
                                                          {"tec9", 30},
                                                          {"taser", 31},
                                                          {"hkp2000", 32},
                                                          {"mp7", 33},
                                                          {"mp9", 34},
                                                          {"nova", 35},
                                                          {"p250", 36},
                                                          {"scar20", 38},
                                                          {"sg556", 39},
                                                          {"ssg08", 40},
                                                          {"knife", 42},
                                                          {"knife_t", 59},
                                                          {"m4a1_silencer", 60},
                                                          {"usp_silencer", 61},
                                                          {"cz75a", 63},
                                                          {"revolver", 64},
                                                          {"bayonet", 500},
                                                          {"knife_css", 503},
                                                          {"knife_flip", 505},
                                                          {"knife_gut", 506},
                                                          {"knife_karambit", 507},
                                                          {"knife_m9_bayonet", 508},
                                                          {"knife_tactical", 509},
                                                          {"knife_falchion", 512},
                                                          {"knife_survival_bowie", 514},
                                                          {"knife_butterfly", 515},
                                                          {"knife_push", 516},
                                                          {"knife_cord", 517},
                                                          {"knife_canis", 518},
                                                          {"knife_ursus", 519},
                                                          {"knife_gypsy_jackknife", 520},
                                                          {"knife_outdoor", 521},
                                                          {"knife_stiletto", 522},
                                                          {"knife_widowmaker", 523},
                                                          {"knife_skeleton", 525},
                                                          {"knife_kukri", 526},
                                                          {"studded_bloodhound_gloves", 5027},
                                                          {"t_gloves", 5028},
                                                          {"ct_gloves", 5029},
                                                          {"sporty_gloves", 5030},
                                                          {"slick_gloves", 5031},
                                                          {"leather_handwraps", 5032},
                                                          {"motorcycle_gloves", 5033},
                                                          {"specialist_gloves", 5034},
                                                          {"studded_hydra_gloves", 5035},
                                                          {"studded_brokenfang_gloves", 4725}};
    const std::map<std::string, std::uint16_t>& ids = *idsPtr;
    auto found = ids.find(id);
    return found == ids.end() ? 0 : found->second;
}
std::uint16_t SkinSelectionKey(std::uint16_t definition) {
    return skin_core::SelectionKey(definition);
}
bool CallCreate(const GameInv::NewItem* item) {
    __try {
        return GameInv::CreateItem(*item);
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
// A successful cache insertion is not proof that the item view exposes its
// requested paint attributes. Fail closed rather than sending partially
// painted items to the material builder.
bool VerifyCreatedFinish(const GameInv::NewItem& requested) {
    if (requested.paintKit <= 0)
        return true;
    GameInv::ItemSnapshot seen;
    if (!GameInv::ReadItem(requested.id, seen)) {
        SetStatus(Lit(kStUnreadable));
        return false;
    }
    if (seen.definition != requested.definition || seen.paintKit != requested.paintKit || seen.seed != requested.seed ||
        std::fabs(seen.wear - requested.wear) > 0.005f) {
        SetStatus(std::string(Lit(kStMismatch)) + std::to_string(requested.paintKit) + Lit(kStInvKit) +
                  std::to_string(seen.paintKit) + Lit(kStSeed) + std::to_string(seen.seed) + Lit(kStWear) +
                  std::to_string(seen.wear) + Lit(kStNotApplied));
        return false;
    }
    return true;
}
bool CallBuild(uintptr_t item, uintptr_t model) {
    runtime_perf::Record(runtime_perf::MaterialBuild, 0);
    // Verified in build 14196: RCX is the item view; RDX is the model entity.
    // Keep the existing material-builder flags separate from the mesh mask.
    __try {
        buildSkin(reinterpret_cast<void*>(item), reinterpret_cast<void*>(model), 0, 2048, 0, 0, nullptr);
        return true;
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
uintptr_t MatchRefreshBinding(uintptr_t client, const skin_refresh::Function& binding) {
    std::array<std::uint8_t, 24> entry{};
    return client && Read(client + binding.rva, entry) && entry == binding.entry ? client + binding.rva : 0;
}
bool InvalidateFinish(uintptr_t item) {
    // The restore path can reach here with a null saved item; the game function
    // dereferences its argument at fixed offsets and faults on a null base.
    if (!invalidateItem || !item)
        return true;
    __try {
        invalidateItem(reinterpret_cast<void*>(item));
        return true;
    } __except (local_memory::Filter(GetExceptionCode())) {
        char line[64];
        std::snprintf(line, sizeof line, "skin: inv fault item=%llu", static_cast<unsigned long long>(item));
        ArcticDiagStr(line);
        return false;
    }
}
bool RefreshComposite(uintptr_t weapon) {
    __try {
        updateCompositeOwner(reinterpret_cast<void*>(weapon + skin_refresh::CompositeOwnerOffset), true);
        if (updateCompositeSet)
            updateCompositeSet(reinterpret_cast<void*>(weapon), false);
        return true;
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
uintptr_t Resolve(uintptr_t list, std::uint32_t handle) {
    if (!list || !handle || handle == 0xffffffffu)
        return 0;
    uintptr_t chunk = 0, entity = 0;
    const unsigned index = handle & 0x7fff;
    if (Read(list + 16 + 8 * (index >> 9), chunk) && chunk)
        Read(chunk + 112 * (index & 511), entity);
    return entity;
}
bool RefreshHudLabel(uintptr_t weapon, uintptr_t list) {
    if (!findHud || !clearHud)
        return false;
    __try {
        char hud[19];
        Dec(kHudSelection, hud);
        const auto element = findHud(hud);
        if (element < 0x98)
            return false;
        const auto selection = element - 0x98;
        int count = 0;
        uintptr_t entries = 0;
        if (!Read(selection + 0x50, count) || count < 1 || count > 64 || !Read(selection + 0x58, entries) || !entries)
            return false;
        for (int i = count - 1; i >= 0; --i) {
            std::uint32_t handle = 0;
            if (Read(entries + uintptr_t(i) * 0x48 + 0x38, handle) && Resolve(list, handle) == weapon) {
                clearHud(selection, i, 0);
                return true;
            }
        }
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
    return false;
}
uintptr_t HudWeapon(uintptr_t pawn, uintptr_t weapon, uintptr_t list) {
    // Pawn HUD-arms handle offset is validated from the live schema before use.
    std::uint32_t armsHandle = 0;
    uintptr_t arms = 0, node = 0, child = 0;
    if (!Read(pawn + 7592, armsHandle) || !(arms = Resolve(list, armsHandle)) || !Read(arms + 816, node) || !node ||
        !Read(node + 64, child))
        return 0;
    for (int i = 0; child && i < 128; ++i) {
        uintptr_t entity = 0, next = 0;
        std::uint32_t owner = 0;
        if (Read(child + 48, entity) && entity && Read(entity + 1312, owner) && Resolve(list, owner) == weapon)
            return entity;
        if (!Read(child + 72, next) || next == child)
            break;
        child = next;
    }
    return 0;
}
struct SkinBindings {
    uintptr_t client = 0, pawn = 0, list = 0;
};
// [PERF] Bindings are stable for the life of a match. Resolving them per call
// meant three GetModuleHandleW walks, a shared_ptr copy and string-keyed map
// lookups on every invocation. Validate once a second instead.
SkinBindings cachedBindings;
ULONGLONG bindingsValidatedAt = 0;
std::mutex bindingsMutex;
constexpr ULONGLONG kBindingsRecheckMs = 1000;
// 0 = unresolved, 1 = unavailable, otherwise combined offset + 2.
std::atomic<std::uint32_t> meshOffsetCache{0};
bool ResolveBindingsFresh(SkinBindings& out) {
    wchar_t wideClient[11], wideEngine[12], wideSchema[17];
    Dec(kClientDllW, wideClient);
    Dec(kEngineDllW, wideEngine);
    Dec(kSchemaDllW, wideSchema);
    const auto client = reinterpret_cast<uintptr_t>(GetModuleHandleW(wideClient));
    const auto engine = reinterpret_cast<uintptr_t>(GetModuleHandleW(wideEngine));
    if (!client || !engine)
        return false;
    const auto offsets = runtime_offsets::Current();
    const bool schema = offsets && offsets->skinLayoutReady && offsets->client == client && offsets->engine == engine;
    int build = 0;
    const auto buildOffset = offsets ? offsets->Global("dwBuildNumber") : build_compatibility::buildNumberOffset;
    if (!Read(engine + buildOffset, build))
        return false;
    // The schema snapshot carries the live globals; a newer build number
    // must not disqualify skins on its own.
    if (schema) {
        const auto pawn = offsets->Global("dwLocalPlayerPawn");
        const auto list = offsets->Global("dwEntityList");
        if (pawn && list) {
            out = {client, pawn, list};
            return true;
        }
    }
    out = {client, build_compatibility::localPawnOffset, build_compatibility::LegacySkinEntityList(build)};
    return true;
}
bool ResolveBindings(SkinBindings& out) {
    const auto now = GetTickCount64();
    std::lock_guard<std::mutex> lock(bindingsMutex);
    if (cachedBindings.client && cachedBindings.pawn && cachedBindings.list &&
        now - bindingsValidatedAt < kBindingsRecheckMs) {
        out = cachedBindings;
        return true;
    }
    SkinBindings fresh;
    if (!ResolveBindingsFresh(fresh)) {
        cachedBindings = {};
        bindingsValidatedAt = now;
        return false;
    }
    cachedBindings = fresh;
    bindingsValidatedAt = now;
    out = fresh;
    return true;
}
void ResetCaches() {
    meshOffsetCache.store(0, std::memory_order_release);
    std::lock_guard<std::mutex> lock(bindingsMutex);
    cachedBindings = {};
    bindingsValidatedAt = 0;
}
bool Supported() {
    SkinBindings bindings;
    return ResolveBindings(bindings);
}
bool CallSetModel(uintptr_t entity, const char* model) {
    if (!setModel || !entity || !model)
        return false;
    runtime_perf::Record(runtime_perf::ModelSet, 0);
    __try {
        setModel(reinterpret_cast<void*>(entity), model);
        return true;
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
bool CallSubclass(uintptr_t entity) {
    if (!updateSubclass)
        return false;
    runtime_perf::Record(runtime_perf::SubclassUpdate, 0);
    __try {
        updateSubclass(reinterpret_cast<void*>(entity));
        return true;
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
bool CallMesh(uintptr_t node, std::uint64_t mask) {
    if (!setMesh || !node)
        return false;
    runtime_perf::Record(runtime_perf::MeshSet, 0);
    __try {
        setMesh(reinterpret_cast<void*>(node), mask);
        return true;
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
uintptr_t CallPaintKit(uintptr_t item) {
    if (!itemPaintKit)
        return 0;
    __try {
        return itemPaintKit(reinterpret_cast<void*>(item));
    } __except (local_memory::Filter(GetExceptionCode())) {
        return 0;
    }
}
uintptr_t __fastcall PaintKitHook(void* item) {
    static std::atomic<unsigned> total{0};
    if ((++total & 1023) == 0) ArcticDiag("skin: hook total=%u", total.load());
    const uintptr_t result = originalItemPaintKit ? originalItemPaintKit(item) : 0;
    if (!result)
        return result;
    const auto view = gloveView.load(std::memory_order_relaxed);
    const int want = glovePaint.load(std::memory_order_relaxed);
    if (!view || want <= 0 || reinterpret_cast<uintptr_t>(item) != view)
        return result;
    static std::atomic<unsigned> hits{0};
    if (hits.load() <= 5) ArcticDiag("skin: hook glove=%u", hits.load());
    int have = 0;
    if (Read(result, have) && have == want)
        return result;
    Write(view + 0x14F0, want);
    const uintptr_t forced = originalItemPaintKit(item);
    return forced ? forced : result;
}
void FreeAttributes(uintptr_t pointer) {
    if (!pointer)
        return;
    if (EnsureTier0() && tier0.free)
        tier0.free(reinterpret_cast<void*>(pointer));
}
// [PERF] The model/mesh field pair is constant. Encoding: 0 = unresolved,
// 1 = unavailable, otherwise combined offset + 2. Two string-keyed map lookups
// and a shared_ptr copy used to run on every mesh access, twice per weapon.
uintptr_t MeshAddress(uintptr_t node) {
    if (!node)
        return 0;
    std::uint32_t cached = meshOffsetCache.load(std::memory_order_acquire);
    if (cached == 1)
        return 0;
    if (!cached) {
        std::uint32_t combined = 0;
        const auto snapshot = runtime_offsets::Current();
        if (snapshot) {
            const auto model = snapshot->fields.find("CSkeletonInstance::m_modelState");
            const auto mask = snapshot->fields.find("CModelState::m_MeshGroupMask");
            if (model != snapshot->fields.end() && mask != snapshot->fields.end() &&
                model->second + mask->second <= 0x10000)
                combined = static_cast<std::uint32_t>(model->second + mask->second) + 2;
        }
        if (!combined) {
            meshOffsetCache.store(1, std::memory_order_release);
            return 0;
        }
        meshOffsetCache.store(combined, std::memory_order_release);
        cached = combined;
    }
    return node + (cached - 2);
}
bool ApplyMesh(uintptr_t entity, std::uint64_t mask, WeaponBackup& saved) {
    uintptr_t node = 0;
    std::uint64_t current = 0;
    if (!Read(entity + 816, node) || !node || node == ~uintptr_t(0) || !Read(MeshAddress(node), current))
        return false;
    if (!saved.meshMasks.count(node))
        saved.meshMasks[node] = current;
    if (current == mask)
        return true;
    return CallMesh(node, mask);
}
bool AppearanceError(const char* reason) {
    SetStatus(std::string(Lit(kStSkins)) + reason);
    return false;
}
bool EnsureKnifeSubclass(uintptr_t weapon, std::uint16_t definition, WeaponBackup& saved) {
    const auto snapshot = runtime_offsets::Current();
    const auto offset = snapshot ? snapshot->OptionalField("C_BaseEntity::m_nSubclassID") : 0;
    std::uint32_t current = 0;
    if (!offset || offset > 0x10000 || !Read(weapon + offset, current))
        return AppearanceError(Lit(kStSubclassField));
    if (!saved.subclassOffset) {
        saved.subclassOffset = offset;
        saved.originalSubclass = current;
    }
    saved.appliedSubclass = skin_core::SubclassToken(definition);
    if (current == saved.appliedSubclass)
        return true;
    if (!Write(weapon + offset, saved.appliedSubclass) || !CallSubclass(weapon))
        return AppearanceError(Lit(kStSubclassFail));
    saved.modeledDefinition = 0; // Rebind the model after the subclass changes.
    return true;
}
bool RefreshAppearance(uintptr_t item, uintptr_t weapon, uintptr_t hud, const GameInv::NewItem& chosen,
                       WeaponBackup& saved) {
    if (!InvalidateFinish(item))
        return AppearanceError(Lit(kStBuildFail));
    std::uint64_t mask = 1;
    if (chosen.paintKit > 0) {
        const auto kit = CallPaintKit(item);
        int id = 0;
        std::uint8_t legacy = 0;
        if (!kit || !Read(kit, id) || id != chosen.paintKit || !Read(kit + 0xae, legacy) || legacy > 1)
            return AppearanceError(Lit(kStPaintMeta));
        if (!skin_core::IsKnife(chosen.definition))
            mask = 1 + legacy;
    }
    saved.appliedMesh = mask;
    uintptr_t node = 0;
    std::uint64_t originalMask = 0;
    for (const auto entity : {weapon, hud})
        if (entity) {
            if (!Read(entity + 816, node) || !node || !Read(MeshAddress(node), originalMask))
                return AppearanceError(Lit(kStMeshSchema));
            if (!saved.meshMasks.count(node))
                saved.meshMasks[node] = originalMask;
        }
    if (skin_core::IsKnife(chosen.definition)) {
        if (!EnsureKnifeSubclass(weapon, chosen.definition, saved))
            return false;
        const auto model = skin_core::KnifeModel(chosen.definition);
        if (!model || (saved.modeledDefinition != chosen.definition && !CallSetModel(weapon, model)) ||
            (hud && (saved.modeledHud != hud || saved.modeledDefinition != chosen.definition) &&
             !CallSetModel(hud, model)))
            return AppearanceError(Lit(kStModelFail));
        saved.modeledDefinition = chosen.definition;
        saved.modeledHud = hud;
    }
    if (!CallSubclass(weapon) || !ApplyMesh(weapon, mask, saved) || (hud && !ApplyMesh(hud, mask, saved)))
        return AppearanceError(Lit(kStMeshFail));
    const bool refreshed =
        updateCompositeOwner ? RefreshComposite(weapon) : CallBuild(item, weapon) && (!hud || CallBuild(item, hud));
    if (!refreshed)
        return AppearanceError(Lit(kStBuildFail));
    if (!ApplyMesh(weapon, mask, saved) || (hud && !ApplyMesh(hud, mask, saved)))
        return AppearanceError(Lit(kStMaskFail));
    return true;
}
// Gloves and music kits are not loadout slots CS2 will infer, so the slot is
// named explicitly when the default lookup comes back empty.
std::string EquipSlot(std::uint64_t id, std::uint16_t definition) {
    auto slot = GameInv::DefaultSlot(id);
    if (slot.empty() && definition == 1314)
        slot = "musickit";
    if (slot.empty() && skin_core::IsGlove(definition))
        slot = "clothing";
    return slot;
}
void Save() {
    try {
        std::filesystem::create_directories(ConfigDirectory());
        std::ofstream file(ConfigDirectory() / "local-inventory.txt", std::ios::trunc);
        file << "ARCTIC_LOCAL_INVENTORY_2\n";
        for (const auto& [id, item] : localItems) {
            const auto& d = item.data;
            file << id << ' ' << d.definition << ' ' << d.paintKit << ' ' << d.seed << ' ' << d.wear << ' '
                 << d.statTrak << ' ' << d.quality << ' ' << d.rarity << ' ' << item.team << ' ' << item.equip << ' '
                 << d.musicKit << ' ' << std::quoted(d.customName) << '\n';
        }
    } catch (...) {
        SetStatus(Lit(kStSaveFail));
    }
}
void LoadSaved() {
    inventoryLoaded = true;
    std::ifstream file(ConfigDirectory() / "local-inventory.txt");
    std::string header;
    if (!std::getline(file, header))
        return;
    const bool modern = header == "ARCTIC_LOCAL_INVENTORY_2";
    if (!modern && header != "ARCTIC_LOCAL_INVENTORY_1")
        return;
    for (int count = 0; count < 4096; ++count) {
        LocalItem item;
        auto& d = item.data;
        unsigned definition = 0;
        if (!(file >> d.id >> definition >> d.paintKit >> d.seed >> d.wear >> d.statTrak >> d.quality >> d.rarity >>
              item.team >> item.equip))
            break;
        if (modern && !(file >> d.musicKit))
            break;
        if (!(file >> std::quoted(d.customName)))
            break;
        if (d.id <= IdBase || d.id >= IdBase + 0x100000000ull || !definition || definition > 65535 || d.paintKit < 0 ||
            d.paintKit > 100000 || d.seed < 0 || d.seed > 1000 || !std::isfinite(d.wear) || d.wear < 0 || d.wear > 1 ||
            d.customName.size() > 31 ||
            (definition == 1314 ? (item.team != 0 || !music_kits::Valid(d.musicKit))
                                : (item.team != 2 && item.team != 3)))
            continue;
        d.definition = static_cast<std::uint16_t>(definition);
        nextId = std::max(nextId, d.id);
        if (d.definition == 1314 && d.statTrak)
            d.statTrakType = 1; // Music counts MVP awards.
        if (!GameInv::HasItem(d.id) && CallCreate(&d)) {
            if (!VerifyCreatedFinish(d)) {
                GameInv::RemoveItem(d.id);
                continue;
            }
            localItems[d.id] = item;
            if (item.equip) {
                const auto slot = EquipSlot(d.id, d.definition);
                if (slot.empty() || !GameInv::LoadoutEquip(d.definition == 1314 ? "noteam"
                                                           : item.team == 3     ? "ct"
                                                                                : "t",
                                                           d.id, slot.c_str()))
                    localItems[d.id].equip = false;
            }
        }
    }
}
bool RestoreWeaponInner(uintptr_t weapon, const WeaponBackup& saved) {
    {
        char b[128];
        std::snprintf(b, sizeof b, "skin: restore w=%p i=%p comp=%d knife=%d",
                      reinterpret_cast<void*>(weapon), reinterpret_cast<void*>(saved.item),
                      int(updateCompositeOwner), int(skin_core::IsKnife(saved.definition)));
        ArcticDiagStr(b);
    }
    std::uint64_t current = 0;
    std::uint16_t definition = 0;
    if (!Read(saved.item + 442, definition) || SkinSelectionKey(definition) != SkinSelectionKey(saved.definition) ||
        !Read(saved.item + 456, current) ||
        (current != saved.applied && current != saved.id && current != saved.previousApplied))
        return false;
    const bool restored = Write(saved.item + 456, saved.id) && Write(saved.item + 468, saved.low) &&
                          Write(saved.item + 472, saved.account) && Write(saved.item + 442, saved.definition) &&
                          Write(saved.item + 528, saved.attributes) && Write(saved.item + 648, saved.networked) &&
                          Write(saved.item + 444, saved.quality) && Write(saved.item + 488, saved.initialized) &&
                          Write(saved.item + 489, saved.disallow) && Write(saved.item + 440, saved.restoreMaterial) &&
                          local_memory::Write(weapon + 6312, saved.fallback, sizeof(saved.fallback)) &&
                          local_memory::Write(saved.item + 760, saved.name, sizeof(saved.name)) &&
                          Write(saved.item + 512, saved.originalCustomData) && Write(saved.item + 464, saved.high);
    if (!restored)
        return false;
    if (saved.subclassOffset && !Write(weapon + saved.subclassOffset, saved.originalSubclass))
        return false;
    CallSubclass(weapon);
    if (skin_core::IsKnife(saved.definition))
        CallSetModel(weapon, skin_core::KnifeModel(saved.definition));
    if (buildSkin || updateCompositeOwner) {
        const bool invalidated = InvalidateFinish(saved.item);
        if (!updateCompositeOwner) {
            char b[160];
            std::snprintf(b, sizeof b, "skin: prebuild mat=%llu att=%llu net=%llu cust=%llu high=%llu acct=%llu",
                          static_cast<unsigned long long>(saved.restoreMaterial),
                          static_cast<unsigned long long>(saved.attributes.data),
                          static_cast<unsigned long long>(saved.networked.data),
                          static_cast<unsigned long long>(saved.originalCustomData),
                          static_cast<unsigned long long>(saved.high),
                          static_cast<unsigned long long>(saved.account));
            ArcticDiagStr(b);
            CallBuild(saved.item, weapon);
        }
        SkinBindings bindings;
        uintptr_t pawn = 0, list = 0;
        if (ResolveBindings(bindings) && Read(bindings.client + bindings.pawn, pawn) && pawn &&
            Read(bindings.client + bindings.list, list)) {
            if (const auto hud = HudWeapon(pawn, weapon, list)) {
                if (skin_core::IsKnife(saved.definition))
                    CallSetModel(hud, skin_core::KnifeModel(saved.definition));
                if (!updateCompositeOwner)
                    CallBuild(saved.item, hud);
            }
            RefreshHudLabel(weapon, list);
        }
        if (updateCompositeOwner && invalidated)
            RefreshComposite(weapon);
    }
    ArcticDiag("skin: rw mesh n=%zu", saved.meshMasks.size());
    ArcticDiagStr((std::string("skin: rw item=") + std::to_string(saved.item)).c_str());
    for (const auto& entry : saved.meshMasks) {
        std::uint64_t mask = 0;
        uintptr_t owner = 0;
        if (Read(entry.first + 48, owner) && (owner == weapon || owner == saved.lastHud) && entry.first != ~uintptr_t(0) &&
            Read(MeshAddress(entry.first), mask))
            CallMesh(entry.first, entry.second);
    }
    FreeAttributes(saved.customAttributes);
    return true;
}
bool RestoreWeapon(uintptr_t weapon, const WeaponBackup& saved) {
    __try {
        return RestoreWeaponInner(weapon, saved);
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
void CleanupGame() {
    for (auto it = backups.begin(); it != backups.end();)
        if (RestoreWeapon(it->first, it->second))
            it = backups.erase(it);
        else
            ++it;
    if (!backups.empty()) {
        SetStatus(Lit(kStDetachWait));
        return;
    }
    for (const auto& [id, item] : localItems)
        GameInv::RemoveItem(id);
    for (const auto& entry : liveSelections)
        GameInv::RemoveItem(entry.second.id);
    localItems.clear();
    liveSelections.clear();
    cleaned = true;
    materialRetries.clear();
}
void CaptureCurrentItem() {
    skin_runtime::CurrentItem result;
    SkinBindings bindings;
    uintptr_t pawn = 0, services = 0, list = 0;
    std::uint32_t handle = 0;
    if (ResolveBindings(bindings) && Read(bindings.client + bindings.pawn, pawn) && pawn &&
        Read(pawn + 4848, services) && services && Read(services + 96, handle) &&
        Read(bindings.client + bindings.list, list)) {
        const auto weapon = Resolve(list, handle);
        // An ordinary equipped weapon may have a stock/faux item ID which is
        // not returned by the local inventory cache. Identify the held model
        // from its item-view definition first; paint inspection is optional.
        std::uint16_t definition = 0;
        if (weapon && Read(weapon + 4752 + 80 + 442, definition) && definition) {
            result.valid = true;
            result.definition = definition;
            std::uint64_t id = 0;
            GameInv::ItemSnapshot item;
            if (inventoryInitialized.load() && Read(weapon + 4752 + 80 + 456, id) && GameInv::ReadItem(id, item) &&
                item.definition == definition) {
                result.paintKit = item.paintKit;
                result.seed = item.seed;
                result.wear = item.wear;
                result.statTrak = item.quality == 9;
                result.name = item.customName;
            }
        }
    }
    std::lock_guard<std::recursive_mutex> lock(mutex);
    currentItem = std::move(result);
    currentVersion.fetch_add(1, std::memory_order_relaxed);
}
// Only weapon entities may enter the fallback/material-builder path.
struct ApplyTarget {
    uintptr_t entity = 0;
    uintptr_t item = 0;
    std::uint16_t definition = 0;
    bool knife = false;
};
void ApplyOwnedWeapons(int stage = 0) {
    SkinBindings bindings;
    if ((!buildSkin && !updateCompositeOwner) || !ResolveBindings(bindings)) {
        ArcticDiagStr("skin: bail bindings");
        return;
    }
    uintptr_t pawn = 0, list = 0, services = 0;
    std::uint8_t team = 0;
    if (!Read(bindings.client + bindings.pawn, pawn) || !pawn || !Read(pawn + 999, team) || (team != 2 && team != 3) ||
        !Read(bindings.client + bindings.list, list) || !list || !Read(pawn + 4848, services) || !services) {
        ArcticDiagStr("skin: bail pointers");
        return;
    }
    ArcticDiag("skin: enter pawn=%p list=%p svc=%p team=%d", (void*)pawn, (void*)list, (void*)services, int(team));
    applyExamined.store(0, std::memory_order_relaxed);
    applyChosen.store(0, std::memory_order_relaxed);
    ArcticDiagStr("skin: counters reset");
    // [PERF] Build the equipped-item lookup once instead of rescanning the whole
    // local inventory for every owned weapon. Later ids win, matching the
    // previous in-order overwrite.
    std::map<std::uint16_t, const GameInv::NewItem*> equippedByKey;
    for (const auto& entry : localItems)
        if (entry.second.equip && entry.second.team == team)
            equippedByKey[SkinSelectionKey(entry.second.data.definition)] = &entry.second.data;
    ArcticDiag("skin: equipped=%zu", equippedByKey.size());
    std::vector<ApplyTarget> targets;
    targets.reserve(66);
    std::uint32_t handles[65]{};
    int handleCount = 0;
    std::uint32_t active = 0;
    if (Read(services + 96, active) && active && active != 0xffffffffu)
        handles[handleCount++] = active;
    int ownedCount = 0;
    uintptr_t data = 0;
    if (Read(services + 72, ownedCount) && ownedCount > 0 && ownedCount <= 64 && Read(services + 80, data) && data) {
        for (int i = 0; i < ownedCount; ++i) {
            std::uint32_t handle = 0;
            if (Read(data + 4 * i, handle) && handle && handle != 0xffffffffu && handle != active)
                handles[handleCount++] = handle;
        }
    }
    ArcticDiagStr((std::string("skin: handles=") + std::to_string(handleCount) + " owned=" + std::to_string(ownedCount) + " active=" + std::to_string(active)).c_str());
    for (int i = 0; i < handleCount; ++i) {
        const uintptr_t weapon = Resolve(list, handles[i]);
        if (!weapon)
            continue;
        ApplyTarget target;
        target.entity = weapon;
        target.item = weapon + 4752 + 80;
        if (!Read(target.item + 442, target.definition))
            continue;
        target.knife = skin_core::IsKnife(target.definition);
        targets.push_back(target);
    }
    ArcticDiagStr((std::string("skin: targets=") + std::to_string(targets.size())).c_str());
    // Gloves live on the pawn's econ glove view, not on a weapon entity. Fill
    // the view and refresh the pawn subclass; the arms model is pawn-owned so
    // there is no model swap here.
    {
        static std::uint64_t gloveApplied = 0;
        static ULONGLONG gloveAppliedAt = 0;
        const GameInv::NewItem* glove = nullptr;
        std::uint16_t gloveDef = 0;
        ArcticDiagStr((std::string("skin: sel=") + std::to_string(liveSelections.size()) + " applied=" + std::to_string(gloveApplied) + " team=" + std::to_string(int(team))).c_str());
        for (const auto& entry : liveSelections) {
            const auto def = static_cast<std::uint16_t>(entry.first.second);
            ArcticDiagStr((std::string("skin: entry def=") + std::to_string(def) + " team=" + std::to_string(entry.first.first)).c_str());
            if (!skin_core::IsGlove(def))
                continue;
            if (entry.first.first != team && entry.first.first != 0)
                continue;
            glove = &entry.second;
            gloveDef = def;
            break;
        }
        ArcticDiagStr((std::string("skin: postloop glove=") + std::to_string(glove != nullptr) + " id=" + std::to_string(glove ? glove->id : 0) + " applied=" + std::to_string(gloveApplied)).c_str());
        if (glove && (gloveApplied != glove->id || GetTickCount64() - gloveAppliedAt > 1500)) {
            ArcticDiagStr("skin: glove start");
            const auto snap = runtime_offsets::Current();
            ArcticDiagStr("skin: glove snap");
            uintptr_t gloveOffset = 0;
            if (snap) { const auto it = snap->fields.find("C_CSPlayerPawn::m_EconGloves"); if (it != snap->fields.end()) gloveOffset = it->second; else ArcticDiagStr("skin: glove offset MISSING"); }
            { uintptr_t found = 0; for (uintptr_t off = 0x1000; off < 0x2400; off += 8) { std::uint16_t d = 0; if (Read(pawn + off + 0x1BA, d) && skin_core::IsGlove(d)) { found = off; break; } } ArcticDiag("skin: scan off=%llx table=%llx", (unsigned long long)found, (unsigned long long)gloveOffset); }
            ArcticDiagStr((std::string("skin: glove off=") + std::to_string(gloveOffset)).c_str());
            if (gloveOffset && EnsureTier0()) {
                ArcticDiagStr("skin: glove tier0");
                const auto view = pawn + gloveOffset;
                gloveView.store(view, std::memory_order_relaxed);
                glovePaint.store(glove->paintKit, std::memory_order_relaxed);
                static uintptr_t gloveMemory = 0;
                if (!gloveMemory) gloveMemory = reinterpret_cast<uintptr_t>(tier0.alloc(16 * sizeof(Attribute)));
                const auto memory = gloveMemory;
                ArcticDiagStr((std::string("skin: glove alloc=") + std::to_string(memory != 0)).c_str());
                if (memory) {
                    Attribute attributes[16]{};
                    int count = 0;
                    auto attribute = [&](std::uint16_t index, float value) {
                        auto& a = attributes[count++];
                        a.definition = index;
                        a.value = a.initial = value;
                    };
                    if (glove->paintKit > 0) {
                        attribute(6, float(glove->paintKit));
                        attribute(7, float(glove->seed));
                        attribute(8, glove->wear);
                    }
                    if (local_memory::Write(memory, attributes, sizeof(attributes))) {
                        ArcticDiagStr("skin: glove attrs");
                        AttributeVector vector{count, 0, memory, 16, 0x40000000};
                        skin_core::Finish finish;
                        finish.id = glove->id;
                        finish.account = GameInv::AccountId();
                        finish.definition = gloveDef;
                        finish.quality = 3;
                        finish.paint = glove->paintKit;
                        finish.seed = glove->seed;
                        finish.wear = glove->wear;
                        finish.kills = -1;
                        finish.attributes = vector;
                        std::memcpy(finish.name, glove->customName.data(),
                                    std::min(glove->customName.size(), sizeof(finish.name) - 1));
                        ArcticDiagStr("skin: glove write");
                        { int pre = 0; Read(view + 0x14F0, pre); ArcticDiag("skin: pk pre=%d", pre); }
                        const bool ok =
                            skin_core::WriteFinish(pawn, view, finish, [](uintptr_t address, const auto& value) {
                                return local_memory::Write(address, &value, sizeof(value));
                            });
                        { std::uint8_t bpre = 0; Read(pawn + 0x1D50, bpre); ArcticDiag("skin: bump pre=%d", int(bpre)); }
                        { Write(view + 0x14F0, int(glove->paintKit)); Write(view + 0x14F4, glove->seed); Write(view + 0x14F8, glove->wear); static std::uint8_t bump = 0; Write(pawn + 0x1D50, std::uint8_t(++bump)); int chk = 0; std::uint8_t bc = 0; Read(view + 0x14F0, chk); Read(pawn + 0x1D50, bc); ArcticDiag("skin: pk=%d want=%d bump=%d", chk, glove->paintKit, int(bc)); }
                        { Write(view + 0x14F0, int(glove->paintKit)); Write(view + 0x14F4, glove->seed); Write(view + 0x14F8, glove->wear); int chk = 0; Read(view + 0x14F0, chk); ArcticDiag("skin: pk=%d want=%d", chk, glove->paintKit); }
                        if (ok) {
                            Write(view + 520, vector); Write(view + 640, vector);
                            { int rb = 0; std::uint16_t rbd = 0; Read(pawn + 6312, rb); Read(view + 442, rbd); ArcticDiagStr((std::string("skin: glove rb paint=") + std::to_string(rb) + " want=" + std::to_string(glove->paintKit) + " def=" + std::to_string(rbd)).c_str()); }
                            ArcticDiagStr("skin: glove ok");
                            { const bool gi = InvalidateFinish(view); const bool b1 = CallBuild(view, pawn); const bool b2 = CallBuild(view, view); ArcticDiag("skin: gb inv=%d pawn=%d self=%d", int(gi), int(b1), int(b2)); }
                            CallSubclass(pawn);
                            gloveAppliedAt = GetTickCount64();
                            gloveApplied = glove->id;
                            SetStatus(Lit(kStApplied));
                        }
                    }
                }
            }
        }
    }
    ArcticDiagStr("skin: glove block done");
    for (const auto& target : targets) {
        const auto weapon = target.entity;
        const auto item = target.item;
        auto definition = target.definition;
        const bool knife = target.knife;
        applyExamined.fetch_add(1, std::memory_order_relaxed);
        ArcticDiagStr((std::string("skin: t def=") + std::to_string(definition) + " knife=" + std::to_string(int(knife))).c_str());
        if (!skin_core::StageMatches(stage, knife))
            continue;
        const auto selectKey = knife ? std::uint16_t(42) : definition;
        ArcticDiagStr("skin: key");
        const GameInv::NewItem* chosen = nullptr;
        if (auto live = liveSelections.find({team, selectKey}); live != liveSelections.end())
            chosen = &live->second;
        else if (auto live = liveSelections.find({0, selectKey}); live != liveSelections.end())
            chosen = &live->second;
        else if (auto equipped = equippedByKey.find(selectKey); equipped != equippedByKey.end())
            chosen = equipped->second;
        if (!chosen)
            for (const auto& entry : liveSelections)
                if (entry.first.second == selectKey) { chosen = &entry.second; break; }
        if (chosen)
        ArcticDiagStr("skin: resolved");
            applyChosen.fetch_add(1, std::memory_order_relaxed);
        ArcticDiagStr((std::string("skin: chosen kit=") + std::to_string(chosen ? chosen->paintKit : -1)).c_str());
        if (chosen && knife && !skin_core::KnifeModel(chosen->definition)) {
            SetStatus(Lit(kStKnifePath));
            continue;
        }
        if (chosen)
            if (const auto retry = materialRetries.find(weapon); retry != materialRetries.end() &&
                                                                 retry->second.first == chosen->id &&
                                                                 GetTickCount64() < retry->second.second)
                continue;
        if (!chosen) {
            ArcticDiagStr("skin: restore");
            if (auto prior = backups.find(weapon); prior != backups.end())
                if (RestoreWeapon(weapon, prior->second))
                    backups.erase(prior);
            continue;
        }
        if (auto prior = backups.find(weapon); prior != backups.end() && prior->second.applied == chosen->id &&
                                               !prior->second.materialReady &&
                                               GetTickCount64() < prior->second.nextMaterialAttempt)
            continue;
        std::uint64_t id = 0;
        std::uint32_t high = 0;
        int paint = 0;
        if (!Read(item + 456, id))
            continue;
        if (auto prior = backups.find(weapon);
            prior != backups.end() && (prior->second.item != item || prior->second.applied != id ||
                                       prior->second.appliedDefinition != definition)) {
            if (!RestoreWeapon(weapon, prior->second)) {
                SetStatus(Lit(kStIdentity));
                continue;
            }
            backups.erase(prior);
            if (!Read(item + 442, definition) || !Read(item + 456, id))
                continue;
        }
        if (id == chosen->id && Read(item + 464, high) && high == 0xffffffffu && Read(weapon + 6312, paint) &&
            paint == chosen->paintKit) {
            auto prior = backups.find(weapon);
            AttributeVector current{};
            int seed = 0, stat = 0;
            float wear = 0;
            if (prior != backups.end() && prior->second.materialReady && Read(item + 528, current) &&
                current.data == prior->second.customAttributes && Read(weapon + 6316, seed) && seed == chosen->seed &&
                Read(weapon + 6320, wear) && wear == chosen->wear && Read(weapon + 6324, stat) &&
                stat == (chosen->statTrak ? chosen->statTrakKills : -1)) {
                const auto hud = HudWeapon(pawn, weapon, list);
        ArcticDiagStr("skin: finish ok");
                if (knife && !EnsureKnifeSubclass(weapon, chosen->definition, prior->second))
                    continue;
                if (!ApplyMesh(weapon, prior->second.appliedMesh, prior->second) ||
                    (hud && !ApplyMesh(hud, prior->second.appliedMesh, prior->second))) {
                    prior->second.materialReady = false;
                    prior->second.nextMaterialAttempt = GetTickCount64() + 1000;
                    SetStatus(Lit(kStMeshRefresh));
                    continue;
                }
                if (hud != prior->second.lastHud || (knife && prior->second.modeledDefinition != chosen->definition)) {
                    if (!hud || RefreshAppearance(item, weapon, hud, *chosen, prior->second)) {
                        prior->second.lastHud = hud;
                        RefreshHudLabel(weapon, list);
                    } else {
                        prior->second.materialReady = false;
                        prior->second.nextMaterialAttempt = GetTickCount64() + 1000;
                    }
                }
                continue;
            }
        }
        WeaponBackup saved;
        ArcticDiagStr("skin: fresh path");
        saved.item = item;
        saved.definition = definition;
        saved.id = id;
        saved.applied = chosen->id;
        bool reused = false;
        if (auto prior = backups.find(weapon); prior != backups.end() && prior->second.item == item &&
                                               prior->second.appliedDefinition == definition &&
                                               prior->second.applied == id) {
            saved = prior->second;
            saved.applied = chosen->id;
            reused = true;
        } else {
            if (!Read(item + 472, saved.account) || !Read(item + 464, saved.high) || !Read(item + 468, saved.low) ||
                !Read(item + 528, saved.attributes) || !Read(item + 648, saved.networked) ||
                !Read(item + 444, saved.quality) || !Read(item + 488, saved.initialized) ||
                !Read(item + 489, saved.disallow) || !Read(item + 440, saved.restoreMaterial) ||
                !Read(item + 512, saved.originalCustomData) ||
                !local_memory::Read(weapon + 6312, saved.fallback, sizeof(saved.fallback)) ||
                !local_memory::Read(item + 760, saved.name, sizeof(saved.name)))
                continue;
            if (!EnsureTier0())
                continue;
            saved.customAttributes = reinterpret_cast<uintptr_t>(tier0.alloc(16 * sizeof(Attribute)));
            if (!saved.customAttributes || saved.customAttributes == ~uintptr_t(0)) {
                ArcticDiagStr("skin: bad attribute buffer");
                continue;
            }
        }
        saved.previousApplied = id;
        saved.appliedDefinition = chosen->definition;
        Attribute attributes[16]{};
        int count = 0;
        auto attribute = [&](std::uint16_t index, float value) {
            auto& a = attributes[count++];
            a.definition = index;
            a.value = a.initial = value;
        };
        if (chosen->paintKit > 0) {
            attribute(6, float(chosen->paintKit));
            attribute(7, float(chosen->seed));
            attribute(8, chosen->wear);
        }
        if (chosen->statTrak) {
            float kills = 0;
            std::memcpy(&kills, &chosen->statTrakKills, 4);
            attribute(80, kills);
            attribute(81, 0.f);
        }
        AttributeVector vector{count, 0, saved.customAttributes, 16, 0x40000000};
        if (!local_memory::Write(saved.customAttributes, attributes, sizeof(attributes))) {
            if (!reused)
                FreeAttributes(saved.customAttributes);
            continue;
        }
        backups[weapon] = saved;
        skin_core::Finish finish;
        finish.id = chosen->id;
        finish.account = GameInv::AccountId();
        finish.definition = chosen->definition;
        finish.quality = chosen->quality;
        finish.paint = chosen->paintKit;
        finish.seed = chosen->seed;
        finish.wear = chosen->wear;
        finish.kills = chosen->statTrak ? chosen->statTrakKills : -1;
        finish.attributes = vector;
        std::memcpy(finish.name, chosen->customName.data(),
                    std::min(chosen->customName.size(), sizeof(finish.name) - 1));
        ArcticDiagStr("skin: writing finish");
        const bool wrote =
            finish.account && skin_core::WriteFinish(weapon, item, finish, [](uintptr_t address, const auto& value) {
                return local_memory::Write(address, &value, sizeof(value));
            });
        if (!wrote) {
            if (RestoreWeapon(weapon, saved))
                backups.erase(weapon);
            SetStatus(Lit(kStWriteFail));
            continue;
        }
        const auto hud = HudWeapon(pawn, weapon, list);
        auto& tracked = backups[weapon];
        tracked.lastHud = hud;
        ArcticDiagStr("skin: refresh start");
        tracked.materialReady = RefreshAppearance(item, weapon, hud, *chosen, tracked);
        tracked.nextMaterialAttempt = tracked.materialReady ? 0 : GetTickCount64() + 1000;
        if (!tracked.materialReady) {
            materialRetries[weapon] = {chosen->id, GetTickCount64() + 1000};
            if (RestoreWeapon(weapon, tracked))
                backups.erase(weapon);
        } else {
            materialRetries.erase(weapon);
            SetStatus(Lit(kStApplied));
        }
        RefreshHudLabel(weapon, list);
    }
}
void Tick() {
    if (stopping) {
        native_utilities::Configure(false, false);
        native_utilities::Restore();
        night_mode::RestoreGameThread(); // Restore exposure before game-thread hook stops.
        CleanupGame();
        return;
    }
    if (!skinBindingsReady.load() || !Supported())
        return;
    // Held-weapon detection must work even while the local inventory is loading.
    // [PERF] Only capture when the menu actually asked for it.
    if (inspectRequested.exchange(false))
        CaptureCurrentItem();
    if (!inventoryInitialized.load())
        return;
    if (!GameInv::InventoryReady()) {
        if (!inventoryWaitReported) {
            inventoryWaitReported = true;
            SetStatus(Lit(kStInvWait));
        }
        return;
    }
    inventoryWaitReported = false;
    if (!inventoryLoaded)
        LoadSaved();
    std::deque<skin_runtime::ItemRequest> requests;
    {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        requests.swap(pending);
        pendingCount.store(0, std::memory_order_relaxed);
    }
    for (const auto& request : requests) {
        if (request.action == skin_runtime::Action::MusicAdd || request.action == skin_runtime::Action::MusicRemove) {
            if (!music_kits::Valid(request.musicKit)) {
                SetStatus(Lit(kStKitUnknown));
                continue;
            }
            if (request.action == skin_runtime::Action::MusicRemove) {
                int removed = 0;
                for (auto it = localItems.begin(); it != localItems.end();) {
                    if (it->second.data.definition == 1314 && it->second.data.musicKit == request.musicKit) {
                        if (it->second.equip)
                            GameInv::LoadoutEquip("noteam", 0, "musickit");
                        if (GameInv::RemoveItem(it->first)) {
                            it = localItems.erase(it);
                            ++removed;
                            continue;
                        }
                    }
                    ++it;
                }
                if (removed)
                    Save();
                SetStatus(removed ? Lit(kStKitRemoved) : Lit(kStKitMissing));
                continue;
            }
            LocalItem kit;
            do {
                kit.data.id = ++nextId;
            } while (GameInv::HasItem(kit.data.id));
            kit.data.definition = 1314;
            kit.data.musicKit = request.musicKit;
            kit.data.quality = request.statTrak ? 9 : 4;
            kit.data.statTrak = request.statTrak;
            kit.data.statTrakType = 1; // MVP score counter for StatTrak music kits.
            kit.data.rarity = 3;
            kit.team = 0;
            kit.equip = request.equip;
            if (!CallCreate(&kit.data)) {
                SetStatus(std::string(Lit(kStKitCreate)) + GameInv::LastError());
                continue;
            }
            if (kit.equip) {
                auto slot = GameInv::DefaultSlot(kit.data.id);
                if (slot.empty())
                    slot = "musickit";
                if (!GameInv::LoadoutEquip("noteam", kit.data.id, slot.c_str())) {
                    kit.equip = false;
                    SetStatus(Lit(kStKitEquipFail));
                } else {
                    for (auto& prior : localItems)
                        if (prior.second.data.definition == 1314)
                            prior.second.equip = false;
                    SetStatus(Lit(kStKitEquipped));
                }
            } else
                SetStatus(Lit(kStKitAdded));
            localItems[kit.data.id] = std::move(kit);
            Save();
            continue;
        }
        const auto definition = Definition(request.weaponId);
        if (!definition) {
            SetStatus(Lit(kStNoDefinition));
            continue;
        }
        const auto knifeKey = SkinSelectionKey(definition);
        if (request.action == skin_runtime::Action::Clear) {
            if (auto old = liveSelections.find({request.team, knifeKey}); old != liveSelections.end())
                GameInv::RemoveItem(old->second.id);
            liveSelections.erase({request.team, knifeKey});
            SetStatus(Lit(kStCleared));
            continue;
        }
        if (request.action == skin_runtime::Action::Remove) {
            for (auto it = localItems.begin(); it != localItems.end();) {
                if (it->second.data.definition == definition && it->second.data.paintKit == request.paintKit &&
                    GameInv::RemoveItem(it->first))
                    it = localItems.erase(it);
                else
                    ++it;
            }
            Save();
            SetStatus(Lit(kStRemoved));
            continue;
        }
        if (request.action == skin_runtime::Action::Select) {
            const int side = request.team;
            GameInv::NewItem selected;
            do {
                selected.id = ++nextId;
            } while (GameInv::HasItem(selected.id));
            selected.definition = definition;
            selected.paintKit = request.paintKit;
            selected.seed = std::clamp(request.seed, 0, 1000);
            selected.wear = std::clamp(request.wear, 0.f, 1.f);
            selected.statTrak = request.statTrak;
            selected.customName = request.name.substr(0, 31);
            selected.quality = request.statTrak ? 9 : (knifeKey == 42 || skin_core::IsGlove(definition) ? 3 : 4);
            // BuildModernSkin resolves item IDs through the local inventory.
            // Previously these live IDs were invented but never registered.
            if (!CallCreate(&selected)) {
                SetStatus(std::string(Lit(kStSelectFail)) + GameInv::LastError());
                continue;
            }
            if (!VerifyCreatedFinish(selected)) {
                GameInv::RemoveItem(selected.id);
                continue;
            }
            if (auto old = liveSelections.find({side, knifeKey}); old != liveSelections.end())
                GameInv::RemoveItem(old->second.id);
            if (skin_core::IsGlove(definition)) {
                for (auto& prior : localItems)
                    if (prior.second.data.definition == definition)
                        prior.second.equip = false;
                LocalItem equippedGlove;
                equippedGlove.data = selected;
                equippedGlove.team = side;
                equippedGlove.equip = true;
                localItems[equippedGlove.data.id] = equippedGlove;
                Save();
                const auto gloveSlot = EquipSlot(equippedGlove.data.id, definition);
                if (gloveSlot.empty() ||
                    !GameInv::LoadoutEquip(side == 3 ? "ct" : "t", equippedGlove.data.id, gloveSlot.c_str())) {
                    localItems[equippedGlove.data.id].equip = false;
                    Save();
                }
            }
            liveSelections[{side, knifeKey}] = std::move(selected);
            SetStatus(Lit(kStSelected));
            continue;
        }
        LocalItem item;
        do {
            item.data.id = ++nextId;
        } while (GameInv::HasItem(item.data.id));
        item.data.definition = definition;
        item.data.paintKit = request.paintKit;
        item.data.seed = std::clamp(request.seed, 0, 1000);
        item.data.wear = std::clamp(request.wear, 0.f, 1.f);
        item.data.statTrak = request.statTrak;
        item.data.quality = request.statTrak ? 9 : definition >= 500 ? 3 : 4;
        item.data.rarity = std::clamp(request.rarity, 1, 6);
        item.data.customName = request.name.substr(0, 31);
        item.team = request.team;
        item.equip = request.equip;
        if (!CallCreate(&item.data)) {
            SetStatus(std::string(Lit(kStCreateFail)) + GameInv::LastError());
            continue;
        }
        if (!VerifyCreatedFinish(item.data)) {
            GameInv::RemoveItem(item.data.id);
            continue;
        }
        if (item.equip)
            for (auto& prior : localItems)
                if (prior.second.team == item.team && prior.second.data.definition == definition)
                    prior.second.equip = false;
        localItems[item.data.id] = item;
        Save();
        if (item.equip) {
            const auto slot = EquipSlot(item.data.id, definition);
            if (slot.empty() || !GameInv::LoadoutEquip(item.team == 3 ? "ct" : "t", item.data.id, slot.c_str())) {
                localItems[item.data.id].equip = false;
                Save();
                SetStatus(Lit(kStEquipFail));
                continue;
            }
        }
        constexpr XorArr<sizeof("Local item added and equipped."), 'Z'> kStEquipped{"Local item added and equipped."};

        SetStatus(item.equip ? Lit(kStEquipped) : Lit(kStAdded));

    }
    std::deque<EquipEvent> events;
    {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        events.swap(equipEvents);
        equipCount.store(0, std::memory_order_relaxed);
    }
    for (const auto& event : events) {
        const auto key = std::make_pair(event.team, event.slot);
        const auto previous = equippedSlots.find(key);
        if (previous != equippedSlots.end())
            if (auto old = localItems.find(previous->second); old != localItems.end())
                old->second.equip = false;
        equippedSlots[key] = event.id;
        if (auto own = localItems.find(event.id); own != localItems.end()) {
            own->second.team = event.team;
            own->second.equip = true;
        }
    }
    if (!events.empty())
        Save();
}

// ---------------------------------------------------------------------------
// SEH / C++ exception split. MSVC rejects both forms in one function (C2713)
// and __try in a frame that needs object unwinding (C2712). The three bodies
// below own destructors (std::string, std::deque, vectors, ofstream), so
// each lives in a noinline inner function and its wrapper is pure SEH - the
// same shape as WindowProcInner / DrawInner in the host runtime.
// ---------------------------------------------------------------------------

// Tick owns deque/string locals; keep them out of the SEH frame. noinline
// so the compiler cannot merge the frames back together.
__declspec(noinline) void TickInner() {
    Tick();
}
bool GuardedTick() {
    __try {
        TickInner();
        return true;
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}

bool __fastcall Equip(void* api, const char* team, const char* id, const char* slot) {
    const bool result = originalEquip(api, team, id, slot);
    try {
        if (result && team && id && slot) {
            const int side = std::strcmp(team, "ct") == 0 ? 3 : std::strcmp(team, "t") == 0 ? 2 : 0;
            if (side) {
                std::lock_guard<std::recursive_mutex> lock(mutex);
                if (equipEvents.size() < 128) {
                    equipEvents.push_back({side, _strtoui64(id, nullptr, 10), std::string(slot).substr(0, 64)});
                    equipCount.fetch_add(1, std::memory_order_relaxed);
                }
                applyRequested.store(true, std::memory_order_relaxed);
            }
        }
    } catch (...) {
    }
    return result;
}

// ApplyOwnedWeapons builds std::string in SetStatus and vector/map locals.
__declspec(noinline) bool ApplyWeaponsInner(int stage) {
    try {
        ApplyOwnedWeapons(stage);
        return true;
    } catch (...) {
        return false;
    }
}
bool GuardedApplyWeapons(int stage) {
    __try {
        return ApplyWeaponsInner(stage);
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}
constexpr bool kFramePassthrough = false;
void __fastcall FrameBody(void* instance, int stage) {
    if (kFramePassthrough) {
        original(instance, stage);
        return;
    }
    sound_esp::TickGameThread();
    if (runtime_diagnostics::Bypassed() && !stopping) {
        original(instance, stage);
        return;
    }
    const auto now = GetTickCount64();
    // [PERF] FrameStageNotify runs once per stage, several times per frame. Skin
    // apply is a verification pass, not a per-frame necessity: throttle it and
    // force a run only when something actually changed. Guns run before the
    // original callback rebuilds the render model, knives after it.
    bool apply = false;
    if ((stage == skin_core::GunStage || stage == skin_core::KnifeStage) && !stopping && skinBindingsReady &&
        inventoryLoaded && (!updateCompositeOwner || stage == skin_core::KnifeStage) &&
        (!liveSelections.empty() || !localItems.empty() || !backups.empty())) {
        if (stage == skin_core::KnifeStage) {
            apply = now >= nextApplyKnife || applyRequested.exchange(false);
            if (apply)
                nextApplyKnife = now + kApplyIntervalMs;
        } else {
            apply = now >= nextApplyGun || applyRequested.load(std::memory_order_relaxed);
            if (apply)
                nextApplyGun = now + kApplyIntervalMs;
        }
    }
    // Apply exposure before the render-start stage consumes it.
    if (stage == 6 && !stopping && native_utilities::NeedsTick())
        native_utilities::Tick();
    if (stage == 6 && !stopping && night_mode::NeedsTick())
        night_mode::TickGameThread();
    if (stage == 6 && !stopping)
        rage::ApplyVisualFrame();

    const bool skinFailed = !skin_core::DispatchFrame(
        stage, apply, [&] { original(instance, stage); },
        [&] {
            // The source regenerates both weapon types after post-data update.
            const int applyStage = updateCompositeOwner ? 0 : stage;
            return runtime_perf::Measure(runtime_perf::SkinApply, [&] { return GuardedApplyWeapons(applyStage); });
        });
    if (skinFailed)
        SetStatus(Lit(kStApplyFail));
    // Native radar writes a networked flag; tick rate is enough, not frame rate.
    if (stage == 6 && !stopping)
        runtime_perf::Measure(runtime_perf::Radar, [] { native_radar::TickGameThread(); });
    // Menu-only sessions can skip render-end notifications. Match Lootline's
    // frame-stage fallback for inventory requests.
    const bool work = pendingCount.load(std::memory_order_relaxed) || equipCount.load(std::memory_order_relaxed);
    if ((stage == 7 || work || (stopping && !cleaned)) &&
        !runtime_perf::Measure(runtime_perf::InventoryTick, [] { return GuardedTick(); }))
        SetStatus(Lit(kStPointer));
}

// FrameBody owns string/vector locals through DispatchFrame's lambdas and the
// Measure scopes; keep the C++ side here, SEH only in Frame itself.
__declspec(noinline) void FrameBodyInner(void* instance, int stage) {
    try {
        FrameBody(instance, stage);
    } catch (...) {
        if (original)
            original(instance, stage);
    }
}

// Hard fault guard: a bad read anywhere in the frame path must not take the
// game down. Count occurrences and always chain to the original callback.
static volatile LONG g_frameFaults = 0;
    void FrameCatch(void* instance, int stage) {
        try { FrameBody(instance, stage); } catch (...) { if (original) original(instance, stage); }
    }
void __fastcall Frame(void* instance, int stage) {
    static int depth = 0;
    if (depth++ > 8) {
        --depth;
        return;
    }
    if (kFramePassthrough) {
        --depth;
        if (original)
            original(instance, stage);
        return;
    }
    __try {
        FrameBodyInner(instance, stage);
    } __except (local_memory::Filter(GetExceptionCode())) {
        InterlockedIncrement(&g_frameFaults);
        if (original)
            original(instance, stage);
    }
    --depth;
}

// One-time verification of the frame-stage entry. The verified RVA is used
// directly and the pattern scan only cross-checks it once, so a failing
// install never re-scans the module image.
bool ResolveFrameAddress() {
    if (frameAddressResolved)
        return frameAddress != nullptr;
    const auto snapshot = runtime_offsets::Current();
    if (!snapshot)
        return false;
    const auto offset = build_compatibility::FrameStageOffset(snapshot->build);
    const auto expected = offset ? snapshot->client + offset : 0;
    // 14201 is past the known table. Anchor on the newest verified RVA (14197)
    // and walk outward, nearest first, requiring the full 20-byte prologue:
    // the 15-byte generic frame setup alone matches far too much.
    const auto anchor = snapshot->client + 0xb628b0;
    const auto looksLikeEntry = [](const std::uint8_t* p) {
        return p[0] == 0x48 && p[1] == 0x89 && p[2] == 0x5C && p[3] == 0x24 && p[5] == 0x48 && p[6] == 0x89 &&
               p[7] == 0x6C && p[8] == 0x24 && p[10] == 0x57 && p[11] == 0x48 && p[12] == 0x83 && p[13] == 0xEC &&
               p[14] == 0x40 && p[15] == 0x48 && p[16] == 0x8B && p[17] == 0xF9 && p[18] == 0x33 && p[19] == 0xED;
    };
    // The body switches on the stage argument, which arrives in EDX (this in RCX).
    const auto dispatchScore = [](const std::uint8_t* p) {
        int s = 0;
        for (std::size_t i = 0; i + 2 < 0x100; ++i) {
            if (p[i] == 0x83 && p[i + 1] >= 0xF8)
                ++s;
            else if (p[i] == 0x81 && p[i + 1] >= 0xF8)
                s += 2;
            else if (p[i] == 0xFF && p[i + 1] == 0x24)
                s += 3;
        }
        return s;
    };
    frameAddressResolved = true;
    std::ofstream log("C:/Users/Owner/Documents/Cheating/Arctic-CS2/framediag.txt", std::ios::app);
    std::uintptr_t strong = 0, weak = 0;
    int strongScore = 0, total = 0;
    for (std::ptrdiff_t delta = 0; delta <= 0x80000; delta += 0x10) {
        for (int sign = 0; sign < 2; ++sign) {
            if (!delta && sign)
                continue;
            const auto candidate = anchor + (sign ? -delta : delta);
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(candidate);
            if (!looksLikeEntry(bytes))
                continue;
            const int score = dispatchScore(bytes);
            ++total;
            log << "cand=" << std::hex << (candidate - snapshot->client) << " dir=" << (sign ? '-' : '+')
                << " delta=" << std::dec << delta << " score=" << score << " b0=";
            for (int i = 0; i < 20; ++i)
                log << std::hex << std::setw(2) << std::setfill('0') << int(bytes[i]);
            log << "\n";
            if (score >= 3 && !strong) {
                strong = candidate;
                strongScore = score;
            }
            if (!weak)
                weak = candidate;
        }
        if (strong && delta > 0x4000)
            break;
    }
    log << "resolve: anchor=" << std::hex << (anchor - snapshot->client) << " total=" << std::dec << total
        << " strong=" << std::hex << (strong ? strong - snapshot->client : 0) << " weak=" << std::hex
        << (weak ? weak - snapshot->client : 0) << "\n";
    log.flush();
    if (strong) {
        log << "resolve: accepted strong (score " << std::dec << strongScore << ")\n";
        frameAddress = reinterpret_cast<void*>(strong);
        return true;
    }
    if (weak) {
        log << "resolve: weak-only match\n";
        frameAddress = reinterpret_cast<void*>(weak);
        return true;
    }
    char clientName[11];
    Dec(kClientDll, clientName);
    const auto scanned = M::FindPattern(clientName, Patterns::FrameStageNotify);
    if (!scanned) {
        SetStatus(Lit(kStFrameEntry));
        return false;
    }
    // Past the table there is no expected RVA to compare against, so the
    // pattern hit is validated against the full prologue before trusting it.
    if (expected && reinterpret_cast<uintptr_t>(scanned) != expected) {
        log << "pattern=" << std::hex << (reinterpret_cast<uintptr_t>(scanned) - snapshot->client)
            << " != expected=" << std::hex << (expected - snapshot->client) << "\n";
        SetStatus(Lit(kStFrameEntry));
        return false;
    }
    if (!looksLikeEntry(reinterpret_cast<const std::uint8_t*>(scanned))) {
        log << "pattern=" << std::hex << (reinterpret_cast<uintptr_t>(scanned) - snapshot->client)
            << " rejected: prologue mismatch\n";
        SetStatus(Lit(kStFrameEntry));
        return false;
    }
    frameAddress = scanned;
    return true;
}
// Retries creation and enabling only. Never scans.
bool TryInstallFrameHook() {
    if (installed)
        return true;
    if (!frameAddress)
        return false;
    ArcticRegisterHook(frameAddress, reinterpret_cast<void*>(original));
    if (!original &&
        MH_CreateHook(frameAddress, reinterpret_cast<void*>(Frame), reinterpret_cast<void**>(&original)) != MH_OK) {
        SetStatus(Lit(kStHookCreate));
        return false;
    }
    ArcticRegisterHook(frameAddress, reinterpret_cast<void*>(original));
    if (MH_EnableHook(frameAddress) != MH_OK) {
        SetStatus(Lit(kStHookEnable));
        return false;
    }
    installed = true;
    ResetCaches();
    return true;
}
} // namespace
namespace skin_runtime {
CurrentItem Current() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    return currentItem;
}
std::uint64_t CurrentVersion() {
    return currentVersion.load(std::memory_order_relaxed);
}
std::uint32_t ApplyExamined() {
    return applyExamined.load(std::memory_order_relaxed);
}
std::uint32_t ApplyChosen() {
    return applyChosen.load(std::memory_order_relaxed);
}
void RequestInspect() {
    inspectRequested.store(true, std::memory_order_relaxed);
}
std::uint16_t DefinitionIndex(const std::string& id) {
    return Definition(id);
}
void Queue(ItemRequest request) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const bool music = request.action == Action::MusicAdd || request.action == Action::MusicRemove;
    if (music && !music_kits::Valid(request.musicKit)) {
        SetStatusLocked(Lit(kStKitUnknown));
        return;
    }
    if (!music && (!std::isfinite(request.wear) || request.paintKit < 0 || request.paintKit > 100000 ||
                   (request.team != 2 && request.team != 3 &&
                    !((request.action == Action::Select || request.action == Action::Clear) && request.team == 0)))) {
        SetStatusLocked(Lit(kStInvalid));
        return;
    }
    if (request.action == Action::Select || request.action == Action::Clear) {
        std::size_t erased = 0;
        for (auto it = pending.begin(); it != pending.end();) {
            if ((it->action == Action::Select || it->action == Action::Clear) && it->team == request.team &&
                SkinSelectionKey(Definition(it->weaponId)) == SkinSelectionKey(Definition(request.weaponId))) {
                it = pending.erase(it);
                ++erased;
            } else
                ++it;
        }
        if (erased)
            pendingCount.fetch_sub(erased, std::memory_order_relaxed);
    }
    if (pending.size() >= 32) {
        SetStatusLocked(Lit(kStPending));
        return;
    }
    pending.push_back(std::move(request));
    pendingCount.fetch_add(1, std::memory_order_relaxed);
    applyRequested.store(true, std::memory_order_relaxed);
    SetStatusLocked(Lit(kStQueued));
}
void Update() {
    { static unsigned dbg = 0; if ((++dbg % 50) == 0) ArcticDiagStr("skin: update reached"); }
    if (stopping)
        return;
    const auto now = GetTickCount64();
    if (skinBindingsReady.load()) {
        if (!inventoryInitialized.load() && now >= inventoryRetryAt) {
            inventoryRetryAt = now + 3000;
            if (GameInv::Initialize())
                inventoryInitialized = true;
            else
                SetStatus(std::string(Lit(kStInvUnavailable)) + GameInv::LastError());
        }
        return;
    }
    if (now < nextSetupAttempt)
        return;
    nextSetupAttempt = now + 1000;
    const bool frameExtras =
        night_mode::NeedsTick() || native_radar::Enabled() || native_utilities::NeedsTick() || rage::NeedsFrameHook();


    // Radar, Night Mode and sound ESP need the callback without any skin selection.
    ArcticDiagStr((std::string("skin: upd inst=") + std::to_string(int(installed)) + " att=" + std::to_string(skinSetupAttempts) + " attd=" + std::to_string(int(attempted)) + " bind=" + std::to_string(int(skinBindingsReady.load())) + " extra=" + std::to_string(int(frameExtras)) + " inv=" + std::to_string(int(inventoryInitialized.load()))).c_str());
    if ((frameExtras || sound_esp::NeedsTick()) && !installed && !stopping && ResolveFrameAddress())
        TryInstallFrameHook();

    if (attempted || skinBindingsReady.load())
        return;
    bool requested = inspectRequested.load(std::memory_order_relaxed);
    {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        requested = requested || !pending.empty();
    }
    if (!requested) {
        std::error_code error;
        requested = std::filesystem::exists(ConfigDirectory() / "local-inventory.txt", error) && !error;
    }
    requested = requested || frameExtras;
    if (!requested)
        return;

    const auto snapshot = runtime_offsets::Current();
    if (!snapshot)
        return;
    if (!Supported()) {
        std::string why = "Skins: unsupported (";
        why += snapshot ? "snap" : "nosnap";
        if (snapshot) {
            why += " lay=" + std::to_string(static_cast<int>(snapshot->skinLayoutReady));
            why += " mis=" + std::to_string(snapshot->skinMismatch.size());
            if (!snapshot->skinMismatch.empty())
                why += " m0=" + snapshot->skinMismatch[0];
            why += " b=" + std::to_string(snapshot->build);
            why += " g=" + std::to_string(snapshot->globals.count("dwLocalPlayerPawn"));
        }
        SetStatus(why + ")");
        return;
    }
    if (++skinSetupAttempts > kMaxSkinSetupAttempts) {
        attempted = true;
        return;
    }
    if (!ResolveFrameAddress()) {
        if (frameAddressResolved)
            attempted = true; // verified mismatch, stop trying
        return;
    }
    if (!TryInstallFrameHook()) {
        ArcticDiagStr("skin: hook install failed");
        return;
    }

    using Factory = void*(__cdecl*)(const char*, int*);
    char clientName[11], procName[16], ifaceName[17];
    Dec(kClientDll, clientName);
    Dec(kCreateInterface, procName);
    Dec(kClientV2, ifaceName);
    wchar_t wideClient[11];
    Dec(kClientDllW, wideClient);
    const auto factory = reinterpret_cast<Factory>(GetProcAddress(GetModuleHandleW(wideClient), procName));
    I::Source2Client = factory ? static_cast<CSource2Client*>(factory(ifaceName, nullptr)) : nullptr;
    if (!I::Source2Client) {
        SetStatus(Lit(kStInterface));
        return;
    }
    buildSkin = reinterpret_cast<BuildFn>(M::FindPattern(clientName, Patterns::BuildModernSkin));
    setModel = reinterpret_cast<SetModelFn>(M::FindPattern(clientName, Patterns::SetModel));
    updateSubclass = reinterpret_cast<SubclassFn>(M::FindPattern(clientName, Patterns::UpdateSubclass));
    setMesh = reinterpret_cast<MeshFn>(M::FindPattern(clientName, Patterns::SetMeshGroupMask));
    itemPaintKit = reinterpret_cast<PaintKitFn>(M::FindPattern(clientName, Patterns::ItemPaintKit));
    findHud = reinterpret_cast<FindHudFn>(M::FindPattern(clientName, Patterns::FindHudElement));
    if (const auto call = M::FindPattern(clientName, Patterns::ClearHudWeapon)) {
        std::int32_t displacement = 0;
        if (Read(reinterpret_cast<uintptr_t>(call) + 1, displacement))
            clearHud = reinterpret_cast<ClearHudFn>(call + 5 + displacement);
    }
    if (!setModel || !updateSubclass || !setMesh || !itemPaintKit) {
        SetStatus(Lit(kStBindings));
        return;
    }
    if (!paintKitHookInstalled && itemPaintKit) {
        if (MH_CreateHook(reinterpret_cast<void*>(itemPaintKit), reinterpret_cast<void*>(PaintKitHook),
                          reinterpret_cast<void**>(&originalItemPaintKit)) == MH_OK) {
            ArcticRegisterHook(reinterpret_cast<void*>(itemPaintKit), reinterpret_cast<void*>(originalItemPaintKit));
            if (MH_EnableHook(reinterpret_cast<void*>(itemPaintKit)) == MH_OK)
                paintKitHookInstalled = true;
        }
        if (!paintKitHookInstalled)
            ArcticDiagStr("skin: paint hook failed");
    }
    if (snapshot->build == build_compatibility::fixedLayoutBuild) {
        const auto module = GetModuleHandleW(wideClient);
        const auto client = reinterpret_cast<uintptr_t>(module);
        const auto invalidate = MatchRefreshBinding(client, skin_refresh::InvalidateItem);
        const auto owner = MatchRefreshBinding(client, skin_refresh::UpdateCompositeOwner);
        if (invalidate && owner && skin_refresh::MatchesClientFile(module)) {
            invalidateItem = reinterpret_cast<ItemRefreshFn>(invalidate);
            updateCompositeOwner = reinterpret_cast<CompositeRefreshFn>(owner);
            updateCompositeSet =
                reinterpret_cast<CompositeRefreshFn>(MatchRefreshBinding(client, skin_refresh::UpdateCompositeSet));
        }
    }
    if (!buildSkin && !updateCompositeOwner) {
        SetStatus(Lit(kStBuildSig));
        return;
    }
    attempted = true;
    equipAddress = GameInv::LoadoutEquipFunction();
    if (equipAddress) ArcticRegisterHook(equipAddress, reinterpret_cast<void*>(originalEquip));
    if (equipAddress && MH_CreateHook(equipAddress, reinterpret_cast<void*>(Equip),
                                      reinterpret_cast<void**>(&originalEquip)) == MH_OK) {
        ArcticRegisterHook(equipAddress, reinterpret_cast<void*>(originalEquip));
        if (MH_EnableHook(equipAddress) == MH_OK)
            equipHookInstalled = true;
        else
            MH_RemoveHook(equipAddress);
    }
    skinBindingsReady = true;
}
bool Stop() {
    if (!installed)
        return true;
    stopping = true;
    // Cleanup runs on the game thread from the frame hook. Give it a short
    // window, then unhook regardless: hooks left installed are worse than an
    // unclean skin state, which CS2 rebuilds by itself.
    const auto deadline = GetTickCount64() + 600;
    while (!cleaned && GetTickCount64() < deadline)
        Sleep(2);
    if (!cleaned)
        ArcticDiagStr("skin: stop timed out before cleanup");
    const auto result = MH_DisableHook(frameAddress);
    const auto paint = paintKitHookInstalled ? MH_DisableHook(reinterpret_cast<void*>(itemPaintKit)) : MH_OK;
    gloveView.store(0, std::memory_order_relaxed);
    glovePaint.store(0, std::memory_order_relaxed);
    const auto equip = equipHookInstalled ? MH_DisableHook(equipAddress) : MH_OK;
    ResetCaches();
    const auto gone = [](MH_STATUS s) {
        return s == MH_OK || s == MH_ERROR_DISABLED || s == MH_ERROR_NOT_CREATED;
    };
    return gone(result) && gone(equip) && gone(paint);
}
std::string Status() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    return status;
}
std::uint64_t StatusVersion() {
    return statusVersion.load(std::memory_order_relaxed);
}
void BindCallbacks() {
    submit = Queue;
    statusProvider = Status;
}
} // namespace skin_runtime
