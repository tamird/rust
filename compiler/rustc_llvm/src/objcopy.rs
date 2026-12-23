use std::ffi::CStr;

pub fn strip_object(executable: &CStr, mode: u8) -> Result<(), String> {
    use std::ffi::c_char;

    use crate::RustString;

    unsafe extern "C" {
        fn LLVMRustStripObject(executable: *const c_char, mode: u8, error: &RustString);
    }

    let error = RustString::build_byte_buffer(|error| unsafe {
        LLVMRustStripObject(executable.as_ptr(), mode, error)
    });
    if error.is_empty() { Ok(()) } else { Err(String::from_utf8_lossy(&error).into_owned()) }
}
