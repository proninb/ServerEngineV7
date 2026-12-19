# Concrete G and identity

G owns interned strings, scoped identities, concrete types, members, bases, constants, aliases, objects, project tree, source provenance, construction descriptors and connection records. WHO identifies an entity; WHERE locates its record. SHM offset is independent. Zero invalid for IDs. Concrete type readiness distinguishes declared from complete. A type declaration does not allocate object storage.

UPDATE preserves WHERE for same WHO; DELETE marks inactive; RE-ADD same WHO reactivates WHERE; NEW WHO appends. These lifecycle rules are required for future incremental operations; current V7 does not establish them. Never reuse a live handle for another identity. Runtime readers must not observe partially committed state.

Current G uses vectors/maps, separate constructor/default-binding/construction-write tables and uint32 IDs. Do not freeze these layouts as file format. Compact ranges and CSR indexes are proposed only where measured useful. Keep ordinary type records free of transient template state. No second semantic graph for SHM.
