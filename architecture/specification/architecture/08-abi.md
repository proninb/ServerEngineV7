# Type ABI and layout

Target Windows x64 MSVC ABI. Define primitive widths, alignment, pointer/reference slot width, array stride, union overlap, base placement and padding explicitly. Distinguish nominal identity from physical representation. Checked arithmetic for size, alignment, array extent and offset. Do not derive ABI from the host Linux compiler. Qualify empty base placement, repeated empty subobjects, multiple inheritance and nested arrays against native MSVC fixtures. Unsupported virtual/polymorphic layout must be rejected until contract established.

Examples expected on x64: `U_ARRAY_REF<U_INT>` size 16 alignment 8; `U_ARRAY<U_INT,1,14>` size 28 alignment 2, subject to native oracle. `U_STRING` has 256 bytes with char alignment and distinct semantic identity. Index metadata and bounds must be available for path resolution.

CURRENT: concrete layout builder exists; UnitProTr stops at empty-base collision guard. Do not remove guard without establishing actual collision and correct MSVC offsets. Diagnostic location can be after the failing declaration; inspect original source and semantic context.
