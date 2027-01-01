# generations/catalog.json — WIPED

**2026-08-15** · owner: kill the generations index, dump files only.

The S3 Index `s3://neon/generations/catalog.json` (601 classified rows, auto-bound by title/OCR) is **void**. Do not treat it as canon. Do not run `update_generations_catalog.py` / `build_catalog.py` to recreate it.

Raw plates stay as files:

- `generations/rendered/`
- `generations/imagine_images/`

New catalog is rebuilt **manually, one image at a time**.

## Rebuild 2027-01-01

Manual rebuild, image by image. The 2026-08-15 wipe stays in force for the old auto index: that file is kept only as `s3://neon/generations/catalog.invalid-20260815.json` and is not canon.

New index: `s3://neon/generations/catalog.json`.

- Dump plates reviewed: 576 (`generations/rendered/` 380 + `generations/imagine_images/` 196).
- Bound to a catalog position after OCR, the manual catalog, or a visual check: 266 plates, 103 distinct positions.
- Left unbound: scenes and sheets without a readable asset identity, and ledger titles rejected by the visual check.
- Canon copies included only when the dump plate they match is itself verified: 46.
- Hero locks: `generations/canon/hero/{medoed,egida,feliks,avian,ursus}/master.jpg` plus `meta.json`.
- Near-duplicates recorded, not deleted: `imagine_images/307rv.jpg` = `rendered/307rv.jpg`; `imagine_images/cc945761-64d9-4fe3-bb4b-92beb0e8e99d.jpg` near `imagine_images/22365d81-9d7a-4784-9057-8d90337e40b8.jpg`.
- Defect: `generations/imagine_images/cx_cruiser_canon.jpg` is empty (0 bytes).

Do not restore the void auto-index. Index is rewritten on a new lock and on every change.
