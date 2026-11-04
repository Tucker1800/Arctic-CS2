#pragma once
namespace chams {
void Update(); // render thread, after ESP samples and menu changes
void Clear();  // stop applying; retains materials for queued draws
bool Stop();   // disable hook, called outside the render lock
const char* Status();
}
