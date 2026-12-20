# Default-only construction and namespaces

ServerEngine describes a finite apparatus, not executable C++. Only default constructor definitions and member initializers contribute initialization and bindings. Non-default constructors are consumed as balanced syntax; no parameterized constructor program is retained in G. Explicit aggregate initialization remains a separate declarative mechanism. Namespace identities reuse kind::scope, with reopening and qualified type lookup. Duplicate record definitions remain errors.

Scope: named namespaces and qualified type names. Namespace imports, qualified object bindings, complete constructor signature validation, deleted default construction, and distinguishing all constructor-call syntax from aggregate initialization remain unqualified. Full MSVC and real-project qualification is required.
