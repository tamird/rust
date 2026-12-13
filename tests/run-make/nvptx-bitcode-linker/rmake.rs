//@ needs-llvm-components: nvptx
//@ ignore-backends: gcc

use std::fs;

use run_make_support::rustc;

fn main() {
    fs::create_dir("empty-sysroot").unwrap();
    let compile = || {
        let mut cmd = rustc();
        cmd.input("kernel.rs")
            .crate_type("cdylib")
            .target("nvptx64-nvidia-cuda")
            .arg("--sysroot=empty-sysroot")
            .output("kernel.ptx");
        cmd
    };

    compile().run();
    let ptx = fs::read_to_string("kernel.ptx").unwrap();
    assert!(ptx.contains(".visible .entry kernel("), "{ptx}");

    compile()
        .linker("nonexistent-custom-linker")
        .run_fail()
        .assert_stderr_contains("nonexistent-custom-linker");
}
