#include <nacar/nacar.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int expectTrue(int condition, const char* name, int* failures)
{
  if (!condition) {
    (void)fputs("FAILED: ", stderr);
    (void)fputs(name, stderr);
    (void)fputs("\n", stderr);
    *failures += 1;
  }
  return condition;
}

static int sameText(struct nacar_str text, const char* expected)
{
  const size_t length = strlen(expected);
  return text.data != 0 && text.size == length &&
         memcmp(text.data, expected, length) == 0;
}

static struct nacar_app_desc descriptor(const char* id, uint32_t structSize)
{
  struct nacar_app_desc desc;
  desc.struct_size = structSize;
  desc.id.data = id;
  desc.id.size = strlen(id);
  return desc;
}

static void checkLayout(int* failures)
{
  expectTrue(offsetof(struct nacar_app_desc, struct_size) == 0,
             "struct_size is the first field", failures);
}

static void checkVersion(int* failures)
{
  const struct nacar_version version = nacar_version_get();
  expectTrue(version.major == NACAR_VERSION_MAJOR, "major version", failures);
  expectTrue(version.minor == NACAR_VERSION_MINOR, "minor version", failures);
  expectTrue(version.patch == NACAR_VERSION_PATCH, "patch version", failures);
}

static void checkRoundTrip(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc desc =
      descriptor("dev.nacar.hello", (uint32_t)sizeof(struct nacar_app_desc));
  const struct nacar_result result = nacar_app_create(&desc, &app);
  expectTrue(result.ok == 1, "create succeeds", failures);
  expectTrue(app != 0, "create returns a handle", failures);
  expectTrue(sameText(result.error_code, ""), "success has no code", failures);
  expectTrue(sameText(nacar_app_id(app), "dev.nacar.hello"), "id reads back",
             failures);
  nacar_app_destroy(app);
}

static void checkInvalidId(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc desc =
      descriptor("Dev.x", (uint32_t)sizeof(struct nacar_app_desc));
  const struct nacar_result result = nacar_app_create(&desc, &app);
  expectTrue(result.ok == 0, "invalid id fails", failures);
  expectTrue(sameText(result.error_code, "abi.invalid-app-id"),
             "invalid id code", failures);
  expectTrue(
      sameText(result.error_message,
               "Invalid app id, expected reverse-DNS like dev.nacar.app"),
      "invalid id message", failures);
  expectTrue(app == 0, "failed create leaves the handle null", failures);
}

static void checkNullArguments(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc desc =
      descriptor("dev.nacar.hello", (uint32_t)sizeof(struct nacar_app_desc));
  struct nacar_result result = nacar_app_create(0, &app);
  expectTrue(result.ok == 0, "null descriptor fails", failures);
  expectTrue(sameText(result.error_code, "abi.null-argument"),
             "null descriptor code", failures);
  result = nacar_app_create(&desc, 0);
  expectTrue(result.ok == 0, "null output fails", failures);
  expectTrue(sameText(result.error_code, "abi.null-argument"),
             "null output code", failures);
}

static void checkStructSize(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc undersized =
      descriptor("dev.nacar.hello",
                 (uint32_t)sizeof(struct nacar_app_desc) - 1);
  const struct nacar_result result = nacar_app_create(&undersized, &app);
  expectTrue(result.ok == 0, "short struct_size fails", failures);
  expectTrue(sameText(result.error_code, "abi.struct-too-small"),
             "short struct_size code", failures);
  expectTrue(app == 0, "short struct_size leaves the handle null", failures);
}

static void checkNullHandles(int* failures)
{
  const struct nacar_str text = nacar_app_id(0);
  expectTrue(text.size == 0, "null handle id is empty", failures);
  expectTrue(text.data != 0, "null handle id pointer is not null", failures);
  nacar_app_destroy(0);
}

int main(void)
{
  int failures = 0;
  checkLayout(&failures);
  checkVersion(&failures);
  checkRoundTrip(&failures);
  checkInvalidId(&failures);
  checkNullArguments(&failures);
  checkStructSize(&failures);
  checkNullHandles(&failures);
  return failures == 0 ? 0 : 1;
}
