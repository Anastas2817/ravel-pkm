#ifdef _MSC_VER
#pragma warning(disable : 26495 26439 26813)
#endif

#include "add_node_dialog.hpp"
#include "add_node_type_dialog.hpp"
#include "add_relation_dialog.hpp"
#include "canvas_view.hpp"
#include "node_item.hpp"
#include "relation_item.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGraphicsScene>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QWheelEvent>
#include <QtTest>

namespace {

QPushButton* StandardButton(QDialog& dialog, QDialogButtonBox::StandardButton standard) {
  auto* buttons = dialog.findChild<QDialogButtonBox*>();
  if (buttons == nullptr) {
    return nullptr;
  }
  return buttons->button(standard);
}

class RavelUiTests : public QObject {
  Q_OBJECT

 private slots:
  void AddNodeDialogAcceptsInput();
  void AddNodeDialogRequestsAndAddsType();
  void AddNodeTypeDialogReturnsValues();
  void AddRelationDialogAcceptsAndRejects();
  void NodeItemGeometryAndChanges();
  void RelationItemGeometryAndChanges();
  void CanvasViewZoomAndDoubleClick();
};

void RavelUiTests::AddNodeDialogAcceptsInput() {
  ravel::ui::AddNodeDialog dialog({"model", "function"});
  auto* type = dialog.findChild<QComboBox*>();
  auto* title = dialog.findChild<QLineEdit*>();
  auto* description = dialog.findChild<QPlainTextEdit*>();
  auto* size = dialog.findChild<QDoubleSpinBox*>();
  QPushButton* ok = StandardButton(dialog, QDialogButtonBox::Ok);
  QVERIFY(type != nullptr);
  QVERIFY(title != nullptr);
  QVERIFY(description != nullptr);
  QVERIFY(size != nullptr);
  QVERIFY(ok != nullptr);

  dialog.show();
  type->setCurrentText("function");
  QTest::keyClicks(title, "Derivative");
  QTest::keyClicks(description, "Rate of change");
  size->setValue(2.5);
  QTest::mouseClick(ok, Qt::LeftButton);

  QCOMPARE(dialog.result(), QDialog::Accepted);
  QCOMPARE(dialog.type(), "function");
  QCOMPARE(dialog.title(), "Derivative");
  QCOMPARE(dialog.description(), "Rate of change");
  QCOMPARE(dialog.size(), 2.5);
}

void RavelUiTests::AddNodeDialogRequestsAndAddsType() {
  ravel::ui::AddNodeDialog dialog({"model"});
  auto* type = dialog.findChild<QComboBox*>();
  QVERIFY(type != nullptr);
  QSignalSpy requested(&dialog, &ravel::ui::AddNodeDialog::NodeTypeRequested);

  emit type->activated(type->count() - 1);
  QCOMPARE(requested.size(), 1);
  QCOMPARE(dialog.type(), "model");

  dialog.AddNodeType("function");
  QCOMPARE(dialog.type(), "function");
  QCOMPARE(type->count(), 3);

  for (int i = 0; i < 5; ++i) {
    dialog.AddNodeType(QString("type_%1").arg(i));
  }
  QCOMPARE(type->count(), 7);
  QCOMPARE(dialog.type(), "type_4");
  QVERIFY(!type->itemData(type->count() - 1).toBool());
}

void RavelUiTests::AddNodeTypeDialogReturnsValues() {
  ravel::ui::AddNodeTypeDialog dialog({"rect", "oval"});
  auto* name = dialog.findChild<QLineEdit*>();
  auto* shape = dialog.findChild<QComboBox*>();
  QPushButton* ok = StandardButton(dialog, QDialogButtonBox::Ok);
  QVERIFY(name != nullptr);
  QVERIFY(shape != nullptr);
  QVERIFY(ok != nullptr);

  dialog.show();
  QTest::keyClicks(name, "concept");
  shape->setCurrentText("oval");
  QTest::mouseClick(ok, Qt::LeftButton);

  QCOMPARE(dialog.result(), QDialog::Accepted);
  QCOMPARE(dialog.name(), "concept");
  QCOMPARE(dialog.shape(), ravel::Shape::oval);
  QCOMPARE(dialog.color(), QColor(Qt::white));
  QCOMPARE(dialog.frame_color(), QColor(Qt::black));
}

void RavelUiTests::AddRelationDialogAcceptsAndRejects() {
  ravel::ui::AddRelationDialog accepted({"is_a"}, "Cause", "Effect");
  auto* description = accepted.findChild<QLineEdit*>();
  QPushButton* ok = StandardButton(accepted, QDialogButtonBox::Ok);
  QVERIFY(description != nullptr);
  QVERIFY(ok != nullptr);
  const QList<QLabel*> labels = accepted.findChildren<QLabel*>();
  QCOMPARE(labels.size(), 2);
  QCOMPARE(labels[0]->text(), "Cause");
  QCOMPARE(labels[1]->text(), "Effect");

  accepted.show();
  QTest::keyClicks(description, "explains");
  QTest::mouseClick(ok, Qt::LeftButton);
  QCOMPARE(accepted.result(), QDialog::Accepted);
  QCOMPARE(accepted.type(), "is_a");
  QCOMPARE(accepted.description(), "explains");

  ravel::ui::AddRelationDialog rejected({"is_a"}, "A", "B");
  QPushButton* cancel = StandardButton(rejected, QDialogButtonBox::Cancel);
  QVERIFY(cancel != nullptr);
  rejected.show();
  QTest::mouseClick(cancel, Qt::LeftButton);
  QCOMPARE(rejected.result(), QDialog::Rejected);
}

void RavelUiTests::NodeItemGeometryAndChanges() {
  QGraphicsScene scene;
  ravel::ui::NodeItem item(42, "Node", "model", 1.0, QRectF(-50, -20, 100, 40), "#112233", "rect",
                           "#445566");
  scene.addItem(&item);
  item.setPos(10, 20);

  QCOMPARE(item.id(), 42);
  QCOMPARE(item.boundingRect(), QRectF(-50, -20, 100, 40));
  QCOMPARE(item.AnchorTowards(QPointF(110, 20)), QPointF(60, 20));
  QCOMPARE(item.AnchorTowards(item.pos()), item.pos());

  item.SetRect(QRectF(-30, -10, 60, 20), 1.5);
  QCOMPARE(item.boundingRect(), QRectF(-30, -10, 60, 20));
  item.Change("Changed", "function", "#abcdef", "oval", "#010203");
  QCOMPARE(item.title(), "Changed");
  QCOMPARE(item.GetType(), "function");
  item.SetShadowSize(3);
  QCOMPARE(item.shadow(), 3);
  scene.removeItem(&item);
}

void RavelUiTests::RelationItemGeometryAndChanges() {
  ravel::ui::RelationItem item(7, 1, 2, "#112233", "solid", false);
  const QLineF line(10, 20, 110, 120);
  item.setLine(line);

  QCOMPARE(item.id(), 7);
  QCOMPARE(item.from(), 1);
  QCOMPARE(item.to(), 2);
  QCOMPARE(item.line(), line);
  QVERIFY(item.boundingRect().contains(line.p1()));
  QVERIFY(item.boundingRect().contains(line.p2()));
  QVERIFY(item.shape().contains(line.center()));

  item.Change("is_a", "#abcdef", "dashed", true);
  QCOMPARE(item.GetType(), "is_a");
}

void RavelUiTests::CanvasViewZoomAndDoubleClick() {
  QGraphicsScene scene;
  scene.setSceneRect(0, 0, 1000, 1000);
  ravel::ui::CanvasView view;
  view.setScene(&scene);
  view.resize(320, 240);
  view.show();

  QWheelEvent zoom(QPointF(20, 30), QPointF(20, 30), QPoint(), QPoint(0, 120), Qt::NoButton,
                   Qt::ControlModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(view.viewport(), &zoom);
  QVERIFY(qAbs(view.transform().m11() - 1.15) < 0.0001);

  QSignalSpy double_clicked(&view, &ravel::ui::CanvasView::DoubleClicked);
  QTest::mouseDClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(20, 30));
  QCOMPARE(double_clicked.size(), 1);
  QCOMPARE(double_clicked.takeFirst().at(0).toPointF(), view.mapToScene(QPoint(20, 30)));
}

}  // namespace

QTEST_MAIN(RavelUiTests)

#include "ui_test.moc"
