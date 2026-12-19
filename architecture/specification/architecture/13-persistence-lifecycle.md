# Persistence and lifecycle

One server / one project. PUBLISH builds validated concrete G and physical image and writes compiled.bin in place under the existing contract; no A/B project files. Define failure handling before production: invalidate incomplete output, verify header/version/lengths/checksum and reject corrupt artifacts. Exact crash consistency protocol is OPEN. Do not invent a second persisted runtime format without evidence. LOAD consumes compiled.bin only, validates ABI/schema and reconstructs required resident indexes/relocations without source parsing or template resolution.

UNLOAD gates project access, stops project tasks, quiesces readers and destroys all project-owned G/SHM, mappings, caches, subscriptions and indexes. Listener and client connections survive; same connection may LOAD again. Historical V4 qualification target: quiescent Private Bytes drift <=128 MiB; requalify for V7. BUILD/REBUILD remain future scope, do not expose incomplete incremental behavior as supported. Preserve WHO/WHERE lifecycle contract when implemented.

CURRENT: no complete V7 persistence or server lifecycle qualification in SOURCE-COMPILER-01.
