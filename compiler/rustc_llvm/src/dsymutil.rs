use std::ffi::CStr;

#[cfg(llvm_component = "dsymutil")]
pub const BUNDLED_DSYMUTIL: Option<fn(&CStr) -> i32> = Some(|executable| {
    unsafe extern "C" {
        fn LLVMRustDsymutil(executable: *const std::ffi::c_char) -> i32;
    }

    unsafe { LLVMRustDsymutil(executable.as_ptr()) }
});

#[cfg(not(llvm_component = "dsymutil"))]
pub const BUNDLED_DSYMUTIL: Option<fn(&CStr) -> i32> = None;
