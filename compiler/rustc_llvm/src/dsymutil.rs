use std::ffi::CStr;

type LinkDsymBundle = fn(&CStr) -> Result<(), Vec<u8>>;

#[cfg(not(llvm_component = "dsymutil"))]
pub const LINK_DSYM_BUNDLE: Option<LinkDsymBundle> = None;

#[cfg(llvm_component = "dsymutil")]
pub const LINK_DSYM_BUNDLE: Option<LinkDsymBundle> = Some(link_dsym_bundle);

#[cfg(llvm_component = "dsymutil")]
fn link_dsym_bundle(executable: &CStr) -> Result<(), Vec<u8>> {
    use std::ffi::c_char;

    use crate::RustString;

    unsafe extern "C" {
        fn LLVMRustLinkDsymBundle(executable: *const c_char, failure: &RustString);
    }

    // The shared linker can run even when another backend performed codegen.
    crate::initialize_available_targets();
    let failure = RustString::build_byte_buffer(|failure| unsafe {
        LLVMRustLinkDsymBundle(executable.as_ptr(), failure)
    });
    if failure.is_empty() { Ok(()) } else { Err(failure) }
}
