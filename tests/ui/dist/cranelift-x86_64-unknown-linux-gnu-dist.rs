// Ensure that Cranelift can be used to compile a simple program with `x86_64-unknown-linux-gnu`
// dist artifacts.

//@ only-dist
//@ only-nightly (cranelift is not stable yet)
//@ only-x86_64-unknown-linux-gnu
//@ compile-flags: -Z codegen-backend=cranelift
//@ run-pass

// The assembler input contains a Rust raw-string delimiter.
core::arch::global_asm!(r####"
    .pushsection .rodata
    .globl asm_bytes
    asm_bytes:
    .ascii "###"
    .popsection
"####);

unsafe extern "C" {
    static asm_bytes: [u8; 3];
}

fn main() {
    assert_eq!(unsafe { asm_bytes }, *b"###");
    println!("Hello world!");
}
