# Baseline and open decisions — 2026-12-19

Evidence: V7-SOURCE-COMPILER-01.zip and results(20261219-101338-417257).zip, logs/summary.json, logs/attached-corpus.log, logs/test.log, project logs and source snapshot. Windows regression 15/15 PASS. Real header status REAL_HEADERS_BLOCKED. Attached corpus 2 files / 97,416 bytes, 0/1 entries, first active template at base line 82; parser 0.1788 ms before failure. PLC 0/4 entries; Tr 0/1 entries. Tr empty-base collision guard remains unresolved. No full compilation or PUBLISH benchmark.

| Area | Current status |
|---|---|
| Source manager/preprocessor/cursor | Implemented subset; reorganized |
| Header parser | Partial concrete syntax/semantics |
| Template resolver | Missing |
| G/SHM | Concrete foundation, vector image |
| ABI | Partial; empty base collision unresolved |
| Construction and bindings | Scoped tests pass; full parity open |
| Parallel semantic build | Not qualified |
| Persistence/runtime/TCP/tasks | Target architecture, not qualified |

Open decisions: exact descriptor packing; constant expression subset; native MSVC empty-base rules; indexing attribute/lower bounds; include-interleaved source priority encoding; dynamic target write semantics; native SHM representation; persistence failure protocol; complete V4 grammar/protocol inventory. Do not resolve these by silent assumptions. Next implementation priority is semantic Template Resolver integrated with existing parser and concrete model, not another directory migration.
