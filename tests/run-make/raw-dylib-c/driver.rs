extern crate raw_dylib_test;

// Import a different symbol from the same DLL as the rlib. GNU ld can
// leave an import address missing if it sees two short import libraries.
#[link(name = "extern_1", kind = "raw-dylib")]
extern "C" {
    fn read_extern_variable() -> i32;
}

fn main() {
    raw_dylib_test::library_function();
    assert_eq!(unsafe { read_extern_variable() }, -42);
}
