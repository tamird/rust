use std::path::{Path, PathBuf};

pub fn link(
    files: &[PathBuf],
    exports: &[String],
    output: &Path,
    cpu: &str,
    features: &str,
    optimization: &str,
    debug: bool,
) -> Result<(), String> {
    #[cfg(llvm_component = "nvptx")]
    {
        use std::ffi::{CString, c_char};

        use crate::RustString;

        unsafe extern "C" {
            fn LLVMRustLinkBitcode(
                files: *const *const c_char,
                num_files: usize,
                exports: *const *const c_char,
                num_exports: usize,
                output: *const c_char,
                cpu: *const c_char,
                features: *const c_char,
                optimization: *const c_char,
                debug: bool,
                error: &RustString,
            );
        }

        fn c_string(bytes: &[u8]) -> Result<CString, String> {
            CString::new(bytes).map_err(|err| err.to_string())
        }

        let files = files
            .iter()
            .map(|p| c_string(p.as_os_str().as_encoded_bytes()))
            .collect::<Result<Vec<_>, _>>()?;
        let exports =
            exports.iter().map(|s| c_string(s.as_bytes())).collect::<Result<Vec<_>, _>>()?;
        let file_ptrs: Vec<_> = files.iter().map(|f| f.as_ptr()).collect();
        let export_ptrs: Vec<_> = exports.iter().map(|s| s.as_ptr()).collect();
        let output = c_string(output.as_os_str().as_encoded_bytes())?;
        let cpu = c_string(cpu.as_bytes())?;
        let features = c_string(features.as_bytes())?;
        let optimization = c_string(optimization.as_bytes())?;
        let error = RustString::build_byte_buffer(|error| unsafe {
            LLVMRustLinkBitcode(
                file_ptrs.as_ptr(),
                file_ptrs.len(),
                export_ptrs.as_ptr(),
                export_ptrs.len(),
                output.as_ptr(),
                cpu.as_ptr(),
                features.as_ptr(),
                optimization.as_ptr(),
                debug,
                error,
            )
        });
        if error.is_empty() { Ok(()) } else { Err(String::from_utf8_lossy(&error).into_owned()) }
    }
    #[cfg(not(llvm_component = "nvptx"))]
    {
        let _ = (files, exports, output, cpu, features, optimization, debug);
        Err("LLVM was built without the NVPTX target".into())
    }
}
