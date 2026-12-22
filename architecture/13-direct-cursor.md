> PLC directive contract supersedes any macro expansion description below; see architecture/10-macro-expansion.md.

# Direct Cursor Optimization — Source Manager 07

Source loading uses a size-checked binary block read into one immutable
snapshot per registered File ID. The source store is sealed before sharing.
The cursor tracks first preprocessing element on each physical line during
forward traversal (including whitespace and comments); the directive reader
does not scan backwards. Punctuation recognition uses longest matching
operators with the same prefix. A directive consumes its logical line and
resumes the cursor. The comment-before-directive case is now recognized.

The parser-facing compilation_context returns source_element: a transient
kind, spelling view and source coordinates. Raw text borrows the sealed
source store (standalone streams borrow their snapshot); keep the store
or snapshot alive for that view. Macro definition and generated spellings
retain shared immutable backing storage, including across #undef and
redefinition. Expanded text may have invocation coordinates rather than
coordinates matching its spelling view. No stored full-file token sequence,
expanded source buffer, AST, or second semantic model is created.
The only buffered elements are macro replacements, active arguments,
pending expansions, one lookahead, and the current conditional expression.

Macro definitions are immutable during an invocation, with stable
worker-local name IDs and shared immutable recursion-suppression sets.
No G entries for macros. Project root contexts are independent: the
qualification harness can run multiple roots against the same sealed
store with independent cursor, macro context and diagnostics. Results and
source order remain in Project Tree order. This is not a semantic
dependency scheduler: actual parser/G/SHM integration is still pending.

The baseline conditional/macro subset, include resolver and project
configuration adapter otherwise remain unchanged. Passing qualification
means only that the requested header streams can be consumed; it does
not validate C++ declarations, compare types in G, or build SHM.
