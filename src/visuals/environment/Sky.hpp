#pragma once
namespace sky {
// Called once per frame from the present path, before ESP samples are drawn.
void Tick(bool enabled);
// Restores every sky material this feature replaced.
void Stop();
const char* Status();
}
