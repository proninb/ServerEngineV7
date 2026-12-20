# Source Compiler migration

Source manager, cursor, preprocessor and header parser have moved under source_compiler. Old includes forward to the new locations. Namespaces and G remain unchanged. Template resolver is not implemented in this checkpoint. No token replay or template-specific runtime fields are introduced. The original attached corpus is included byte-for-byte and must pass before this work can be accepted as a complete Source Compiler.
