//! C ABI consumed by the Windows keyboard hook.
//!
//! The shim never allocates, never owns a `String`, and never sees a Rust type.
//! Text is returned as UTF-16 in a buffer owned by the engine and valid until the
//! next call on the same handle, which matches how a composition is applied:
//! immediately, then forgotten.

use std::os::raw::{c_char, c_void};
use std::panic::{catch_unwind, AssertUnwindSafe};

use crate::{Engine, Mode, Step};

/// Mirrors `Step`.
#[repr(u32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum StepKind {
    Compose = 0,
    Commit = 1,
    PassThrough = 2,
    Consume = 3,
    Error = 4,
}

#[repr(C)]
pub struct SinhalaResult {
    pub kind: u32,
    /// UTF-16 code units, NUL terminated. Owned by the engine.
    pub utf16: *const u16,
    /// Length in code units, excluding the terminator.
    pub len: usize,
    /// Compose results only: a further keystroke could rewrite this render,
    /// so the host may hold the step instead of typing it out. Zero for every
    /// other kind.
    pub unstable: u32,
}

/// Handle handed across the ABI. Opaque to callers.
pub struct SinhalaEngine {
    engine: Engine,
    out: Vec<u16>,
}

impl SinhalaEngine {
    fn record(&mut self, step: Step, unstable: bool) -> SinhalaResult {
        self.out.clear();
        let kind = match step {
            Step::Compose(text) => {
                self.out.extend(text.encode_utf16());
                StepKind::Compose
            }
            Step::Commit(text) => {
                self.out.extend(text.encode_utf16());
                StepKind::Commit
            }
            Step::PassThrough => StepKind::PassThrough,
            Step::Consume => StepKind::Consume,
        };
        self.out.push(0);
        SinhalaResult {
            kind: kind as u32,
            utf16: self.out.as_ptr(),
            len: self.out.len() - 1,
            unstable: (kind == StepKind::Compose && unstable) as u32,
        }
    }

    fn error(&mut self) -> SinhalaResult {
        self.out.clear();
        self.out.push(0);
        SinhalaResult {
            kind: StepKind::Error as u32,
            utf16: self.out.as_ptr(),
            len: 0,
            unstable: 0,
        }
    }
}

fn with_engine<F>(handle: *mut c_void, body: F) -> SinhalaResult
where
    F: FnOnce(&mut SinhalaEngine) -> SinhalaResult,
{
    if handle.is_null() {
        return SinhalaResult {
            kind: StepKind::Error as u32,
            utf16: std::ptr::null(),
            len: 0,
            unstable: 0,
        };
    }
    let engine = unsafe { &mut *(handle as *mut SinhalaEngine) };
    match catch_unwind(AssertUnwindSafe(|| body(engine))) {
        Ok(result) => result,
        Err(_) => engine.error(),
    }
}

/// Creates an engine, or returns null for an unknown mode index.
#[no_mangle]
pub extern "C" fn sa_engine_new(mode: u32) -> *mut c_void {
    match Mode::from_index(mode) {
        Some(mode) => Box::into_raw(Box::new(SinhalaEngine {
            engine: Engine::new(mode),
            out: Vec::with_capacity(8),
        })) as *mut c_void,
        None => std::ptr::null_mut(),
    }
}

/// # Safety
/// `handle` must come from [`sa_engine_new`] and must not be used afterwards.
#[no_mangle]
pub unsafe extern "C" fn sa_engine_free(handle: *mut c_void) {
    if !handle.is_null() {
        drop(Box::from_raw(handle as *mut SinhalaEngine));
    }
}

/// Feeds one Unicode code point (a keystroke).
#[no_mangle]
pub extern "C" fn sa_engine_feed_cp(handle: *mut c_void, code_point: u32) -> SinhalaResult {
    with_engine(handle, |e| {
        let step = match char::from_u32(code_point) {
            Some(ch) => e.engine.feed_char(ch),
            None => Step::Consume,
        };
        let unstable = matches!(step, Step::Compose(_)) && e.engine.unstable();
        e.record(step, unstable)
    })
}

#[no_mangle]
pub extern "C" fn sa_engine_backspace(handle: *mut c_void) -> SinhalaResult {
    with_engine(handle, |e| {
        let step = e.engine.backspace();
        let unstable = matches!(step, Step::Compose(_)) && e.engine.unstable();
        e.record(step, unstable)
    })
}

#[no_mangle]
pub extern "C" fn sa_engine_flush(handle: *mut c_void) -> SinhalaResult {
    with_engine(handle, |e| {
        let step = e.engine.flush();
        e.record(step, false)
    })
}

#[no_mangle]
pub extern "C" fn sa_engine_reset(handle: *mut c_void) {
    with_engine(handle, |e| {
        e.engine.reset();
        SinhalaResult {
            kind: StepKind::Consume as u32,
            utf16: std::ptr::null(),
            len: 0,
            unstable: 0,
        }
    });
}

/// Non-zero while a composition is open.
#[no_mangle]
pub extern "C" fn sa_engine_has_composition(handle: *mut c_void) -> u32 {
    if handle.is_null() {
        return 0;
    }
    let engine = unsafe { &*(handle as *mut SinhalaEngine) };
    engine.engine.has_composition() as u32
}

/// Active mode index, or `u32::MAX` for a null handle.
#[no_mangle]
pub extern "C" fn sa_engine_mode(handle: *mut c_void) -> u32 {
    if handle.is_null() {
        return u32::MAX;
    }
    let engine = unsafe { &*(handle as *mut SinhalaEngine) };
    engine.engine.mode().index()
}

/// ABI version, bumped when the struct layouts change.
#[no_mangle]
pub extern "C" fn sa_abi_version() -> u32 {
    2
}

/// The crate version this engine was built from, as a NUL terminated UTF-8
/// string. Lets the Windows host compare itself against a release tag without
/// a second source of truth for the version.
#[no_mangle]
pub extern "C" fn sa_engine_version() -> *const c_char {
    concat!(env!("CARGO_PKG_VERSION"), "\0").as_ptr().cast()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn text(result: &SinhalaResult) -> String {
        let units = unsafe { std::slice::from_raw_parts(result.utf16, result.len) };
        String::from_utf16(units).expect("engine emits valid UTF-16")
    }

    #[test]
    fn compose_through_the_abi() {
        let handle = sa_engine_new(0);
        assert!(!handle.is_null());
        let result = sa_engine_feed_cp(handle, 'a' as u32);
        assert_eq!(result.kind, StepKind::Compose as u32);
        assert_eq!(text(&result), "අ");
        unsafe { sa_engine_free(handle) };
    }

    #[test]
    fn commit_carries_the_separator() {
        let handle = sa_engine_new(0);
        sa_engine_feed_cp(handle, 'k' as u32);
        sa_engine_feed_cp(handle, 'a' as u32);
        let result = sa_engine_feed_cp(handle, ' ' as u32);
        assert_eq!(result.kind, StepKind::Commit as u32);
        assert_eq!(text(&result), "ක ");
        unsafe { sa_engine_free(handle) };
    }

    #[test]
    fn legacy_output_mode_renders_through_the_abi() {
        let mode = Mode::LegacyOutput.index();
        let handle = sa_engine_new(mode);
        assert!(!handle.is_null());
        assert_eq!(sa_engine_mode(handle), mode);
        sa_engine_feed_cp(handle, 'k' as u32);
        sa_engine_feed_cp(handle, 'a' as u32);
        let result = sa_engine_flush(handle);
        assert_eq!(result.kind, StepKind::Commit as u32);
        assert_eq!(text(&result), crate::legacy_abhaya::to_legacy("ක"));
        unsafe { sa_engine_free(handle) };
    }

    #[test]
    fn unknown_mode_is_rejected() {
        assert!(sa_engine_new(99).is_null());
    }

    #[test]
    fn null_handle_is_safe() {
        let result = sa_engine_feed_cp(std::ptr::null_mut(), 'a' as u32);
        assert_eq!(result.kind, StepKind::Error as u32);
        assert_eq!(sa_engine_has_composition(std::ptr::null_mut()), 0);
    }

    #[test]
    fn invalid_code_point_is_swallowed() {
        let handle = sa_engine_new(0);
        let result = sa_engine_feed_cp(handle, 0x110000);
        assert_eq!(result.kind, StepKind::Consume as u32);
        unsafe { sa_engine_free(handle) };
    }

    #[test]
    fn version_matches_the_crate() {
        let raw = sa_engine_version();
        assert!(!raw.is_null());
        let version = unsafe { std::ffi::CStr::from_ptr(raw) }
            .to_str()
            .expect("version is UTF-8");
        assert_eq!(version, env!("CARGO_PKG_VERSION"));
    }
}
