# Architecture contract

Header Source Manager owns Diagnostics access, Preprocessor Context and Source Context.
Preprocessor owns macro definitions, expansion, include and conditional state. It does not depend on G or SHM.
Source Context owns the logical Cursor and scope and accesses G and SHM.
Parser implements C++ semantic rules directly against G and SHM.
No separate lexer pipeline, persistent token array, full expanded source copy, intermediate AST or declaration proof subsystem.
Lexical recognition and temporary macro expansion state are permitted as required by C++ rules.
G owns semantic entities, template semantic descriptions, identities, types, ABI, objects and links.
SHM owns physical object storage. G and SHM are constructed together subject to semantic dependencies.
Independent compilation contexts may run in parallel; preserve include order, visibility and deterministic diagnostics.
Preserve V4 functional and diagnostic contracts. Do not automatically define __cplusplus or modify project inputs.
Validate UnitProTr and UnitPro PLC; measure header compilation time, memory and scaling at 1, 4 and 8 workers.
