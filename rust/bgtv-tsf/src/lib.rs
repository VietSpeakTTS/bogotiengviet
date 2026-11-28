//! bgtv_tsf.dll: the Windows TSF text input processor of the Vietnamese IME, a 1:1 Rust port of
//! src/platform/windows/tsf (+ common/bgtv_win, common/teacher_painter). COM entry points only;
//! registration never runs from DllMain.

#[macro_use]
pub mod debug;
pub mod edit_session;
pub mod ipc;
pub mod keys;
pub mod langbar;
pub mod overlay;
pub mod painter;
pub mod registration;
pub mod text_service;
pub mod win;

use std::ffi::c_void;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::atomic::{AtomicI32, Ordering};

use windows::core::{implement, ComObject, IUnknown, Interface, Ref, Result, BOOL, GUID, HRESULT};
use windows::Win32::Foundation::{CLASS_E_CLASSNOTAVAILABLE, CLASS_E_NOAGGREGATION, E_INVALIDARG, E_UNEXPECTED, HMODULE, S_FALSE, S_OK};
use windows::Win32::System::Com::{IClassFactory, IClassFactory_Impl};
use windows::Win32::System::LibraryLoader::{
    GetModuleFileNameW, GetModuleHandleExW, GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
};

use crate::text_service::TextService;
use crate::win::CLSID_TEXT_SERVICE;

/// SELFREG_E_CLASS
const SELFREG_E_CLASS: HRESULT = HRESULT(0x8004_0201u32 as i32);

/// Live text services + class factory references + LockServer count (`g_dll_refs`).
pub static DLL_REFS: AtomicI32 = AtomicI32::new(0);

pub(crate) fn dll_ref() {
    DLL_REFS.fetch_add(1, Ordering::SeqCst);
}
pub(crate) fn dll_unref() {
    DLL_REFS.fetch_sub(1, Ordering::SeqCst);
}

/// HMODULE of this DLL (`g_module`); resolved from a code address instead of DllMain.
pub fn module_handle() -> HMODULE {
    static ANCHOR: u8 = 0;
    let mut h = HMODULE::default();
    unsafe {
        let _ = GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            windows::core::PCWSTR(&ANCHOR as *const u8 as *const u16),
            &mut h,
        );
    }
    h
}

/// No panic may cross the FFI boundary: run `f`, mapping a panic to E_UNEXPECTED.
pub(crate) fn guard_hr(f: impl FnOnce() -> HRESULT) -> HRESULT {
    catch_unwind(AssertUnwindSafe(f)).unwrap_or_else(|_| {
        dlog!("guard_hr: panic caught -> E_UNEXPECTED");
        E_UNEXPECTED
    })
}
pub(crate) fn guard<T>(default: T, f: impl FnOnce() -> T) -> T {
    catch_unwind(AssertUnwindSafe(f)).unwrap_or_else(|_| {
        dlog!("guard: panic caught -> default");
        default
    })
}
pub(crate) fn guard_unit(f: impl FnOnce()) {
    if catch_unwind(AssertUnwindSafe(f)).is_err() {
        dlog!("guard_unit: panic caught");
    }
}
pub(crate) fn guard_result<T>(f: impl FnOnce() -> Result<T>) -> Result<T> {
    catch_unwind(AssertUnwindSafe(f)).unwrap_or_else(|_| {
        dlog!("guard_result: panic caught -> E_UNEXPECTED");
        Err(E_UNEXPECTED.into())
    })
}

// Agile = false: apartment-threaded like the C++ object (no IAgileObject / free-threaded IMarshal).
#[implement(IClassFactory, Agile = false)]
struct ClassFactory;

impl ClassFactory {
    fn new() -> Self {
        dll_ref();
        ClassFactory
    }
}

impl Drop for ClassFactory {
    fn drop(&mut self) {
        dll_unref();
    }
}

impl IClassFactory_Impl for ClassFactory_Impl {
    fn CreateInstance(&self, outer: Ref<IUnknown>, riid: *const GUID, ppv: *mut *mut c_void) -> Result<()> {
        guard_result(|| {
            if ppv.is_null() {
                return Err(E_INVALIDARG.into());
            }
            unsafe { *ppv = std::ptr::null_mut() };
            if !outer.is_null() {
                return Err(CLASS_E_NOAGGREGATION.into());
            }
            let ts: IUnknown = ComObject::new(TextService::new()).into_interface();
            unsafe { ts.query(riid, ppv) }.ok()
        })
    }
    fn LockServer(&self, lock: BOOL) -> Result<()> {
        if lock.as_bool() {
            dll_ref();
        } else {
            dll_unref();
        }
        Ok(())
    }
}

/// # Safety
/// COM entry point: pointers come from the COM runtime.
#[no_mangle]
pub unsafe extern "system" fn DllGetClassObject(clsid: *const GUID, riid: *const GUID, ppv: *mut *mut c_void) -> HRESULT {
    guard_hr(|| unsafe {
        if ppv.is_null() {
            return E_INVALIDARG;
        }
        *ppv = std::ptr::null_mut();
        if clsid.is_null() || *clsid != CLSID_TEXT_SERVICE {
            return CLASS_E_CLASSNOTAVAILABLE;
        }
        let f: IUnknown = ComObject::new(ClassFactory::new()).into_interface();
        // IUnknown / IClassFactory only, like the C++ factory's QueryInterface.
        if riid.is_null() || (*riid != IUnknown::IID && *riid != IClassFactory::IID) {
            return windows::Win32::Foundation::E_NOINTERFACE;
        }
        f.query(riid, ppv)
    })
}

#[no_mangle]
pub extern "system" fn DllCanUnloadNow() -> HRESULT {
    if DLL_REFS.load(Ordering::SeqCst) == 0 {
        S_OK
    } else {
        S_FALSE
    }
}

#[no_mangle]
pub extern "system" fn DllRegisterServer() -> HRESULT {
    guard_hr(|| {
        let mut p = [0u16; 520];
        let n = unsafe { GetModuleFileNameW(Some(module_handle()), &mut p) } as usize;
        if registration::register_all(&p[..n.min(p.len())]) == registration::OK {
            S_OK
        } else {
            SELFREG_E_CLASS
        }
    })
}

#[no_mangle]
pub extern "system" fn DllUnregisterServer() -> HRESULT {
    guard_unit(|| {
        registration::unregister_all();
    });
    S_OK
}

#[cfg(test)]
mod tests {
    use super::*;
    use windows::Win32::Foundation::{E_NOINTERFACE, LPARAM, WPARAM};
    use windows::Win32::UI::TextServices::{
        ITfCompartmentEventSink, ITfCompositionSink, ITfContext, ITfKeyEventSink, ITfLangBarItem, ITfLangBarItemButton,
        ITfTextEditSink, ITfTextInputProcessor, ITfTextInputProcessorEx, ITfThreadMgrEventSink, GUID_LBI_INPUTMODE,
        TF_LANGBARITEMINFO,
    };

    /// Class factory + QueryInterface surface without registering anything or activating TSF.
    #[test]
    fn com_surface() {
        unsafe {
            let mut p: *mut c_void = std::ptr::null_mut();
            let other = GUID::from_u128(1);
            assert_eq!(DllGetClassObject(&other, &IClassFactory::IID, &mut p), CLASS_E_CLASSNOTAVAILABLE);
            assert!(p.is_null());
            assert_eq!(DllGetClassObject(&CLSID_TEXT_SERVICE, &ITfKeyEventSink::IID, &mut p), E_NOINTERFACE);
            assert_eq!(DllGetClassObject(&CLSID_TEXT_SERVICE, &IClassFactory::IID, std::ptr::null_mut()), E_INVALIDARG);
            assert_eq!(DllGetClassObject(&CLSID_TEXT_SERVICE, &IClassFactory::IID, &mut p), S_OK);
            let cf = IClassFactory::from_raw(p);
            assert_eq!(DllCanUnloadNow(), S_FALSE);
            let tip: ITfTextInputProcessorEx = cf.CreateInstance(None::<&IUnknown>).unwrap();
            let outer: IUnknown = tip.cast().unwrap();
            assert_eq!(cf.CreateInstance::<_, ITfTextInputProcessorEx>(&outer).unwrap_err().code(), CLASS_E_NOAGGREGATION);
            tip.cast::<ITfTextInputProcessor>().unwrap();
            tip.cast::<ITfThreadMgrEventSink>().unwrap();
            let ks: ITfKeyEventSink = tip.cast().unwrap();
            tip.cast::<ITfCompositionSink>().unwrap();
            tip.cast::<ITfTextEditSink>().unwrap();
            tip.cast::<ITfCompartmentEventSink>().unwrap();
            assert!(tip.cast::<IClassFactory>().is_err());
            // Apartment-threaded like the C++: neither IAgileObject nor IMarshal.
            for iid in [GUID::from_u128(0x94ea2b94_e9cc_49e0_c0ff_ee64ca8f5b90), GUID::from_u128(0x00000003_0000_0000_c000_000000000046)] {
                let mut q: *mut c_void = std::ptr::null_mut();
                assert_eq!(outer.query(&iid, &mut q), E_NOINTERFACE);
            }
            // Not activated: no snapshot, nothing composing -> only the Vietnamese-layout safety net
            // may claim a printable key; navigation keys are never eaten.
            let eaten = ks.OnTestKeyDown(None::<&ITfContext>, WPARAM(0x41), LPARAM(0x001E_0001)).unwrap();
            assert_eq!(eaten.as_bool(), keys::vietnamese_layout() && keys::classify(0x41, 0x001E_0001).cls == keys::KeyClass::Text);
            let eaten = ks.OnKeyDown(None::<&ITfContext>, WPARAM(0x25), LPARAM(0x014B_0001)).unwrap();
            assert!(!eaten.as_bool());
            assert!(!ks.OnTestKeyUp(None::<&ITfContext>, WPARAM(0x11), LPARAM(0)).unwrap().as_bool());
            drop((tip, outer, ks));
            drop(cf);
        }
        assert_eq!(DllCanUnloadNow(), S_OK);
    }

    #[test]
    fn langbar_button() {
        let b = langbar::LangBarButton::create(std::ptr::null(), true, None);
        let item: ITfLangBarItemButton = b.to_interface();
        unsafe {
            let mut info = TF_LANGBARITEMINFO::default();
            item.GetInfo(&mut info).unwrap();
            assert_eq!(info.clsidService, CLSID_TEXT_SERVICE);
            assert_eq!(info.guidItem, GUID_LBI_INPUTMODE);
            assert_eq!(info.dwStyle, 0x10002);
            assert_eq!(String::from_utf16_lossy(win::until_nul(&info.szDescription)), langbar::DESCRIPTION);
            assert_eq!(item.GetText().unwrap().to_string(), "VI");
            assert_eq!(item.GetTooltipString().unwrap().to_string(), langbar::TOOLTIP_ON);
            assert_eq!(item.GetStatus().unwrap(), 0);
            b.refresh(false);
            assert_eq!(item.GetText().unwrap().to_string(), "EN");
            assert_eq!(item.GetTooltipString().unwrap().to_string(), langbar::TOOLTIP_OFF);
            item.cast::<ITfLangBarItem>().unwrap();
            let src: windows::Win32::UI::TextServices::ITfSource = item.cast().unwrap();
            assert_eq!(src.AdviseSink(&ITfKeyEventSink::IID, &item).unwrap_err().code(), windows::Win32::System::Ole::CONNECT_E_CANNOTCONNECT);
            assert_eq!(src.UnadviseSink(0x4247).unwrap_err().code(), windows::Win32::System::Ole::CONNECT_E_NOCONNECTION);
            // Clicking with no text service attached is a no-op.
            item.OnClick(windows::Win32::UI::TextServices::TF_LBI_CLK_LEFT, windows::Win32::Foundation::POINT::default(), std::ptr::null())
                .unwrap();
        }
    }
}
