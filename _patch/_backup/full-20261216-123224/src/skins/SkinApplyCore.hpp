#pragma once
#include <cstdint>
#include <charconv>

namespace skin_core {
    // Guns apply at FRAME_RENDER_START and knives at FRAME_RENDER_END: the original
    // callback rebuilds the render model between them, so a knife written at 6 is
    // overwritten before it is used. Keep both stages in one place.
    inline constexpr int GunStage = 6;
    inline constexpr int KnifeStage = 7;

    inline bool IsKnife(std::uint16_t definition) {
        return definition == 42 || definition == 59 || (definition >= 500 && definition < 600);
    }
    inline bool IsGlove(std::uint16_t definition) {
        return definition == 4725 || (definition >= 5027 && definition <= 5035);
    }
    inline std::uint16_t SelectionKey(std::uint16_t definition) { return IsKnife(definition) ? 42 : definition; }
    inline int StageFor(bool knife) { return knife ? KnifeStage : GunStage; }
    // Stage 0 means "every stage", used by callers that already own a safe context.
    inline bool StageMatches(int stage, bool knife) { return !stage || stage == StageFor(knife); }
    template<class Original, class Apply>
    bool DispatchFrame(int stage, bool apply, Original original, Apply finish) {
        bool succeeded = true;
        if (apply && stage == GunStage)succeeded = finish();
        original();
        if (apply && stage == KnifeStage)succeeded = finish();
        return succeeded;
    }
    // CUtlStringToken for the decimal item definition (MurmurHash2, Valve seed).
    inline std::uint32_t SubclassToken(std::uint16_t definition) {
        char text[6]{};
        const auto end = std::to_chars(text, text + sizeof(text), definition).ptr;
        unsigned remaining = static_cast<unsigned>(end - text), at = 0;
        constexpr std::uint32_t multiplier = 0x5bd1e995u;
        std::uint32_t hash = 0x31415926u ^ remaining;
        while (remaining >= 4) {
            std::uint32_t word = 0;
            for (unsigned i = 0;i < 4;++i)word |= std::uint32_t(static_cast<unsigned char>(text[at + i])) << (8 * i);
            word *= multiplier;word ^= word >> 24;word *= multiplier;
            hash = hash * multiplier ^ word;at += 4;remaining -= 4;
        }
        std::uint32_t tail = 0;
        for (unsigned i = 0;i < remaining;++i)tail |= std::uint32_t(static_cast<unsigned char>(text[at + i])) << (8 * i);
        if (remaining)hash = (hash ^ tail) * multiplier;
        hash ^= hash >> 13;hash *= multiplier;hash ^= hash >> 15;
        return hash;
    }
    inline const char* KnifeModel(std::uint16_t definition) {
        switch (definition) {
#define KNIFE(id,name) case id:return "weapons/models/knife/knife_" name "/weapon_knife_" name ".vmdl"
            KNIFE(42, "default_ct");KNIFE(59, "default_t");KNIFE(500, "bayonet");KNIFE(503, "css");
            KNIFE(505, "flip");KNIFE(506, "gut");KNIFE(507, "karambit");KNIFE(508, "m9");
            KNIFE(509, "tactical");KNIFE(512, "falchion");KNIFE(514, "bowie");KNIFE(515, "butterfly");
            KNIFE(516, "push");KNIFE(517, "cord");KNIFE(518, "canis");KNIFE(519, "ursus");
            KNIFE(520, "navaja");KNIFE(521, "outdoor");KNIFE(522, "stiletto");KNIFE(523, "talon");
            KNIFE(525, "skeleton");KNIFE(526, "kukri");
#undef KNIFE
        default:return nullptr;
        }
    }
    struct AttributeVector { int count = 0, pad = 0;uintptr_t data = 0;int capacity = 0, flags = 0; };
    struct Finish {
        std::uint64_t id = 0;
        std::uint32_t account = 0;
        std::uint16_t definition = 0;
        std::int32_t quality = 0;
        int paint = 0, seed = 0, kills = -1;
        float wear = 0.f;
        AttributeVector attributes;
        char name[161]{};
    };
    // IDHigh is the final write, after identity, attributes, and fallback data.
    // The installed ItemView::GetQuality reads a DWORD at +0x1bc, not a byte.
    template<class Write>
    bool WriteFinish(uintptr_t weapon, uintptr_t item, const Finish& finish, Write write) {
        return write(item + 456, finish.id) && write(item + 468, std::uint32_t(finish.id)) &&
            write(item + 472, finish.account) && write(item + 489, false) &&
            write(item + 442, finish.definition) && write(item + 444, finish.quality) &&
            write(item + 528, finish.attributes) && write(item + 648, AttributeVector{}) &&
            write(item + 488, true) && write(item + 440, true) &&
            write(weapon + 6312, finish.paint) && write(weapon + 6316, finish.seed) &&
            write(weapon + 6320, finish.wear) && write(weapon + 6324, finish.kills) &&
            write(item + 760, finish.name) && write(item + 512, uintptr_t(0)) &&
            write(item + 464, std::uint32_t(0xffffffff));
    }
    // Item-view fields only. Used for gloves, which are an embedded
    // C_EconItemView on the pawn and have no C_EconEntity fallback block.
    template<class Write>
    bool WriteItemView(uintptr_t item, const Finish& finish, Write write) {
        return write(item + 456, finish.id) && write(item + 468, std::uint32_t(finish.id)) &&
            write(item + 472, finish.account) && write(item + 489, false) &&
            write(item + 442, finish.definition) && write(item + 444, finish.quality) &&
            write(item + 528, finish.attributes) && write(item + 648, AttributeVector{}) &&
            write(item + 488, true) && write(item + 440, true) &&
            write(item + 760, finish.name) && write(item + 512, uintptr_t(0)) &&
            write(item + 464, std::uint32_t(0xffffffff));
    }
} // namespace skin_core
