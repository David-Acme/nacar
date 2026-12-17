#include <nacar/nacar.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct ExpectTrueSpec
{
  int condition;
  const char* name;
  int* failures;
};

static int expectTrue(struct ExpectTrueSpec spec)
{
  if (!spec.condition) {
    (void)fputs("FAILED: ", stderr);
    (void)fputs(spec.name, stderr);
    (void)fputs("\n", stderr);
    *spec.failures += 1;
  }
  return spec.condition;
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
  expectTrue(
      (struct ExpectTrueSpec){.condition = offsetof(struct nacar_app_desc,
                                                    struct_size) == 0,
                              .name = "struct_size is the first field",
                              .failures = failures});
}

static void checkVersion(int* failures)
{
  const struct nacar_version version = nacar_version_get();
  expectTrue(
      (struct ExpectTrueSpec){.condition = version.major == NACAR_VERSION_MAJOR,
                              .name = "major version",
                              .failures = failures});
  expectTrue(
      (struct ExpectTrueSpec){.condition = version.minor == NACAR_VERSION_MINOR,
                              .name = "minor version",
                              .failures = failures});
  expectTrue(
      (struct ExpectTrueSpec){.condition = version.patch == NACAR_VERSION_PATCH,
                              .name = "patch version",
                              .failures = failures});
}

static void checkRoundTrip(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc desc =
      descriptor("dev.nacar.hello", (uint32_t)sizeof(struct nacar_app_desc));
  const struct nacar_result result = nacar_app_create(&desc, &app);
  expectTrue((struct ExpectTrueSpec){.condition = result.ok == 1,
                                     .name = "create succeeds",
                                     .failures = failures});
  expectTrue((struct ExpectTrueSpec){.condition = app != 0,
                                     .name = "create returns a handle",
                                     .failures = failures});
  expectTrue(
      (struct ExpectTrueSpec){.condition = sameText(result.error_code, ""),
                              .name = "success has no code",
                              .failures = failures});
  expectTrue((struct ExpectTrueSpec){.condition = sameText(nacar_app_id(app),
                                                           "dev.nacar.hello"),
                                     .name = "id reads back",
                                     .failures = failures});
  nacar_app_destroy(app);
}

static void checkInvalidId(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc desc =
      descriptor("Dev.x", (uint32_t)sizeof(struct nacar_app_desc));
  const struct nacar_result result = nacar_app_create(&desc, &app);
  expectTrue((struct ExpectTrueSpec){.condition = result.ok == 0,
                                     .name = "invalid id fails",
                                     .failures = failures});
  expectTrue(
      (struct ExpectTrueSpec){.condition = sameText(result.error_code,
                                                    "abi.invalid-app-id"),
                              .name = "invalid id code",
                              .failures = failures});
  expectTrue((struct ExpectTrueSpec){
      .condition =
          sameText(result.error_message,
                   "Invalid app id, expected reverse-DNS like dev.nacar.app"),
      .name = "invalid id message",
      .failures = failures});
  expectTrue(
      (struct ExpectTrueSpec){.condition = app == 0,
                              .name = "failed create leaves the handle null",
                              .failures = failures});
}

static void checkNullArguments(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc desc =
      descriptor("dev.nacar.hello", (uint32_t)sizeof(struct nacar_app_desc));
  struct nacar_result result = nacar_app_create(0, &app);
  expectTrue((struct ExpectTrueSpec){.condition = result.ok == 0,
                                     .name = "null descriptor fails",
                                     .failures = failures});
  expectTrue((struct ExpectTrueSpec){.condition = sameText(result.error_code,
                                                           "abi.null-argument"),
                                     .name = "null descriptor code",
                                     .failures = failures});
  result = nacar_app_create(&desc, 0);
  expectTrue((struct ExpectTrueSpec){.condition = result.ok == 0,
                                     .name = "null output fails",
                                     .failures = failures});
  expectTrue((struct ExpectTrueSpec){.condition = sameText(result.error_code,
                                                           "abi.null-argument"),
                                     .name = "null output code",
                                     .failures = failures});
}

static void checkStructSize(int* failures)
{
  struct nacar_app* app = 0;
  const struct nacar_app_desc undersized =
      descriptor("dev.nacar.hello",
                 (uint32_t)sizeof(struct nacar_app_desc) - 1);
  const struct nacar_result result = nacar_app_create(&undersized, &app);
  expectTrue((struct ExpectTrueSpec){.condition = result.ok == 0,
                                     .name = "short struct_size fails",
                                     .failures = failures});
  expectTrue(
      (struct ExpectTrueSpec){.condition = sameText(result.error_code,
                                                    "abi.struct-too-small"),
                              .name = "short struct_size code",
                              .failures = failures});
  expectTrue((
      struct ExpectTrueSpec){.condition = app == 0,
                             .name = "short struct_size leaves the handle null",
                             .failures = failures});
}

static void checkNullHandles(int* failures)
{
  const struct nacar_str text = nacar_app_id(0);
  expectTrue((struct ExpectTrueSpec){.condition = text.size == 0,
                                     .name = "null handle id is empty",
                                     .failures = failures});
  expectTrue(
      (struct ExpectTrueSpec){.condition = text.data != 0,
                              .name = "null handle id pointer is not null",
                              .failures = failures});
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
