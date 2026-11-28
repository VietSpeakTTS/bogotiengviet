//! InputCoordinator: one owner (TSF, Hook, Floating or None) per focus context (port of coordinator.hpp).
use std::sync::Mutex;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum AdapterId {
    #[default]
    None,
    Tsf,
    Hook,
    Floating,
}

#[derive(Debug)]
struct Inner {
    context_id: u64,
    owner: AdapterId,
    generation: u64,
}

#[derive(Debug)]
pub struct InputCoordinator {
    m: Mutex<Inner>,
}

impl Default for InputCoordinator {
    fn default() -> Self {
        Self { m: Mutex::new(Inner { context_id: 0, owner: AdapterId::None, generation: 1 }) }
    }
}

impl InputCoordinator {
    pub fn new() -> Self {
        Self::default()
    }
    fn lock(&self) -> std::sync::MutexGuard<'_, Inner> {
        self.m.lock().unwrap_or_else(|e| e.into_inner())
    }
    /// Claim the lease for a focus context. A new owner invalidates the previous one by
    /// bumping the lease generation, so the old owner's session must reset.
    pub fn claim(&self, context_id: u64, owner: AdapterId) -> u64 {
        let mut g = self.lock();
        if g.context_id != context_id || g.owner != owner {
            g.context_id = context_id;
            g.owner = owner;
            g.generation += 1;
        }
        g.generation
    }
    pub fn release(&self, context_id: u64, owner: AdapterId) {
        let mut g = self.lock();
        if g.context_id == context_id && g.owner == owner {
            g.owner = AdapterId::None;
            g.generation += 1;
        }
    }
    /// A key observed by `observer` may only reach an engine if observer owns the context.
    pub fn should_handle(&self, context_id: u64, observer: AdapterId) -> bool {
        let g = self.lock();
        g.owner != AdapterId::None && g.context_id == context_id && g.owner == observer
    }
    pub fn owner(&self) -> AdapterId {
        self.lock().owner
    }
    pub fn generation(&self) -> u64 {
        self.lock().generation
    }
}
