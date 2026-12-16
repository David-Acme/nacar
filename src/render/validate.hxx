#pragma once

#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::render
{
Result<void> validateTarget(const Target& target);
Result<void> validateDamage(std::span<const PixelRect> damage);
Result<void> validateList(const DisplayList& list);
}
