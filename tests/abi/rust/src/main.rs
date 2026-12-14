mod bindings {
    #![allow(
        non_camel_case_types,
        non_upper_case_globals,
        non_snake_case,
        dead_code,
        unused_imports
    )]
    include!(concat!(env!("OUT_DIR"), "/bindings.rs"));
}

use bindings::{
    nacar_app, nacar_app_create, nacar_app_desc, nacar_app_destroy, nacar_app_id,
    nacar_result, nacar_str, nacar_version_get,
};
use std::env;
use std::mem;
use std::ptr;
use std::slice;
use std::str;

fn text(value: nacar_str) -> String {
    if value.size == 0 {
        return String::new();
    }
    let bytes = unsafe { slice::from_raw_parts(value.data as *const u8, value.size) };
    str::from_utf8(bytes)
        .expect("nacar returns UTF-8 text")
        .to_owned()
}

fn borrowed(value: &str) -> nacar_str {
    nacar_str {
        data: value.as_ptr() as *const _,
        size: value.len(),
    }
}

fn create(id: &str) -> (nacar_result, *mut nacar_app) {
    let desc = nacar_app_desc {
        struct_size: mem::size_of::<nacar_app_desc>() as u32,
        id: borrowed(id),
    };
    let mut app: *mut nacar_app = ptr::null_mut();
    let result = unsafe { nacar_app_create(&desc, &mut app) };
    (result, app)
}

fn main() {
    let expected = env::var("NACAR_EXPECTED_VERSION")
        .expect("NACAR_EXPECTED_VERSION is set by ctest");
    let version = unsafe { nacar_version_get() };
    let actual = format!("{}.{}.{}", version.major, version.minor, version.patch);
    assert_eq!(actual, expected, "library version differs from the CMake project version");

    let (created, app) = create("dev.nacar.hello");
    assert_eq!(created.ok, 1, "a valid id creates an app");
    assert!(!app.is_null(), "a successful create returns a handle");
    assert_eq!(text(unsafe { nacar_app_id(app) }), "dev.nacar.hello");
    unsafe { nacar_app_destroy(app) };

    let (rejected, handle) = create("");
    assert_eq!(rejected.ok, 0, "an empty id is rejected");
    assert!(handle.is_null(), "a rejected create leaves the handle null");
    assert_eq!(text(rejected.error_code), "abi.invalid-app-id");

    println!("nacar ABI check passed: version {actual}, app id round trip, invalid id rejected");
}
