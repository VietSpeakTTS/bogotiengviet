//! Key classification (port of TextService::classify / is_modifier). The Win32-free parts are
//! split out so they can be unit tested without a keyboard or a live TSF.
use std::sync::OnceLock;

use windows::core::w;
use windows::Win32::UI::Input::KeyboardAndMouse::{
    GetKeyState, GetKeyboardLayout, GetKeyboardState, LoadKeyboardLayoutW, ToUnicodeEx, HKL, KLF_NOTELLSHELL,
};

pub const VK_BACK: u32 = 0x08;
pub const VK_TAB: u32 = 0x09;
pub const VK_RETURN: u32 = 0x0D;
pub const VK_SHIFT: u32 = 0x10;
pub const VK_CONTROL: u32 = 0x11;
pub const VK_MENU: u32 = 0x12;
pub const VK_CAPITAL: u32 = 0x14;
pub const VK_ESCAPE: u32 = 0x1B;
pub const VK_SPACE: u32 = 0x20;
pub const VK_PRIOR: u32 = 0x21;
pub const VK_NEXT: u32 = 0x22;
pub const VK_END: u32 = 0x23;
pub const VK_HOME: u32 = 0x24;
pub const VK_LEFT: u32 = 0x25;
pub const VK_UP: u32 = 0x26;
pub const VK_RIGHT: u32 = 0x27;
pub const VK_DOWN: u32 = 0x28;
pub const VK_INSERT: u32 = 0x2D;
pub const VK_DELETE: u32 = 0x2E;
pub const VK_LWIN: u32 = 0x5B;
pub const VK_RWIN: u32 = 0x5C;
pub const VK_APPS: u32 = 0x5D;
pub const VK_F1: u32 = 0x70;
pub const VK_F24: u32 = 0x87;
pub const VK_NUMLOCK: u32 = 0x90;
pub const VK_SCROLL: u32 = 0x91;
pub const VK_LSHIFT: u32 = 0xA0;
pub const VK_RSHIFT: u32 = 0xA1;
pub const VK_LCONTROL: u32 = 0xA2;
pub const VK_RCONTROL: u32 = 0xA3;
pub const VK_LMENU: u32 = 0xA4;
pub const VK_RMENU: u32 = 0xA5;

/// PRIMARYLANGID(LANG_VIETNAMESE)
pub const LANG_VIETNAMESE: u16 = 0x2A;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum KeyClass {
    #[default]
    Ignore,
    Text,
    Backspace,
    Space,
    Enter,
    Tab,
    Foreign,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct KeyInfo {
    pub cls: KeyClass,
    pub ch: char,
}

impl Default for KeyInfo {
    fn default() -> Self {
        Self { cls: KeyClass::Ignore, ch: '\0' }
    }
}

impl KeyInfo {
    fn of(cls: KeyClass) -> Self {
        Self { cls, ch: '\0' }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Mods {
    pub ctrl: bool,
    pub alt: bool,
    pub win: bool,
}

pub fn is_modifier(vk: u32) -> bool {
    matches!(
        vk,
        VK_SHIFT
            | VK_CONTROL
            | VK_MENU
            | VK_LSHIFT
            | VK_RSHIFT
            | VK_LCONTROL
            | VK_RCONTROL
            | VK_LMENU
            | VK_RMENU
            | VK_LWIN
            | VK_RWIN
            | VK_CAPITAL
            | VK_NUMLOCK
            | VK_SCROLL
            | VK_APPS
    )
}

pub fn is_ctrl_vk(vk: u32) -> bool {
    vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL
}
pub fn is_shift_vk(vk: u32) -> bool {
    vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT
}
pub fn is_alt_vk(vk: u32) -> bool {
    vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU
}

/// Keys whose class is decided before translation (`None`: translate with ToUnicodeEx).
pub fn classify_fixed(vk: u32, m: Mods) -> Option<KeyInfo> {
    if is_modifier(vk) {
        return Some(KeyInfo::default());
    }
    let any = m.ctrl || m.alt || m.win;
    let cls = match vk {
        VK_BACK => {
            if m.ctrl || m.alt {
                KeyClass::Foreign
            } else {
                KeyClass::Backspace
            }
        }
        VK_RETURN => {
            if any {
                KeyClass::Foreign
            } else {
                KeyClass::Enter
            }
        }
        VK_TAB => {
            if any {
                KeyClass::Foreign
            } else {
                KeyClass::Tab
            }
        }
        VK_SPACE => {
            if any {
                KeyClass::Foreign
            } else {
                KeyClass::Space
            }
        }
        VK_LEFT | VK_RIGHT | VK_UP | VK_DOWN | VK_HOME | VK_END | VK_PRIOR | VK_NEXT | VK_DELETE | VK_INSERT | VK_ESCAPE => {
            KeyClass::Foreign
        }
        _ if (VK_F1..=VK_F24).contains(&vk) => KeyClass::Foreign,
        _ => return None,
    };
    Some(KeyInfo::of(cls))
}

/// Class of a key from its ToUnicodeEx result (`n` = return value, `buf` = output buffer).
pub fn classify_translated(m: Mods, n: i32, buf: &[u16]) -> KeyInfo {
    let altgr = m.ctrl && m.alt && n == 1;
    if (m.ctrl || m.alt || m.win) && !altgr {
        return KeyInfo::of(KeyClass::Foreign);
    }
    if n == 1 {
        let c = buf[0];
        if c >= 0x20 && c != 0x7F && !(0xD800..=0xDFFF).contains(&c) {
            if let Some(ch) = char::from_u32(c as u32) {
                return KeyInfo { cls: KeyClass::Text, ch };
            }
        }
    }
    KeyInfo::default()
}

/// True when the low word of an HKL is a Vietnamese language id.
pub fn hkl_is_vietnamese(hkl: usize) -> bool {
    ((hkl & 0xFFFF) as u16 & 0x3FF) == LANG_VIETNAMESE
}

pub fn down(vk: u32) -> bool {
    (unsafe { GetKeyState(vk as i32) } as u16 & 0x8000) != 0
}

pub fn current_mods() -> Mods {
    Mods { ctrl: down(VK_CONTROL), alt: down(VK_MENU), win: down(VK_LWIN) || down(VK_RWIN) }
}

/// True when Windows paired our TIP with the "Vietnamese" keyboard layout (number row = ă â ê ô…).
pub fn vietnamese_layout() -> bool {
    hkl_is_vietnamese(unsafe { GetKeyboardLayout(0) }.0 as usize)
}

fn us_layout() -> Option<HKL> {
    // Function-static in the C++ (`static HKL us = LoadKeyboardLayoutW(...)`): loaded once.
    static US: OnceLock<usize> = OnceLock::new();
    let v = *US.get_or_init(|| unsafe { LoadKeyboardLayoutW(w!("00000409"), KLF_NOTELLSHELL) }.map(|h| h.0 as usize).unwrap_or(0));
    (v != 0).then_some(HKL(v as *mut _))
}

/// Full classification with the live keyboard state (TextService::classify).
pub fn classify(vk: usize, lp: isize) -> KeyInfo {
    let vk = vk as u32;
    if is_modifier(vk) {
        return KeyInfo::default();
    }
    let m = current_mods();
    if let Some(k) = classify_fixed(vk, m) {
        return k;
    }
    let mut ks = [0u8; 256];
    if unsafe { GetKeyboardState(&mut ks) }.is_err() {
        return KeyInfo::default();
    }
    let mut buf = [0u16; 8];
    let scan = ((lp as usize as u32) >> 16) & 0xFF;
    // Windows pairs a vi-VN TIP with the "Vietnamese" layout whose number row yields ă â ê ô,
    // combining marks and đ. Telex/VNI are defined on the physical US keys, so translate with
    // the US layout whenever the active layout is Vietnamese; other layouts are respected.
    let mut hkl = unsafe { GetKeyboardLayout(0) };
    if hkl_is_vietnamese(hkl.0 as usize) {
        if let Some(us) = us_layout() {
            hkl = us;
        }
    }
    let n = unsafe { ToUnicodeEx(vk, scan, &ks, &mut buf, 0x4 /* don't change kbd state */, Some(hkl)) };
    classify_translated(m, n, &buf)
}

#[cfg(test)]
mod tests {
    use super::*;

    const NONE: Mods = Mods { ctrl: false, alt: false, win: false };
    const CTRL: Mods = Mods { ctrl: true, alt: false, win: false };
    const ALT: Mods = Mods { ctrl: false, alt: true, win: false };
    const WIN: Mods = Mods { ctrl: false, alt: false, win: true };
    const ALTGR: Mods = Mods { ctrl: true, alt: true, win: false };

    #[test]
    fn modifiers_are_ignored() {
        for vk in [VK_SHIFT, VK_CONTROL, VK_MENU, VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LWIN, VK_RWIN, VK_CAPITAL, VK_NUMLOCK, VK_SCROLL, VK_APPS] {
            assert!(is_modifier(vk));
            assert_eq!(classify_fixed(vk, CTRL), Some(KeyInfo::default()));
        }
        assert!(!is_modifier('A' as u32));
        assert!(!is_modifier(VK_SPACE));
    }

    #[test]
    fn fixed_keys() {
        assert_eq!(classify_fixed(VK_BACK, NONE).unwrap().cls, KeyClass::Backspace);
        assert_eq!(classify_fixed(VK_BACK, WIN).unwrap().cls, KeyClass::Backspace); // Win does not affect Backspace
        assert_eq!(classify_fixed(VK_BACK, CTRL).unwrap().cls, KeyClass::Foreign);
        assert_eq!(classify_fixed(VK_BACK, ALT).unwrap().cls, KeyClass::Foreign);
        assert_eq!(classify_fixed(VK_RETURN, NONE).unwrap().cls, KeyClass::Enter);
        assert_eq!(classify_fixed(VK_RETURN, WIN).unwrap().cls, KeyClass::Foreign);
        assert_eq!(classify_fixed(VK_TAB, NONE).unwrap().cls, KeyClass::Tab);
        assert_eq!(classify_fixed(VK_TAB, ALT).unwrap().cls, KeyClass::Foreign);
        assert_eq!(classify_fixed(VK_SPACE, NONE).unwrap().cls, KeyClass::Space);
        assert_eq!(classify_fixed(VK_SPACE, CTRL).unwrap().cls, KeyClass::Foreign);
        for vk in [VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_DELETE, VK_INSERT, VK_ESCAPE] {
            assert_eq!(classify_fixed(vk, NONE).unwrap().cls, KeyClass::Foreign);
        }
        for vk in VK_F1..=VK_F24 {
            assert_eq!(classify_fixed(vk, NONE).unwrap().cls, KeyClass::Foreign);
        }
        assert_eq!(classify_fixed('A' as u32, NONE), None);
        assert_eq!(classify_fixed(0xBA, CTRL), None); // OEM keys go through translation
    }

    #[test]
    fn translated_keys() {
        assert_eq!(classify_translated(NONE, 1, &['a' as u16]), KeyInfo { cls: KeyClass::Text, ch: 'a' });
        assert_eq!(classify_translated(NONE, 1, &['@' as u16]).ch, '@');
        // AltGr (Ctrl+Alt producing one character) is text.
        assert_eq!(classify_translated(ALTGR, 1, &[0x20AC]), KeyInfo { cls: KeyClass::Text, ch: '€' });
        // Ctrl+key / Alt+key / Win+key are shortcuts.
        assert_eq!(classify_translated(CTRL, 1, &['c' as u16]).cls, KeyClass::Foreign);
        assert_eq!(classify_translated(ALT, 1, &['z' as u16]).cls, KeyClass::Foreign);
        assert_eq!(classify_translated(WIN, 1, &['e' as u16]).cls, KeyClass::Foreign);
        assert_eq!(classify_translated(ALTGR, 0, &[0]).cls, KeyClass::Foreign);
        // Control characters, DEL, surrogates, dead keys and multi-char results are ignored.
        assert_eq!(classify_translated(NONE, 1, &[0x1B]).cls, KeyClass::Ignore);
        assert_eq!(classify_translated(NONE, 1, &[0x7F]).cls, KeyClass::Ignore);
        assert_eq!(classify_translated(NONE, 1, &[0xD83D]).cls, KeyClass::Ignore);
        assert_eq!(classify_translated(NONE, -1, &['`' as u16]).cls, KeyClass::Ignore);
        assert_eq!(classify_translated(NONE, 2, &['a' as u16, 'b' as u16]).cls, KeyClass::Ignore);
        assert_eq!(classify_translated(NONE, 0, &[0]).cls, KeyClass::Ignore);
    }

    #[test]
    fn vietnamese_hkl() {
        assert!(hkl_is_vietnamese(0x042A_042A));
        assert!(hkl_is_vietnamese(0xF0C0_042A));
        assert!(!hkl_is_vietnamese(0x0409_0409));
        assert!(!hkl_is_vietnamese(0x042A_0409));
    }

    #[test]
    fn vk_groups() {
        assert!(is_ctrl_vk(VK_LCONTROL) && is_ctrl_vk(VK_RCONTROL) && is_ctrl_vk(VK_CONTROL));
        assert!(is_shift_vk(VK_LSHIFT) && is_shift_vk(VK_RSHIFT) && is_shift_vk(VK_SHIFT));
        assert!(is_alt_vk(VK_LMENU) && is_alt_vk(VK_RMENU) && is_alt_vk(VK_MENU));
        assert!(!is_alt_vk(VK_SHIFT));
    }
}
