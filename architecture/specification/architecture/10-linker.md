# Linker and binding priority

Resolve endpoints using concrete G type/member/array/base paths. Validate slot type, target identity, bounds, object readiness and provenance. SHM provides physical aliasing; no redundant universal alias graph or sequential resolver for all links. Resolve independent direct links as soon as dependencies are ready. Deferred links only for genuine unresolved dependencies.

Last binding wins by deterministic project-tree Source ID and local order. Warn for overwritten operations, retaining previous and winning locations. Example: `A.Input=&B; A.Input->SP=100; A.Input=&C; A.Input->SP=200;` must end with Input targeting C and final SP=200 on C; precise effects of earlier indirect writes require V4 semantic qualification, not assumption. Dynamic target overwriting an already-resolved reference slot remains OPEN. Never silently drop diagnostics when compacting.

GET_LINK needs incoming reverse lookup; proposed CSR offsets indexed by object WHERE and compact incident handles, built only when useful. Outgoing paths can use existing G/SHM metadata. Do not store duplicate links for declaration-local bindings without a demonstrated query requirement. Usage metadata must support declaration, definition, read/write and binding provenance for Studio.

CURRENT: direct bind validation and final offset+1 resolution; linear link scan and deterministic multi-conflict warning details require improvement. Full dynamic path and alias semantics unqualified.
