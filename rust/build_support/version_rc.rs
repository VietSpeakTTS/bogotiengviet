// Shared by the build scripts of bgtv-tsf and bgtv-register (include!d): compiles the product's
// VERSIONINFO (resources/version.rc, identity from resources/app_info.h) with the Windows SDK's
// rc.exe, exactly like the CMake build does for the C++ binaries. Returns the .res path.
#[allow(dead_code)]
fn compile_version_rc(defines: &[(&str, &str)], res_name: &str) -> Option<std::path::PathBuf> {
    use std::path::{Path, PathBuf};
    let manifest = PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").ok()?);
    let resources = manifest.join("..").join("..").join("resources");
    let rc_file = resources.join("version.rc");
    println!("cargo:rerun-if-changed={}", rc_file.display());
    println!("cargo:rerun-if-changed={}", resources.join("app_info.h").display());
    println!("cargo:rerun-if-env-changed=BGTV_RC_EXE");
    if !rc_file.exists() {
        return None;
    }
    // Locate rc.exe and the SDK include directories (newest installed Windows 10/11 SDK).
    let kits = Path::new(r"C:\Program Files (x86)\Windows Kits\10");
    let mut versions: Vec<String> = std::fs::read_dir(kits.join("Include"))
        .ok()?
        .filter_map(|e| e.ok())
        .filter_map(|e| e.file_name().into_string().ok())
        .filter(|n| n.starts_with("10."))
        .collect();
    versions.sort_by_key(|v| v.split('.').map(|p| p.parse::<u32>().unwrap_or(0)).collect::<Vec<_>>());
    let ver = versions.pop()?;
    let rc_exe = match std::env::var("BGTV_RC_EXE") {
        Ok(p) => PathBuf::from(p),
        Err(_) => {
            let host = if cfg!(target_arch = "x86") { "x86" } else { "x64" };
            let p = kits.join("bin").join(&ver).join(host).join("rc.exe");
            if p.exists() {
                p
            } else {
                kits.join("bin").join(host).join("rc.exe")
            }
        }
    };
    let inc = kits.join("Include").join(&ver);
    let out = PathBuf::from(std::env::var("OUT_DIR").ok()?).join(res_name);
    let mut cmd = std::process::Command::new(&rc_exe);
    cmd.arg("/nologo");
    for (k, v) in defines {
        cmd.arg(format!("/d{k}={v}"));
    }
    cmd.arg("/I").arg(&resources);
    cmd.arg("/I").arg(inc.join("um"));
    cmd.arg("/I").arg(inc.join("shared"));
    cmd.arg("/fo").arg(&out);
    cmd.arg(&rc_file);
    match cmd.status() {
        Ok(s) if s.success() => Some(out),
        _ => panic!("rc.exe failed to compile {} (set BGTV_RC_EXE to override {})", rc_file.display(), rc_exe.display()),
    }
}
