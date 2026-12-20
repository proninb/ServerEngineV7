# Scoped template resolver
Compilation-only semantic descriptors, no token replay. Supports type and int parameters, additive integer expressions, dependent arrays, bases, pointer/reference members and explicit specialization. Concrete types use existing G layout and construction.

Limitations: index attribute is parsed but not propagated to runtime indexing; empty aggregate initialization relies on existing zero/default construction; dependent nonempty initializers, partial specialization, full template grammar and cross-entry definition sharing are not qualified. Resolver state is parser-local. No production integration.
