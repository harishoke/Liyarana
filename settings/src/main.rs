// The settings window for LiyanaSekara.
//
// It is a separate process from the tray host on purpose: the host is a keyboard
// hook that must never wait on a window, and this is the only part of the app
// that has one. Everything the window knows comes from the registry the host
// already reads (`HKCU\Software\LiyanaSekara`), and every change is written there
// and then announced with a broadcast message, which is how a running host picks
// it up without being restarted.

#![windows_subsystem = "windows"]

use std::cell::RefCell;
use std::rc::Rc;

use slint::{ModelRc, VecModel};
use windows_sys::Win32::Foundation::HWND;
use windows_sys::Win32::System::Registry::{
    RegDeleteKeyValueW, RegGetValueW, RegSetKeyValueW, HKEY_CURRENT_USER, REG_DWORD, REG_SZ,
    RRF_RT_REG_DWORD,
};
use windows_sys::Win32::UI::Shell::ShellExecuteW;
use windows_sys::Win32::UI::WindowsAndMessaging::{
    PostMessageW, RegisterWindowMessageW, SW_SHOWNORMAL,
};

slint::include_modules!();

const CONFIG_KEY: &str = "Software\\LiyanaSekara";
const RUN_KEY: &str = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const RUN_VALUE: &str = "LiyanaSekara";
const PERSONALIZE_KEY: &str = "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

const MODE_PHONETIC: i32 = 0;
const MODE_LEGACY: i32 = 1;
const THEME_SYSTEM: i32 = 0;
const THEME_LIGHT: i32 = 1;
const THEME_DARK: i32 = 2;

fn wide(text: &str) -> Vec<u16> {
    text.encode_utf16().chain(std::iter::once(0)).collect()
}

fn read_dword(key: &str, name: &str, fallback: i32) -> i32 {
    let key = wide(key);
    let name = wide(name);
    let mut value: u32 = 0;
    let mut size = std::mem::size_of::<u32>() as u32;
    let status = unsafe {
        RegGetValueW(
            HKEY_CURRENT_USER,
            key.as_ptr(),
            name.as_ptr(),
            RRF_RT_REG_DWORD,
            std::ptr::null_mut(),
            (&mut value as *mut u32).cast(),
            &mut size,
        )
    };
    if status != 0 {
        fallback
    } else {
        value as i32
    }
}

/// One DWORD, written where the host already reads it. RegSetKeyValueW creates
/// the key on first use, so there is no open/create dance to keep in step.
fn write_dword(key: &str, name: &str, value: i32) {
    let path = wide(key);
    let name = wide(name);
    let bytes = (value as u32).to_le_bytes();
    unsafe {
        RegSetKeyValueW(
            HKEY_CURRENT_USER,
            path.as_ptr(),
            name.as_ptr(),
            REG_DWORD,
            bytes.as_ptr().cast(),
            bytes.len() as u32,
        );
    }
}

fn run_value() -> Option<String> {
    let key = wide(RUN_KEY);
    let name = wide(RUN_VALUE);
    let mut buffer = [0u16; 1024];
    let mut size = std::mem::size_of_val(&buffer) as u32;
    let status = unsafe {
        RegGetValueW(
            HKEY_CURRENT_USER,
            key.as_ptr(),
            name.as_ptr(),
            windows_sys::Win32::System::Registry::RRF_RT_REG_SZ,
            std::ptr::null_mut(),
            buffer.as_mut_ptr().cast(),
            &mut size,
        )
    };
    if status != 0 {
        return None;
    }
    let len = buffer
        .iter()
        .position(|ch| *ch == 0)
        .unwrap_or(buffer.len());
    Some(String::from_utf16_lossy(&buffer[..len]))
}

fn set_run_value(path: Option<&str>) {
    let key = wide(RUN_KEY);
    let name = wide(RUN_VALUE);
    match path {
        Some(path) => {
            let value = wide(path);
            unsafe {
                RegSetKeyValueW(
                    HKEY_CURRENT_USER,
                    key.as_ptr(),
                    name.as_ptr(),
                    REG_SZ,
                    value.as_ptr().cast(),
                    (value.len() * std::mem::size_of::<u16>()) as u32,
                );
            }
        }
        None => unsafe {
            RegDeleteKeyValueW(HKEY_CURRENT_USER, key.as_ptr(), name.as_ptr());
        },
    }
}

fn system_wants_dark() -> bool {
    read_dword(PERSONALIZE_KEY, "AppsUseLightTheme", 1) == 0
}

fn resolve_dark(theme: i32) -> bool {
    match theme {
        THEME_DARK => true,
        THEME_LIGHT => false,
        _ => system_wants_dark(),
    }
}

/// Tells a running tray host that the config changed. The host registers the
/// same message name, so both sides agree without sharing anything else.
fn announce_change() {
    let name = wide("LiyanaSekaraReloadConfig");
    let message = unsafe { RegisterWindowMessageW(name.as_ptr()) };
    if message != 0 {
        // HWND_BROADCAST: every top-level window, which includes the tray host.
        let broadcast: HWND = 0xffff as *mut std::ffi::c_void;
        unsafe {
            PostMessageW(broadcast, message, 0, 0);
        }
    }
}

fn open_url(url: &str) {
    let operation = wide("open");
    let url = wide(url);
    unsafe {
        ShellExecuteW(
            std::ptr::null_mut(),
            operation.as_ptr(),
            url.as_ptr(),
            std::ptr::null(),
            std::ptr::null(),
            SW_SHOWNORMAL,
        );
    }
}

/// The keymap page: the engine's own tables, in the order the engine reads them,
/// with the groups the documentation uses.
fn keymap_rows() -> Vec<KeyRow> {
    use sinhala_tables::{KeyEntry, CONSONANTS, INDEPENDENT_VOWELS, MARKS, VOWEL_SIGNS};

    fn group(rows: &mut Vec<KeyRow>, text: &str) {
        rows.push(KeyRow {
            key: slint::SharedString::default(),
            letter: slint::SharedString::default(),
            group: text.into(),
        });
    }

    fn entries(rows: &mut Vec<KeyRow>, list: &[KeyEntry]) {
        for entry in list {
            rows.push(KeyRow {
                key: entry.key.into(),
                letter: entry.out.into(),
                group: slint::SharedString::default(),
            });
        }
    }

    let mut rows = Vec::new();
    group(&mut rows, "Vowels");
    entries(&mut rows, INDEPENDENT_VOWELS);
    group(&mut rows, "Consonants");
    entries(&mut rows, CONSONANTS);
    group(&mut rows, "Vowel signs");
    entries(&mut rows, VOWEL_SIGNS);
    group(&mut rows, "Marks and joiners");
    entries(&mut rows, MARKS);
    rows
}

struct State {
    startup_check: bool,
    double_tap_shift: bool,
    ctrl_alt_l: bool,
    run_at_signin: bool,
    mode: i32,
    theme: i32,
}

impl State {
    fn load() -> State {
        let mode = {
            let value = read_dword(CONFIG_KEY, "Mode", MODE_PHONETIC);
            if value == MODE_PHONETIC || value == MODE_LEGACY {
                value
            } else {
                MODE_PHONETIC
            }
        };
        let theme = {
            let value = read_dword(CONFIG_KEY, "Theme", THEME_SYSTEM);
            if (THEME_SYSTEM..=THEME_DARK).contains(&value) {
                value
            } else {
                THEME_SYSTEM
            }
        };
        State {
            startup_check: read_dword(CONFIG_KEY, "StartupCheck", 1) != 0,
            double_tap_shift: read_dword(CONFIG_KEY, "DoubleTapShift", 1) != 0,
            ctrl_alt_l: read_dword(CONFIG_KEY, "CtrlAltL", 1) != 0,
            run_at_signin: run_value().is_some(),
            mode,
            theme,
        }
    }

    fn save(&self) {
        write_dword(CONFIG_KEY, "StartupCheck", self.startup_check as i32);
        write_dword(CONFIG_KEY, "DoubleTapShift", self.double_tap_shift as i32);
        write_dword(CONFIG_KEY, "CtrlAltL", self.ctrl_alt_l as i32);
        write_dword(CONFIG_KEY, "Mode", self.mode);
        write_dword(CONFIG_KEY, "Theme", self.theme);
        announce_change();
    }

    fn hook_path() -> String {
        let mut path = std::env::current_exe().unwrap_or_default();
        path.set_file_name("liyanasekara-hook.exe");
        path.to_string_lossy().into_owned()
    }
}

fn push_state(ui: &AppWindow, state: &State) {
    ui.set_startup_check(state.startup_check);
    ui.set_double_tap_shift(state.double_tap_shift);
    ui.set_ctrl_alt_l(state.ctrl_alt_l);
    ui.set_run_at_signin(state.run_at_signin);
    ui.set_mode(state.mode);
    ui.set_theme(state.theme);
    ui.set_dark(resolve_dark(state.theme));
}

/// A line in `%LOCALAPPDATA%\LiyanaSekara\settings.log`.
///
/// The window is a windowed-subsystem process: when it fails to start, there is
/// no console to say why, and the user only sees that nothing happened. This is
/// what makes that failure answerable - the sandbox test reads the same file.
fn log_line(text: &str) {
    use std::io::Write;
    let Some(base) = std::env::var_os("LOCALAPPDATA") else {
        return;
    };
    let dir = std::path::PathBuf::from(base).join("LiyanaSekara");
    let _ = std::fs::create_dir_all(&dir);
    if let Ok(mut file) = std::fs::OpenOptions::new()
        .create(true)
        .append(true)
        .open(dir.join("settings.log"))
    {
        let _ = writeln!(file, "{text}");
    }
}

fn main() -> Result<(), slint::PlatformError> {
    log_line(&format!("start version={}", env!("CARGO_PKG_VERSION")));
    std::panic::set_hook(Box::new(|info| {
        log_line(&format!("panic: {info}"));
    }));
    let ui = match AppWindow::new() {
        Ok(ui) => ui,
        Err(error) => {
            log_line(&format!("window creation failed: {error}"));
            return Err(error);
        }
    };
    let state = Rc::new(RefCell::new(State::load()));

    ui.set_version(env!("CARGO_PKG_VERSION").into());
    ui.set_licence(include_str!("../../LICENSE").into());
    ui.set_keymap(ModelRc::new(VecModel::from(keymap_rows())));
    push_state(&ui, &state.borrow());

    {
        let ui_weak = ui.as_weak();
        let state = state.clone();
        ui.on_toggle_startup(move || {
            let mut state = state.borrow_mut();
            state.startup_check = !state.startup_check;
            state.save();
            if let Some(ui) = ui_weak.upgrade() {
                push_state(&ui, &state);
            }
        });
    }

    {
        let ui_weak = ui.as_weak();
        let state = state.clone();
        ui.on_toggle_shift(move || {
            let mut state = state.borrow_mut();
            state.double_tap_shift = !state.double_tap_shift;
            state.save();
            if let Some(ui) = ui_weak.upgrade() {
                push_state(&ui, &state);
            }
        });
    }

    {
        let ui_weak = ui.as_weak();
        let state = state.clone();
        ui.on_toggle_hotkey(move || {
            let mut state = state.borrow_mut();
            state.ctrl_alt_l = !state.ctrl_alt_l;
            state.save();
            if let Some(ui) = ui_weak.upgrade() {
                push_state(&ui, &state);
            }
        });
    }

    {
        let ui_weak = ui.as_weak();
        let state = state.clone();
        ui.on_toggle_run(move || {
            let mut state = state.borrow_mut();
            state.run_at_signin = !state.run_at_signin;
            if state.run_at_signin {
                set_run_value(Some(&State::hook_path()));
            } else {
                set_run_value(None);
            }
            state.save();
            if let Some(ui) = ui_weak.upgrade() {
                push_state(&ui, &state);
            }
        });
    }

    {
        let ui_weak = ui.as_weak();
        let state = state.clone();
        ui.on_choose_mode(move |mode| {
            let mut state = state.borrow_mut();
            state.mode = if mode == MODE_LEGACY {
                MODE_LEGACY
            } else {
                MODE_PHONETIC
            };
            state.save();
            if let Some(ui) = ui_weak.upgrade() {
                push_state(&ui, &state);
            }
        });
    }

    {
        let ui_weak = ui.as_weak();
        let state = state.clone();
        ui.on_choose_theme(move |theme| {
            let mut state = state.borrow_mut();
            state.theme = if (THEME_LIGHT..=THEME_DARK).contains(&theme) {
                theme
            } else {
                THEME_SYSTEM
            };
            state.save();
            if let Some(ui) = ui_weak.upgrade() {
                push_state(&ui, &state);
            }
        });
    }

    ui.on_open_url(|url| open_url(&url));

    let result = ui.run();
    match &result {
        Ok(()) => log_line("closed"),
        Err(error) => log_line(&format!("run failed: {error}")),
    }
    result
}
