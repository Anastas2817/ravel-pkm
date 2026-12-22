#include "add_node_dialog.hpp"

#include <QVBoxLayout>

namespace ravel::ui {

namespace {
constexpr int kMaxNodeTypes = 7;
}

AddNodeDialog::AddNodeDialog(const QStringList& types, QWidget* parent) : QDialog(parent) {
  auto* layout = new QVBoxLayout(this);
  type_ = new QComboBox(this);
  type_->addItems(types);
  if (types.size() < kMaxNodeTypes) {
    type_->addItem(tr("Добавить новый тип…"), true);
  }
  title_ = new QLineEdit(this);
  description_ = new QPlainTextEdit(this);
  size_ = new QDoubleSpinBox(this);
  size_->setValue(1.0);
  size_->setRange(0.5, 5.0);
  size_->setSingleStep(0.1);
  size_->setDecimals(1);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

  title_->setPlaceholderText(tr("Название"));
  description_->setPlaceholderText(tr("Описание (необязательно)"));

  layout->addWidget(type_);
  layout->addWidget(title_);
  layout->addWidget(description_);
  layout->addWidget(size_);
  layout->addWidget(buttons);
  connect(type_, &QComboBox::activated, this, &AddNodeDialog::OnTypeActivated);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void AddNodeDialog::OnTypeActivated(int index) {
  if (type_->itemData(index).toBool()) {
    type_->setCurrentIndex(previous_type_index_);
    emit NodeTypeRequested();
    return;
  }
  previous_type_index_ = index;
}

void AddNodeDialog::AddNodeType(const QString& name) {
  const bool has_add_item = type_->itemData(type_->count() - 1).toBool();
  const int index = type_->count() - (has_add_item ? 1 : 0);
  type_->insertItem(index, name);
  type_->setCurrentIndex(index);
  previous_type_index_ = index;
  if (index + 1 == kMaxNodeTypes && has_add_item) {
    type_->removeItem(index + 1);
  }
}

QString AddNodeDialog::type() const {
  return type_->currentText();
}

QString AddNodeDialog::title() const {
  return title_->text();
}

QString AddNodeDialog::description() const {
  return description_->toPlainText();
}
double AddNodeDialog::size() const {
  return size_->value();
}

}  // namespace ravel::ui
