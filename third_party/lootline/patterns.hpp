#pragma once
namespace Patterns {
inline constexpr const char* CreateBaseTypeCache="40 ? 48 83 EC ? 4C 8B 49 ? 44 8B D2";
inline constexpr const char* CreateEconItem="48 83 EC 28 B9 48 00 00 00 E8 ? ? ? ? 48 85";
inline constexpr const char* InventoryManager="48 8D 05 ? ? ? ? C3 CC CC CC CC CC CC CC CC 8B 91 ? ? ? ? B8";
inline constexpr const char* ItemViewById="40 53 48 83 EC 20 48 8B D9 48 8B 0D ? ? ? ? 48 85 C9 74 ? 48 8B D3 E8 ? ? ? ? 48 85 C0 75 ? 48 B8 00 00 00 00 00 00 00 F0";
inline constexpr const char* KeychainPlacement="F3 0F 10 05 ? ? ? ? 48 8B 0D ? ? ? ? 48 81 C1 A0 00 00 00 81 48 10 80 00 00 00 F3 0F 11 40 3C 48 8B 44 24 ? F3 0F 10 0D ? ? ? ? 81 48 10 00 01 00 00 F3 0F 11 48 40 48 8B 44 24 ? F3 0F 10 05 ? ? ? ? 81 48 10 00 02 00 00 F3 0F 11 40 44";
inline constexpr const char* PatchSlot="48 8D 54 24 ? 8B 05 ? ? ? ? 83 49 10 04 89 41 28 48 8B 0D ? ? ? ? 48 81 C1 A0 00 00 00";
inline constexpr const char* StickerPlacement="40 84 F6 75 ? 8B 05 ? ? ? ? 48 8B 4C 24 ? 83 49 10 04 89 41 28 48 8B 44 24 ? F3 0F 10 05 ? ? ? ? 81 48 10 80 00 00 00 F3 0F 11 40 3C 48 8B 44 24 ? F3 0F 10 0D ? ? ? ? 81 48 10 00 01 00 00 F3 0F 11 48 40 0F 57 C9 F3 0F 10 05 ? ? ? ? 48 8B 44 24 ? 83 48 10 20 F3 0F 11 40 34 F3 0F 10 05 ? ? ? ? 0F 2F C1";
inline constexpr const char* UseTool="48 85 D2 0F 84 ? ? ? ? 53 41 57 48 83 EC 28 49 8B D8 4C 8B F9 48 85 DB 0F 84";
inline constexpr const char* FrameStageNotify="48 89 5C 24 ? 48 89 6C 24 ? 57 48 83 EC 40 48 8B F9 33 ED";
inline constexpr const char* BuildModernSkin="48 85 C9 0F 84 ? ? ? ? 48 8B C4 48 89 50 10";
inline constexpr const char* SetModel="40 53 48 83 EC ? 48 8B D9 4C 8B C2 48 8B 0D ? ? ? ? 48 8D 54 24 40";
inline constexpr const char* UpdateSubclass="4C 8B DC 53 48 81 EC ? ? ? ? 48 8B 41";
inline constexpr const char* SetMeshGroupMask="48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC ? 48 8D 99 ? ? ? ? 48 8B 71";
// Item-view paint-kit getter used by the installed material builder. Its return
// is the CPaintKit pointer, avoiding an assumed CUtlMap layout/dereference count.
inline constexpr const char* ItemPaintKit="48 89 5C 24 10 56 48 83 EC 20 48 8B 01 FF 50 18 48 8B 1D ? ? ? ? 8B F0";
inline constexpr const char* FindHudElement="40 53 48 83 EC ? 48 8B 05 ? ? ? ? 48 8B D9 48 85 C0 74 ? 48 89 5C 24";
inline constexpr const char* ClearHudWeapon="E8 ? ? ? ? 8B F8 C6 84 24";
}
