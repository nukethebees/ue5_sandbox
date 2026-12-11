# Rust tests

Put test implementations, fixtures and helpers in each crate's tests/, never inline or under src/.
Private-access tests may use #[cfg(test)] and #[path = "../tests/<module>/mod.rs"] declarations
in source modules.
