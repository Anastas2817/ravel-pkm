#ifndef RAVEL_CORE_INCLUDE_DOMAIN_ERROR_HPP_
#define RAVEL_CORE_INCLUDE_DOMAIN_ERROR_HPP_

#include <stdexcept>

namespace ravel {

/// Invalid domain input rejected by core invariants (Graph, Ontology, type parsers).
class DomainError : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

}  // namespace ravel

#endif  // RAVEL_CORE_INCLUDE_DOMAIN_ERROR_HPP_
