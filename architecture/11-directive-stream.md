> PLC directive contract supersedes any macro expansion description below; see architecture/10-macro-expansion.md.

# Directive stream (scoped)
Worker-local macro context, include stack and conditional stack consume immutable registered snapshots. Include resolution is supplied by caller. Occurrence IDs and raw token order are local to a stream, not project-global. Expanded tokens inherit invocation provenance. Peek caches one expanded token. Errors emit preprocessing diagnostics and terminate the stream. No G/SHM dependency.
Limitations: decimal integer/logical/comparison conditions only; literal include operands; directive recognition requires whitespace before #; no general translation-phase splicing, variadics, macro-expanded include, or full C++ preprocessor parity. Source context integration and project-global order remain future work.
