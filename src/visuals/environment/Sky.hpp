#pragma once
#include <cstdint>
namespace sky {
// Called once per frame from the present path, before ESP samples are drawn.
void Tick(bool enabled);
// Restores every sky material this feature replaced.
void Stop();
const char* Status();
// Map sky material object (source) and our replacement, for the scene sort hook.
uintptr_t SourceObject();
uintptr_t ReplacementObject();
uintptr_t SourceBinding();
uintptr_t ReplacementBinding();
void NoteSort(unsigned matched);
}
