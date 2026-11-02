# Arctic CS2 catalogue mapping audit — 2 November 2026

This is a reproducible **data mapping** audit, not a claim that all models can
be swapped in a running CS2 game.

## Independent evidence

- July 11, 2026 `unicbm/cs2-econ-id-index`: 1,456 weapon-to-paint combinations,
  1,481 paint kits and independently extracted item-definition IDs.
  https://github.com/unicbm/cs2-econ-id-index
- October 31, 2026 `cs2.gs`, client 1.41.9.4: 1,478 gun finishes,
  556 knife finishes and 94 glove finishes (2,128 painted finishes total).
  https://cs2.gs/skins/
- Arctic checked: 2,126 rows in `catalogue/skins.tsv`, of which 20 are
  unpainted SFUI knife artwork records. Painted inventory total: 2,106.

## Verification performed

- All 1,456 July weapon/paint pairs are present.
- Every one of Arctic's 2,106 painted records uses a paint kit recognised in
  the independent paint schema, and its finish name and wear range agree.
- No orphaned weapon references, duplicated skin IDs or repeated
  weapon/paint-kit pairs were found.
- Every actual painted model now has a `SkinRuntime::Definition()` mapping;
  Broken Fang Gloves (4725) were missing and were added.
- The 20 art-only `sfui_wpnhud_` knife entries have no valid paint index.
  They are excluded from the selectable model/finish lists, rather than
  submitting false "skins" to the runtime.
- This audit intentionally does **not** change the existing live knife
  model replacement guard. Swapping viewmodels is separate from mapping IDs.

## Outstanding current-build completeness gap

Arctic's data predates the full October client list. **22 real gun finishes
are missing across 20 weapons.** Their exact paint IDs and weapon associations
must be verified from the October game schema before adding them.

| Weapon | Arctic | Oct client | Missing |
| --- | ---: | ---: | ---: |
| Glock-18 | 59 | 60 | 1 |
| P2000 | 36 | 37 | 1 |
| Dual Berettas | 43 | 44 | 1 |
| Five-SeveN | 42 | 43 | 1 |
| R8 Revolver | 27 | 28 | 1 |
| Desert Eagle | 45 | 46 | 1 |
| UMP-45 | 45 | 47 | 2 |
| PP-Bizon | 39 | 40 | 1 |
| MP5-SD | 24 | 25 | 1 |
| P90 | 52 | 53 | 1 |
| FAMAS | 44 | 45 | 1 |
| M4A1-S | 46 | 47 | 1 |
| SG 553 | 38 | 39 | 1 |
| AUG | 46 | 47 | 1 |
| AWP | 52 | 53 | 1 |
| SCAR-20 | 33 | 34 | 1 |
| Nova | 47 | 48 | 1 |
| MAG-7 | 37 | 39 | 2 |
| XM1014 | 45 | 46 | 1 |
| Negev | 25 | 26 | 1 |

**Do not invent missing paint-kit IDs or substitute a similarly named finish
from another weapon.** October data establishes the gap but requires
weapon-specific model/paint verification before adding the missing records.

## Run audit

```powershell
python tools/audit_skin_mapping.py
# Above fails for structurally incorrect data / July schema mismatch;
# it reports October completeness differences as notices.

python tools/audit_skin_mapping.py --strict-current
# Strict mode fails while newer October game finishes are missing.
```

Validation is file-based and safe to run offline. A successful run means the
loaded metadata is internally consistent against the included independent
July snapshot; it does not guarantee an injected model or material rebuild
works in-game.