#pragma once

#include "compiler/check/check.hxx"

namespace nacar::check
{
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
