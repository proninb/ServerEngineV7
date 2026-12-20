# Scoped ABI correction

Default MSVC x64 layout can overlap a single empty base with a member containing the same empty type. Preserve existing restrictions on complex multiple empty bases. Do not infer native MSVC qualification from Clang target evidence. Complete qualified record/enum representations are accepted; the current implementation copies layout/member metadata and still materializes method return types. Full qualified object construction and binding semantics are not qualified. Future optimization should avoid materializing method-only types without weakening syntax diagnostics.
