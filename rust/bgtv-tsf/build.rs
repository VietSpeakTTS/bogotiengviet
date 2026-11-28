// Build script of bgtv_tsf.dll:
//  * exports exactly DllGetClassObject / DllCanUnloadNow / DllRegisterServer / DllUnregisterServer,
//    undecorated on x86 too, mirroring src/platform/windows/tsf/bgtv_tsf.def;
//  * links the VERSIONINFO resource (resources/version.rc) like the CMake target.
include!("../build_support/version_rc.rs");

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-changed=bgtv_tsf.def");
    let target_os = std::env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    let target_env = std::env::var("CARGO_CFG_TARGET_ENV").unwrap_or_default();
    if target_os != "windows" || target_env != "msvc" {
        return;
    }
    let manifest = std::path::PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").unwrap());
    // The .def is applied to the cdylib only; rustc's own export list contains the same four
    // functions, the .def adds the PRIVATE flag and pins the undecorated names on x86 (stdcall).
    println!("cargo:rustc-link-arg-cdylib=/DEF:{}", manifest.join("bgtv_tsf.def").display());
    if let Some(res) = compile_version_rc(
        &[
            ("BGTV_RC_FILENAME", "\"bgtv_tsf.dll\""),
            ("BGTV_RC_INTERNAL", "\"bgtv_tsf\""),
            ("BGTV_RC_COMMENTS", "\"TSF text service\""),
            ("BGTV_RC_DLL", "1"),
        ],
        "bgtv_tsf.res",
    ) {
        println!("cargo:rustc-link-arg-cdylib={}", res.display());
    }
}
