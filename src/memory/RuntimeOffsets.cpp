#include "src/runtime/ModuleNames.h"
#include <windows.h>
#include "src/memory/RuntimeOffsets.hpp"
#include "src/memory/RuntimeOffsetCore.hpp"
#include "src/memory/LocalMemory.hpp"
#include "resolver.h"
#include "third_party/json.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace runtime_offsets {
    namespace {
        std::mutex statusMutex;
        std::string status = "Offsets: waiting for runtime scan";
        void SetStatus(std::string value) { std::lock_guard<std::mutex> lock(statusMutex); status = std::move(value); }
        // Deliberately CRT-light: only GetTempPathW, CreateFileW and WriteFile, so a
        // probe still lands if the runtime never ran its initialiser table.
        void Trace(const char* tag, unsigned long a = 0, unsigned long b = 0) {
            wchar_t path[MAX_PATH]{};
            if (!GetTempPathW(MAX_PATH, path)) return;
            if (wcslen(path) + 16 >= MAX_PATH) return;
            wcscat_s(path, L"arctic_rt.log");
            HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return;
            char line[128]{};
            const int count = wsprintfA(line, "[%lu] %s %lu %lu\r\n", GetCurrentThreadId(), tag, a, b);
            DWORD written = 0;
            WriteFile(file, line, static_cast<DWORD>(count), &written, nullptr);
            CloseHandle(file);
        }
        void TraceMsg(const char* tag, const char* text) {
            wchar_t path[MAX_PATH]{};
            if (!GetTempPathW(MAX_PATH, path)) return;
            if (wcslen(path) + 16 >= MAX_PATH) return;
            wcscat_s(path, L"arctic_rt.log");
            HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return;
            char line[256]{};
            const int count = wsprintfA(line, "[%lu] %s %s\r\n", GetCurrentThreadId(), tag, text ? text : "?");
            DWORD written = 0;
            WriteFile(file, line, static_cast<DWORD>(count), &written, nullptr);
            CloseHandle(file);
        }
        bool Read(uintptr_t address, void* output, std::size_t size) {
            return local_memory::Read(address, output, size);
        }
        template<class T> bool Read(uintptr_t address, T& output) { return Read(address, &output, sizeof(output)); }
        struct Image {
            uintptr_t base = 0;
            DWORD size = 0, timestamp = 0;
            std::vector<core::Section> sections;
        };
        bool Header(const wchar_t* name, Image& image) {
            image.base = reinterpret_cast<uintptr_t>(GetModuleHandleW(name));
            IMAGE_DOS_HEADER dos{};
            IMAGE_NT_HEADERS64 nt{};
            if (!image.base || !Read(image.base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
                dos.e_lfanew < 0 || dos.e_lfanew > 4096 || !Read(image.base + dos.e_lfanew, nt) ||
                nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
                !nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections > 96 ||
                nt.OptionalHeader.SizeOfImage < 4096 || nt.OptionalHeader.SizeOfImage > 512u * 1024 * 1024) return false;
            image.size = nt.OptionalHeader.SizeOfImage;
            image.timestamp = nt.FileHeader.TimeDateStamp;
            return true;
        }
        bool Mapped(const Image& image, uintptr_t rva, std::size_t size) {
            if (!image.base || !size || rva >= image.size || size > image.size - rva)
                return false;
            IMAGE_DOS_HEADER dos{};
            IMAGE_NT_HEADERS64 nt{};
            if (!Read(image.base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
                dos.e_lfanew < 0 || dos.e_lfanew > 4096 ||
                static_cast<std::size_t>(dos.e_lfanew) > image.size ||
                sizeof(nt) > image.size - static_cast<std::size_t>(dos.e_lfanew) ||
                !Read(image.base + dos.e_lfanew, nt) ||
                nt.Signature != IMAGE_NT_SIGNATURE ||
                nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
                nt.FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64) ||
                !nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections > 96)
                return false;
            const uintptr_t table = static_cast<uintptr_t>(dos.e_lfanew) +
                sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader;
            const std::size_t tableSize =
                nt.FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER);
            if (table >= image.size || tableSize > image.size - table) return false;
            for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
                IMAGE_SECTION_HEADER section{};
                if (!Read(image.base + table + i * sizeof(section), section)) return false;
                const uintptr_t start = section.VirtualAddress;
                const uintptr_t length = section.Misc.VirtualSize;
                if (!length || start >= image.size || length > image.size - start) continue;
                if (rva >= start && rva - start < length && size <= length - (rva - start))
                    return true;
            }
            return false;
        }
        bool Sections(Image& image) {
            IMAGE_DOS_HEADER dos{};
            IMAGE_NT_HEADERS64 nt{};
            if (!Read(image.base, dos) || !Read(image.base + dos.e_lfanew, nt)) return false;
            const uintptr_t table = image.base + dos.e_lfanew + 4 + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader;
            std::size_t total = 0;
            for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
                IMAGE_SECTION_HEADER section{};
                if (!Read(table + i * sizeof(section), section)) return false;
                if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                const uintptr_t start = section.VirtualAddress;
                const uintptr_t size = section.Misc.VirtualSize;
                if (!size || start >= image.size || size > image.size - start) return false;
                // Copy only readable executable regions. Inaccessible gaps cannot create
                // matches and are never filled with fabricated zero bytes.
                uintptr_t at = image.base + start, end = at + size;
                while (at < end) {
                    MEMORY_BASIC_INFORMATION memory{};
                    if (!VirtualQuery(reinterpret_cast<const void*>(at), &memory, sizeof(memory))) return false;
                    const auto next = std::min(end, reinterpret_cast<uintptr_t>(memory.BaseAddress) + memory.RegionSize);
                    if (next <= at) return false;
                    if (memory.State == MEM_COMMIT && !(memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                        (memory.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
                        const auto count = next - at;
                        total += count;
                        if (total > 128u * 1024 * 1024) return false;
                        core::Section copy{ at - image.base, std::vector<std::uint8_t>(count) };
                        if (!Read(at, copy.bytes.data(), count)) return false;
                        image.sections.push_back(std::move(copy));
                    }
                    at = next;
                }
            }
            return !image.sections.empty();
        }
        // These live behind accessors rather than as file-scope constants. A file-scope
        // std::set needs a dynamic initialiser in .CRT$XCU; under a manual map that
        // table may never be walked, leaving _Myhead null and the first lookup faulting.
        // A function-local static is constructed on first use and does not depend on it.
        const std::set<std::string>& MiscFields() {
            static const std::set<std::string>* p;
            if (!p) p = new std::set<std::string>{
                "C_BaseEntity::m_iHealth", "C_CSPlayerPawn::m_pBulletServices", "CCSPlayer_BulletServices::m_totalHitsOnServer"
            };
            return *p;
        }
        const std::set<std::string>& BhopFields() {
            static const std::set<std::string>* p;
            if (!p) p = new std::set<std::string>{
                "C_BaseEntity::m_iHealth", "C_BaseEntity::m_fFlags"
            };
            return *p;
        }
        const std::set<std::string>& EspFields() {
            static const std::set<std::string>* p;
            if (!p) p = new std::set<std::string>{
                "C_BaseEntity::m_iHealth", "C_BaseEntity::m_iTeamNum", "C_BaseEntity::m_pGameSceneNode",
                "CGameSceneNode::m_vecAbsOrigin", "CGameSceneNode::m_bDormant", "CGameSceneNode::m_angAbsRotation",
                "CCSPlayerController::m_hPlayerPawn", "CBasePlayerController::m_iszPlayerName",
                "CEntityInstance::m_pEntity", "CEntityIdentity::m_designerName", "C_BaseEntity::m_hOwnerEntity",
                "C_BaseModelEntity::m_clrRender", "C_BaseEntity::m_pCollision",
                "CCollisionProperty::m_vecMins", "CCollisionProperty::m_vecMaxs",
                "C_BasePlayerPawn::m_pWeaponServices", "CPlayer_WeaponServices::m_hActiveWeapon",
                "C_BasePlayerPawn::m_pItemServices", "CCSPlayer_ItemServices::m_bHasDefuser"
            };
            return *p;
        }
        // Optional live-grenade fields never gate the existing ESP/trajectory features.
        // Night Mode fields are optional: unsupported game builds must not disable ESP.
        const std::set<std::string>& ExposureFields() {
            static const std::set<std::string>* p;
            if (!p) p = new std::set<std::string>{
                "C_BasePlayerPawn::m_pCameraServices",
                "CPlayer_CameraServices::m_PostProcessingVolumes",
                "C_PostProcessingVolume::m_flMinExposure",
                "C_PostProcessingVolume::m_flMaxExposure",
                "C_PostProcessingVolume::m_bExposureControl"
            };
            return *p;
        }
        const std::set<std::string>& EffectFields() {
            static const std::set<std::string>* p;
            if (!p) p = new std::set<std::string>{
                "C_SmokeGrenadeProjectile::m_bDidSmokeEffect", "C_SmokeGrenadeProjectile::m_nSmokeEffectTickBegin",
                "C_SmokeGrenadeProjectile::m_vSmokeDetonationPos",
                "C_Inferno::m_fireCount", "C_Inferno::m_firePositions", "C_Inferno::m_bFireIsBurning",
                "C_Inferno::m_nFireEffectTickBegin", "C_Inferno::m_nFireLifetime",
                "C_Inferno::m_bInPostEffectTime", "C_Inferno::m_maxFireHalfWidth"
            };
            return *p;
        }
        // Native skin calls still consume fixed item structures. Check their exposed
        // Skybox fields are optional: an unsupported build must not gate ESP or aiming.
const std::set<std::string>& SkyFields() {
    static const std::set<std::string>* p;
    if (!p) p = new std::set<std::string>{
        "C_EnvSky::m_hSkyMaterial",
        "C_EnvSky::m_hSkyMaterialLightingOnly",
        "C_EnvSky::m_vTintColor",
        "C_EnvSky::m_flTint",
        "C_EnvSky::m_vSkyTint",
        "C_EnvSky::m_flBrightnessScale",
        "C_EnvSky::m_bIsSunOn",
        "C_EnvSky::m_bStartDisabled",
        "C_EnvSky::m_bLightingOnly",
    };
    return *p;
}
// fields against the loaded schema before allowing the schema-build backend.
        // Plain pairs, so this one is constant-initialised already.
        const std::pair<const char*, uintptr_t> skinLayout[] = {
            { "CGameSceneNode::m_pChild", 0x40 },
            { "CGameSceneNode::m_pNextSibling", 0x48 },
            { "CGameSceneNode::m_pOwner", 0x30 },
            { "CPlayer_WeaponServices::m_hActiveWeapon", 0x60 },
            { "CPlayer_WeaponServices::m_hMyWeapons", 0x48 },
            { "C_AttributeContainer::m_Item", 0x50 },
            { "C_BaseEntity::m_hOwnerEntity", 0x520 },
            { "C_BaseEntity::m_iTeamNum", 0x3e7 },
            { "C_BaseEntity::m_pGameSceneNode", 0x330 },
            { "C_BasePlayerPawn::m_pWeaponServices", 0x12f0 },
            { "C_EconEntity::m_AttributeManager", 0x1290 },
            { "C_EconEntity::m_flFallbackWear", 0x18b0 },
            { "C_EconEntity::m_nFallbackPaintKit", 0x18a8 },
            { "C_EconEntity::m_nFallbackSeed", 0x18ac },
            { "C_EconEntity::m_nFallbackStatTrak", 0x18b4 },
            { "C_EconItemView::m_AttributeList", 0x208 },
            { "C_EconItemView::m_NetworkedDynamicAttributes", 0x280 },
            { "C_EconItemView::m_bDisallowSOC", 0x1e9 },
            { "C_EconItemView::m_bInitialized", 0x1e8 },
            { "C_EconItemView::m_bRestoreCustomMaterialAfterPrecache", 0x1b8 },
            { "C_EconItemView::m_iAccountID", 0x1d8 },
            { "C_EconItemView::m_iEntityQuality", 0x1bc },
            { "C_EconItemView::m_iItemDefinitionIndex", 0x1ba },
            { "C_EconItemView::m_iItemID", 0x1c8 },
            { "C_EconItemView::m_iItemIDHigh", 0x1d0 },
            { "C_EconItemView::m_iItemIDLow", 0x1d4 },
            { "C_EconItemView::m_szCustomName", 0x2f8 },
        };
        bool Has(const std::map<std::string, uintptr_t>& values, const std::set<std::string>& names) {
            for (const auto& name : names) if (!values.count(name)) return false;
            return true;
        }
        core::Pattern Pattern(const nlohmann::json& row) {
            core::Pattern p;
            p.name = row.at("name").get<std::string>();
            p.signature = row.at("sig").get<std::string>();
            p.offset = row.at("offset").get<int>();
            p.size = row.at("size").get<int>();
            p.rip = row.at("rip").get<bool>();
            p.address = row.value("address", false);
            p.readSize = row.value("read_size", 4);
            p.subName = row.value("sub_name", std::string{});
            p.subSignature = row.value("sub_sig", std::string{});
            p.subOffset = row.value("sub_offset", 0);
            if (p.name.empty() || p.name.size() > 128 || p.offset < 0 || p.offset > 256 ||
                p.size < 0 || p.size > 256 || (p.readSize != 1 && p.readSize != 4) ||
                (p.address && (p.rip || p.offset || p.size)) ||
                !core::Parse(p.signature) || p.subOffset < 0 || p.subOffset > 256 ||
                (!p.subSignature.empty() && (p.subName.empty() || p.subName.size() > 128 || !core::Parse(p.subSignature))))
                throw std::runtime_error("invalid signature configuration");
            return p;
        }
    }
    struct State {
        std::string cachedKey, publishedKey, sectionsKey, globalsKey, reportedKey;
        bool completeForKey = false;
        Image cachedClient, cachedEngine, cachedSchema, cachedParticles;
        std::map<std::string, uintptr_t> cachedGlobals, cachedFields;
        uintptr_t cachedSchemaRoot = 0;
        std::chrono::steady_clock::time_point nextAttempt{};
        std::chrono::steady_clock::time_point nextValidation{};
        std::chrono::milliseconds retryDelay{ 1000 };
    };

    // Reached through a constant-initialised pointer, so no static-init guard is
    // involved. The guarded function-local statics came up zeroed under a kernel
    // map and the first cachedGlobals.emplace() hit a null _Myhead.
    static State* g_state;
    static State& S() { if (!g_state) g_state = new State(); return *g_state; }
    std::string Status() { std::lock_guard<std::mutex> lock(statusMutex); return status; }

    void Refresh(const char* begin, std::size_t bytes) {
        // Serialized by the only caller. State lives in the heap object.
        State& s = S();
        auto& cachedKey = s.cachedKey;
        auto& completeForKey = s.completeForKey;
        auto& publishedKey = s.publishedKey;
        // Copied executable regions are expensive (tens of MB per module) and only
        // change when a module reloads, so they outlive a single call.
        auto& sectionsKey = s.sectionsKey;
        Image& cachedClient = s.cachedClient;
        Image& cachedEngine = s.cachedEngine;
        Image& cachedSchema = s.cachedSchema;
        Image& cachedParticles = s.cachedParticles;
        // Resolved globals and schema fields depend only on module bytes, so they are
        // keyed the same way. A retry after an incomplete pass reuses them and only
        // looks up the field names still missing.
        auto& globalsKey = s.globalsKey;
        auto& cachedGlobals = s.cachedGlobals;
        auto& cachedFields = s.cachedFields;
        uintptr_t& cachedSchemaRoot = s.cachedSchemaRoot;
        auto& reportedKey = s.reportedKey;
        auto& nextAttempt = s.nextAttempt;
        auto& nextValidation = s.nextValidation;
        auto& retryDelay = s.retryDelay;
        if (std::chrono::steady_clock::now() < nextAttempt) return;
        Trace("rt-enter");
        // size() is a bare _Mysize read, so it cannot fault. Zero here means the
        // file-scope containers were never constructed.
        Trace("rt-sets", static_cast<unsigned long>(EspFields().size()), static_cast<unsigned long>(MiscFields().size()));
        try {
            Image clientHeader, engineHeader, schemaHeader, particlesHeader;
            if (!Header(arctic::names::ClientDll(), clientHeader) || !Header(L"engine2.dll", engineHeader) || !Header(L"schemasystem.dll", schemaHeader))
                throw std::runtime_error("waiting for client/engine/schema modules");
            const bool haveParticles = Header(L"particles.dll", particlesHeader);
            Trace("rt-headers");
            // Compare module identity as scalars so the common path costs a
            // handful of integer compares instead of nine string allocations.
            const bool sameModules =
                clientHeader.base == cachedClient.base && clientHeader.timestamp == cachedClient.timestamp && clientHeader.size == cachedClient.size &&
                engineHeader.base == cachedEngine.base && engineHeader.timestamp == cachedEngine.timestamp && engineHeader.size == cachedEngine.size &&
                schemaHeader.base == cachedSchema.base && schemaHeader.timestamp == cachedSchema.timestamp && schemaHeader.size == cachedSchema.size &&
                (!haveParticles || (particlesHeader.base == cachedParticles.base && particlesHeader.timestamp == cachedParticles.timestamp && particlesHeader.size == cachedParticles.size));
            if (sameModules && !cachedKey.empty() && completeForKey && Current() &&
                std::chrono::steady_clock::now() < nextValidation) return;
            const std::string key = (sameModules && !cachedKey.empty()) ? cachedKey :
                std::to_string(clientHeader.base) + ":" + std::to_string(clientHeader.timestamp) + ":" + std::to_string(clientHeader.size) + ":" +
                std::to_string(engineHeader.base) + ":" + std::to_string(engineHeader.timestamp) + ":" + std::to_string(engineHeader.size) + ":" +
                std::to_string(schemaHeader.base) + ":" + std::to_string(schemaHeader.timestamp) + ":" + std::to_string(schemaHeader.size);
            // A changed module must never keep an old resolved snapshot alive.
            if (key != publishedKey)
                published.store(std::shared_ptr<const Snapshot>{});
            SetStatus("Offsets: scanning loaded modules and client schema");
            if (!begin || !bytes || bytes > 65536) throw std::runtime_error("embedded offsets missing or invalid");
            const auto data = nlohmann::json::parse(begin, begin + bytes, nullptr, false);
            if (data.is_discarded()) throw std::runtime_error("invalid embedded offsets JSON");
            Trace("rt-json");
            const auto& modules = data.at("modules");
            if (!modules.is_array() || modules.size() < 3) throw std::runtime_error("expected client/engine/schema config");
            {
                bool hasClient = false, hasEngine = false, hasSchema = false;
                for (const auto& m : modules) {
                    const auto n = m.value("name", std::string{});
                    if (n == "client.dll") hasClient = true;
                    else if (n == "engine2.dll") hasEngine = true;
                    else if (n == "schemasystem.dll") hasSchema = true;
                }
                if (!hasClient || !hasEngine || !hasSchema) throw std::runtime_error("client/engine/schema modules missing");
            }
            // Re-copy code only when the module set actually changed. A retry that
            // did not reach completeness still reuses these buffers.
            if (key != sectionsKey) {
                cachedClient = std::move(clientHeader);
                cachedEngine = std::move(engineHeader);
                cachedSchema = std::move(schemaHeader);
                if (haveParticles) cachedParticles = std::move(particlesHeader);
                sectionsKey.clear();
                if (!Sections(cachedClient)) throw std::runtime_error("client sections unreadable");
                if (!Sections(cachedEngine)) throw std::runtime_error("engine sections unreadable");
                if (!Sections(cachedSchema)) throw std::runtime_error("schema sections unreadable");
                if (haveParticles && !Sections(cachedParticles)) cachedParticles = Image{};
                Trace("rt-ptsec", haveParticles ? 1 : 0, cachedParticles.base ? 1 : 0);
                sectionsKey = key;
            }
            Trace("rt-sections");
            Image& client = cachedClient;
            Image& engine = cachedEngine;
            Image& schema = cachedSchema;
            Image& particles = cachedParticles;
            // Pattern scanning is the expensive half of a pass. The module bytes it
            // reads cannot change while the key holds, so scan once per key and
            // reuse the result for every retry in between.
            if (key != globalsKey) {
                globalsKey.clear();
                cachedGlobals.clear();
                cachedFields.clear();
                cachedSchemaRoot = 0;
                std::set<std::string> seenModules;
                uintptr_t schemaRoot = 0;
                for (const auto& module : modules) {
                    const auto name = module.at("name").get<std::string>();
                    Image* image = name == "client.dll" ? &client : name == "engine2.dll" ? &engine : name == "schemasystem.dll" ? &schema : name == "particles.dll" ? &particles : nullptr;
                    // Modules outside client/engine/schema are optional: their patterns are
                    // only resolved when the module has a parsed image.
                    if (!image) continue;
                    if (!seenModules.insert(name).second) throw std::runtime_error("duplicate module name");
                    const auto& rows = module.at("patterns");
                    if (!rows.is_array() || rows.empty() || rows.size() > 32) throw std::runtime_error("invalid module patterns");
                    for (const auto& row : rows) {
                        const auto p = Pattern(row);
                        const auto value = core::Resolve(image->sections, image->size, p);
                        if (!value) continue;
                        if (!cachedGlobals.emplace(p.name, *value).second) throw std::runtime_error("duplicate offset name");
                        if (name == "schemasystem.dll" && p.name == "dwSchemaSystem") schemaRoot = image->base + *value;
                        if (!p.subSignature.empty()) {
                            const auto match = core::Unique(image->sections, p.subSignature);
                            if (!match) continue;
                            const auto immediate = core::Immediate(*match, p.subOffset, 4);
                            if (immediate && *immediate < image->size - *value &&
                                !cachedGlobals.emplace(p.subName, *value + *immediate).second)
                                throw std::runtime_error("duplicate sub-offset name");
                        }
                    }
                }
                cachedSchemaRoot = schemaRoot;
                { const auto pt = cachedGlobals.find("dwParticleSystemMgr"); Trace("rt-ptoff", haveParticles ? 1 : 0, pt == cachedGlobals.end() ? 0 : static_cast<unsigned long>(pt->second)); }
                globalsKey = key;
            }
            Trace("rt-scan", static_cast<unsigned long>(cachedGlobals.size()), static_cast<unsigned long>(cachedFields.size()));
            Snapshot next;
            next.client = client.base; next.engine = engine.base; next.schema = schema.base; next.particles = haveParticles ? particles.base : 0;
            next.globals = cachedGlobals;
            const uintptr_t schemaRoot = cachedSchemaRoot;
            if (!next.globals.count("dwBuildNumber") || !Read(engine.base + next.Global("dwBuildNumber"), next.build) ||
                next.build < 10000 || next.build > 1000000) throw std::runtime_error("build signature missing or invalid");
            Trace("rt-build", next.build);
            auto wanted = EspFields();
            Trace("rt-wanted", static_cast<unsigned long>(wanted.size()));
            // Optional player identity for Player List; does not gate ESP readiness.
            wanted.insert("CBasePlayerController::m_steamID");
            wanted.insert("CBasePlayerController::m_iConnected");
            wanted.insert("CCSPlayerController::m_hObserverPawn");
            wanted.insert("C_BasePlayerPawn::m_pObserverServices");
            wanted.insert("CPlayer_ObserverServices::m_hObserverTarget");
            wanted.insert("C_Player_ObserverServices::m_hObserverTarget");
            wanted.insert("C_CSPlayerPawn::m_bIsScoped");
            wanted.insert("C_CSPlayerPawn::m_angEyeAngles");
            wanted.insert("C_CSPlayerPawn::m_flFlashDuration");
            wanted.insert("C_CSPlayerPawnBase::m_flFlashBangTime");
            wanted.insert("CCSWeaponBaseVData::m_flThrowVelocity");
            wanted.insert("CCSWeaponBaseVData::m_szName");
            wanted.insert("C_BasePlayerWeapon::m_iClip1");
            wanted.insert("C_BaseCSGrenade::m_flThrowStrength");
            wanted.insert("C_CSPlayerPawn::m_bIsDefusing");
            wanted.insert("C_CSPlayerPawn::m_ArmorValue");
        wanted.insert("C_CSPlayerPawnBase::m_ArmorValue");
        wanted.insert("CCSPlayerPawnBase::m_ArmorValue");
            wanted.insert("C_CSWeaponBase::m_bInReload");
            wanted.insert("CPlayer_WeaponServices::m_hMyWeapons");
            // Optional aiming fields do not affect ESP/Misc readiness.
            wanted.insert("C_BaseEntity::m_lifeState");
            wanted.insert("C_BaseModelEntity::m_vecViewOffset");
            wanted.insert("CSkeletonInstance::m_modelState");
            wanted.insert("CModelState::m_MeshGroupMask");
            wanted.insert("C_BaseEntity::m_nSubclassID");
            wanted.insert("C_CSPlayerPawn::m_iIDEntIndex");
            wanted.insert("C_BaseEntity::m_vecAbsVelocity");
            wanted.insert("C_BasePlayerPawn::m_pMovementServices");
            wanted.insert("CPlayer_MovementServices::m_flMaxspeed");
                        // ARCTIC-SPECTATOR: schema fields required by the spectator list
                        wanted.insert("CBasePlayerController::m_hPlayerPawn");
                        wanted.insert("CBasePlayerController::m_steamID");
                        wanted.insert("CBasePlayerController::m_iszPlayerName");
                        wanted.insert("C_BaseEntity::m_iTeamNum");
                        wanted.insert("C_BasePlayerPawn::m_pObserverServices");
                        wanted.insert("C_CSPlayerPawnBase::m_pObserverServices");
                        wanted.insert("CPlayer_ObserverServices::m_hObserverTarget");
                        wanted.insert("CPlayer_ObserverServices::m_iObserverMode");
            wanted.insert("C_CSWeaponBase::m_fAccuracyPenalty");
            wanted.insert("C_CSPlayerPawn::m_iShotsFired");
            wanted.insert("C_BaseCSGrenade::m_bPinPulled");
            wanted.insert("C_CSPlayerPawn::m_pAimPunchServices");
            wanted.insert("C_CSPlayerPawn::m_aimPunchCache");
            wanted.insert("C_CSPlayerPawn::m_aimPunchAngle");
            wanted.insert("C_CSPlayerPawnBase::m_aimPunchCache");
            wanted.insert("C_CSPlayerPawnBase::m_aimPunchAngle");
            wanted.insert("CCSPlayer_AimPunchServices::m_predictableBaseAngle");
            wanted.insert("C_CSPlayerPawn::m_bGunGameImmunity");
            // Optional native HUD radar bindings; they do not gate other ESP.
            wanted.insert("C_CSPlayerPawn::m_entitySpottedState");
            wanted.insert("C_CSPlayerPawnBase::m_entitySpottedState");
            wanted.insert("CCSPlayerPawnBase::m_entitySpottedState");
            wanted.insert("EntitySpottedState_t::m_bSpotted");
            wanted.insert(MiscFields().begin(), MiscFields().end());
            wanted.insert(BhopFields().begin(), BhopFields().end());
            wanted.insert("C_BaseEntity::m_MoveType");
            wanted.insert("C_BaseEntity::m_nActualMoveType");
            wanted.insert(EffectFields().begin(), EffectFields().end());
    wanted.insert(SkyFields().begin(), SkyFields().end());
            wanted.insert(ExposureFields().begin(), ExposureFields().end());
            wanted.insert("C_CSPlayerPawn::m_EconGloves");
            for (const auto& field : skinLayout) wanted.insert(field.first);
            // Only walk the schema for names not already found, so each retry is
            // cheaper than the last instead of repeating the whole lookup.
            if (schemaRoot) {
                std::set<std::string> missing;
                for (const auto& name : wanted) if (!cachedFields.count(name)) missing.insert(name);
                if (!missing.empty()) {
                    for (const auto& found : core::Schemas(static_cast<bool(*)(uintptr_t, void*, std::size_t)>(Read), schemaRoot, missing))
                        cachedFields.emplace(found.first, found.second);
                }
            }
            next.fields = cachedFields;
            Trace("rt-schema", static_cast<unsigned long>(next.fields.size()));
            // Only the verified fixed build may use fixed bone/native layouts.
            // A missing signature alone cannot establish a native calling convention.
            next.schemaLayout = next.build != build_compatibility::fixedLayoutBuild;

            // Native skin calls still consume hardcoded structures, so every
            // expected member must match exactly; mismatches are logged by name.
            for (const auto& expected : skinLayout) {
                const auto it = next.fields.find(expected.first);
                if (it == next.fields.end() || it->second != expected.second)
                    next.skinMismatch.push_back(expected.first);
            }
            next.skinLayoutReady = next.globals.count("dwEntityList") &&
                next.globals.count("dwLocalPlayerPawn") && next.skinMismatch.empty();
            next.miscReady = next.globals.count("dwLocalPlayerPawn") && Has(next.fields, MiscFields());
            next.espReady = Has(next.globals, { "dwEntityList", "dwLocalPlayerPawn", "dwViewMatrix", "dwViewAngles", "dwGameEntitySystem_highestEntityIndex" }) && Has(next.fields, EspFields());
            // Schema layout uses frame input. The fixed layout uses CreateMove.
            // Count checks, not Global(): at() throws and would hide the real
            // reason behind a map::at message.
            if (build_compatibility::UsesFrameMovement(next.build) && next.globals.contains("dwButtonList")) {
                // KeyButton layout from a2x/cs2-dumper's source2/client/input.rs.
                uintptr_t node = 0;
                Read(client.base + next.Global("dwButtonList"), node);
                for (unsigned i = 0; i < 128 && node >= client.base && node - client.base + 0x90 <= client.size; ++i) {
                    uintptr_t name = 0, following = 0;
                    char text[6]{};
                    if (!Read(node + 8, name) || !Read(node + 0x88, following))break;
                    if (name && Read(name, text, sizeof(text)) && std::memcmp(text, "jump", 5) == 0) {
                        next.globals["dwJumpButton"] = node - client.base + 0x30;
                        break;
                    }
                    if (following == node)break;
                    node = following;
                }
            }
            const bool frameMovement = build_compatibility::UsesFrameMovement(next.build);
            const bool jumpAddressReady = frameMovement
                ? next.globals.contains("dwJumpButton") &&
                Mapped(client, next.Global("dwJumpButton"), 3 * sizeof(std::uint64_t))
                : Mapped(client, build_compatibility::jumpButtonOffset, sizeof(std::uint64_t));
            const bool jumpDataReady = jumpAddressReady &&
                next.globals.count("dwLocalPlayerPawn") && Has(next.fields, BhopFields()) &&
                (next.fields.contains("C_BaseEntity::m_nActualMoveType") ||
                 next.fields.contains("C_BaseEntity::m_MoveType"));
            next.bhopReady = jumpDataReady && build_compatibility::SupportsMovementLayout(next.build) &&
                (frameMovement || Has(next.globals,
                    { "dwCreateMove", "dwNetworkGameClient", "dwNetworkGameClient_clientTickCount" }));
            std::string message = "Offsets: runtime build " + std::to_string(next.build) + " | " +
                std::to_string(next.globals.size()) + " globals, " + std::to_string(next.fields.size()) +
                " fields | Misc " + (next.miscReady ? "ready" : "unresolved") +
                ", ESP " + (next.espReady ? "ready" : "unresolved") +
                ", Bhop " + (next.bhopReady ? "ready" : "unresolved/build restricted") +
                ", Skin layout " + (next.skinLayoutReady ? "verified" : "unresolved") +
                " | embedded JSON";
            if (!next.skinMismatch.empty()) {
                message += " | skin drift:";
                for (const auto& field : next.skinMismatch) { message += " "; message += field; }
            }
            const bool aimFieldsReady = Has(next.fields, { "C_BaseEntity::m_lifeState","C_CSPlayerPawn::m_bGunGameImmunity","C_BaseModelEntity::m_vecViewOffset","CSkeletonInstance::m_modelState","C_CSPlayerPawn::m_iIDEntIndex" });
            const bool coreComplete = next.miscReady && next.espReady && aimFieldsReady;
            const bool complete = coreComplete &&
                (!build_compatibility::SupportsMovementLayout(next.build) || next.bhopReady);
            const auto attemptDelay = coreComplete ? std::chrono::milliseconds{ 500 } : retryDelay;
            message += " | complete " + std::to_string(complete ? 1 : 0) +
                " retry " + std::to_string(attemptDelay.count()) + "ms" +
                " keymatch " + std::to_string(key == cachedKey ? 1 : 0) +
                " current " + std::to_string(Current() ? 1 : 0);
            message += " | k " + std::to_string(clientHeader.base) + "," + std::to_string(clientHeader.timestamp) + "," + std::to_string(clientHeader.size) +
                " e " + std::to_string(engineHeader.timestamp) + "," + std::to_string(engineHeader.size) +
                " s " + std::to_string(schemaHeader.timestamp) + "," + std::to_string(schemaHeader.size);
            message += " | same " + std::to_string(sameModules ? 1 : 0) +
                " ck " + std::to_string(cachedKey.size()) + " pk " + std::to_string(publishedKey.size());
            const auto previous = Current();
            // Keep snapshot identity stable when a retry found the same values.
            const bool changed = !previous || previous->build != next.build || previous->client != next.client ||
                previous->engine != next.engine || previous->schema != next.schema ||
                previous->globals != next.globals || previous->fields != next.fields ||
                previous->miscReady != next.miscReady || previous->espReady != next.espReady ||
                previous->bhopReady != next.bhopReady || previous->skinLayoutReady != next.skinLayoutReady ||
                previous->schemaLayout != next.schemaLayout;
            if (changed)
                published.store(std::make_shared<const Snapshot>(next));
            publishedKey = key;
            // The resolver report is only rebuilt when the outcome actually moved.
            // A repeated identical retry would otherwise rewrite it every second.
            if (changed || reportedKey != key) {
                resolver::Reset();
                for (const auto& module : modules) {
                    for (const auto& row : module.at("patterns")) {
                        const auto name = row.at("name").get<std::string>();
                        resolver::Bind(name.c_str(), next.globals.count(name), false);
                        const auto sub = row.value("sub_name", std::string{});
                        if (!sub.empty()) resolver::Bind(sub.c_str(), next.globals.count(sub), false);
                    }
                }
                for (const auto& name : wanted)
                    resolver::Bind(name.c_str(), next.fields.count(name), EspFields().count(name) || MiscFields().count(name));
                for (const auto& name : next.skinMismatch)
                    resolver::Bind(("Skin layout mismatch: " + name).c_str(), 0, false);
                resolver::Bind("Misc", next.miscReady, true);
                resolver::Bind("ESP", next.espReady, true);
                resolver::Bind("Aim fields", aimFieldsReady, true);
                resolver::Bind("Bhop (fixed input address requires verified build)", next.bhopReady, false);
                resolver::Bind("Skin native layout", next.skinLayoutReady, false);
                resolver::Report(reinterpret_cast<HMODULE>(next.client), next.build);
                reportedKey = key;
                Trace("rt-report");
            }
            if (!next.miscReady && !next.espReady && !next.bhopReady)
                throw std::runtime_error("required signatures or schema fields unresolved");
            completeForKey = complete;
            if (coreComplete) {
                cachedKey = key;
                nextAttempt = std::chrono::steady_clock::now() + attemptDelay;
                nextValidation = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                retryDelay = std::chrono::milliseconds{ 1000 };
            }
            else {
                cachedKey.clear();
                nextAttempt = std::chrono::steady_clock::now() + attemptDelay;
                retryDelay = std::min(retryDelay * 2, std::chrono::milliseconds{ 8000 });
            }
            SetStatus(std::move(message));
            Trace("rt-done", complete ? 1 : 0);
        }
        catch (const std::exception& error) {
            Trace("rt-catch");
            TraceMsg("rt-catch-why", error.what());
            resolver::Reset();
            resolver::Bind(error.what(), 0, true);
            resolver::Report(nullptr);
            published.store(std::shared_ptr<const Snapshot>{});
            reportedKey.clear();
            cachedKey.clear();
            completeForKey = false;
            retryDelay = std::max(retryDelay, std::chrono::milliseconds{ 3000 });
            nextAttempt = std::chrono::steady_clock::now() + retryDelay;
            retryDelay = std::min(retryDelay * 2, std::chrono::milliseconds{ 8000 });
            SetStatus(std::string("Offsets: ") + error.what());
        }
    }
} // namespace runtime_offsets
