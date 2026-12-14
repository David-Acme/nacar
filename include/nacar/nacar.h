#ifndef NACAR_NACAR_H
#define NACAR_NACAR_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#if defined(NACAR_BUILDING_RUNTIME)
#define NACAR_API __declspec(dllexport)
#else
#define NACAR_API __declspec(dllimport)
#endif
#else
#define NACAR_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

struct nacar_str
{
  const char* data;
  size_t size;
};

struct nacar_result
{
  int32_t ok;
  struct nacar_str error_code;
  struct nacar_str error_message;
};

struct nacar_version
{
  uint32_t major;
  uint32_t minor;
  uint32_t patch;
};

struct nacar_app_desc
{
  uint32_t struct_size;
  struct nacar_str id;
};

struct nacar_app;

NACAR_API struct nacar_version nacar_version_get(void);

NACAR_API struct nacar_result
nacar_app_create(const struct nacar_app_desc* desc, struct nacar_app** out_app);

NACAR_API void nacar_app_destroy(struct nacar_app* app);

NACAR_API struct nacar_str nacar_app_id(const struct nacar_app* app);

#ifdef __cplusplus
}
#endif

#endif
