#include "error_text.hpp"

#include <QCoreApplication>
#include <QStringList>
#include <algorithm>
#include <cstdint>
#include <type_traits>

namespace ravel::ui {
namespace {

using ravel::app::IssueArg;
using ravel::app::IssueCode;

QString Tr(const char* source) {
  return QCoreApplication::translate("ErrorText", source);
}

QString ToQString(const IssueArg& arg) {
  return std::visit(
      [](const auto& v) -> QString {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::string>) {
          return QString::fromUtf8(v);
        } else if constexpr (std::is_same_v<T, std::vector<std::uint64_t>>) {
          QStringList parts;
          parts.reserve(static_cast<qsizetype>(v.size()));
          for (const std::uint64_t id : v) {
            parts.push_back(QString::number(id));
          }
          return parts.join(QStringLiteral(", "));
        } else {
          return QString::number(v);
        }
      },
      arg);
}

QString Arg(const ravel::app::ControllerIssue& issue, std::size_t i) {
  return i < issue.args.size() ? ToQString(issue.args[i]) : QString{};
}

std::uint64_t Flag(const ravel::app::ControllerIssue& issue, std::size_t i) {
  if (i >= issue.args.size()) {
    return 0;
  }
  const auto* p = std::get_if<std::uint64_t>(&issue.args[i]);
  return p != nullptr ? *p : 0;
}

}  // namespace

QString FormatControllerIssue(const ravel::app::ControllerIssue& issue) {
  using C = IssueCode;
  switch (issue.code) {
    case C::NonObject:
      return Tr("Поле «%1» должно быть объектом, а не %2.").arg(Arg(issue, 0), Arg(issue, 1));
    case C::UnknownKey:
      return Tr("Неизвестное поле «%2» в разделе «%1».").arg(Arg(issue, 0), Arg(issue, 1));
    case C::NonArray:
      return Tr("Поле «%1» должно быть массивом, а не %2.").arg(Arg(issue, 0), Arg(issue, 1));
    case C::WrongFieldType:
      return Tr("Поле «%1»: ожидался тип «%2», получен «%3».")
          .arg(Arg(issue, 0), Arg(issue, 1), Arg(issue, 2));
    case C::MissingKey:
      return Tr("В разделе «%1» отсутствует обязательное поле «%2».")
          .arg(Arg(issue, 0), Arg(issue, 1));
    case C::InvalidFormatVersion:
      return Tr("Неподдерживаемая версия формата: ожидается %1, в файле %2.")
          .arg(Arg(issue, 0), Arg(issue, 1));
    case C::RepeatedTypeName:
      return Tr("Повторяющееся имя типа «%2» (запись %1).").arg(Arg(issue, 0), Arg(issue, 1));
    case C::ParseError:
      return Tr("Синтаксическая ошибка JSON: %1.").arg(Arg(issue, 0));
    case C::OutputFailed:
      return Tr("Не удалось записать данные в поток вывода.");
    case C::InvalidUTF8:
      return Tr("Текст карты содержит некорректную кодировку (требуется UTF-8).");
    case C::InputFailed:
      return Tr("Ошибка чтения файлового потока.");

    case C::NameAlreadyExists:
      return Tr("Тип с именем «%1» уже существует.").arg(Arg(issue, 0));
    case C::InvalidColor:
      return Tr("Тип «%1»: недопустимый цвет «%2» (ожидается #RRGGBB).")
          .arg(Arg(issue, 0), Arg(issue, 1));
    case C::InvalidShape:
      return Tr("Тип узла «%1»: неизвестная форма «%2».").arg(Arg(issue, 0), Arg(issue, 1));
    case C::InvalidArrow:
      return Tr("Тип связи «%1»: неизвестный тип наконечника «%2».")
          .arg(Arg(issue, 0), Arg(issue, 1));
    case C::VisuallyIdenticalRelation: {
      const QString sym = Flag(issue, 4) != 0 ? Tr("симметричная") : Tr("направленная");
      return Tr("Тип связи «%1» визуально не отличается от «%2» (цвет %3, наконечник %4, %5).")
          .arg(Arg(issue, 0), Arg(issue, 1), Arg(issue, 2), Arg(issue, 3), sym);
    }
    case C::VisuallyIdenticalNode:
      return Tr("Тип узла «%1» визуально не отличается от «%2» (цвет %3, форма %4, рамка %5).")
          .arg(Arg(issue, 0), Arg(issue, 1), Arg(issue, 2), Arg(issue, 3), Arg(issue, 4));

    case C::IdOutOfRange:
      return Tr("id=%1 выходит за допустимый диапазон (максимум %2).")
          .arg(Arg(issue, 0), Arg(issue, 1));
    case C::IdAlreadyInUse:
      return Tr("Слот с id=%1 уже занят существующим объектом.").arg(Arg(issue, 0));
    case C::UnknownType:
      return Tr("Объект id=%1 ссылается на неизвестный тип «%2».")
          .arg(Arg(issue, 0), Arg(issue, 1));
    case C::InvalidSize:
      return Tr("Узел id=%1 имеет недопустимый размер %2 (нужно конечное число больше 0).")
          .arg(Arg(issue, 0), Arg(issue, 1));
    case C::InvalidPosition:
      return Tr("Узел id=%1 имеет некорректные координаты (%2, %3).")
          .arg(Arg(issue, 0), Arg(issue, 1), Arg(issue, 2));
    case C::UnknownEndpoint:
      return Tr("Связь id=%1 указывает на отсутствующий узел (from=%2, to=%3).")
          .arg(Arg(issue, 0), Arg(issue, 1), Arg(issue, 2));
    case C::DuplicateRelation:
      return Tr("Дубликат связи id=%1: пара (%2 → %3) с типом «%4» уже существует.")
          .arg(Arg(issue, 0), Arg(issue, 1), Arg(issue, 2), Arg(issue, 3));

    case C::InvalidCycle:
      return Tr("Помеченный цикл (рёбра: %1) недопустим: пуст, содержит удалённую связь или не "
                "является "
                "простым циклом одного типа.")
          .arg(Arg(issue, 0));
    case C::DuplicateCycle:
      return Tr("Повторяющийся помеченный цикл (рёбра: %1).").arg(Arg(issue, 0));
    case C::Unknown:
      return Tr("Неизвестная ошибка данных.");
  }
  return Tr("Неизвестная ошибка данных (код %1).").arg(static_cast<std::uint64_t>(issue.code));
}

QString FormatControllerError(const ravel::app::ControllerErrorInfo& error) {
  using K = ravel::app::ControllerErrorCode;
  QString header = Tr("Неизвестная ошибка при работе с файлом.");
  switch (error.kind) {
    case K::NoPath:
      header = Tr("Файл не найден или путь сохранения не задан.");
      break;
    case K::PermissionDenied:
      header = Tr("Нет прав доступа к этому файлу или каталогу.");
      break;
    case K::IoError:
      header = Tr("Ошибка чтения или записи файла.");
      break;
    case K::InvalidData:
      header = Tr("Файл или данные карты содержат ошибки.");
      break;
  }

  if (error.issues.empty()) {
    return header;
  }
  constexpr std::size_t kMaxShown = 8;
  QStringList lines;
  const std::size_t shown = std::min(error.issues.size(), kMaxShown);
  lines.reserve(static_cast<qsizetype>(shown));
  for (std::size_t i = 0; i < shown; ++i) {
    lines.push_back(FormatControllerIssue(error.issues[i]));
  }
  if (error.issues.size() > shown) {
    lines.push_back(Tr("…и ещё %1").arg(error.issues.size() - shown));
  }
  return header + QLatin1Char('\n') + lines.join(QLatin1Char('\n'));
}

}  // namespace ravel::ui
