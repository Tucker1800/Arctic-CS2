#pragma once
namespace chams {
void Update(); // render thread, after ESP samples and menu changes
void Clear();  // stop applying; retains materials for queued draws
bool Stop();   // disable hook, called outside the render lock
const char* Status();
// Creates a standalone material (sky.vfx) and returns its resource handle.
bool CreateSkyMaterial(const char* kv3,const char* name,uintptr_t& handle);
}
