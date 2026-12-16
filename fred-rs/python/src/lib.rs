//! The native accelerator of the Python package `fred-format` (ADR 0012).

use pyo3::prelude::*;

mod decode;
mod encode;

#[pymodule]
mod _fred_native {
    #[pymodule_export]
    use super::decode::loads;
    #[pymodule_export]
    use super::encode::dumps;
}
