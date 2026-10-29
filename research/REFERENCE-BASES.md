# Supplied references reviewed on 29 October 2026

Arctic's menu is retained. Extracted text is under reference-bases/, outside the
build. No archive scripts, installers, executables or build steps were run.
Archive SHA-256 hashes are in reference-archive-hashes.json.

| Archive | Findings | Use |
| --- | --- | --- |
| CS2-Internal-Cheat-main | MIT; Kiero/Present and ESP/glow. Current compatibility not established. | Graphics reference; no framework or menu imported. |
| Games8Th-master | MIT-labelled; primitive/material chams and KV3 creation. Comments attribute material code to another project. | Most promising chams reference; verify attribution before substantial reuse. |
| opensource2-main | MIT; Source 2 SDK and material interception. Readme states testing against a 2023 build. | Architecture reference, not a current drop-in SDK. |

The read-only check_reference_patterns.py scan found one match each for
Games8Th's GeneratePrimitives vtable locator, SortPrimitives, primary and
fallback CreateMaterial patterns, SetTypeKV3 and DestroyKV3. The fallback
GeneratePrimitives body pattern had no match. OpenSource2's GetMaterialForDraw
and DrawArrayExt patterns had no matches. Module paths, hashes and file offsets
are recorded in reference-pattern-results.json.

A byte match does not verify function identity, arguments, primitive layout,
scene-owner lookup, material lifetime or thread requirements. No candidate
material hook is enabled in the DLL. A graphics-host test cannot establish
working chams. The user confirmed none of the supplied bases was tested locally.

The build uses separately downloaded upstream MinHook v1.3.4:
https://github.com/TsudaKageyu/minhook/tree/v1.3.4
Its license is retained in third_party/minhook and copied beside the DLL.

Next chams work: resolve and validate the candidate vtable function; verify
primitive output and owner layouts against the installed modules; integrate
material creation/replacement behind Arctic's existing controls.
