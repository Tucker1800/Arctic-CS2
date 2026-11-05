#pragma once
#include <windows.h>
#include <cstdint>

namespace resolver {

	// Scans committed, executable sections of `module` for an IDA-style pattern
	// ("48 8B 05 ? ? ? ?"). Returns the first match, or 0.
	uintptr_t Scan(HMODULE module, const char* pattern);

	// Reads the int32 displacement at `at + dispOffset` and resolves
	// at + instrLen + disp.
	uintptr_t RipRelative(uintptr_t at, int dispOffset = 3, int instrLen = 7);

	// Scans, then dereferences: the value of a global pointer.
	uintptr_t Global(HMODULE module, const char* pattern);

	// Registers a slot for the report. `required` slots block their feature.
	bool Bind(const char* name, uintptr_t value, bool required);
	bool Ok(const char* name);
	void Reset();

	// Writes build=<n> and every unresolved slot to the log.
	void Report(HMODULE module, int build = 0);

} // namespace resolver
