#ifndef RAVEL_CORE_INCLUDE_TYPES_HPP_
#define RAVEL_CORE_INCLUDE_TYPES_HPP_

#include "domain_error.hpp"

#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>

namespace ravel {

/// Node shape style.
enum class Shape : std::uint8_t { oval, rect, rounded_rect };

/// @throws std::logic_error if shape is not a Shape enumerator.
[[nodiscard]] inline std::string ToString(Shape shape) {
  switch (shape) {
    case Shape::oval:
      return "oval";
    case Shape::rect:
      return "rect";
    case Shape::rounded_rect:
      return "rounded_rect";
    default:
      throw std::logic_error(
          std::format("ToString unknown shape value {}", static_cast<int>(shape)));
  }
}

/// @throws DomainError if the string is not a known shape name.
[[nodiscard]] inline Shape ParseShape(const std::string& shape) {
  if (shape == "oval") {
    return Shape::oval;
  }
  if (shape == "rect") {
    return Shape::rect;
  }
  if (shape == "rounded_rect") {
    return Shape::rounded_rect;
  }
  throw DomainError(std::format("ParseShape unknown shape '{}'", shape));
}

/// Relation line/arrow style.
enum class Arrow : std::uint8_t { dashed, dotted, solid };

/// @throws std::logic_error if arrow is not an Arrow enumerator.
[[nodiscard]] inline std::string ToString(Arrow arrow) {
  switch (arrow) {
    case Arrow::dashed:
      return "dashed";
    case Arrow::dotted:
      return "dotted";
    case Arrow::solid:
      return "solid";
    default:
      throw std::logic_error(
          std::format("ToString unknown arrow value {}", static_cast<int>(arrow)));
  }
}

/// @throws DomainError if the string is not a known arrow name.
[[nodiscard]] inline Arrow ParseArrow(const std::string& arrow) {
  if (arrow == "solid") {
    return Arrow::solid;
  }
  if (arrow == "dashed") {
    return Arrow::dashed;
  }
  if (arrow == "dotted") {
    return Arrow::dotted;
  }
  throw DomainError(std::format("ParseArrow unknown arrow '{}'", arrow));
}

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_TYPES_HPP_
