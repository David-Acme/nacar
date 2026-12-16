use std::env;
use std::path::PathBuf;

fn main() {
    println!("cargo:rerun-if-env-changed=NACAR_LIB_DIR");
    let directory = match env::var_os("NACAR_LIB_DIR") {
        Some(value) => PathBuf::from(value),
        None => panic!(
            "NACAR_LIB_DIR must name the directory that holds nacar_capi: libnacar.so, libnacar.dylib or nacar.lib"
        ),
    };
    let file = match env::var("CARGO_CFG_TARGET_OS").unwrap_or_default().as_str() {
        "windows" => "nacar.lib",
        "macos" => "libnacar.dylib",
        _ => "libnacar.so",
    };
    if !directory.join(file).is_file() {
        panic!(
            "{} is missing: NACAR_LIB_DIR must hold the nacar_capi link library, {file}",
            directory.display()
        );
    }
    println!("cargo:rustc-link-search=native={}", directory.display());
    println!("cargo:rustc-link-lib=dylib=nacar");
}
