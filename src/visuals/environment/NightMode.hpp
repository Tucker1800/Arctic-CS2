#pragma once

// Game-thread post-processing exposure modulation. Values are applied only to
// schema-resolved camera volumes and restored individually when disabled.
// Public configuration is atomically shared with the render/menu thread.
namespace night_mode {
void Configure(bool enabled, float exposure);
bool Enabled();
bool NeedsTick();
void TickGameThread();
void RestoreGameThread();
const char* Status();
int ActiveVolumes();
}
