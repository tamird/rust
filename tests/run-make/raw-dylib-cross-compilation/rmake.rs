//@ needs-llvm-components: x86

// Cross-compilation used to depend on finding a target-specific dlltool
// (see #108355). Exercise both targets without requiring either tool.

use run_make_support::object::read::archive::ArchiveFile;
use run_make_support::object::{self, FileKind, Object};
use run_make_support::{llvm_objdump, rfs, rust_lib_name, rustc};

fn main() {
    // Build as x86 and make sure that we have x86 objects only.
    rustc()
        .crate_type("lib")
        .crate_name("i686_raw_dylib_test")
        .target("i686-pc-windows-gnu")
        .input("lib.rs")
        .run();
    llvm_objdump()
        .arg("-a")
        .input(rust_lib_name("i686_raw_dylib_test"))
        .run()
        .assert_stdout_contains("file format coff-i386")
        .assert_stdout_not_contains("file format coff-x86-64");
    check_import_order("i686_raw_dylib_test");
    // Build as x64 and make sure that we have x64 objects only.
    rustc()
        .crate_type("lib")
        .crate_name("x64_raw_dylib_test")
        .target("x86_64-pc-windows-gnu")
        .input("lib.rs")
        .run();
    llvm_objdump()
        .arg("-a")
        .input(rust_lib_name("x64_raw_dylib_test"))
        .run()
        .assert_stdout_not_contains("file format coff-i386")
        .assert_stdout_contains("file format coff-x86-64");
    check_import_order("x64_raw_dylib_test");
}

// Before binutils 2.40, ld sorted the import contributions in a mixed rlib by
// member name. Check what that linker would see in the compiler's actual rlib.
fn check_import_order(krate: &str) {
    let contents = rfs::read(rust_lib_name(krate));
    let archive = ArchiveFile::parse(contents.as_slice()).unwrap();
    let mut imports = Vec::new();
    for member in archive.members() {
        let member = member.unwrap();
        let data = member.data(contents.as_slice()).unwrap();
        let role = if matches!(FileKind::parse(data), Ok(FileKind::CoffImport)) {
            "import"
        } else if let Ok(file) = object::File::parse(data) {
            if file.section_by_name(".idata$2").is_some() {
                "descriptor"
            } else if file.section_by_name(".idata$3").is_some()
                || file.section_by_name(".idata$5").is_some()
            {
                "terminator"
            } else {
                continue;
            }
        } else {
            continue;
        };
        imports.push((member.name(), role));
    }
    imports.sort_by_key(|&(name, _)| name);
    let roles: Vec<_> = imports.into_iter().map(|(_, role)| role).collect();
    assert_eq!(roles, ["descriptor", "import", "terminator", "terminator"].repeat(2));
}
