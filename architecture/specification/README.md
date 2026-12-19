# ServerEngine V7 — Architecture specification

2026-12-19 | Target architecture and verified baseline, not implementation.

Read in order. This consolidated specification supersedes conflicting design proposals, not historical test evidence. Existing repository architecture files are not automatically overwritten.

- [Contract](architecture/00-contract.md)
- [System](architecture/01-system.md)
- [Project Source](architecture/02-project-source.md)
- [Source Compiler](architecture/03-source-compiler.md)
- [Preprocessor](architecture/04-preprocessor.md)
- [Header Parser](architecture/05-header-parser.md)
- [Template Resolver](architecture/06-template-resolver.md)
- [G Model](architecture/07-g-model.md)
- [Abi](architecture/08-abi.md)
- [Shm Construction](architecture/09-shm-construction.md)
- [Linker](architecture/10-linker.md)
- [Diagnostics](architecture/11-diagnostics.md)
- [Parallel Performance](architecture/12-parallel-performance.md)
- [Persistence Lifecycle](architecture/13-persistence-lifecycle.md)
- [Runtime Tcp Tasks](architecture/14-runtime-tcp-tasks.md)
- [Qualification](architecture/15-qualification.md)
- [Current Status](architecture/16-current-status.md)

Sources: SOURCE-COMPILER-01 package, Windows results archive, current supplied base/database headers, and agreed V4–V7 project contracts. No full V4 source audit performed for this document.
