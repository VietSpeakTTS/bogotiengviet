//! The text input processor (port of tsf/text_service.h/.cpp).
//!
//! Reentrancy: TSF calls back into this object during synchronous edit sessions (OnEndEdit,
//! OnCompositionTerminated, DoEditSession) and from Win32 hooks. State lives in Cell/RefCell and
//! no RefCell borrow is ever held across RequestEditSession or any COM call that can re-enter:
//! interface pointers are cloned out of their cells before use. `in_own_session` is a Cell that is
//! checked before anything is borrowed. Typed text is never logged.
use std::cell::{Cell, RefCell};
use std::mem::ManuallyDrop;
use std::rc::Rc;
use std::sync::Arc;

use bgtv_core::vn_text::{to_nfc_vietnamese, u16_to_u32, u32_to_u16};
use bgtv_core::{
    apply_profile, resolve_profile, snapshot_from_json, ApplyReceipt, ApplyStatus, AppIdentity, BoundaryKind, ContextStamp,
    Disposition, EditKind, EditPlan, EmptyMacros, EngineOptions, EventKind, InputEngine, InputEvent, MacroTable, RuntimeSnapshot,
    ScopedMacros, SentenceStart, TeacherStyle, ToggleHotkey,
};
use windows::core::{implement, w, IUnknownImpl, Interface, Ref, Result, BOOL, GUID, HRESULT};
use windows::Win32::Foundation::{E_FAIL, E_INVALIDARG, E_NOINTERFACE, HWND, LPARAM, LRESULT, POINT, RECT, S_OK, WPARAM};
use windows::Win32::System::Com::CoTaskMemFree;
use windows::Win32::System::LibraryLoader::{GetModuleFileNameW, GetModuleHandleW, GetProcAddress};
use windows::Win32::System::Threading::{GetCurrentThreadId, OpenMutexW, SYNCHRONIZATION_SYNCHRONIZE};
use windows::Win32::System::Variant::{VariantClear, VARIANT, VT_I4, VT_UNKNOWN};
use windows::Win32::UI::Input::Ime::{
    ImmGetCompositionStringW, ImmGetContext, ImmNotifyIME, ImmReleaseContext, CPS_COMPLETE, GCS_COMPSTR, NI_COMPOSITIONSTR,
};
use windows::Win32::UI::Input::KeyboardAndMouse::{
    GetAsyncKeyState, GetFocus, SendInput, INPUT, INPUT_0, INPUT_KEYBOARD, INPUT_MOUSE, KEYBDINPUT, KEYBD_EVENT_FLAGS,
    KEYEVENTF_EXTENDEDKEY, KEYEVENTF_KEYUP, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP, MOUSEINPUT, VIRTUAL_KEY, VK_LBUTTON, VK_RBUTTON,
};
use windows::Win32::UI::TextServices::{
    ITfCompartment, ITfCompartmentEventSink, ITfCompartmentEventSink_Impl, ITfCompartmentMgr, ITfComposition, ITfCompositionSink,
    ITfCompositionSink_Impl, ITfContext, ITfContextComposition, ITfDocumentMgr, ITfEditRecord, ITfInputScope, ITfInsertAtSelection,
    ITfKeyEventSink, ITfKeyEventSink_Impl, ITfKeystrokeMgr, ITfRange, ITfSource, ITfTextEditSink, ITfTextEditSink_Impl,
    ITfTextInputProcessorEx, ITfTextInputProcessorEx_Impl, ITfTextInputProcessor_Impl, ITfThreadMgr, ITfThreadMgrEventSink,
    ITfThreadMgrEventSink_Impl, InputScope, GUID_COMPARTMENT_EMPTYCONTEXT, GUID_COMPARTMENT_KEYBOARD_DISABLED, GUID_PROP_INPUTSCOPE,
    INSERT_TEXT_AT_SELECTION_FLAGS, IS_NUMERIC_PASSWORD, IS_NUMERIC_PIN, IS_PASSWORD, TF_AE_NONE, TF_ANCHOR_END,
    TF_DEFAULT_SELECTION, TF_ES_ASYNCDONTCARE, TF_ES_READ, TF_ES_READWRITE, TF_ES_SYNC, TF_GTP_INCL_TEXT, TF_IAS_QUERYONLY,
    TF_INVALID_COOKIE, TF_SELECTION, TF_SELECTIONSTYLE, TF_TF_MOVESTART,
};
use windows::Win32::UI::WindowsAndMessaging::{
    CallNextHookEx, GetAncestor, GetClassNameW, GetMessageExtraInfo, GetSystemMetrics, GetWindowThreadProcessId, RealGetWindowClassW,
    SendMessageW, SetWindowsHookExW, UnhookWindowsHookEx, GA_ROOT, HC_ACTION, HHOOK, MOUSEHOOKSTRUCT, SM_SWAPBUTTON, WH_MOUSE,
    WM_LBUTTONDBLCLK, WM_LBUTTONDOWN, WM_MBUTTONDOWN, WM_NCLBUTTONDOWN, WM_NCMBUTTONDOWN, WM_NCRBUTTONDOWN, WM_RBUTTONDOWN,
};

use crate::edit_session;
use crate::ipc::IpcClient;
use crate::keys::{self, KeyClass, KeyInfo};
use crate::langbar::LangBarButton;
use crate::overlay::{rect_empty, TeacherOverlay};
use crate::win::{read_file_utf8, snapshot_path, wz, BROKER_MUTEX, GUID_COMPARTMENT_STATE, INJECTED_MARKER};

/// TF_CLIENTID_NULL
const TF_CLIENTID_NULL: u32 = 0;
/// Largest snapshot accepted (8 MiB), as in the C++.
const MAX_SNAPSHOT_BYTES: u64 = 8 << 20;

// ---- global compartment state bits -----------------------------------------------------------
/// vn | broker << 1 | generation << 2
pub fn pack_state(vn: bool, broker: bool, generation: u64) -> i32 {
    (((generation as u32) << 2) | if broker { 2 } else { 0 } | if vn { 1 } else { 0 }) as i32
}
/// (vn, broker, generation)
pub fn unpack_state(v: i32) -> (bool, bool, u64) {
    let val = v as u32;
    ((val & 1) != 0, (val & 2) != 0, (val >> 2) as u64)
}

// ---- small TSF helpers --------------------------------------------------------------------------
fn variant_i4(v: &VARIANT) -> Option<i32> {
    unsafe {
        let inner = &v.Anonymous.Anonymous;
        (inner.vt == VT_I4).then(|| inner.Anonymous.lVal)
    }
}

fn make_variant_i4(x: i32) -> VARIANT {
    let mut v = VARIANT::default();
    unsafe {
        let inner = &mut *v.Anonymous.Anonymous;
        inner.vt = VT_I4;
        inner.Anonymous.lVal = x;
    }
    v
}

fn new_selection(range: Option<ITfRange>) -> TF_SELECTION {
    TF_SELECTION { range: ManuallyDrop::new(range), style: TF_SELECTIONSTYLE { ase: TF_AE_NONE, fInterimChar: BOOL(0) } }
}

fn free_selection(sel: &mut TF_SELECTION) {
    unsafe { ManuallyDrop::drop(&mut sel.range) };
}

fn range_text(ec: u32, r: &ITfRange) -> Vec<u16> {
    let mut out = Vec::new();
    let Ok(c) = (unsafe { r.Clone() }) else { return out };
    let mut buf = [0u16; 128];
    for _ in 0..256 {
        let mut got = 0u32;
        if unsafe { c.GetText(ec, TF_TF_MOVESTART, &mut buf, &mut got) }.is_err() || got == 0 {
            break;
        }
        out.extend_from_slice(&buf[..(got as usize).min(buf.len())]);
    }
    out
}

fn same_nfc(a: &[u16], b: &[u16]) -> bool {
    to_nfc_vietnamese(&u16_to_u32(a)) == to_nfc_vietnamese(&u16_to_u32(b))
}

fn selection_at_end(ec: u32, pic: &ITfContext, range: &ITfRange) -> bool {
    let mut sel = [new_selection(None)];
    let mut n = 0u32;
    let ok = unsafe { pic.GetSelection(ec, TF_DEFAULT_SELECTION, &mut sel, &mut n) }.is_ok() && n == 1;
    let result = if ok {
        match sel[0].range.as_ref() {
            Some(sr) => {
                let empty = unsafe { sr.IsEmpty(ec) }.unwrap_or(BOOL(0));
                let cmp = unsafe { sr.CompareEnd(ec, range, TF_ANCHOR_END) }.unwrap_or(1);
                empty.as_bool() && cmp == 0
            }
            None => false,
        }
    } else {
        false
    };
    free_selection(&mut sel[0]);
    result
}

fn set_selection_end(ec: u32, pic: &ITfContext, range: &ITfRange) {
    let Ok(c) = (unsafe { range.Clone() }) else { return };
    unsafe {
        let _ = c.Collapse(ec, TF_ANCHOR_END);
        let mut s = [new_selection(Some(c))];
        let _ = pic.SetSelection(ec, &s);
        free_selection(&mut s[0]);
    }
}

fn debug_log_release(hr: HRESULT, hrs: HRESULT) {
    dlog!("release_token hr=0x{:08X} hrs=0x{:08X}", hr.0 as u32, hrs.0 as u32);
}

// ---- mouse: commit the open word before the app moves the caret --------------------------------
thread_local! {
    static MOUSE_OWNER: Cell<*const TextService_Impl> = const { Cell::new(std::ptr::null()) };
    static MOUSE_HOOK: Cell<Option<HHOOK>> = const { Cell::new(None) };
}

unsafe extern "system" fn mouse_proc(code: i32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    let owner = MOUSE_OWNER.with(|o| o.get());
    if code == HC_ACTION as i32 && !owner.is_null() {
        let msg = wp.0 as u32;
        match msg {
            WM_LBUTTONDOWN | WM_RBUTTONDOWN | WM_MBUTTONDOWN | WM_LBUTTONDBLCLK | WM_NCLBUTTONDOWN | WM_NCRBUTTONDOWN | WM_NCMBUTTONDOWN => {
                let mh = lp.0 as *const MOUSEHOOKSTRUCT;
                let client_click = matches!(msg, WM_LBUTTONDOWN | WM_RBUTTONDOWN | WM_MBUTTONDOWN | WM_LBUTTONDBLCLK);
                if !mh.is_null() {
                    let (hwnd, pt) = unsafe { ((*mh).hwnd, (*mh).pt) };
                    // SAFETY: the owner removes the hook (and this pointer) in Deactivate.
                    let swallowed = crate::guard(false, || unsafe { (*owner).commit_before_mouse(hwnd, client_click, msg, pt) });
                    if swallowed {
                        return LRESULT(1); // swallowed: replayed after the composition is committed
                    }
                }
            }
            _ => {}
        }
    }
    let hook = MOUSE_HOOK.with(|h| h.get());
    unsafe { CallNextHookEx(hook, code, wp, lp) }
}

const EM_GETSEL: u32 = 0x00B0;
const WM_CLEAR: u32 = 0x0303;

/// A plain EDIT control, including superclassed ones (WinForms TextBox "WindowsForms10.EDIT...",
/// Delphi TEdit...). RealGetWindowClass does not report "Edit" for WinForms, so also match the name.
fn is_legacy_edit(h: HWND) -> bool {
    if h.is_invalid() {
        return false;
    }
    let mut buf = [0u16; 64];
    let n = unsafe { RealGetWindowClassW(h, &mut buf) } as usize;
    if n > 0 && String::from_utf16_lossy(&buf[..n.min(64)]).eq_ignore_ascii_case("Edit") {
        return true;
    }
    let n = unsafe { GetClassNameW(h, &mut buf) } as usize;
    if n == 0 {
        return false;
    }
    let cls = String::from_utf16_lossy(&buf[..n.min(64)]);
    cls.eq_ignore_ascii_case("Edit") || cls.contains(".EDIT.")
}

/// Typing over a selection in a legacy EDIT control (Notepad/WinForms via CUAS): CUAS keeps the
/// selected text on screen in front of the composition until commit. Delete the selection first, as
/// the app itself would for a typed character. TSF-native controls replace the selection themselves.
fn clear_legacy_edit_selection() {
    let f = unsafe { GetFocus() };
    if !is_legacy_edit(f) {
        return;
    }
    let (mut a, mut b) = (0u32, 0u32);
    unsafe {
        SendMessageW(f, EM_GETSEL, Some(WPARAM(&mut a as *mut u32 as usize)), Some(LPARAM(&mut b as *mut u32 as isize)));
        if a != b {
            SendMessageW(f, WM_CLEAR, None, None);
        }
    }
}

// ---- the text service ---------------------------------------------------------------------------
#[implement(
    ITfTextInputProcessorEx,
    ITfThreadMgrEventSink,
    ITfKeyEventSink,
    ITfCompositionSink,
    ITfTextEditSink,
    ITfCompartmentEventSink,
    Agile = false
)]
pub struct TextService {
    thread_mgr: RefCell<Option<ITfThreadMgr>>,
    client_id: Cell<u32>,
    thread_mgr_cookie: Cell<u32>,
    global_comp_cookie: Cell<u32>,
    edit_sink_ctx: RefCell<Option<ITfContext>>,
    text_edit_cookie: Cell<u32>,
    composition: RefCell<Option<ITfComposition>>,
    last_commit_range: RefCell<Option<ITfRange>>,

    engine: RefCell<InputEngine>,
    macros: RefCell<Option<Arc<MacroTable>>>,
    snap: RefCell<Option<RuntimeSnapshot>>,
    loaded_generation: Cell<u64>,
    global_generation: Cell<u64>,
    broker_running_bit: Cell<bool>,
    vn_enabled: Cell<bool>,
    excluded: Cell<bool>,
    sensitive: Cell<bool>,
    profile_id: RefCell<String>,
    app: RefCell<AppIdentity>,
    effective: RefCell<EngineOptions>,
    focus_epoch: Cell<u64>,
    doc_revision: Cell<u64>,
    in_own_session: Cell<bool>,
    /// a word was just committed: the next text change is our own echo
    commit_echo: Cell<bool>,
    options_dirty: Cell<bool>,

    // Modifier-only toggle (Ctrl+Shift): toggles on release if no third key was pressed.
    ctrl_down: Cell<bool>,
    shift_down: Cell<bool>,
    chord_armed: Cell<bool>,
    chord_broken: Cell<bool>,
    alt_down: Cell<bool>,

    overlay: RefCell<Option<Rc<TeacherOverlay>>>,
    langbar: RefCell<Option<windows::core::ComObject<LangBarButton>>>,
    ipc: IpcClient,
}

impl TextService {
    pub fn new() -> Self {
        crate::dll_ref();
        TextService {
            thread_mgr: RefCell::new(None),
            client_id: Cell::new(TF_CLIENTID_NULL),
            thread_mgr_cookie: Cell::new(TF_INVALID_COOKIE),
            global_comp_cookie: Cell::new(TF_INVALID_COOKIE),
            edit_sink_ctx: RefCell::new(None),
            text_edit_cookie: Cell::new(TF_INVALID_COOKIE),
            composition: RefCell::new(None),
            last_commit_range: RefCell::new(None),
            engine: RefCell::new(InputEngine::new()),
            macros: RefCell::new(None),
            snap: RefCell::new(None),
            loaded_generation: Cell::new(0),
            global_generation: Cell::new(0),
            broker_running_bit: Cell::new(false),
            vn_enabled: Cell::new(true),
            excluded: Cell::new(false),
            sensitive: Cell::new(false),
            profile_id: RefCell::new(String::new()),
            app: RefCell::new(AppIdentity::default()),
            effective: RefCell::new(EngineOptions::default()),
            focus_epoch: Cell::new(1),
            doc_revision: Cell::new(1),
            in_own_session: Cell::new(false),
            commit_echo: Cell::new(false),
            options_dirty: Cell::new(false),
            ctrl_down: Cell::new(false),
            shift_down: Cell::new(false),
            chord_armed: Cell::new(false),
            chord_broken: Cell::new(false),
            alt_down: Cell::new(false),
            overlay: RefCell::new(None),
            langbar: RefCell::new(None),
            ipc: IpcClient::default(),
        }
    }
}

impl Default for TextService {
    fn default() -> Self {
        Self::new()
    }
}

impl Drop for TextService {
    fn drop(&mut self) {
        crate::dll_unref();
    }
}

impl TextService_Impl {
    // ---- cell accessors (clone out; never hold a borrow across a COM call) ----
    fn tm(&self) -> Option<ITfThreadMgr> {
        self.thread_mgr.borrow().clone()
    }
    fn comp(&self) -> Option<ITfComposition> {
        self.composition.borrow().clone()
    }
    fn has_comp(&self) -> bool {
        self.composition.borrow().is_some()
    }
    fn set_comp(&self, c: Option<ITfComposition>) {
        let old = self.composition.replace(c);
        drop(old);
    }
    fn release_comp(&self) {
        self.set_comp(None);
    }
    fn release_last_commit(&self) {
        let old = self.last_commit_range.take();
        drop(old);
    }
    fn sink_ctx(&self) -> Option<ITfContext> {
        self.edit_sink_ctx.borrow().clone()
    }
    fn overlay(&self) -> Option<Rc<TeacherOverlay>> {
        self.overlay.borrow().clone()
    }
    fn hide_overlay(&self) {
        if let Some(o) = self.overlay() {
            o.hide();
        }
    }
    fn has_snap(&self) -> bool {
        self.snap.borrow().is_some()
    }
    fn snap_toggle(&self) -> Option<ToggleHotkey> {
        self.snap.borrow().as_ref().map(|s| s.toggle)
    }
    fn active(&self) -> bool {
        self.has_snap() && self.broker_running_bit.get() && !self.excluded.get() && !self.sensitive.get()
    }
    fn bump_revision(&self) {
        self.doc_revision.set(self.doc_revision.get() + 1);
    }

    /// Used by the language bar button.
    pub fn vietnamese_on(&self) -> bool {
        self.vn_enabled.get()
    }

    // ---- activation ----
    fn activate_ex(&self, ptim: Option<&ITfThreadMgr>, tid: u32) -> Result<()> {
        let Some(tm) = ptim.cloned() else { return Err(E_INVALIDARG.into()) };
        *self.thread_mgr.borrow_mut() = Some(tm.clone());
        self.client_id.set(tid);

        let mut app = AppIdentity::default();
        let mut path = [0u16; 520];
        let n = unsafe { GetModuleFileNameW(None, &mut path) } as usize;
        let path = &path[..n.min(path.len())];
        app.full_path = String::from_utf16_lossy(path);
        let slash = path.iter().rposition(|&c| c == b'\\' as u16);
        app.exe_name = String::from_utf16_lossy(match slash {
            Some(i) => &path[i + 1..],
            None => path,
        });
        type GetPkgFn = unsafe extern "system" fn(*mut u32, *mut u16) -> i32;
        unsafe {
            if let Ok(k32) = GetModuleHandleW(w!("kernel32.dll")) {
                if let Some(f) = GetProcAddress(k32, windows::core::s!("GetCurrentPackageFamilyName")) {
                    let f: GetPkgFn = std::mem::transmute(f);
                    let mut fam = [0u16; 256];
                    let mut len = fam.len() as u32;
                    if f(&mut len, fam.as_mut_ptr()) == 0 {
                        app.package_family = String::from_utf16_lossy(crate::win::until_nul(&fam));
                    }
                }
            }
        }
        dlog!("activate tid={} app={}", tid, app.exe_name);
        *self.app.borrow_mut() = app;

        unsafe {
            if let Ok(src) = tm.cast::<ITfSource>() {
                let sink: ITfThreadMgrEventSink = self.to_interface();
                if let Ok(c) = src.AdviseSink(&ITfThreadMgrEventSink::IID, &sink) {
                    self.thread_mgr_cookie.set(c);
                }
            }
            if let Ok(km) = tm.cast::<ITfKeystrokeMgr>() {
                let sink: ITfKeyEventSink = self.to_interface();
                let _ = km.AdviseKeyEventSink(tid, &sink, true);
            }
            if let Ok(gm) = tm.GetGlobalCompartment() {
                if let Ok(comp) = gm.GetCompartment(&GUID_COMPARTMENT_STATE) {
                    if let Ok(cs) = comp.cast::<ITfSource>() {
                        let sink: ITfCompartmentEventSink = self.to_interface();
                        if let Ok(c) = cs.AdviseSink(&ITfCompartmentEventSink::IID, &sink) {
                            self.global_comp_cookie.set(c);
                        }
                    }
                }
            }
        }
        *self.overlay.borrow_mut() = Some(Rc::new(TeacherOverlay::new()));
        self.read_global_state();
        self.load_snapshot_if_needed(true);
        let lb = LangBarButton::create(self as *const TextService_Impl, self.vietnamese_on(), Some(&tm));
        *self.langbar.borrow_mut() = Some(lb);
        self.install_mouse_hook();

        if let Ok(dm) = unsafe { tm.GetFocus() } {
            self.on_set_focus(Some(&dm));
        }
        Ok(())
    }

    fn deactivate(&self) -> Result<()> {
        self.remove_mouse_hook();
        self.ipc.stop();
        let ov = self.overlay.borrow_mut().take();
        if let Some(o) = ov {
            o.hide();
            drop(o);
        }
        let tm = self.tm();
        let lb = self.langbar.borrow_mut().take();
        if let Some(lb) = lb {
            LangBarButton::remove(&lb, tm.as_ref());
            drop(lb);
        }
        self.set_focus_context(None);
        self.release_comp();
        self.release_last_commit();
        self.engine.borrow_mut().reset();
        if let Some(tm) = &tm {
            unsafe {
                if self.thread_mgr_cookie.get() != TF_INVALID_COOKIE {
                    if let Ok(src) = tm.cast::<ITfSource>() {
                        let _ = src.UnadviseSink(self.thread_mgr_cookie.get());
                    }
                }
                self.thread_mgr_cookie.set(TF_INVALID_COOKIE);
                if let Ok(km) = tm.cast::<ITfKeystrokeMgr>() {
                    let _ = km.UnadviseKeyEventSink(self.client_id.get());
                }
                if self.global_comp_cookie.get() != TF_INVALID_COOKIE {
                    if let Ok(gm) = tm.GetGlobalCompartment() {
                        if let Ok(comp) = gm.GetCompartment(&GUID_COMPARTMENT_STATE) {
                            if let Ok(cs) = comp.cast::<ITfSource>() {
                                let _ = cs.UnadviseSink(self.global_comp_cookie.get());
                            }
                        }
                    }
                }
                self.global_comp_cookie.set(TF_INVALID_COOKIE);
            }
        }
        let old = self.thread_mgr.borrow_mut().take();
        drop(old);
        self.client_id.set(TF_CLIENTID_NULL);
        Ok(())
    }

    // ---- state / snapshot ----
    #[allow(dead_code)]
    fn broker_alive(&self) -> bool {
        let name = wz(BROKER_MUTEX);
        match unsafe { OpenMutexW(SYNCHRONIZATION_SYNCHRONIZE, false, windows::core::PCWSTR(name.as_ptr())) } {
            Ok(h) => {
                let _ = unsafe { windows::Win32::Foundation::CloseHandle(h) };
                true
            }
            Err(_) => false,
        }
    }

    fn global_compartment(&self) -> Option<ITfCompartment> {
        let tm = self.tm()?;
        unsafe {
            let gm: ITfCompartmentMgr = tm.GetGlobalCompartment().ok()?;
            gm.GetCompartment(&GUID_COMPARTMENT_STATE).ok()
        }
    }

    fn read_global_state(&self) {
        if self.tm().is_none() {
            return;
        }
        let Some(comp) = self.global_compartment() else { return };
        match unsafe { comp.GetValue() } {
            Ok(mut v) => {
                match variant_i4(&v) {
                    Some(x) => {
                        let (vn, broker, generation) = unpack_state(x);
                        self.vn_enabled.set(vn);
                        self.broker_running_bit.set(broker);
                        self.global_generation.set(generation);
                    }
                    None => self.broker_running_bit.set(false),
                }
                let _ = unsafe { VariantClear(&mut v) };
            }
            Err(_) => self.broker_running_bit.set(false),
        }
    }

    fn write_global_state(&self, vn: bool) {
        if self.tm().is_none() {
            return;
        }
        let Some(comp) = self.global_compartment() else { return };
        let v = make_variant_i4(pack_state(vn, self.broker_running_bit.get(), self.global_generation.get()));
        let _ = unsafe { comp.SetValue(self.client_id.get(), &v) };
    }

    fn load_snapshot_if_needed(&self, force: bool) {
        if !force && self.has_snap() && self.loaded_generation.get() == self.global_generation.get() {
            return;
        }
        // keep the previous snapshot if any
        let Some(path) = snapshot_path() else { return };
        let Some(data) = read_file_utf8(&path, MAX_SNAPSHOT_BYTES) else { return };
        let Some(s) = snapshot_from_json(&String::from_utf8_lossy(&data)) else { return };
        *self.macros.borrow_mut() = Some(Arc::new(MacroTable::new(s.macros.clone(), s.generation)));
        self.loaded_generation.set(s.generation);
        *self.snap.borrow_mut() = Some(s);
        self.options_dirty.set(true);
        if !self.has_comp() {
            self.apply_effective_options();
        }
    }

    fn apply_effective_options(&self) {
        let o = {
            let snap = self.snap.borrow();
            let Some(s) = snap.as_ref() else { return };
            let mut o = s.options.clone();
            o.vietnamese_enabled = self.vn_enabled.get();
            let app = self.app.borrow();
            let rp = resolve_profile(&s.profiles, &app);
            self.excluded.set(rp.excluded);
            o = apply_profile(o, rp.profile);
            *self.profile_id.borrow_mut() = rp.profile.map(|p| p.id.clone()).unwrap_or_default();
            o
        };
        self.engine.borrow_mut().set_options(&o);
        *self.effective.borrow_mut() = o;
        self.options_dirty.set(false);
        self.update_langbar();
    }

    fn update_langbar(&self) {
        let lb = self.langbar.borrow().clone();
        if let Some(lb) = lb {
            lb.refresh(self.vn_enabled.get());
        }
    }

    /// Used by the language bar button and the hotkeys.
    pub fn toggle_vietnamese(&self) {
        let vn = !self.vn_enabled.get();
        self.vn_enabled.set(vn);
        self.write_global_state(vn);
        if let Some(ctx) = self.sink_ctx() {
            if self.has_comp() {
                self.release_token(Some(&ctx));
            }
        }
        self.apply_effective_options();
        self.hide_overlay();
    }

    fn on_change(&self, guid: &GUID) {
        if *guid != GUID_COMPARTMENT_STATE {
            return;
        }
        let prev_vn = self.vn_enabled.get();
        self.read_global_state();
        self.load_snapshot_if_needed(false);
        if prev_vn != self.vn_enabled.get() {
            if let Some(ctx) = self.sink_ctx() {
                if self.has_comp() {
                    self.release_token(Some(&ctx));
                }
            }
            self.options_dirty.set(true);
        }
        if self.options_dirty.get() && !self.has_comp() {
            self.apply_effective_options();
        }
        self.update_langbar();
    }

    fn stamp(&self) -> ContextStamp {
        ContextStamp {
            focus_epoch: self.focus_epoch.get(),
            document_revision: self.doc_revision.get(),
            config_generation: self.loaded_generation.get(),
            sensitive_field: self.sensitive.get(),
            can_verify_owned_range: true,
            ..ContextStamp::default()
        }
    }

    fn reset_engine(&self) {
        {
            let mut e = self.engine.borrow_mut();
            e.reset();
            e.set_sentence_start(SentenceStart::Unknown);
        }
        self.hide_overlay();
    }

    // ---- focus / context ----
    fn set_focus_context(&self, ctx: Option<&ITfContext>) {
        let old = self.sink_ctx();
        if let Some(old) = old {
            if self.text_edit_cookie.get() != TF_INVALID_COOKIE {
                if let Ok(s) = old.cast::<ITfSource>() {
                    let _ = unsafe { s.UnadviseSink(self.text_edit_cookie.get()) };
                }
            }
            self.text_edit_cookie.set(TF_INVALID_COOKIE);
            let prev = self.edit_sink_ctx.borrow_mut().take();
            drop(prev);
        }
        let Some(ctx) = ctx else { return };
        *self.edit_sink_ctx.borrow_mut() = Some(ctx.clone());
        if let Ok(s) = ctx.cast::<ITfSource>() {
            let sink: ITfTextEditSink = self.to_interface();
            if let Ok(c) = unsafe { s.AdviseSink(&ITfTextEditSink::IID, &sink) } {
                self.text_edit_cookie.set(c);
            }
        }
    }

    fn check_context_sensitivity(&self, ctx: Option<&ITfContext>) {
        self.sensitive.set(false);
        let Some(ctx) = ctx else { return };
        if let Ok(cm) = ctx.cast::<ITfCompartmentMgr>() {
            for g in [&GUID_COMPARTMENT_KEYBOARD_DISABLED, &GUID_COMPARTMENT_EMPTYCONTEXT] {
                if let Ok(c) = unsafe { cm.GetCompartment(g) } {
                    if let Ok(mut v) = unsafe { c.GetValue() } {
                        if matches!(variant_i4(&v), Some(x) if x != 0) {
                            self.sensitive.set(true);
                        }
                        let _ = unsafe { VariantClear(&mut v) };
                    }
                }
            }
        }
        if self.sensitive.get() {
            return;
        }
        // InputScope (password) is a hint read in an async read-only session; it never sends text anywhere.
        let me = self.to_object();
        let c = ctx.clone();
        let _ = edit_session::request_owned(ctx, self.client_id.get(), TF_ES_ASYNCDONTCARE | TF_ES_READ, move |ec| {
            let mut sel = [new_selection(None)];
            let mut n = 0u32;
            unsafe {
                if c.GetSelection(ec, TF_DEFAULT_SELECTION, &mut sel, &mut n).is_ok() && n == 1 {
                    if let (Ok(prop), Some(r)) = (c.GetProperty(&GUID_PROP_INPUTSCOPE), sel[0].range.as_ref()) {
                        if let Ok(mut v) = prop.GetValue(ec, r) {
                            let inner = &v.Anonymous.Anonymous;
                            if inner.vt == VT_UNKNOWN {
                                if let Some(unk) = inner.Anonymous.punkVal.as_ref() {
                                    if let Ok(is) = unk.cast::<ITfInputScope>() {
                                        let mut scopes: *mut InputScope = std::ptr::null_mut();
                                        let mut count = 0u32;
                                        if is.GetInputScopes(&mut scopes, &mut count).is_ok() && !scopes.is_null() {
                                            for i in 0..count as usize {
                                                let s = *scopes.add(i);
                                                if s == IS_PASSWORD || s == IS_NUMERIC_PASSWORD || s == IS_NUMERIC_PIN {
                                                    me.sensitive.set(true);
                                                }
                                            }
                                            CoTaskMemFree(Some(scopes as *const _));
                                        }
                                    }
                                }
                            }
                            let _ = VariantClear(&mut v);
                        }
                    }
                }
            }
            free_selection(&mut sel[0]);
            S_OK
        });
    }

    fn on_set_focus(&self, focus: Option<&ITfDocumentMgr>) {
        self.focus_epoch.set(self.focus_epoch.get() + 1);
        self.release_comp(); // TSF terminates it for the old context
        self.release_last_commit();
        self.reset_engine();
        let ctx = focus.and_then(|f| unsafe { f.GetTop() }.ok());
        self.set_focus_context(ctx.as_ref());
        self.check_context_sensitivity(ctx.as_ref());
        self.read_global_state();
        self.load_snapshot_if_needed(false);
        if self.options_dirty.get() {
            self.apply_effective_options();
        }
        dlog!(
            "set_focus ctx={} sensitive={} snap={} broker={} excluded={} vn={} active={}",
            ctx.is_some(),
            self.sensitive.get(),
            self.has_snap(),
            self.broker_running_bit.get(),
            self.excluded.get(),
            self.vn_enabled.get(),
            self.active()
        );
    }

    // ---- keys ----
    fn make_event(&self, k: &KeyInfo) -> InputEvent {
        let mut ev = InputEvent { context: self.stamp(), ..Default::default() };
        ev.context.can_verify_owned_range = self.last_commit_range.borrow().is_some() || self.has_comp();
        match k.cls {
            KeyClass::Text => {
                ev.kind = EventKind::Text;
                ev.text = vec![k.ch];
            }
            KeyClass::Backspace => ev.kind = EventKind::Backspace,
            KeyClass::Space => {
                ev.kind = EventKind::Boundary;
                ev.boundary = BoundaryKind::Space;
            }
            KeyClass::Enter => {
                ev.kind = EventKind::Boundary;
                ev.boundary = BoundaryKind::Enter;
            }
            KeyClass::Tab => {
                ev.kind = EventKind::Boundary;
                ev.boundary = BoundaryKind::Tab;
            }
            _ => ev.kind = EventKind::Navigation,
        }
        ev
    }

    fn decide(&self, k: &KeyInfo) -> bool {
        let fix_layout = k.cls == KeyClass::Text && !self.sensitive.get() && keys::vietnamese_layout();
        if !self.active() {
            return fix_layout || (self.has_comp() && k.cls != KeyClass::Ignore); // finish what we own
        }
        match k.cls {
            KeyClass::Ignore => return false,
            KeyClass::Foreign | KeyClass::Enter | KeyClass::Tab => return self.has_comp(),
            _ => {}
        }
        let ev = self.make_event(k);
        let mut probe = self.engine.borrow().clone(); // OnTestKeyDown must not mutate: decide on a copy
        let macros = self.macros.borrow().clone();
        let profile = self.profile_id.borrow().clone();
        let effective = self.effective.borrow().clone();
        let view = ScopedMacros::new(macros, profile, Some(&effective));
        let p = probe.prepare(&ev, &view);
        p.disposition == Disposition::Consume || fix_layout
    }

    fn alt_z(&self, vk: u32) -> bool {
        self.snap_toggle() == Some(ToggleHotkey::AltZ) && vk == b'Z' as u32 && keys::down(keys::VK_MENU) && !keys::down(keys::VK_CONTROL)
    }

    fn on_test_key_down(&self, pic: Option<&ITfContext>, vk: usize, lp: isize) -> bool {
        let _ = pic;
        if unsafe { GetMessageExtraInfo() }.0 as usize == INJECTED_MARKER {
            return false; // our own forwarded key
        }
        let v = vk as u32;
        // Modifier-only toggle tracking (state of the chord only, never token/text).
        if keys::is_ctrl_vk(v) {
            self.ctrl_down.set(true);
            if self.shift_down.get() {
                self.chord_armed.set(true);
            }
        } else if keys::is_shift_vk(v) {
            self.shift_down.set(true);
            if self.ctrl_down.get() {
                self.chord_armed.set(true);
            }
        } else if keys::is_alt_vk(v) {
            self.alt_down.set(true);
            self.chord_broken.set(true);
        } else {
            self.chord_broken.set(true);
        }
        if self.alt_z(v) {
            return true;
        }
        let ki = keys::classify(vk, lp);
        // Navigation / shortcut keys reach only this callback when nothing is composing: they move the
        // caret elsewhere, so an English sentence context ends here (idempotent; no text effect).
        if ki.cls == KeyClass::Foreign {
            self.engine.borrow_mut().end_english_context();
            self.commit_echo.set(false);
        }
        let d = self.decide(&ki);
        dlog!("test_key_down cls={:?} active={} comp={} eat={}", ki.cls, self.active(), self.has_comp(), d);
        d
    }

    fn on_key_down(&self, pic: Option<&ITfContext>, vk: usize, lp: isize) -> bool {
        if unsafe { GetMessageExtraInfo() }.0 as usize == INJECTED_MARKER {
            return false;
        }
        self.commit_echo.set(false); // a real key: later text changes are no longer the echo of our last commit
        if self.alt_z(vk as u32) {
            self.toggle_vietnamese();
            return true;
        }
        let k = keys::classify(vk, lp);
        if !self.decide(&k) {
            dlog!("key_down cls={:?} not eaten", k.cls);
            return false;
        }
        let active = self.active();
        if !active || k.cls == KeyClass::Foreign {
            if k.cls == KeyClass::Foreign {
                self.engine.borrow_mut().end_english_context(); // arrows, Home/End, Ctrl+… end an English sentence
            }
            self.release_token(pic);
            if k.cls == KeyClass::Text && keys::vietnamese_layout() {
                self.insert_char(pic, k.ch);
            } else {
                reinject(vk, lp);
            }
            return true;
        }
        if !self.has_comp() && k.cls == KeyClass::Text {
            clear_legacy_edit_selection(); // before the engine sees the key
        }
        let ev = self.make_event(&k);
        let plan = {
            let macros = self.macros.borrow().clone();
            let profile = self.profile_id.borrow().clone();
            let effective = self.effective.borrow().clone();
            let view = ScopedMacros::new(macros, profile, Some(&effective));
            let mut e = self.engine.borrow_mut();
            e.prepare(&ev, &view)
        };
        dlog!("key_down cls={:?} disp={:?} edit={:?}", k.cls, plan.disposition, plan.edit);
        if k.cls == KeyClass::Enter || k.cls == KeyClass::Tab {
            if plan.disposition == Disposition::Consume {
                let _ = self.run_plan(pic, plan, true);
            } else {
                self.release_token(pic);
            }
            reinject(vk, lp); // the app handles Enter/Tab natively after the word is committed
            return true;
        }
        if plan.disposition != Disposition::Consume {
            let rcpt = ApplyReceipt { plan_id: plan.plan_id, observed: self.stamp(), status: ApplyStatus::StateOnly };
            self.engine.borrow_mut().resolve(&rcpt);
            if k.cls == KeyClass::Text && keys::vietnamese_layout() {
                self.insert_char(pic, k.ch);
                return true;
            }
            return false;
        }
        let _ = self.run_plan(pic, plan, false);
        true
    }

    fn on_test_key_up(&self, vk: usize) {
        let v = vk as u32;
        let is_ctrl = keys::is_ctrl_vk(v);
        let is_shift = keys::is_shift_vk(v);
        if is_ctrl || is_shift {
            if self.chord_armed.get()
                && !self.chord_broken.get()
                && !self.alt_down.get()
                && self.snap_toggle() == Some(ToggleHotkey::CtrlShift)
                && self.broker_running_bit.get()
            {
                self.toggle_vietnamese();
            }
            self.chord_armed.set(false);
            if is_ctrl {
                self.ctrl_down.set(false);
            }
            if is_shift {
                self.shift_down.set(false);
            }
        }
        if keys::is_alt_vk(v) {
            self.alt_down.set(false);
        }
        if !self.ctrl_down.get() && !self.shift_down.get() && !self.alt_down.get() {
            self.chord_broken.set(false);
        }
    }

    // ---- mouse ----
    fn install_mouse_hook(&self) {
        if MOUSE_HOOK.with(|h| h.get()).is_some() {
            return;
        }
        MOUSE_OWNER.with(|o| o.set(self as *const TextService_Impl));
        // Thread-local hook in the host's own UI thread only (not global): sees clicks before the app does.
        let h = unsafe { SetWindowsHookExW(WH_MOUSE, Some(mouse_proc), None, GetCurrentThreadId()) }.ok();
        MOUSE_HOOK.with(|c| c.set(h));
    }

    fn remove_mouse_hook(&self) {
        if let Some(h) = MOUSE_HOOK.with(|c| c.get()) {
            let _ = unsafe { UnhookWindowsHookEx(h) };
        }
        MOUSE_HOOK.with(|c| c.set(None));
        MOUSE_OWNER.with(|o| o.set(std::ptr::null()));
    }

    /// true: click swallowed and replayed after the composition is committed.
    pub fn commit_before_mouse(&self, hwnd: HWND, client: bool, msg: u32, _pt: POINT) -> bool {
        let Some(ctx) = self.sink_ctx() else { return false };
        if !self.has_comp() {
            return false;
        }
        let mut legacy = false;
        let focus = unsafe { GetFocus() };
        unsafe {
            if !focus.is_invalid() {
                let himc = ImmGetContext(focus);
                if !himc.is_invalid() {
                    legacy = ImmGetCompositionStringW(himc, GCS_COMPSTR, None, 0) > 0;
                    let _ = ImmReleaseContext(focus, himc);
                }
            }
        }
        let legacy_edit = legacy && is_legacy_edit(focus);
        // Left press on the EDIT itself, or on the composition window CUAS draws over it (same thread,
        // not the app frame): the user clicked or started dragging on the word being typed.
        let on_edit = msg == WM_LBUTTONDOWN && hwnd == focus;
        let on_comp_window = (msg == WM_LBUTTONDOWN || msg == WM_NCLBUTTONDOWN)
            && !hwnd.is_invalid()
            && hwnd != focus
            && hwnd != unsafe { GetAncestor(focus, GA_ROOT) }
            && unsafe { GetWindowThreadProcessId(hwnd, None) } == unsafe { GetCurrentThreadId() };
        if legacy_edit && (on_edit || on_comp_window) {
            // Swallow the press, commit the word through IMM (CUAS completes it synchronously and hands
            // the result string to the EDIT), then replay the press so it lands on the committed text.
            unsafe {
                let himc = ImmGetContext(focus);
                if !himc.is_invalid() {
                    let _ = ImmNotifyIME(himc, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
                    let _ = ImmReleaseContext(focus, himc);
                }
            }
            if self.has_comp() {
                self.release_token(Some(&ctx));
            }
            self.engine.borrow_mut().reset();
            self.bump_revision();
            let mk = |f| INPUT {
                r#type: INPUT_MOUSE,
                Anonymous: INPUT_0 { mi: MOUSEINPUT { dwFlags: f, dwExtraInfo: INJECTED_MARKER, ..Default::default() } },
            };
            let btn = if unsafe { GetSystemMetrics(SM_SWAPBUTTON) } != 0 { VK_RBUTTON } else { VK_LBUTTON };
            let still_down = (unsafe { GetAsyncKeyState(btn.0 as i32) } as u16 & 0x8000) != 0;
            let input = [mk(MOUSEEVENTF_LEFTDOWN), mk(MOUSEEVENTF_LEFTUP)];
            // a quick click already released: replay its release too
            unsafe { SendInput(if still_down { &input[..1] } else { &input[..] }, std::mem::size_of::<INPUT>() as i32) };
            return true;
        }
        if legacy || !client || hwnd.is_invalid() {
            // Other legacy IMM windows: ending the composition from a mouse hook was measured to lose
            // or misplace text there, so the click is left untouched.
            return false;
        }
        self.release_token(Some(&ctx)); // TSF-native apps: end the composition where it is, as displayed
        self.engine.borrow_mut().reset();
        self.bump_revision();
        false
    }

    // ---- edits ----
    /// Layout safety net: a printable key we do not transform is inserted as its US-layout
    /// character, instead of letting the Vietnamese layout turn Shift+2 into "Â" or 1 into "ă".
    fn insert_char(&self, pic: Option<&ITfContext>, ch: char) {
        if let Some(pic) = pic {
            let t = u32_to_u16(&[ch]);
            self.in_own_session.set(true);
            let (hr, hrs) = edit_session::request(pic, self.client_id.get(), TF_ES_SYNC | TF_ES_READWRITE, E_FAIL, |ec| {
                let Ok(ins) = pic.cast::<ITfInsertAtSelection>() else { return E_NOINTERFACE };
                match unsafe { ins.InsertTextAtSelection(ec, INSERT_TEXT_AT_SELECTION_FLAGS(0), &t) } {
                    Ok(r) => {
                        set_selection_end(ec, pic, &r);
                        S_OK
                    }
                    Err(e) => e.code(),
                }
            });
            self.in_own_session.set(false);
            dlog!("insert_char hr=0x{:08X} hrs=0x{:08X}", hr.0 as u32, hrs.0 as u32);
        }
        self.bump_revision();
    }

    fn apply_plan(&self, ec: u32, pic: &ITfContext, plan: &EditPlan, rect: Option<&mut RECT>) -> HRESULT {
        if plan.edit == EditKind::ReleaseOwnedRange {
            if let Some(c) = self.comp() {
                let _ = unsafe { c.EndComposition(ec) };
                self.release_comp();
            }
            return S_OK;
        }
        let expected = u32_to_u16(&plan.expected_owned_text);
        let repl = u32_to_u16(&plan.replacement_nfc);
        let Ok(cc) = pic.cast::<ITfContextComposition>() else { return E_NOINTERFACE };
        let sink: ITfCompositionSink = self.to_interface();
        let range: Option<ITfRange>;
        if plan.targets_last_commit {
            let lcr = self.last_commit_range.borrow().clone();
            let Some(lcr) = lcr else { return E_FAIL };
            if !same_nfc(&range_text(ec, &lcr), &expected) || !selection_at_end(ec, pic, &lcr) {
                return E_FAIL;
            }
            let r = unsafe { cc.StartComposition(ec, &lcr, &sink) };
            self.release_last_commit();
            match r {
                Ok(c) => self.set_comp(Some(c)),
                Err(e) => {
                    self.release_comp();
                    return e.code();
                }
            }
            range = self.comp().and_then(|c| unsafe { c.GetRange() }.ok());
        } else if let Some(c) = self.comp() {
            let r = unsafe { c.GetRange() }.ok();
            match &r {
                Some(rr) if same_nfc(&range_text(ec, rr), &expected) && selection_at_end(ec, pic, rr) => {}
                _ => return E_FAIL, // stale: never edit a range we cannot verify
            }
            range = r;
        } else {
            if !expected.is_empty() {
                return E_FAIL;
            }
            self.release_last_commit();
            let q = match pic.cast::<ITfInsertAtSelection>() {
                Ok(ins) => unsafe { ins.InsertTextAtSelection(ec, TF_IAS_QUERYONLY, &[]) },
                Err(_) => Err(E_NOINTERFACE.into()),
            };
            let started = match q {
                Ok(r) => unsafe { cc.StartComposition(ec, &r, &sink) },
                Err(e) => Err(e),
            };
            match started {
                Ok(c) => self.set_comp(Some(c)),
                Err(e) => {
                    self.release_comp();
                    let code = e.code();
                    return if code.is_err() { code } else { E_FAIL };
                }
            }
            range = self.comp().and_then(|c| unsafe { c.GetRange() }.ok());
        }
        drop(cc);
        let Some(range) = range else { return E_FAIL };
        if let Err(e) = unsafe { range.SetText(ec, 0, &repl) } {
            return e.code();
        }
        set_selection_end(ec, pic, &range);
        if plan.edit == EditKind::CommitOwnedRange || repl.is_empty() {
            if plan.edit == EditKind::CommitOwnedRange && !repl.is_empty() {
                let cl = unsafe { range.Clone() }.ok();
                *self.last_commit_range.borrow_mut() = cl;
            }
            if let Some(c) = self.comp() {
                let _ = unsafe { c.EndComposition(ec) };
            }
            self.release_comp();
        } else if let Some(rect) = rect {
            if !plan.suggestions.is_empty() {
                if let Ok(view) = unsafe { pic.GetActiveView() } {
                    let mut clipped = BOOL(0);
                    if unsafe { view.GetTextExt(ec, &range, rect, &mut clipped) }.is_err() || clipped.as_bool() {
                        *rect = RECT::default();
                    }
                }
            }
        }
        S_OK
    }

    fn run_plan(&self, pic: Option<&ITfContext>, mut plan: EditPlan, strip_boundary: bool) -> HRESULT {
        if plan.commit.is_some() {
            self.commit_echo.set(true);
        }
        if strip_boundary && plan.adapter_inserts_boundary && !plan.replacement_nfc.is_empty() {
            plan.replacement_nfc.pop();
            plan.adapter_inserts_boundary = false;
        }
        let mut rc = RECT::default();
        let had_composition = self.has_comp();
        let (hr, hrs) = match pic {
            Some(pic) => {
                self.in_own_session.set(true);
                let r = edit_session::request(pic, self.client_id.get(), TF_ES_SYNC | TF_ES_READWRITE, E_FAIL, |ec| {
                    self.apply_plan(ec, pic, &plan, Some(&mut rc))
                });
                self.in_own_session.set(false);
                r
            }
            None => (E_INVALIDARG, E_FAIL),
        };
        let ok = hr.is_ok() && hrs.is_ok();
        dlog!("run_plan edit={:?} hr=0x{:08X} hrs=0x{:08X}", plan.edit, hr.0 as u32, hrs.0 as u32);
        if ok {
            self.bump_revision();
        }
        let me = self as *const TextService_Impl;
        if !had_composition && self.has_comp() && MOUSE_HOOK.with(|h| h.get()).is_some() && MOUSE_OWNER.with(|o| o.get()) == me {
            // A word starts composing: put our mouse hook first in the chain. Controls such as the
            // WinForms PropertyGrid install their own thread mouse hook when editing starts and commit
            // the cell on an outside click; without this they would read the field before the commit.
            self.remove_mouse_hook();
            self.install_mouse_hook();
        }
        let rcpt = ApplyReceipt {
            plan_id: plan.plan_id,
            observed: self.stamp(),
            status: if ok { ApplyStatus::Applied } else { ApplyStatus::Failed },
        };
        let res = self.engine.borrow_mut().resolve(&rcpt);
        if !ok {
            self.release_last_commit();
            self.hide_overlay();
        } else {
            if let Some(c) = &res.confirmed_commit {
                if c.speech_requested && !c.speech_text.is_empty() {
                    self.ipc.send_speech(c.event_id, &c.speech_text);
                }
            }
            if let Some(o) = self.overlay() {
                let teacher = self.effective.borrow().teacher_enabled;
                if teacher && !plan.suggestions.is_empty() && !rect_empty(&rc) {
                    let style: TeacherStyle = self.snap.borrow().as_ref().map(|s| s.teacher_style.clone()).unwrap_or_default();
                    o.show(&rc, &plan.suggestions, &style);
                } else {
                    o.hide();
                }
            }
        }
        if self.options_dirty.get() && !self.has_comp() {
            self.apply_effective_options();
        }
        if ok {
            S_OK
        } else {
            E_FAIL
        }
    }

    fn release_token(&self, pic: Option<&ITfContext>) {
        let ev = InputEvent { kind: EventKind::Navigation, context: self.stamp(), ..Default::default() };
        let _p = self.engine.borrow_mut().prepare(&ev, &EmptyMacros);
        if let Some(pic) = pic {
            if self.has_comp() {
                let rel = EditPlan { edit: EditKind::ReleaseOwnedRange, ..Default::default() };
                self.in_own_session.set(true);
                let (hr, hrs) = edit_session::request(pic, self.client_id.get(), TF_ES_SYNC | TF_ES_READWRITE, E_FAIL, |ec| {
                    self.apply_plan(ec, pic, &rel, None)
                });
                self.in_own_session.set(false);
                debug_log_release(hr, hrs);
            }
        }
        self.release_comp();
        self.release_last_commit();
        self.hide_overlay();
    }

    fn on_composition_terminated(&self, comp: Option<&ITfComposition>) {
        let ours = self.composition.borrow().as_ref().map(|c| c.as_raw());
        let theirs = comp.map(|c| c.as_raw());
        dlog!("composition_terminated ours={} match={}", ours.is_some(), theirs.is_none() || theirs == ours);
        if theirs.is_none() || theirs == ours {
            self.release_comp();
            let ev = InputEvent { kind: EventKind::CompositionLost, context: self.stamp(), ..Default::default() };
            self.engine.borrow_mut().prepare(&ev, &EmptyMacros);
            self.hide_overlay();
        }
    }

    fn on_end_edit(&self, pic: Option<&ITfContext>, ec: u32, rec: Option<&ITfEditRecord>) {
        if self.in_own_session.get() {
            return;
        }
        let Some(rec) = rec else { return };
        let sel_changed = unsafe { rec.GetSelectionStatus() }.map(|b| b.as_bool()).unwrap_or(false);
        let mut text_changed = false;
        if let Ok(e) = unsafe { rec.GetTextAndPropertyUpdates(TF_GTP_INCL_TEXT, &[]) } {
            let mut r: [Option<ITfRange>; 1] = [None];
            let mut f = 0u32;
            if unsafe { e.Next(&mut r, &mut f) }.is_ok() && f != 0 && r[0].is_some() {
                text_changed = true;
            }
        }
        if !sel_changed && !text_changed {
            return;
        }
        dlog!("end_edit (external) sel={} text={} comp={}", sel_changed, text_changed, self.has_comp());
        if let Some(c) = self.comp() {
            // Still consistent if the caret sits at the end of our composition (e.g. app re-layout).
            let range = unsafe { c.GetRange() }.ok();
            let fine = match (&range, pic) {
                (Some(r), Some(pic)) => !text_changed && selection_at_end(ec, pic, r),
                _ => false,
            };
            if fine {
                return;
            }
        }
        self.bump_revision();
        self.release_last_commit();
        // Right after our own commit the app's own boundary insertion / composition end is an echo,
        // not an external edit (keeps the English-sentence context alive).
        let kind = if text_changed && !self.commit_echo.get() { EventKind::ExternalEdit } else { EventKind::SelectionChanged };
        let ev = InputEvent { kind, context: self.stamp(), ..Default::default() };
        self.engine.borrow_mut().prepare(&ev, &EmptyMacros);
        self.hide_overlay();
        if let Some(pic) = pic {
            if self.has_comp() {
                // End our composition asynchronously: the range can no longer be trusted.
                let comp = self.composition.borrow_mut().take();
                if let Some(comp) = comp {
                    let _ = edit_session::request_owned(pic, self.client_id.get(), TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, move |wec| {
                        let _ = unsafe { comp.EndComposition(wec) };
                        S_OK
                    });
                }
            }
        }
    }
}

/// Forwards a non-text key only; never used to write text.
fn reinject(vk: usize, lp: isize) {
    let mut flags = if (lp >> 24) & 1 != 0 { KEYEVENTF_EXTENDEDKEY } else { KEYBD_EVENT_FLAGS(0) };
    let mk = |f: KEYBD_EVENT_FLAGS| INPUT {
        r#type: INPUT_KEYBOARD,
        Anonymous: INPUT_0 {
            ki: KEYBDINPUT {
                wVk: VIRTUAL_KEY(vk as u16),
                wScan: ((lp >> 16) & 0xFF) as u16,
                dwFlags: f,
                time: 0,
                dwExtraInfo: INJECTED_MARKER,
            },
        },
    };
    let down = mk(flags);
    flags |= KEYEVENTF_KEYUP;
    let up = mk(flags);
    unsafe { SendInput(&[down, up], std::mem::size_of::<INPUT>() as i32) };
}

// ---- COM interfaces -----------------------------------------------------------------------------
impl ITfTextInputProcessor_Impl for TextService_Impl {
    fn Activate(&self, ptim: Ref<ITfThreadMgr>, tid: u32) -> Result<()> {
        crate::guard_result(|| self.activate_ex(ptim.as_ref(), tid))
    }
    fn Deactivate(&self) -> Result<()> {
        crate::guard_result(|| self.deactivate())
    }
}

impl ITfTextInputProcessorEx_Impl for TextService_Impl {
    fn ActivateEx(&self, ptim: Ref<ITfThreadMgr>, tid: u32, _flags: u32) -> Result<()> {
        crate::guard_result(|| self.activate_ex(ptim.as_ref(), tid))
    }
}

impl ITfThreadMgrEventSink_Impl for TextService_Impl {
    fn OnInitDocumentMgr(&self, _pdim: Ref<ITfDocumentMgr>) -> Result<()> {
        Ok(())
    }
    fn OnUninitDocumentMgr(&self, _pdim: Ref<ITfDocumentMgr>) -> Result<()> {
        Ok(())
    }
    fn OnSetFocus(&self, focus: Ref<ITfDocumentMgr>, _prev: Ref<ITfDocumentMgr>) -> Result<()> {
        crate::guard_unit(|| self.on_set_focus(focus.as_ref()));
        Ok(())
    }
    fn OnPushContext(&self, _pic: Ref<ITfContext>) -> Result<()> {
        Ok(())
    }
    fn OnPopContext(&self, _pic: Ref<ITfContext>) -> Result<()> {
        Ok(())
    }
}

impl ITfKeyEventSink_Impl for TextService_Impl {
    fn OnSetFocus(&self, _foreground: BOOL) -> Result<()> {
        Ok(())
    }
    fn OnTestKeyDown(&self, pic: Ref<ITfContext>, wparam: WPARAM, lparam: LPARAM) -> Result<BOOL> {
        Ok(BOOL::from(crate::guard(false, || self.on_test_key_down(pic.as_ref(), wparam.0, lparam.0))))
    }
    fn OnTestKeyUp(&self, _pic: Ref<ITfContext>, wparam: WPARAM, _lparam: LPARAM) -> Result<BOOL> {
        crate::guard_unit(|| self.on_test_key_up(wparam.0));
        Ok(BOOL(0))
    }
    fn OnKeyDown(&self, pic: Ref<ITfContext>, wparam: WPARAM, lparam: LPARAM) -> Result<BOOL> {
        Ok(BOOL::from(crate::guard(false, || self.on_key_down(pic.as_ref(), wparam.0, lparam.0))))
    }
    fn OnKeyUp(&self, _pic: Ref<ITfContext>, _wparam: WPARAM, _lparam: LPARAM) -> Result<BOOL> {
        Ok(BOOL(0))
    }
    fn OnPreservedKey(&self, _pic: Ref<ITfContext>, _rguid: *const GUID) -> Result<BOOL> {
        Ok(BOOL(0))
    }
}

impl ITfCompositionSink_Impl for TextService_Impl {
    fn OnCompositionTerminated(&self, _ec: u32, comp: Ref<ITfComposition>) -> Result<()> {
        crate::guard_unit(|| self.on_composition_terminated(comp.as_ref()));
        Ok(())
    }
}

impl ITfTextEditSink_Impl for TextService_Impl {
    fn OnEndEdit(&self, pic: Ref<ITfContext>, ec: u32, rec: Ref<ITfEditRecord>) -> Result<()> {
        crate::guard_unit(|| self.on_end_edit(pic.as_ref(), ec, rec.as_ref()));
        Ok(())
    }
}

impl ITfCompartmentEventSink_Impl for TextService_Impl {
    fn OnChange(&self, guid: *const GUID) -> Result<()> {
        if !guid.is_null() {
            let g = unsafe { *guid };
            crate::guard_unit(|| self.on_change(&g));
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn state_bits_roundtrip() {
        assert_eq!(pack_state(true, false, 0), 1);
        assert_eq!(pack_state(false, true, 0), 2);
        assert_eq!(pack_state(true, true, 5), (5 << 2) | 3);
        assert_eq!(unpack_state((7 << 2) | 1), (true, false, 7));
        assert_eq!(unpack_state(2), (false, true, 0));
        // Generation wraps into 30 bits like the C++ (uint32 << 2).
        let big = 0x4000_0001u64;
        assert_eq!(unpack_state(pack_state(true, true, big)), (true, true, 1));
        assert_eq!(unpack_state(-1), (true, true, 0x3FFF_FFFF));
    }

    #[test]
    fn variant_helpers() {
        let mut v = make_variant_i4(-5);
        assert_eq!(variant_i4(&v), Some(-5));
        unsafe {
            (*v.Anonymous.Anonymous).vt = windows::Win32::System::Variant::VT_I2;
        }
        assert_eq!(variant_i4(&v), None);
    }

    #[test]
    fn nfc_comparison() {
        let nfd: Vec<u16> = "tie\u{0302}\u{0301}ng".encode_utf16().collect();
        let nfc: Vec<u16> = "tiếng".encode_utf16().collect();
        assert!(same_nfc(&nfd, &nfc));
        assert!(!same_nfc(&nfc, &"tieng".encode_utf16().collect::<Vec<_>>()));
    }
}
