#include "add_node_type_dialog.hpp"

#include <QColorDialog>
#include <QFormLayout>

namespace ravel::ui {

AddNodeTypeDialog::AddNodeTypeDialog(const QStringList& shapes, QWidget* parent) : QDialog(parent) {
  auto* layout = new QFormLayout(this);
  shape_ = new QComboBox(this);
  shape_->addItems(shapes);
  name_ = new QLineEdit(this);
  color_button_ = new QPushButton(this);
  frame_color_button_ = new QPushButton(this);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

  UpdateColorButton(color_button_, color_);
  UpdateColorButton(frame_color_button_, frame_color_);

  layout->addRow("Название:", name_);
  layout->addRow("Форма:", shape_);
  layout->addRow("Цвет:", color_button_);
  layout->addRow("Цвет рамки:", frame_color_button_);
  layout->addRow(buttons);

  connect(color_button_, &QPushButton::clicked, this, &AddNodeTypeDialog::ChooseColor);
  connect(frame_color_button_, &QPushButton::clicked, this, &AddNodeTypeDialog::ChooseFrameColor);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void AddNodeTypeDialog::ChooseColor() {
  const QColor selected = QColorDialog::getColor(color_, this, "Цвет узла");
  if (!selected.isValid()) {
    return;
  }
  color_ = selected;
  UpdateColorButton(color_button_, color_);
}

void AddNodeTypeDialog::ChooseFrameColor() {
  const QColor selected = QColorDialog::getColor(frame_color_, this, "Цвет рамки");
  if (!selected.isValid()) {
    return;
  }
  frame_color_ = selected;
  UpdateColorButton(frame_color_button_, frame_color_);
}

void AddNodeTypeDialog::UpdateColorButton(QPushButton* button, const QColor& color) {
  button->setText(color.name());
  button->setStyleSheet(QString("QPushButton {"
                                "  background-color: %1;"
                                "  color: %2;"
                                "  border: 1px solid #666;"
                                "  padding: 4px;"
                                "}")
                            .arg(color.name(), color.lightness() < 128 ? "white" : "black"));
}

QString AddNodeTypeDialog::name() const {
  return name_->text();
}

QColor AddNodeTypeDialog::color() const {
  return color_;
}

QColor AddNodeTypeDialog::frame_color() const {
  return frame_color_;
}

Shape AddNodeTypeDialog::shape() const {
  return ShapeFromString((shape_->currentText()).toStdString());
}

}  // namespace ravel::ui
