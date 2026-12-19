# Project tree and source identity

Load project.json, validate schema, resolve project-relative paths, preserve declared tree order and scopes. Register physical files once by canonical path; do not equate physical file ID with a semantic occurrence. An include may be encountered under different macro contexts. Preserve project tree in compiled representation for browsing and task subtree selection.

Required ordering: monotonic Source ID derived from project tree, with deterministic local order. A source location retains physical file, offset and expansion provenance independently of priority. A simple `(file occurrence ID, byte offset)` cannot order parent statements around nested includes; proposed implementation assigns ordered semantic occurrences within root traversal, then deterministically merges roots in tree order. Validate this against V4 before freezing the encoding. Worker scheduling must not affect winners.

Use uint32 IDs where capacity permits; zero invalid. Check overflow. Physical offsets and sizes must accommodate projects exceeding 4 GiB. Reject ambiguous configuration, duplicate incompatible definitions and missing inputs; never rewrite user files. Source input snapshot and configuration hashes accompany qualification evidence.
