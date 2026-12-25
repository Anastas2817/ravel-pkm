#ifndef RAVEL_UI_INCLUDE_ADD_NODETYPE_DIALOG_HPP_
#define RAVEL_UI_INCLUDE_ADD_NODETYPE_DIALOG_HPP_

#include "types.hpp"

#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPushButton>

namespace ravel::ui {

class AddNodeTypeDialog : public QDialog {
  Q_OBJECT
 public:
  AddNodeTypeDialog(const QStringList& shapes, QWidget* parent = nullptr);
  [[nodiscard]] QString name() const;
  [[nodiscard]] QColor color() const;
  [[nodiscard]] Shape shape() const;
  [[nodiscard]] QColor frame_color() const;

 private:
  void ChooseColor();
  void ChooseFrameColor();
  static void UpdateColorButton(QPushButton* button, const QColor& color);

  QLineEdit* name_;
  QColor color_ = Qt::white;
  QComboBox* shape_;
  QColor frame_color_ = Qt::black;
  QPushButton* color_button_;
  QPushButton* frame_color_button_;
};

}  // namespace ravel::ui

#endif  // RAVEL_UI_INCLUDE_ADD_NODETYPE_DIALOG_HPP_
