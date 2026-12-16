#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct nacar_str {
    pub data: *const ::core::ffi::c_char,
    pub size: usize,
}
#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct nacar_result {
    pub ok: i32,
    pub error_code: nacar_str,
    pub error_message: nacar_str,
}
#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct nacar_version {
    pub major: u32,
    pub minor: u32,
    pub patch: u32,
}
#[repr(C)]
#[derive(Debug, Copy, Clone)]
pub struct nacar_app_desc {
    pub struct_size: u32,
    pub id: nacar_str,
}
#[repr(C)]
#[derive(Debug)]
pub struct nacar_app {
    _unused: [u8; 0],
}
unsafe extern "C" {
    pub fn nacar_version_get() -> nacar_version;
}
unsafe extern "C" {
    pub fn nacar_app_create(
        desc: *const nacar_app_desc,
        out_app: *mut *mut nacar_app,
    ) -> nacar_result;
}
unsafe extern "C" {
    pub fn nacar_app_destroy(app: *mut nacar_app);
}
unsafe extern "C" {
    pub fn nacar_app_id(app: *const nacar_app) -> nacar_str;
}
