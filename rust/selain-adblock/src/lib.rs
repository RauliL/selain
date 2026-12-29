//! C ABI around Brave's adblock-rust engine.
//!
//! The Engine is not `Send` with the default `single-thread` feature, so every
//! handle must be created, queried, and destroyed on one thread.

use std::collections::HashSet;
use std::ffi::{CStr, CString};
use std::os::raw::c_char;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr;
use std::slice;

use adblock::lists::{FilterFormat, FilterSet, ParseOptions};
use adblock::request::Request;
use adblock::Engine;

/// One filter list passed from C++.
#[repr(C)]
pub struct SelainAdblockList {
    pub text: *const c_char,
    /// 0 = Adblock Plus / EasyList, 1 = hosts.
    pub format: i32,
}

pub struct SelainAdblockEngine {
    engine: Engine,
}

fn cstr<'a>(ptr: *const c_char) -> Option<&'a str> {
    if ptr.is_null() {
        return None;
    }
    unsafe { CStr::from_ptr(ptr) }.to_str().ok()
}

fn string_list(ptr: *const *const c_char, len: usize) -> Vec<String> {
    if ptr.is_null() || len == 0 {
        return Vec::new();
    }
    let items = unsafe { slice::from_raw_parts(ptr, len) };
    items
        .iter()
        .filter_map(|item| cstr(*item).map(str::to_owned))
        .collect()
}

fn to_c_string(text: String) -> *mut c_char {
    CString::new(text)
        .unwrap_or_else(|_| CString::new("").expect("empty CString"))
        .into_raw()
}

fn parse_format(format: i32) -> FilterFormat {
    if format == 1 {
        FilterFormat::Hosts
    } else {
        FilterFormat::Standard
    }
}

fn build_engine(lists: &[SelainAdblockList]) -> Engine {
    let mut set = FilterSet::new(false);
    for list in lists {
        let Some(text) = cstr(list.text) else {
            continue;
        };
        if text.is_empty() {
            continue;
        }
        let opts = ParseOptions {
            format: parse_format(list.format),
            ..ParseOptions::default()
        };
        set.add_filter_list(text.to_owned(), opts);
    }
    Engine::new_with_filter_set(set)
}

/// Creates an engine from filter lists. Returns null on panic.
#[no_mangle]
pub extern "C" fn selain_adblock_engine_create_from_lists(
    lists: *const SelainAdblockList,
    count: usize,
) -> *mut SelainAdblockEngine {
    catch_unwind(AssertUnwindSafe(|| {
        let slice = if lists.is_null() || count == 0 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(lists, count) }
        };
        Box::into_raw(Box::new(SelainAdblockEngine {
            engine: build_engine(slice),
        }))
    }))
    .unwrap_or(ptr::null_mut())
}

/// Deserializes an engine previously produced by serialize. Returns null on error.
#[no_mangle]
pub extern "C" fn selain_adblock_engine_deserialize(
    data: *const u8,
    len: usize,
) -> *mut SelainAdblockEngine {
    catch_unwind(AssertUnwindSafe(|| {
        if data.is_null() || len == 0 {
            return ptr::null_mut();
        }
        let bytes = unsafe { slice::from_raw_parts(data, len) };
        let mut engine = Engine::default();
        if engine.deserialize(bytes).is_err() {
            return ptr::null_mut();
        }
        Box::into_raw(Box::new(SelainAdblockEngine { engine }))
    }))
    .unwrap_or(ptr::null_mut())
}

/// Serializes the engine. On success writes a buffer that must be freed with
/// `selain_adblock_bytes_free`. Returns 0 on success.
#[no_mangle]
pub extern "C" fn selain_adblock_engine_serialize(
    engine: *const SelainAdblockEngine,
    out_data: *mut *mut u8,
    out_len: *mut usize,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if engine.is_null() || out_data.is_null() || out_len.is_null() {
            return -1;
        }
        let bytes = unsafe { &*engine }.engine.serialize();
        let mut boxed = bytes.into_boxed_slice();
        let len = boxed.len();
        let ptr = boxed.as_mut_ptr();
        std::mem::forget(boxed);
        unsafe {
            *out_data = ptr;
            *out_len = len;
        }
        0
    }))
    .unwrap_or(-1)
}

/// Returns 1 if the request should be blocked, 0 otherwise.
#[no_mangle]
pub extern "C" fn selain_adblock_engine_should_block(
    engine: *const SelainAdblockEngine,
    url: *const c_char,
    source_url: *const c_char,
    request_type: *const c_char,
    method: *const c_char,
) -> i32 {
    catch_unwind(AssertUnwindSafe(|| {
        if engine.is_null() {
            return 0;
        }
        let Some(url) = cstr(url) else {
            return 0;
        };
        let source_url = cstr(source_url).unwrap_or("");
        let request_type = cstr(request_type).unwrap_or("other");
        let method = cstr(method).unwrap_or("GET");
        let Ok(request) = Request::new(url, source_url, request_type, method) else {
            return 0;
        };
        i32::from(
            unsafe { &*engine }
                .engine
                .check_network_request(&request)
                .should_block(),
        )
    }))
    .unwrap_or(0)
}

/// Returns URL-specific cosmetic resources as JSON. Caller frees with
/// `selain_adblock_string_free`.
#[no_mangle]
pub extern "C" fn selain_adblock_engine_cosmetic_resources(
    engine: *const SelainAdblockEngine,
    url: *const c_char,
) -> *mut c_char {
    catch_unwind(AssertUnwindSafe(|| {
        if engine.is_null() {
            return to_c_string(
                "{\"hide_selectors\":[],\"procedural_actions\":[],\"exceptions\":[],\"injected_script\":\"\",\"generichide\":false}"
                    .to_owned(),
            );
        }
        let url = cstr(url).unwrap_or("");
        let resources = unsafe { &*engine }.engine.url_cosmetic_resources(url);
        let json = serde_json::to_string(&resources).unwrap_or_else(|_| {
            "{\"hide_selectors\":[],\"procedural_actions\":[],\"exceptions\":[],\"injected_script\":\"\",\"generichide\":false}"
                .to_owned()
        });
        to_c_string(json)
    }))
    .unwrap_or(ptr::null_mut())
}

/// Returns generic hide selectors as a JSON array. Caller frees with
/// `selain_adblock_string_free`.
#[no_mangle]
pub extern "C" fn selain_adblock_engine_hidden_class_id_selectors(
    engine: *const SelainAdblockEngine,
    classes: *const *const c_char,
    classes_len: usize,
    ids: *const *const c_char,
    ids_len: usize,
    exceptions: *const *const c_char,
    exceptions_len: usize,
) -> *mut c_char {
    catch_unwind(AssertUnwindSafe(|| {
        if engine.is_null() {
            return to_c_string("[]".to_owned());
        }
        let class_list = string_list(classes, classes_len);
        let id_list = string_list(ids, ids_len);
        let exception_list: HashSet<String> =
            string_list(exceptions, exceptions_len).into_iter().collect();
        let selectors = unsafe { &*engine }.engine.hidden_class_id_selectors(
            class_list,
            id_list,
            &exception_list,
        );
        let json = serde_json::to_string(&selectors).unwrap_or_else(|_| "[]".to_owned());
        to_c_string(json)
    }))
    .unwrap_or(ptr::null_mut())
}

#[no_mangle]
pub extern "C" fn selain_adblock_engine_destroy(engine: *mut SelainAdblockEngine) {
    if engine.is_null() {
        return;
    }
    drop(unsafe { Box::from_raw(engine) });
}

#[no_mangle]
pub extern "C" fn selain_adblock_string_free(text: *mut c_char) {
    if text.is_null() {
        return;
    }
    drop(unsafe { CString::from_raw(text) });
}

#[no_mangle]
pub extern "C" fn selain_adblock_bytes_free(data: *mut u8, len: usize) {
    if data.is_null() {
        return;
    }
    drop(unsafe { Box::from_raw(std::ptr::slice_from_raw_parts_mut(data, len)) });
}
