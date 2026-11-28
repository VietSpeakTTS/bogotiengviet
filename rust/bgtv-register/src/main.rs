//! bgtv_register.exe — registers/unregisters/verifies the product's own TIP for this bitness
//! (port of src/platform/windows/register/main.cpp).
//!   bgtv_register --register   --scope machine --module <absolute path to bgtv_tsf.dll>
//!   bgtv_register --unregister --scope machine
//!   bgtv_register --verify     --scope machine
//! Output: step names and numeric codes only. Only accepts a module that lives in the helper's
//! own directory (the install directory), so it cannot be used as a generic elevated DLL loader.
use std::io::Write;
use std::os::windows::ffi::OsStrExt;

use bgtv_tsf::registration as reg;
use windows::core::PCWSTR;
use windows::Win32::Globalization::{CompareStringOrdinal, CSTR_EQUAL};
use windows::Win32::Storage::FileSystem::GetFullPathNameW;
use windows::Win32::System::LibraryLoader::GetModuleFileNameW;

fn find_last_sep(p: &[u16]) -> Option<usize> {
    p.iter().rposition(|&c| c == b'\\' as u16 || c == b'/' as u16)
}

fn dir_of(p: &[u16]) -> Vec<u16> {
    match find_last_sep(p) {
        Some(i) => p[..i].to_vec(),
        None => Vec::new(),
    }
}

fn full(p: &[u16]) -> Vec<u16> {
    let mut z = p.to_vec();
    z.push(0);
    let mut buf = [0u16; 520];
    let n = unsafe { GetFullPathNameW(PCWSTR(z.as_ptr()), Some(&mut buf), None) };
    if n != 0 {
        bgtv_tsf::win::until_nul(&buf).to_vec()
    } else {
        p.to_vec()
    }
}

fn ieq(a: &[u16], b: &[u16]) -> bool {
    unsafe { CompareStringOrdinal(a, b, true) == CSTR_EQUAL }
}

fn out(s: &str) {
    let mut o = std::io::stdout().lock();
    let _ = o.write_all(s.as_bytes());
    let _ = o.flush();
}

fn run() -> i32 {
    let args: Vec<Vec<u16>> = std::env::args_os().skip(1).map(|a| a.encode_wide().collect()).collect();
    let w = bgtv_tsf::win::w;
    let (mut action, mut scope, mut module) = (Vec::new(), w("machine"), Vec::new());
    let mut i = 0;
    while i < args.len() {
        let a = &args[i];
        if *a == w("--register") || *a == w("--unregister") || *a == w("--verify") {
            action = a.clone();
        } else if *a == w("--scope") && i + 1 < args.len() {
            i += 1;
            scope = args[i].clone();
        } else if *a == w("--module") && i + 1 < args.len() {
            i += 1;
            module = args[i].clone();
        } else {
            out("bad argument\n");
            return reg::BAD_ARGS;
        }
        i += 1;
    }
    if action.is_empty() || scope != w("machine") {
        out("usage: bgtv_register --register|--unregister|--verify --scope machine [--module path]\n");
        return reg::BAD_ARGS;
    }
    let code;
    if action == w("--register") {
        if module.is_empty() {
            return reg::BAD_ARGS;
        }
        let mut selfp = [0u16; 520];
        let n = unsafe { GetModuleFileNameW(None, &mut selfp) } as usize;
        let selfp = &selfp[..n.min(selfp.len())];
        let m = full(&module);
        let name = match find_last_sep(&m) {
            Some(i) => m[i + 1..].to_vec(),
            None => m.clone(),
        };
        if !ieq(&dir_of(&m), &dir_of(selfp)) || !ieq(&name, &w("bgtv_tsf.dll")) {
            out(&format!("step=validate code={}\n", reg::MODULE_NOT_OWNED));
            return reg::MODULE_NOT_OWNED;
        }
        code = reg::register_all(&m);
        out(&format!("step=register code={code}\n"));
    } else if action == w("--unregister") {
        code = reg::unregister_all();
        out(&format!("step=unregister code={code}\n"));
    } else {
        code = reg::verify(None);
        out(&format!("step=verify code={code}\n"));
    }
    code
}

fn main() {
    std::process::exit(run());
}
