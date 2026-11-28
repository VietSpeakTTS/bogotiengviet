//! Shared Windows identifiers for the TIP, the registration helper and the broker EXE
//! (port of common/bgtv_win.h/.cpp + app_info.hpp). GUIDs were generated once on 2026-11-28 and
//! must never change between builds.
use std::fs::OpenOptions;
use std::io::Read;
use std::os::windows::fs::OpenOptionsExt;
use std::path::PathBuf;

use windows::core::GUID;
use windows::Win32::Storage::FileSystem::{FILE_ATTRIBUTE_NORMAL, FILE_SHARE_DELETE, FILE_SHARE_READ};
use windows::Win32::System::Com::CoTaskMemFree;
use windows::Win32::UI::Shell::{FOLDERID_LocalAppData, SHGetKnownFolderPath, KF_FLAG_DEFAULT};

/// {4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}
pub const CLSID_TEXT_SERVICE: GUID = GUID::from_u128(0x4581df4b_f78b_4bcb_a4fb_259c615e3e1c);
/// {191D0D6D-0FDC-467D-8EB1-2516901FE253}
pub const GUID_PROFILE: GUID = GUID::from_u128(0x191d0d6d_0fdc_467d_8eb1_2516901fe253);
/// {9830304A-3583-43A3-A780-A5F97B5DADE2} global compartment: vn | broker << 1 | generation << 2
pub const GUID_COMPARTMENT_STATE: GUID = GUID::from_u128(0x9830304a_3583_43a3_a780_a5f97b5dade2);
/// {8C5BA27D-2CC2-4B43-BA95-431A27814387}
pub const GUID_LANGBAR_ITEM: GUID = GUID::from_u128(0x8c5ba27d_2cc2_4b43_ba95_431a27814387);
/// {E1C9577F-9C98-4132-8D8A-7548B17363E4}
pub const GUID_DISPLAY_ATTRIBUTE: GUID = GUID::from_u128(0xe1c9577f_9c98_4132_8d8a_7548b17363e4);

/// MAKELANGID(LANG_VIETNAMESE, SUBLANG_VIETNAMESE_VIETNAM)
pub const LANG_ID: u16 = 0x042A;
/// Display name (TSF keyboard list, registry descriptions); APPINFO_PRODUCT_NAME in resources/app_info.h.
pub const PRODUCT_NAME: &str = "Én Key - Bộ gõ tiếng Việt";
pub const BROKER_MUTEX: &str = "Local\\BoGoTiengViet.Broker.v1";
pub const BROKER_WINDOW_CLASS: &str = "BoGoTiengViet.Broker.v1";
/// 'BGTV' in dwExtraInfo of our own SendInput.
pub const INJECTED_MARKER: usize = 0x4247_5456;

/// WM_COPYDATA payload kinds sent from adapters to the broker window (`IpcKind`).
pub const IPC_KIND_SPEECH_COMMIT: usize = 0x4247_0001;
pub const IPC_KIND_TOGGLE_REQUEST: usize = 0x4247_0002;
pub const MAX_IPC_CHARS: usize = 4096;

/// Byte-identical to the C++ `IpcHeader` (24 bytes on x86 and x64).
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct IpcHeader {
    /// 'BGTV'
    pub magic: u32,
    pub version: u32,
    pub kind: u32,
    /// UTF-16 code units following the header
    pub length_chars: u32,
    pub commit_id: u64,
}

impl Default for IpcHeader {
    fn default() -> Self {
        Self { magic: 0x5654_4742, version: 1, kind: 0, length_chars: 0, commit_id: 0 }
    }
}

impl IpcHeader {
    pub fn to_bytes(&self) -> [u8; 24] {
        let mut b = [0u8; 24];
        b[0..4].copy_from_slice(&self.magic.to_le_bytes());
        b[4..8].copy_from_slice(&self.version.to_le_bytes());
        b[8..12].copy_from_slice(&self.kind.to_le_bytes());
        b[12..16].copy_from_slice(&self.length_chars.to_le_bytes());
        b[16..24].copy_from_slice(&self.commit_id.to_le_bytes());
        b
    }
}

/// NUL-terminated UTF-16.
pub fn wz(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(std::iter::once(0)).collect()
}

/// UTF-16 without terminator.
pub fn w(s: &str) -> Vec<u16> {
    s.encode_utf16().collect()
}

/// Text before the first NUL.
pub fn until_nul(buf: &[u16]) -> &[u16] {
    let n = buf.iter().position(|&c| c == 0).unwrap_or(buf.len());
    &buf[..n]
}

/// `%LOCALAPPDATA%\BoGoTiengViet\<sub>`; None when the known folder is unavailable.
pub fn user_data_dir(sub: Option<&str>) -> Option<PathBuf> {
    let base = unsafe {
        match SHGetKnownFolderPath(&FOLDERID_LocalAppData, KF_FLAG_DEFAULT, None) {
            Ok(p) if !p.is_null() => {
                let s = String::from_utf16_lossy(p.as_wide());
                CoTaskMemFree(Some(p.0 as *const _));
                s
            }
            _ => String::new(),
        }
    };
    if base.is_empty() {
        return None;
    }
    let mut out = base;
    out.push_str("\\BoGoTiengViet");
    if let Some(sub) = sub {
        out.push('\\');
        out.push_str(sub);
    }
    Some(PathBuf::from(out))
}

/// `...\runtime\snapshot.json`
pub fn snapshot_path() -> Option<PathBuf> {
    user_data_dir(Some("runtime")).map(|mut p| {
        p.push("snapshot.json");
        p
    })
}

/// "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}" exactly like StringFromGUID2.
pub fn guid_string(g: &GUID) -> String {
    format!(
        "{{{:08X}-{:04X}-{:04X}-{:02X}{:02X}-{:02X}{:02X}{:02X}{:02X}{:02X}{:02X}}}",
        g.data1, g.data2, g.data3, g.data4[0], g.data4[1], g.data4[2], g.data4[3], g.data4[4], g.data4[5], g.data4[6], g.data4[7]
    )
}

/// Whole file (shared read/delete), rejected when larger than `max_bytes`.
pub fn read_file_utf8(path: &std::path::Path, max_bytes: u64) -> Option<Vec<u8>> {
    let mut f = OpenOptions::new()
        .read(true)
        .share_mode((FILE_SHARE_READ | FILE_SHARE_DELETE).0)
        .attributes(FILE_ATTRIBUTE_NORMAL.0)
        .open(path)
        .ok()?;
    let len = f.metadata().ok()?.len();
    if len > max_bytes {
        return None;
    }
    let mut out = vec![0u8; len as usize];
    f.read_exact(&mut out).ok()?;
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn guids_are_byte_identical() {
        assert_eq!(guid_string(&CLSID_TEXT_SERVICE), "{4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}");
        assert_eq!(guid_string(&GUID_PROFILE), "{191D0D6D-0FDC-467D-8EB1-2516901FE253}");
        assert_eq!(guid_string(&GUID_COMPARTMENT_STATE), "{9830304A-3583-43A3-A780-A5F97B5DADE2}");
        assert_eq!(guid_string(&GUID_LANGBAR_ITEM), "{8C5BA27D-2CC2-4B43-BA95-431A27814387}");
        assert_eq!(guid_string(&GUID_DISPLAY_ATTRIBUTE), "{E1C9577F-9C98-4132-8D8A-7548B17363E4}");
        // Field layout as in the C++ initialisers.
        assert_eq!(CLSID_TEXT_SERVICE.data1, 0x4581df4b);
        assert_eq!(CLSID_TEXT_SERVICE.data2, 0xf78b);
        assert_eq!(CLSID_TEXT_SERVICE.data3, 0x4bcb);
        assert_eq!(CLSID_TEXT_SERVICE.data4, [0xa4, 0xfb, 0x25, 0x9c, 0x61, 0x5e, 0x3e, 0x1c]);
        assert_eq!(GUID_COMPARTMENT_STATE.data4, [0xa7, 0x80, 0xa5, 0xf9, 0x7b, 0x5d, 0xad, 0xe2]);
    }

    #[test]
    fn ipc_header_matches_cpp_layout() {
        assert_eq!(std::mem::size_of::<IpcHeader>(), 24);
        assert_eq!(std::mem::offset_of!(IpcHeader, magic), 0);
        assert_eq!(std::mem::offset_of!(IpcHeader, version), 4);
        assert_eq!(std::mem::offset_of!(IpcHeader, kind), 8);
        assert_eq!(std::mem::offset_of!(IpcHeader, length_chars), 12);
        assert_eq!(std::mem::offset_of!(IpcHeader, commit_id), 16);
        let h = IpcHeader { kind: IPC_KIND_SPEECH_COMMIT as u32, length_chars: 3, commit_id: 0x0102_0304_0506_0708, ..Default::default() };
        let b = h.to_bytes();
        assert_eq!(&b[0..4], b"BGTV");
        assert_eq!(&b[4..8], &[1, 0, 0, 0]);
        assert_eq!(&b[8..12], &[0x01, 0x00, 0x47, 0x42]);
        assert_eq!(&b[12..16], &[3, 0, 0, 0]);
        assert_eq!(&b[16..24], &[8, 7, 6, 5, 4, 3, 2, 1]);
        // to_bytes is the in-memory representation.
        let raw: [u8; 24] = unsafe { std::mem::transmute(h) };
        assert_eq!(raw, b);
    }

    #[test]
    fn constants() {
        assert_eq!(INJECTED_MARKER, 0x42475456);
        assert_eq!(LANG_ID, 0x042A);
        assert_eq!(PRODUCT_NAME.encode_utf16().count(), 25);
        assert_eq!(MAX_IPC_CHARS, 4096);
        assert_eq!(IPC_KIND_TOGGLE_REQUEST, 0x42470002);
    }
}
