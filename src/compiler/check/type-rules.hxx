#pragma once

#include "compiler/check/check.hxx"
#include "runtime/catalog/element-catalog.hxx"

namespace nacar::check
{
inline TypeKind typeKindOf(catalog::PropertyType type)
{
  switch (type) {
    case catalog::PropertyType::boolean:
      return TypeKind::boolean;
    case catalog::PropertyType::string:
      return TypeKind::string;
    case catalog::PropertyType::length:
      return TypeKind::length;
    case catalog::PropertyType::color:
      return TypeKind::color;
  }
  return TypeKind::unknown;
}

inline bool isUnknown(Type type)
{
  return type.kind == TypeKind::unknown;
}

inline bool isBoolish(Type type)
{
  return type.kind == TypeKind::boolean || isUnknown(type);
}

inline bool isUnit(Type type)
{
  return type.kind == TypeKind::length || type.kind == TypeKind::duration;
}

inline bool isUnitOrZero(Type type)
{
  return isUnit(type) || type.kind == TypeKind::zero;
}

inline bool assignable(Type value, Type target)
{
  if (isUnknown(value) || isUnknown(target)) {
    return true;
  }
  if (value.kind == TypeKind::zero) {
    return target.kind == TypeKind::length || target.kind == TypeKind::duration;
  }
  return value == target;
}
}
