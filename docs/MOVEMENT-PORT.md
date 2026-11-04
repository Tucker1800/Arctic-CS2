# Movement source port status

Imported the NOSENSE/Spectral portable planner into `src/movement/Movement_Policy.hpp`, with a C++17-compatible pi constant. Its source regression suite is in `tests/Movement_Policy_Test.cpp` and runs from the portable test script. Attribution: `Licenses/NOSENSE-MIT.txt`.

Planner coverage: bunny hop, air strafe, jumpbug, fast ladder, edge jump, edge stop, edgebug, slow walk, and quantized test strafe. It also includes grounded countersteering.

This is not yet a live runtime replacement. Arctic still runs its existing BunnyHop adapter. The supplied movement.cpp/context.cpp require combat_access, combat_command, audited MovementBindings, physics convar access, native hull tracing, transactional protobuf/subtick allocation and camera-preservation callbacks from the source input pipeline. Copying those files alone would not compile or connect the feature. No new native bindings have been verified or enabled.

Existing menu settings and Untrusted Mode are unchanged. Do not map No Fall Damage directly to Edgebug or silently reuse old config indices for different features. A full native port and explicit settings migration remain outstanding.
