# Qualification gates

## Immediate gate: SOURCE-COMPILER-02
- Compile both supplied current headers unchanged (canonical filenames for include resolution), with no automatic __cplusplus.
- Instantiate representative U_ARRAY_REF, U_ARRAY_DATA, U_ARRAY, generic U_ADD/U_AND and explicit U_BOOL variants. Verify concrete identity reuse, nominal distinction, ABI, array indexing metadata, defaults and internal/unconnected bindings.
- Assert no template token replay and no runtime template fields; malformed arguments, invalid bounds, cycles and late specialization must fail.
- All existing 15 regression tests plus new positive/negative contracts pass. Native MSVC ABI oracle and warning-free Release build required before Windows acceptance.
- Compile complete UnitPro PLC and UnitProTr header entry sets; record all blockers without modifying source. Full header success is not full PUBLISH success.

## Subsequent gates
Complete source/object and link semantic parity, real project G/SHM counts and values, persistence round-trip and corrupt input rejection, TCP/task compatibility, UNLOAD memory/lifecycle, deterministic parallel output, then performance qualification. Compare native layout and V4 semantics with explicit exceptions approved by user.

Every package includes manifest, source snapshot, exact commands, logs, regression evidence, input hashes and status. Failed gates prevent production checkpoint. A scoped pass must state scope. No performance conclusion from partial parser timings.
