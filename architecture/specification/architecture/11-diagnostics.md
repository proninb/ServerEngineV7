# Diagnostics

Preserve V4 diagnostic IDs, severity and semantic conditions. Core registry independent of parser. Each record carries source location, context, message arguments and related locations; template errors include definition and instantiation sites. Worker-local collection, deterministic merge by semantic source order. No silent recovery that changes project meaning. Stop publication on errors; warnings remain visible. Do not modify project inputs to make tests pass.

Regression includes undefined macros in invalid syntax, unknown type/member, nominal mismatch, invalid bounds, conflicting declarations, invalid references, duplicate bindings and repeated assignments. Verify both positive and negative cases and warning counts. Compare with V4 where applicable; document intentional differences for approval. Existing 2034 warning policy is retained. Existing catalog and tests are not proof of full parity.
