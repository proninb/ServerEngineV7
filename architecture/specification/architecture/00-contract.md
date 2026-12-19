# System contract

ServerEngine V7 compiles a finite declarative apparatus: types, objects, initial states and connections. It is not a general-purpose C++ execution engine. Preserve V4 functionality and diagnostic semantics; redesign implementation rather than transplant V4 algorithms. One server owns one project. PUBLISH and LOAD are the current delivery scope; BUILD and REBUILD remain future operations. No automatic project-source repairs.

## Non-negotiable invariants
- G is the sole authoritative concrete semantic graph; SHM is physical storage. Build both as dependencies become ready, not as two globally serialized phases.
- WHO is scoped identity, WHERE is a typed graph handle, SHM location is a physical offset/address. Never confuse them.
- Parse each active declaration once per required preprocessing context. No template token replay, whole expanded source buffer or duplicate concrete semantic graph.
- Source Compiler owns transient parameterized declarations; completed runtime G contains concrete types. No template-specific overhead on ordinary runtime types.
- Diagnostics must precede destructive optimization. Last binding wins by project source order, not worker completion order.
- Do not auto-define `__cplusplus`; no hardcoded metadata macro names. Undefined macro-like syntax must fail when invalid in its context.

## Status language
REQUIRED = agreed target; PROPOSED = design choice requiring qualification; CURRENT = observed in SOURCE-COMPILER-01; OPEN = unresolved. This specification is not evidence of implementation or full V4 parity.
