// Generating GNU import libraries must work without a target-specific dlltool.
// See https://github.com/rust-lang/rust/pull/108355

//@ needs-llvm-components: x86

use run_make_support::{llvm_nm, llvm_objdump, rust_lib_name, rustc};

fn main() {
    // Build as x86 and make sure that we have x86 objects only.
    rustc()
        .crate_type("lib")
        .crate_name("i686_raw_dylib_test")
        .target("i686-pc-windows-gnu")
        .arg("-Cdlltool=does-not-exist")
        .input("lib.rs")
        .run()
        .assert_stderr_contains("`-C dlltool`: this option has been removed");
    llvm_nm()
        .arg("--defined-only")
        .input(rust_lib_name("i686_raw_dylib_test"))
        .run()
        .assert_stdout_contains("__imp_extern_fn");
    llvm_objdump()
        .arg("-a")
        .input(rust_lib_name("i686_raw_dylib_test"))
        .run()
        .assert_stdout_contains("file format coff-i386")
        .assert_stdout_not_contains("file format coff-x86-64");
    // Build as x64 and make sure that we have x64 objects only.
    rustc()
        .crate_type("lib")
        .crate_name("x64_raw_dylib_test")
        .target("x86_64-pc-windows-gnu")
        .input("lib.rs")
        .run();
    llvm_nm()
        .arg("--defined-only")
        .input(rust_lib_name("x64_raw_dylib_test"))
        .run()
        .assert_stdout_contains("__imp_extern_fn");
    llvm_objdump()
        .arg("-a")
        .input(rust_lib_name("x64_raw_dylib_test"))
        .run()
        .assert_stdout_not_contains("file format coff-i386")
        .assert_stdout_contains("file format coff-x86-64");
}
