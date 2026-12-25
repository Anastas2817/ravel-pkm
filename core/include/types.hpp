#ifndef RAVEL_CORE_INCLUDE_TYPES_HPP_
#define RAVEL_CORE_INCLUDE_TYPES_HPP_

#include <cstdint>
#include <stdexcept>
#include <string>

namespace ravel {

enum class Shape : std::uint8_t { oval, rect, rounded_rect };

[[nodiscard]] inline std::string ShapeToString(Shape shape) {
  switch (shape) {
    case Shape::oval:
      return "oval";
    case Shape::rect:
      return "rect";
    case Shape::rounded_rect:
      return "rounded_rect";
    default:
      throw std::out_of_range("ShapeToString unknown shape");
  }
}

[[nodiscard]] inline Shape ShapeFromString(const std::string& shape) {
  if (shape == "oval") {
    return Shape::oval;
  }
  if (shape == "rect") {
    return Shape::rect;
  }
  if (shape == "rounded_rect") {
    return Shape::rounded_rect;
  }
  throw std::out_of_range("ShapeFromString unknown shape");
}

enum class Arrow : std::uint8_t { dashed, dotted, solid };

[[nodiscard]] inline std::string ArrowToString(Arrow arrow) {
  switch (arrow) {
    case Arrow::dashed:
      return "dashed";
    case Arrow::dotted:
      return "dotted";
    case Arrow::solid:
      return "solid";
    default:
      throw std::out_of_range("ArrowToString unknown arrow");
  }
}

[[nodiscard]] inline Arrow ArrowFromString(const std::string& arrow) {
  if (arrow == "solid") {
    return Arrow::solid;
  }
  if (arrow == "dashed") {
    return Arrow::dashed;
  }
  if (arrow == "dotted") {
    return Arrow::dotted;
  }
  throw std::out_of_range("ArrowFromString unknown arrow");
}

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_TYPES_HPP_
