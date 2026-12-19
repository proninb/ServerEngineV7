# System decomposition

```mermaid
flowchart TD
 P[Project configuration and tree] --> S[Source Compiler]
 S --> G[Concrete G]
 S --> H[SHM construction]
 G <--> H
 G --> L[Link resolution]
 H --> L
 L --> V[Validation and persistence]
 V --> B[compiled.bin]
 B --> R[LOAD / resident project]
 R --> T[TCP and tasks]
```

Arrows denote dependencies, not global execution barriers. The project owns source identity, G, SHM, diagnostic collection and runtime indexes. Source Compiler owns immutable input and temporary compilation contexts. Core diagnostics is independent of parser and runtime. The physical builder uses completed ABI, never reparses source. Linker resolves endpoints using G and writes physical slots using SHM. Persistence captures a validated consistent project; runtime never needs template substitution.

Suggested repository boundaries: `server_engine/{configuration,project,diagnostics,source_compiler,model,physical,linker,persistence,runtime,tcp,tasks}`. These are logical ownership boundaries, not a requirement to create separate libraries. Existing `model.hpp` combines several responsibilities; split only when justified by implementation or measurement.
