#![allow(internal_features)]
#![feature(abi_gpu_kernel, lang_items, no_core)]
#![no_core]

#[lang = "pointee_sized"]
trait PointeeSized {}

#[lang = "meta_sized"]
trait MetaSized: PointeeSized {}

#[lang = "sized"]
trait Sized: MetaSized {}

#[no_mangle]
pub extern "gpu-kernel" fn kernel() {}
