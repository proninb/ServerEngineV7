> PLC directive contract supersedes any macro expansion description below; see architecture/10-macro-expansion.md.

# Header Parser

One parser for ordinary and parameterized declarations. Reuse declarator, name lookup, initializer and binding validation. Parse struct/class/union, bases, enums, using/typedef, primitive and nominal types, pointers/references, arrays, qualifiers, object declarations and supported constructor syntax. Distinguish declaration from definition. Preserve source positions. Function declarations and bodies not required for apparatus construction are syntax-validated to the supported contract, not executed. Unsupported active semantic operations must be diagnosed.

`using U_UINT = uint16_t; using U_WORD = uint16_t;` preserves distinct connection identities. `typedef` is transparent under the agreed contract. `using U_STRING = char[256];` requires nominal array representation. A reference to array is not an array of references. Native-only methods in inactive `__cplusplus` blocks are skipped by preprocessor, not by special parser exceptions.

For ordinary types emit concrete declarations directly. For templates emit the same semantic member/base/initializer concepts with unresolved parameter descriptors into Source Compiler storage. Do not invent a second independent parser. Resolve concrete ABI only after dependent types and bounds are known.

CURRENT: ordinary methods are largely balanced-token skipping; recursive declarators, nominal array aliases, attributes and templates need qualification. `[[cw::index(values)]]` is semantic metadata, not ignorable graphics.
