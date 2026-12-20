# Ordered project compiler context

The header audit treats project-tree header entries as one ordered declaration stream. The project_source_compiler owns directive state (macros, pragma-once physical IDs, occurrence counter) and template descriptors across entries. Each entry owns its cursor, diagnostics and emitted order. Independent compilation_context instances retain isolated state. No token replay or runtime G template storage is added. A failed project compiler cannot be reused.

This is an explicit ordered-stream policy, not a general C++ translation-unit merger. Parallel independent contexts and cross-context definition reconciliation remain unqualified.

The empty-base collision guard now applies only to a wholly empty direct base. A nonempty base occupies its complete ABI extent before members are placed; an inherited empty subobject within that extent cannot collide with later member storage. Genuine empty-direct-base collision cases remain rejected. Native MSVC verification is required.
