#ifndef NACAR_FIXTURE_H
#define NACAR_FIXTURE_H
#include <stddef.h>
#include <stdint.h>
#if defined(_WIN32)
#define NACAR_API __declspec(dllexport)
#else
#define NACAR_API __attribute__((visibility("default")))
#endif
/* Comments, spacing and line breaks do not change the list. */
#ifdef __cplusplus
extern "C" {
#endif
struct nacar_str { const char* data;
  size_t size; };
enum nacar_status {
  NACAR_STATUS_OK = 0, NACAR_STATUS_FAILED,
  NACAR_STATUS_TIMEOUT = 7,
  NACAR_STATUS_CANCELLED,
};
struct nacar_app_desc
{
  uint32_t struct_size ;
  struct
  nacar_str id ;
};
struct nacar_app ;
NACAR_API   struct nacar_str
  nacar_app_id (
     const struct nacar_app *app ) ;
NACAR_API void nacar_app_destroy(struct nacar_app* app);
#ifdef __cplusplus
}
#endif
#endif
