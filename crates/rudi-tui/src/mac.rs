//! macOS: Medientasten und Kontrollzentrum für die TUI.
//!
//! souvlaki meldet ruDI.FM an, die Tastendrücke kommen aber nur an, wenn es eine NSApplication gibt
//! und die Ereignisschleife des Hauptthreads läuft. Ein Terminalprogramm hat beides nicht.

use std::ffi::{CStr, c_char, c_void};

type Id = *mut c_void;

#[link(name = "objc")]
unsafe extern "C" {
    fn objc_getClass(name: *const c_char) -> Id;
    fn sel_registerName(name: *const c_char) -> *const c_void;
    fn objc_msgSend();
    fn objc_autoreleasePoolPush() -> *mut c_void;
    fn objc_autoreleasePoolPop(pool: *mut c_void);
}

#[link(name = "AppKit", kind = "framework")]
unsafe extern "C" {}

#[link(name = "CoreFoundation", kind = "framework")]
unsafe extern "C" {
    static kCFRunLoopDefaultMode: *const c_void;
    fn CFRunLoopRunInMode(mode: *const c_void, seconds: f64, return_after_source_handled: u8) -> i32;
}

const HANDLED_SOURCE: i32 = 4; // kCFRunLoopRunHandledSource
const POLICY_PROHIBITED: isize = 2; // NSApplicationActivationPolicyProhibited: kein Dock-Symbol, kein Fokus

/// SAFETY: `receiver` muss `selector` ohne Argumente kennen und ein Objekt oder nichts zurückgeben.
unsafe fn send(receiver: Id, selector: &CStr) -> Id {
    unsafe {
        let f: unsafe extern "C" fn(Id, *const c_void) -> Id = std::mem::transmute(objc_msgSend as *const c_void);
        f(receiver, sel_registerName(selector.as_ptr()))
    }
}

/// Einmal im Hauptthread aufrufen, bevor die Sitzung startet.
pub fn init() {
    // SAFETY: Klassen und Selektoren gehören zu AppKit, Signaturen laut Apple-Dokumentation.
    unsafe {
        let pool = objc_autoreleasePoolPush();
        let app = send(objc_getClass(c"NSApplication".as_ptr()), c"sharedApplication");
        if !app.is_null() {
            let set_policy: unsafe extern "C" fn(Id, *const c_void, isize) -> i8 = std::mem::transmute(objc_msgSend as *const c_void);
            set_policy(app, sel_registerName(c"setActivationPolicy:".as_ptr()), POLICY_PROHIBITED);
            send(app, c"finishLaunching");
        }
        objc_autoreleasePoolPop(pool);
    }
}

/// Wartende Systemereignisse abarbeiten, kehrt sofort zurück. Nur im Hauptthread aufrufen.
pub fn pump() {
    // SAFETY: Hauptthread, Dauer 0.
    unsafe {
        let pool = objc_autoreleasePoolPush();
        for _ in 0..16 {
            if CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.0, 1) != HANDLED_SOURCE {
                break;
            }
        }
        objc_autoreleasePoolPop(pool);
    }
}
