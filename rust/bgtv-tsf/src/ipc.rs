//! Bounded background sender for confirmed speech commits (never blocks the key path).
//! Port of `IpcClient` in text_service.cpp.
use std::collections::VecDeque;
use std::sync::{Arc, Condvar, Mutex};
use std::thread::JoinHandle;

use windows::core::PCWSTR;
use windows::Win32::Foundation::{LPARAM, WPARAM};
use windows::Win32::System::DataExchange::COPYDATASTRUCT;
use windows::Win32::System::Threading::GetCurrentProcessId;
use windows::Win32::UI::WindowsAndMessaging::{FindWindowW, SendMessageTimeoutW, SMTO_ABORTIFHUNG, SMTO_BLOCK, WM_COPYDATA};

use crate::win::{wz, IpcHeader, BROKER_WINDOW_CLASS, IPC_KIND_SPEECH_COMMIT, MAX_IPC_CHARS};

/// Pending items kept at most (the oldest is dropped).
pub const QUEUE_LIMIT: usize = 12;

#[derive(Default)]
struct State {
    q: VecDeque<(u64, Vec<u16>)>,
    stop: bool,
}

#[derive(Default)]
pub struct IpcClient {
    shared: Arc<(Mutex<State>, Condvar)>,
    th: Mutex<Option<JoinHandle<()>>>,
}

/// High 32 bits: process id; low 32 bits: commit id.
pub fn make_commit_id(pid: u32, id: u64) -> u64 {
    ((pid as u64) << 32) | (id & 0xFFFF_FFFF)
}

/// Header + UTF-16 payload exactly as the C++ builds the WM_COPYDATA buffer.
pub fn build_payload(commit_id: u64, text: &[u16]) -> Vec<u8> {
    let h = IpcHeader { kind: IPC_KIND_SPEECH_COMMIT as u32, length_chars: text.len() as u32, commit_id, ..Default::default() };
    let mut buf = Vec::with_capacity(24 + text.len() * 2);
    buf.extend_from_slice(&h.to_bytes());
    for &c in text {
        buf.extend_from_slice(&c.to_le_bytes());
    }
    buf
}

/// Push with the bounded-queue policy (drop the oldest pending item when full).
fn push_bounded(q: &mut VecDeque<(u64, Vec<u16>)>, item: (u64, Vec<u16>)) {
    if q.len() >= QUEUE_LIMIT {
        q.pop_front();
    }
    q.push_back(item);
}

impl IpcClient {
    pub fn send_speech(&self, id: u64, text: &[char]) {
        if text.is_empty() || text.len() > MAX_IPC_CHARS {
            return;
        }
        let w = bgtv_core::vn_text::u32_to_u16(text);
        let commit_id = make_commit_id(unsafe { GetCurrentProcessId() }, id);
        let (m, cv) = &*self.shared;
        let Ok(mut st) = m.lock() else { return };
        push_bounded(&mut st.q, (commit_id, w));
        if let Ok(mut th) = self.th.lock() {
            if th.is_none() {
                let shared = Arc::clone(&self.shared);
                *th = std::thread::Builder::new().name("bgtv-ipc".into()).spawn(move || run(shared)).ok();
            }
        }
        cv.notify_one();
    }

    pub fn stop(&self) {
        let (m, cv) = &*self.shared;
        if let Ok(mut st) = m.lock() {
            st.stop = true;
        }
        cv.notify_all();
        let th = self.th.lock().ok().and_then(|mut t| t.take());
        if let Some(t) = th {
            let _ = t.join();
        }
        if let Ok(mut st) = m.lock() {
            st.stop = false;
            st.q.clear();
        }
    }
}

impl Drop for IpcClient {
    fn drop(&mut self) {
        self.stop();
    }
}

fn run(shared: Arc<(Mutex<State>, Condvar)>) {
    let class = wz(BROKER_WINDOW_CLASS);
    let (m, cv) = &*shared;
    loop {
        let item = {
            let Ok(mut st) = m.lock() else { return };
            while !st.stop && st.q.is_empty() {
                st = match cv.wait(st) {
                    Ok(g) => g,
                    Err(_) => return,
                };
            }
            if st.stop {
                return;
            }
            match st.q.pop_front() {
                Some(i) => i,
                None => continue,
            }
        };
        let Ok(broker) = (unsafe { FindWindowW(PCWSTR(class.as_ptr()), PCWSTR::null()) }) else { continue };
        if broker.is_invalid() {
            continue;
        }
        let mut buf = build_payload(item.0, &item.1);
        let cds = COPYDATASTRUCT { dwData: IPC_KIND_SPEECH_COMMIT, cbData: buf.len() as u32, lpData: buf.as_mut_ptr() as *mut _ };
        let mut res = 0usize;
        unsafe {
            SendMessageTimeoutW(
                broker,
                WM_COPYDATA,
                WPARAM(0),
                LPARAM(&cds as *const COPYDATASTRUCT as isize),
                SMTO_ABORTIFHUNG | SMTO_BLOCK,
                500,
                Some(&mut res),
            );
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn payload_layout() {
        let p = build_payload(make_commit_id(0x1234, 0x1_0000_0007), &[0x0078, 0x1EC7]);
        assert_eq!(p.len(), 24 + 4);
        assert_eq!(&p[0..4], b"BGTV");
        assert_eq!(u32::from_le_bytes(p[8..12].try_into().unwrap()), 0x42470001);
        assert_eq!(u32::from_le_bytes(p[12..16].try_into().unwrap()), 2);
        assert_eq!(u64::from_le_bytes(p[16..24].try_into().unwrap()), 0x0000_1234_0000_0007);
        assert_eq!(&p[24..], &[0x78, 0x00, 0xC7, 0x1E]);
    }

    #[test]
    fn bounded_queue_drops_oldest() {
        let mut q = VecDeque::new();
        for i in 0..20u64 {
            push_bounded(&mut q, (i, vec![]));
        }
        assert_eq!(q.len(), QUEUE_LIMIT);
        assert_eq!(q.front().unwrap().0, 8);
        assert_eq!(q.back().unwrap().0, 19);
    }

    #[test]
    fn rejects_empty_and_oversized() {
        let c = IpcClient::default();
        c.send_speech(1, &[]);
        c.send_speech(1, &vec!['a'; MAX_IPC_CHARS + 1]);
        assert!(c.th.lock().unwrap().is_none());
        assert!(c.shared.0.lock().unwrap().q.is_empty());
    }
}
