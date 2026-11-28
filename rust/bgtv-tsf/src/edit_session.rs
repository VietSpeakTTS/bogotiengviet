//! Closure-based ITfEditSession (port of FnEditSession).
//!
//! Synchronous sessions borrow the caller's locals exactly like the C++ `[&]` lambdas: the closure
//! is detached from the COM object as soon as RequestEditSession returns, so a session object that
//! TSF might keep alive can never reach a dead stack frame. Asynchronous sessions own their data.
use std::cell::RefCell;

use windows::core::{implement, ComObject, Result, HRESULT};
use windows::Win32::Foundation::E_FAIL;
use windows::Win32::UI::TextServices::{ITfContext, ITfEditSession, ITfEditSession_Impl, TF_CONTEXT_EDIT_CONTEXT_FLAGS};

use crate::guard_hr;

type SessionFn = Box<dyn FnMut(u32) -> HRESULT>;

// Agile = false: apartment-threaded like the C++ object (no IAgileObject / free-threaded IMarshal).
#[implement(ITfEditSession, Agile = false)]
pub struct EditSession {
    f: RefCell<Option<SessionFn>>,
}

impl ITfEditSession_Impl for EditSession_Impl {
    fn DoEditSession(&self, ec: u32) -> Result<()> {
        // Take the closure out while it runs: a nested call on the same object finds nothing.
        let taken = self.f.borrow_mut().take();
        let Some(mut f) = taken else { return Err(E_FAIL.into()) };
        let hr = guard_hr(|| f(ec));
        let mut slot = self.f.borrow_mut();
        if slot.is_none() {
            *slot = Some(f);
        }
        hr.ok()
    }
}

/// Runs `f` through RequestEditSession. Returns (hr of RequestEditSession, hr of the session),
/// the latter being `hrs_init` when the session did not run (like `HRESULT hrs = ...;` in C++).
pub fn request<'a>(
    ctx: &ITfContext,
    tid: u32,
    flags: TF_CONTEXT_EDIT_CONTEXT_FLAGS,
    hrs_init: HRESULT,
    f: impl FnMut(u32) -> HRESULT + 'a,
) -> (HRESULT, HRESULT) {
    let boxed: Box<dyn FnMut(u32) -> HRESULT + 'a> = Box::new(f);
    // SAFETY: the closure is removed from the session object (below) before this function returns,
    // so it never outlives 'a even if TSF keeps a reference to the session object.
    let boxed: SessionFn = unsafe { std::mem::transmute::<Box<dyn FnMut(u32) -> HRESULT + 'a>, SessionFn>(boxed) };
    let obj = ComObject::new(EditSession { f: RefCell::new(Some(boxed)) });
    let sess: ITfEditSession = obj.to_interface();
    let r = unsafe { ctx.RequestEditSession(tid, &sess, flags) };
    drop(obj.f.borrow_mut().take());
    match r {
        Ok(hrs) => (HRESULT(0), hrs),
        Err(e) => (e.code(), hrs_init),
    }
}

/// Asynchronous (or "don't care") session that owns everything it uses.
pub fn request_owned(
    ctx: &ITfContext,
    tid: u32,
    flags: TF_CONTEXT_EDIT_CONTEXT_FLAGS,
    f: impl FnMut(u32) -> HRESULT + 'static,
) -> HRESULT {
    let obj = ComObject::new(EditSession { f: RefCell::new(Some(Box::new(f))) });
    let sess: ITfEditSession = obj.to_interface();
    match unsafe { ctx.RequestEditSession(tid, &sess, flags) } {
        Ok(_) => HRESULT(0),
        Err(e) => e.code(),
    }
}
