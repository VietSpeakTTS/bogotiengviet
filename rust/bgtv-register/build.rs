// Build script of bgtv_register.exe: VERSIONINFO resource + requireAdministrator manifest,
// like the CMake target (LINK_FLAGS /MANIFESTUAC:"level='requireAdministrator' uiAccess='false'").
include!("../build_support/version_rc.rs");

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    let target_os = std::env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    let target_env = std::env::var("CARGO_CFG_TARGET_ENV").unwrap_or_default();
    if target_os != "windows" || target_env != "msvc" {
        return;
    }
    println!("cargo:rustc-link-arg-bins=/MANIFEST:EMBED");
    println!("cargo:rustc-link-arg-bins=/MANIFESTUAC:level='requireAdministrator' uiAccess='false'");
    if let Some(res) = compile_version_rc(
        &[
            ("BGTV_RC_FILENAME", "\"bgtv_register.exe\""),
            ("BGTV_RC_INTERNAL", "\"bgtv_register\""),
            ("BGTV_RC_COMMENTS", "\"TSF registration helper\""),
        ],
        "bgtv_register.res",
    ) {
        println!("cargo:rustc-link-arg-bins={}", res.display());
    }
}
