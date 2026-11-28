//! Machine-scope registration of the TIP (port of tsf/registration.cpp). HKLM in this process's
//! registry view (64-bit or WOW6432Node). Requires elevation. Paths are UTF-16 without terminator.
use std::fs::OpenOptions;
use std::io::{Read, Seek, SeekFrom};
use std::os::windows::fs::OpenOptionsExt;
use std::os::windows::ffi::OsStringExt;

use windows::core::{w, PCWSTR};
use windows::Win32::Foundation::ERROR_SUCCESS;
use windows::Win32::Storage::FileSystem::{GetFileAttributesW, FILE_SHARE_READ, INVALID_FILE_ATTRIBUTES};
use windows::Win32::System::Com::{CoCreateInstance, CoInitializeEx, CoUninitialize, CLSCTX_INPROC_SERVER, COINIT_APARTMENTTHREADED};
use windows::Win32::System::Registry::{
    RegCloseKey, RegCreateKeyExW, RegDeleteKeyW, RegDeleteTreeW, RegGetValueW, RegOpenKeyExW, RegSetValueExW, HKEY,
    HKEY_LOCAL_MACHINE, KEY_READ, KEY_WRITE, REG_OPTION_NON_VOLATILE, REG_SZ, RRF_RT_REG_SZ,
};
use windows::Win32::UI::Input::KeyboardAndMouse::{LoadKeyboardLayoutW, HKL, KLF_NOTELLSHELL};
use windows::Win32::UI::TextServices::{
    CLSID_TF_CategoryMgr, CLSID_TF_InputProcessorProfiles, ITfCategoryMgr, ITfInputProcessorProfileMgr, ITfInputProcessorProfiles,
    GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT, GUID_TFCAT_TIP_KEYBOARD,
};

use crate::win::{guid_string, until_nul, w as wide, wz, CLSID_TEXT_SERVICE, GUID_PROFILE, LANG_ID, PRODUCT_NAME};

// Exit / result codes shared by bgtv_register.exe and the installer.
pub const OK: i32 = 0;
pub const BAD_ARGS: i32 = 2;
pub const MODULE_MISSING: i32 = 10;
pub const MODULE_WRONG_BITNESS: i32 = 11;
pub const MODULE_NOT_OWNED: i32 = 12;
pub const COM_WRITE_FAILED: i32 = 20;
pub const PROFILE_FAILED: i32 = 21;
pub const CATEGORY_FAILED: i32 = 22;
pub const NOT_REGISTERED: i32 = 30;
pub const PATH_MISMATCH: i32 = 31;
pub const COM_INIT_FAILED: i32 = 40;

pub const IMAGE_FILE_MACHINE_I386: u16 = 0x014c;
pub const IMAGE_FILE_MACHINE_AMD64: u16 = 0x8664;
pub const IMAGE_FILE_MACHINE_ARM64: u16 = 0xAA64;

const CATEGORIES: [windows::core::GUID; 2] = [GUID_TFCAT_TIP_KEYBOARD, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT];

pub fn clsid_key() -> String {
    format!("Software\\Classes\\CLSID\\{}", guid_string(&CLSID_TEXT_SERVICE))
}

pub fn tip_key() -> String {
    format!("Software\\Microsoft\\CTF\\TIP\\{}", guid_string(&CLSID_TEXT_SERVICE))
}

struct ComInit(windows::core::HRESULT);

impl ComInit {
    fn new() -> Self {
        ComInit(unsafe { CoInitializeEx(None, COINIT_APARTMENTTHREADED) })
    }
}

impl Drop for ComInit {
    fn drop(&mut self) {
        if self.0.is_ok() {
            unsafe { CoUninitialize() };
        }
    }
}

fn with_nul(p: &[u16]) -> Vec<u16> {
    let mut v = p.to_vec();
    v.push(0);
    v
}

fn as_bytes(v: &[u16]) -> &[u8] {
    // SAFETY: plain u16 data viewed as bytes.
    unsafe { std::slice::from_raw_parts(v.as_ptr() as *const u8, v.len() * 2) }
}

fn file_exists(path: &[u16]) -> bool {
    let p = with_nul(path);
    unsafe { GetFileAttributesW(PCWSTR(p.as_ptr())) != INVALID_FILE_ATTRIBUTES }
}

/// IMAGE_FILE_MACHINE_* from a PE image stream, 0 if unreadable.
pub fn pe_machine_from<R: Read + Seek>(r: &mut R) -> u16 {
    let mut dos = [0u8; 64];
    if r.read_exact(&mut dos).is_err() || &dos[0..2] != b"MZ" {
        return 0;
    }
    let e_lfanew = i32::from_le_bytes([dos[60], dos[61], dos[62], dos[63]]);
    // SetFilePointer(FILE_BEGIN) with a negative offset fails and leaves the position unchanged.
    if e_lfanew >= 0 && r.seek(SeekFrom::Start(e_lfanew as u64)).is_err() {
        return 0;
    }
    let mut sig = [0u8; 4];
    if r.read_exact(&mut sig).is_err() || &sig != b"PE\0\0" {
        return 0;
    }
    let mut fh = [0u8; 20]; // IMAGE_FILE_HEADER; Machine is the first field
    match r.read(&mut fh) {
        Ok(n) if n >= 2 => u16::from_le_bytes([fh[0], fh[1]]),
        _ => 0,
    }
}

/// IMAGE_FILE_MACHINE_* of a PE file, 0 if unreadable.
pub fn pe_machine(path: &[u16]) -> u16 {
    let p = std::ffi::OsString::from_wide(path);
    match OpenOptions::new().read(true).share_mode(FILE_SHARE_READ.0).open(&p) {
        Ok(mut f) => pe_machine_from(&mut f),
        Err(_) => 0,
    }
}

pub fn this_process_machine() -> u16 {
    if cfg!(target_arch = "x86_64") {
        IMAGE_FILE_MACHINE_AMD64
    } else if cfg!(target_arch = "x86") {
        IMAGE_FILE_MACHINE_I386
    } else if cfg!(target_arch = "aarch64") {
        IMAGE_FILE_MACHINE_ARM64
    } else {
        0
    }
}

fn create_key(path: &str) -> Option<HKEY> {
    let p = wz(path);
    let mut key = HKEY::default();
    let r = unsafe {
        RegCreateKeyExW(HKEY_LOCAL_MACHINE, PCWSTR(p.as_ptr()), None, PCWSTR::null(), REG_OPTION_NON_VOLATILE, KEY_WRITE, None, &mut key, None)
    };
    (r == ERROR_SUCCESS).then_some(key)
}

/// Registers the COM class, the TSF language profile and the categories, then verifies.
pub fn register_all(module: &[u16]) -> i32 {
    if !file_exists(module) {
        return MODULE_MISSING;
    }
    if pe_machine(module) != this_process_machine() {
        return MODULE_WRONG_BITNESS;
    }
    let com = ComInit::new();
    if com.0.is_err() {
        return COM_INIT_FAILED;
    }

    // 1. COM class (this process's registry view: 64-bit or WOW6432Node).
    let Some(key) = create_key(&clsid_key()) else { return COM_WRITE_FAILED };
    let name = wz(PRODUCT_NAME);
    unsafe {
        let _ = RegSetValueExW(key, PCWSTR::null(), None, REG_SZ, Some(as_bytes(&name)));
        let _ = RegCloseKey(key);
    }
    let Some(key) = create_key(&format!("{}\\InprocServer32", clsid_key())) else { return COM_WRITE_FAILED };
    let module_z = with_nul(module);
    let tm = wz("Apartment");
    let (r1, r2) = unsafe {
        let r1 = RegSetValueExW(key, PCWSTR::null(), None, REG_SZ, Some(as_bytes(&module_z)));
        let r2 = RegSetValueExW(key, w!("ThreadingModel"), None, REG_SZ, Some(as_bytes(&tm)));
        let _ = RegCloseKey(key);
        (r1, r2)
    };
    if r1 != ERROR_SUCCESS || r2 != ERROR_SUCCESS {
        unregister_all();
        return COM_WRITE_FAILED;
    }

    // 2. TSF language profile.
    let mgr: ITfInputProcessorProfileMgr = match unsafe { CoCreateInstance(&CLSID_TF_InputProcessorProfiles, None, CLSCTX_INPROC_SERVER) } {
        Ok(m) => m,
        Err(_) => {
            unregister_all();
            return PROFILE_FAILED;
        }
    };
    let desc = wide(PRODUCT_NAME);
    // US layout under the TIP
    let us = unsafe { LoadKeyboardLayoutW(w!("00000409"), KLF_NOTELLSHELL) }.unwrap_or(HKL::default());
    let hr = unsafe { mgr.RegisterProfile(&CLSID_TEXT_SERVICE, LANG_ID, &GUID_PROFILE, &desc, module, 0, us, 0, true, 0) };
    drop(mgr);
    if hr.is_err() {
        unregister_all();
        return PROFILE_FAILED;
    }

    // 3. Categories: keyboard TIP + system tray input-mode support (GUID_LBI_INPUTMODE item).
    let cat: ITfCategoryMgr = match unsafe { CoCreateInstance(&CLSID_TF_CategoryMgr, None, CLSCTX_INPROC_SERVER) } {
        Ok(c) => c,
        Err(_) => {
            unregister_all();
            return CATEGORY_FAILED;
        }
    };
    for g in &CATEGORIES {
        if unsafe { cat.RegisterCategory(&CLSID_TEXT_SERVICE, g, &CLSID_TEXT_SERVICE) }.is_err() {
            drop(cat);
            unregister_all();
            return CATEGORY_FAILED;
        }
    }
    drop(cat);
    let r = verify(None);
    drop(com);
    r
}

pub fn unregister_all() -> i32 {
    let _com = ComInit::new();
    unsafe {
        if let Ok(cat) = CoCreateInstance::<_, ITfCategoryMgr>(&CLSID_TF_CategoryMgr, None, CLSCTX_INPROC_SERVER) {
            for g in &CATEGORIES {
                let _ = cat.UnregisterCategory(&CLSID_TEXT_SERVICE, g, &CLSID_TEXT_SERVICE);
            }
        }
        if let Ok(mgr) = CoCreateInstance::<_, ITfInputProcessorProfileMgr>(&CLSID_TF_InputProcessorProfiles, None, CLSCTX_INPROC_SERVER) {
            let _ = mgr.UnregisterProfile(&CLSID_TEXT_SERVICE, LANG_ID, &GUID_PROFILE, 0);
        }
        if let Ok(pp) = CoCreateInstance::<_, ITfInputProcessorProfiles>(&CLSID_TF_InputProcessorProfiles, None, CLSCTX_INPROC_SERVER) {
            // removes the TIP's whole CTF entry (profiles + categories)
            let _ = pp.Unregister(&CLSID_TEXT_SERVICE);
        }
        // Only our own CLSID keys are removed; other IMEs' registrations are never touched.
        let tip = wz(&tip_key());
        let _ = RegDeleteTreeW(HKEY_LOCAL_MACHINE, PCWSTR(tip.as_ptr()));
        let _ = RegDeleteKeyW(HKEY_LOCAL_MACHINE, PCWSTR(tip.as_ptr()));
        let clsid = wz(&clsid_key());
        let _ = RegDeleteTreeW(HKEY_LOCAL_MACHINE, PCWSTR(clsid.as_ptr()));
        let _ = RegDeleteKeyW(HKEY_LOCAL_MACHINE, PCWSTR(clsid.as_ptr()));
    }
    OK
}

/// Checks CLSID -> module path, file presence, PE bitness and TSF profile presence.
pub fn verify(registered_path: Option<&mut Vec<u16>>) -> i32 {
    let mut buf = [0u16; 520];
    let mut cb = std::mem::size_of_val(&buf) as u32;
    let inproc = wz(&format!("{}\\InprocServer32", clsid_key()));
    let r = unsafe {
        RegGetValueW(HKEY_LOCAL_MACHINE, PCWSTR(inproc.as_ptr()), PCWSTR::null(), RRF_RT_REG_SZ, None, Some(buf.as_mut_ptr() as *mut _), Some(&mut cb))
    };
    if r != ERROR_SUCCESS {
        return NOT_REGISTERED;
    }
    let path = until_nul(&buf).to_vec();
    if let Some(out) = registered_path {
        *out = path.clone();
    }
    if !file_exists(&path) {
        return MODULE_MISSING;
    }
    if pe_machine(&path) != this_process_machine() {
        return MODULE_WRONG_BITNESS;
    }
    let tip = wz(&tip_key());
    let mut k = HKEY::default();
    if unsafe { RegOpenKeyExW(HKEY_LOCAL_MACHINE, PCWSTR(tip.as_ptr()), None, KEY_READ, &mut k) } != ERROR_SUCCESS {
        return NOT_REGISTERED;
    }
    let _ = unsafe { RegCloseKey(k) };
    OK
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Cursor;

    fn pe(machine: u16, lfanew: u32) -> Vec<u8> {
        let mut v = vec![0u8; lfanew as usize + 24];
        v[0] = b'M';
        v[1] = b'Z';
        v[60..64].copy_from_slice(&lfanew.to_le_bytes());
        let o = lfanew as usize;
        v[o..o + 4].copy_from_slice(b"PE\0\0");
        v[o + 4..o + 6].copy_from_slice(&machine.to_le_bytes());
        v
    }

    #[test]
    fn pe_machine_parsing() {
        assert_eq!(pe_machine_from(&mut Cursor::new(pe(0x8664, 0x80))), 0x8664);
        assert_eq!(pe_machine_from(&mut Cursor::new(pe(0x014c, 0xF8))), 0x014c);
        let mut bad = pe(0x8664, 0x80);
        bad[0] = b'X';
        assert_eq!(pe_machine_from(&mut Cursor::new(bad)), 0);
        let mut bad = pe(0x8664, 0x80);
        bad[0x81] = b'X';
        assert_eq!(pe_machine_from(&mut Cursor::new(bad)), 0);
        assert_eq!(pe_machine_from(&mut Cursor::new(vec![b'M', b'Z'])), 0);
    }

    #[test]
    fn this_binary_matches_its_own_machine() {
        let exe = std::env::current_exe().unwrap();
        let w: Vec<u16> = exe.as_os_str().encode_wide_vec();
        assert_eq!(pe_machine(&w), this_process_machine());
        assert_ne!(this_process_machine(), 0);
        assert_eq!(pe_machine(&wide("Z:\\definitely\\missing.dll")), 0);
    }

    trait EncodeWideVec {
        fn encode_wide_vec(&self) -> Vec<u16>;
    }
    impl EncodeWideVec for std::ffi::OsStr {
        fn encode_wide_vec(&self) -> Vec<u16> {
            use std::os::windows::ffi::OsStrExt;
            self.encode_wide().collect()
        }
    }

    #[test]
    fn keys_and_codes() {
        assert_eq!(clsid_key(), "Software\\Classes\\CLSID\\{4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}");
        assert_eq!(tip_key(), "Software\\Microsoft\\CTF\\TIP\\{4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}");
        assert_eq!((OK, BAD_ARGS, MODULE_MISSING, MODULE_WRONG_BITNESS, MODULE_NOT_OWNED), (0, 2, 10, 11, 12));
        assert_eq!((COM_WRITE_FAILED, PROFILE_FAILED, CATEGORY_FAILED), (20, 21, 22));
        assert_eq!((NOT_REGISTERED, PATH_MISMATCH, COM_INIT_FAILED), (30, 31, 40));
        assert_eq!(GUID_TFCAT_TIP_KEYBOARD, windows::core::GUID::from_u128(0x34745c63_b2f0_4784_8b67_5e12c8701a31));
        assert_eq!(GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT, windows::core::GUID::from_u128(0x25504fb4_7bab_4bc1_9c69_cf81890f0ef5));
    }
}
