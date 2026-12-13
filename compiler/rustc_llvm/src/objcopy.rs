use std::ffi::CStr;

#[cfg(llvm_component = "objcopy")]
pub const BUNDLED_OBJCOPY: Option<fn(&CStr, &CStr) -> Result<(), String>> =
    Some(|executable, option| {
        use std::ffi::c_char;

        use crate::RustString;

        unsafe extern "C" {
            fn LLVMRustStripMachO(
                executable: *const c_char,
                option: *const c_char,
                error: &RustString,
            );
        }

        let error = RustString::build_byte_buffer(|error| unsafe {
            LLVMRustStripMachO(executable.as_ptr(), option.as_ptr(), error)
        });
        if error.is_empty() { Ok(()) } else { Err(String::from_utf8_lossy(&error).into_owned()) }
    });

#[cfg(not(llvm_component = "objcopy"))]
pub const BUNDLED_OBJCOPY: Option<fn(&CStr, &CStr) -> Result<(), String>> = None;
