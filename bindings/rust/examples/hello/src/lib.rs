use nacar_sys::{
    nacar_app, nacar_app_create, nacar_app_desc, nacar_app_destroy, nacar_app_id, nacar_result,
    nacar_str, nacar_version, nacar_version_get,
};
use std::mem::size_of;
use std::ptr;
use std::slice;
use std::str;

pub const EXPECTED_VERSION: &str = "0.1.0";
const APP_ID: &str = "dev.nacar.hello";
const INVALID_APP_ID_CODE: &str = "abi.invalid-app-id";
const INVALID_APP_ID_MESSAGE: &str = "Invalid app id, expected reverse-DNS like dev.nacar.app";
const NULL_ARGUMENT_CODE: &str = "abi.null-argument";
const NULL_ARGUMENT_MESSAGE: &str = "A required pointer argument is null";

pub fn run() -> Result<String, String> {
    let version = version_text(unsafe { nacar_version_get() });
    require(
        version == EXPECTED_VERSION,
        format!("nacar_version_get returned {version}, expected {EXPECTED_VERSION}"),
    )?;

    let mut app: *mut nacar_app = ptr::null_mut();
    let created = unsafe { nacar_app_create(&descriptor(APP_ID), &mut app) };
    require(created.ok == 1, "a valid app id was rejected")?;
    require(
        text(created.error_code)?.is_empty(),
        "a success has an empty error code",
    )?;
    require(!app.is_null(), "a successful create returned no handle")?;
    let id = text(unsafe { nacar_app_id(app) })?;
    require(
        id == APP_ID,
        format!("nacar_app_id returned {id}, expected {APP_ID}"),
    )?;
    unsafe { nacar_app_destroy(app) };
    unsafe { nacar_app_destroy(ptr::null_mut()) };

    let mut rejected_app: *mut nacar_app = ptr::null_mut();
    let rejected = unsafe { nacar_app_create(&descriptor(""), &mut rejected_app) };
    expect_failure(rejected, INVALID_APP_ID_CODE, INVALID_APP_ID_MESSAGE)?;
    require(
        rejected_app.is_null(),
        "a rejected create left the output set",
    )?;

    let missing_output = unsafe { nacar_app_create(&descriptor(APP_ID), ptr::null_mut()) };
    expect_failure(missing_output, NULL_ARGUMENT_CODE, NULL_ARGUMENT_MESSAGE)?;

    Ok(format!(
        "nacar {version} hello world: app {APP_ID} created and destroyed, invalid id and null output rejected"
    ))
}

fn version_text(version: nacar_version) -> String {
    format!("{}.{}.{}", version.major, version.minor, version.patch)
}

fn descriptor(id: &str) -> nacar_app_desc {
    nacar_app_desc {
        struct_size: size_of::<nacar_app_desc>() as u32,
        id: borrowed(id),
    }
}

fn borrowed(value: &str) -> nacar_str {
    nacar_str {
        data: value.as_ptr().cast(),
        size: value.len(),
    }
}

fn text(value: nacar_str) -> Result<String, String> {
    if value.size == 0 {
        return Ok(String::new());
    }
    require(
        !value.data.is_null(),
        "nacar returned a null string with a non-zero size",
    )?;
    let bytes = unsafe { slice::from_raw_parts(value.data.cast::<u8>(), value.size) };
    str::from_utf8(bytes)
        .map(str::to_owned)
        .map_err(|error| format!("nacar returned text that is not UTF-8: {error}"))
}

fn expect_failure(result: nacar_result, code: &str, message: &str) -> Result<(), String> {
    require(
        result.ok == 0,
        format!("a call that should fail returned ok {}", result.ok),
    )?;
    let actual_code = text(result.error_code)?;
    require(
        actual_code == code,
        format!("error code {actual_code}, expected {code}"),
    )?;
    let actual_message = text(result.error_message)?;
    require(
        actual_message == message,
        format!("error message {actual_message}, expected {message}"),
    )
}

fn require(condition: bool, message: impl Into<String>) -> Result<(), String> {
    if condition {
        Ok(())
    } else {
        Err(message.into())
    }
}

#[cfg(test)]
mod tests {
    #[test]
    fn hello_world_passes() {
        super::run().expect("the hello world checks pass");
    }
}
