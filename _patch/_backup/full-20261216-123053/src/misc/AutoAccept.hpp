#pragma once
namespace auto_accept {
void Configure(bool enabled);
void Maintain(); // Existing runtime worker; installs only when requested.
bool Stop(); // Disable only; retain trampoline until global callback drain.
const char* Status();
}
