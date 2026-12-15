use std::env;
use std::path::PathBuf;

fn main() {
    let include_dir = PathBuf::from(
        env::var("NACAR_INCLUDE_DIR").expect("NACAR_INCLUDE_DIR is set by ctest"),
    );
    let library_dir = PathBuf::from(
        env::var("NACAR_LIBRARY_DIR").expect("NACAR_LIBRARY_DIR is set by ctest"),
    );
    let header = include_dir.join("nacar").join("nacar.h");
    println!("cargo:rerun-if-env-changed=NACAR_INCLUDE_DIR");
    println!("cargo:rerun-if-env-changed=NACAR_LIBRARY_DIR");
    println!("cargo:rerun-if-changed={}", header.display());

    let bindings = bindgen::Builder::default()
        .header(header.display().to_string())
        .allowlist_function("nacar_.*")
        .allowlist_type("nacar_.*")
        .generate()
        .expect("bindgen generates the nacar.h bindings");
    let out_dir = PathBuf::from(env::var("OUT_DIR").expect("OUT_DIR is set by cargo"));
    bindings
        .write_to_file(out_dir.join("bindings.rs"))
        .expect("bindings.rs is written to OUT_DIR");

    println!("cargo:rustc-link-search=native={}", library_dir.display());
    println!("cargo:rustc-link-lib=dylib=nacar");
    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("windows") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{}", library_dir.display());
    }
}
