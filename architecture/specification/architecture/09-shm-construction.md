# SHM and construction

SHM owns bytes; G owns semantic type and object locations. Allocate only when a definition and its ABI are ready. Declare extern without allocating; definition allocates once. Apply defaults, explicit initialization and supported constructor operations in defined order. Relative bindings refer to the current instance, not another instance's storage. Preserve base and nested subobject initialization semantics. No executable general C++ constructor interpreter.

`int& R=X;` binds; `R=20;` is an error; `R=Y;` rebinds. `int* P=&X;` binds, `P=nullptr` disconnects. `R=nullptr` is invalid. `unconnected` is a supported disconnected reference state with no dummy object or link. Nominal type mismatch is an error. Zero reference slot represents unconnected in the current relocatable representation.

Repeated explicit body writes emit warning 2034 with previous and overriding locations before folding. `X=20; X=30; X=40;` gives two warnings, final 40. Default initializer overridden by explicit initializer is not a repeated body assignment under current policy. Emit type-level warnings once, not per instance. Preserve copy/write ordering and overlap-safe copies.

CURRENT: vector-backed SHM image, offset+1 encoded references, not native mapped SHM. Proposed production allocator reserves virtual address space, commits bounded blocks, avoids reallocating published storage. Actual native pointer/offset runtime ABI requires a separate validated contract; do not equate current encoding with native pointers.
