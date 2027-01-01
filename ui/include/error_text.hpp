#ifndef RAVEL_UI_INCLUDE_ERROR_TEXT_HPP_
#define RAVEL_UI_INCLUDE_ERROR_TEXT_HPP_

#include "controller.hpp"

#include <QString>

namespace ravel::ui {

/// Localized text for one ControllerIssue using its positional args.
QString FormatControllerIssue(const ravel::app::ControllerIssue& issue);

/// Localized summary of ControllerErrorInfo: kind header + up to 8 detailed issues.
QString FormatControllerError(const ravel::app::ControllerErrorInfo& error);

}  // namespace ravel::ui

#endif  // RAVEL_UI_INCLUDE_ERROR_TEXT_HPP_
