#pragma once
// UI thread command, consumed by the application lifecycle loop.
inline bool& ExitRequested(){static bool requested=false;return requested;}
