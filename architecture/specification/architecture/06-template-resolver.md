# Template Resolver — required design

Own transient parameterized semantic declarations in Source Compiler. No source text or token replay. Do not add template fields to every G type. Concrete specialization is an ordinary G type with distinct WHO and existing layout/construction interfaces.

## Descriptor contract (proposed physical encoding)
Use compact ranges of parameters, bases, members and initialization descriptors. Type operands can denote a concrete Type ID, parameter ordinal, derived pointer/reference/array or application of a named template. Integer operands can denote checked constants, parameter ordinals and supported constant arithmetic. Store semantic operators and operands, not text. Reuse ordinary declaration validation. Source spans attach to declarations and instantiation requests. No full general C++ AST or interpreter.

```cpp
template<typename T, int Count>
struct [[cw::index(values)]] U_ARRAY_DATA { T values[Count]{}; };
template<typename T, int Lower, int Upper>
struct U_ARRAY : U_ARRAY_DATA<T, Upper-Lower+1> {};
```

The first descriptor contains member `values`, type parameter 0, extent parameter 1, zero initialization and indexing metadata. The second contains a base application with type parameter 0 and checked expression `Upper-Lower+1`. Preserve index semantics; exact V4 lower-bound mapping must be qualified before acceptance.

## Resolution algorithm
1. Register primary declaration identity and parameter kinds/arity in scope; validate nondependent names and syntax once.
2. Resolve application arguments in the correct scope. Normalize type arguments to nominal identities, integral arguments to checked typed values.
3. Find canonical key `(template WHO, ordered typed arguments)`. Select matching explicit specialization before primary materialization; diagnose duplicate or late explicit specialization.
4. Reserve one concrete identity; resolve dependent base/member descriptors recursively. Detect illegal by-value cycles; allow incomplete indirect targets where valid.
5. Invoke existing concrete type and ABI builder, then resolve initialization and binding descriptors. Publish completed type only when valid; failed instances must not become usable cache entries.
6. Reuse concrete WHERE for repeated applications. Allocate SHM only for object definitions, not for type instantiation.

Concurrency: one owner per canonical key; dependent requests wait only for required readiness. No global template lock across recursive resolution. Detect dependency cycles without deadlock. Proposed implementation can start single-threaded and qualify concurrency separately.

Explicit specialization `U_ADD<U_BOOL>` and `U_AND<U_BOOL>` have their own member sets, not patched generic layouts. `U_UINT` and `U_WORD` arguments remain distinct even with identical ABI. Unknown names, wrong arity/kind, overflow, invalid bounds, incompatible dependent bindings and recursive by-value types are errors. Diagnostics include definition and use locations.

PUBLISH discards transient descriptors after all required concrete types are materialized and validation succeeds. LOAD does not instantiate templates. Future BUILD may need retained declarations or recompilation; do not freeze a persistent template format now.

CURRENT: not implemented. The attached corpus fails at the first active template. Partial specialization, defaults, packs and broader C++ template features require an explicit V4 parity inventory; do not claim support or silently accept them.
