> PLC directive contract supersedes any macro expansion description below; see architecture/10-macro-expansion.md.

# Source Compiler

```text
source_compiler/
    source_manager/
    preprocessor/
    cursor/
    header_parser/
    template_resolver/
```

Source Manager owns one immutable byte snapshot per physical file; read in blocks, seal before sharing, preserve line coordinates. Cursor provides transient source elements with spelling views and source provenance, forward traversal and minimal lookahead. Preprocessor handles directives and macro expansion independently of G. Header Parser consumes the cursor and emits semantic declarations; Template Resolver consumes parameterized semantic descriptors, not tokens.

A compilation context owns scope, source cursor, preprocessing state and references to semantic construction interfaces. Independent roots may share the sealed source store but not mutable macro state. Include visibility and macro side effects must be preserved; do not parallelize dependent contexts as independent files. Include guards and pragma once are context-sensitive.

No full-file token arrays, second lexer pass or expanded source copy. Macro replacement tokens and active expansion buffers are permitted. Borrowed text must not outlive its immutable backing. Semantic names are interned; generated spelling storage must survive macro redefinition/undef until consumers finish.

CURRENT: directories moved with compatibility includes; template_resolver missing. Existing source qualification is not semantic compilation qualification.
