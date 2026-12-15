get_target_property(NACAR_FMT_INCLUDE_DIRS fmt::fmt INTERFACE_INCLUDE_DIRECTORIES)
get_target_property(NACAR_TL_INCLUDE_DIRS tl::expected INTERFACE_INCLUDE_DIRECTORIES)
set(NACAR_LOG_COMPILE_INCLUDES
  ${CMAKE_CURRENT_SOURCE_DIR}/log-min-level
  ${PROJECT_SOURCE_DIR}/include)
set(NACAR_LOG_COMPILE_SYSTEM_INCLUDES
  ${NACAR_FMT_INCLUDE_DIRS}
  ${NACAR_TL_INCLUDE_DIRS})
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/disabled-levels.cc [=[
#include <fmt/base.h>
#include <nacar/base/log/log.hxx>

struct Unformattable
{
};

template <>
struct fmt::formatter<Unformattable>
{
  constexpr auto parse(fmt::format_parse_context& context)
  {
    return context.begin();
  }

  template <typename Context>
  typename Context::iterator format(const Unformattable&, Context& context) const
  {
    static_assert(sizeof(Context) == 0, "log formatting was instantiated");
    return context.out();
  }
};

void logDisabledLevels()
{
  nacar::log::trace("{}", Unformattable{});
  nacar::log::debug("{}", Unformattable{});
  nacar::log::info("{}", Unformattable{});
  nacar::log::warn("{}", Unformattable{});
}
]=])
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/enabled-level.cc [=[
#include <fmt/base.h>
#include <nacar/base/log/log.hxx>

struct Unformattable
{
};

template <>
struct fmt::formatter<Unformattable>
{
  constexpr auto parse(fmt::format_parse_context& context)
  {
    return context.begin();
  }

  template <typename Context>
  typename Context::iterator format(const Unformattable&, Context& context) const
  {
    static_assert(sizeof(Context) == 0, "log formatting was instantiated");
    return context.out();
  }
};

void logEnabledLevel()
{
  nacar::log::error("{}", Unformattable{});
}
]=])
add_test(NAME log-min-level-disabled-calls-compile COMMAND ${CMAKE_COMMAND}
  -DCXX=${CMAKE_CXX_COMPILER}
  -DSOURCE=${CMAKE_CURRENT_BINARY_DIR}/disabled-levels.cc
  -DEXPECT=pass
  "-DINCLUDES=${NACAR_LOG_COMPILE_INCLUDES}"
  "-DSYSTEM_INCLUDES=${NACAR_LOG_COMPILE_SYSTEM_INCLUDES}"
  -DFRONTEND=${CMAKE_CXX_COMPILER_FRONTEND_VARIANT}
  -P ${PROJECT_SOURCE_DIR}/cmake/nacar-compile-check.cmake)
add_test(NAME log-min-level-enabled-call-rejected COMMAND ${CMAKE_COMMAND}
  -DCXX=${CMAKE_CXX_COMPILER}
  -DSOURCE=${CMAKE_CURRENT_BINARY_DIR}/enabled-level.cc
  -DEXPECT=fail
  "-DINCLUDES=${NACAR_LOG_COMPILE_INCLUDES}"
  "-DSYSTEM_INCLUDES=${NACAR_LOG_COMPILE_SYSTEM_INCLUDES}"
  -DFRONTEND=${CMAKE_CXX_COMPILER_FRONTEND_VARIANT}
  -P ${PROJECT_SOURCE_DIR}/cmake/nacar-compile-check.cmake)
