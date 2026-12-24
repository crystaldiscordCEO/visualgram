#include "visualmod/visualmod_format.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>

#include <algorithm>

namespace VisualMod {
namespace {

constexpr auto kNanoDigits = 9;
constexpr auto kMaxUsernames = 10;
constexpr auto kMinPhoneDigits = 5;
constexpr auto kMaxPhoneDigits = 15;

[[nodiscard]] QString WithoutSpaces(QString text) {
	static const auto Spaces = QRegularExpression(u"\\s"_q);
	return text.remove(Spaces);
}

} // namespace

std::optional<int64> ParseStars(const QString &text) {
	auto ok = false;
	const auto value = int64(WithoutSpaces(text).toLongLong(&ok));
	return (ok && value >= 0 && value <= kMaxStars)
		? std::make_optional(value)
		: std::nullopt;
}

std::optional<int64> ParseTon(const QString &text) {
	static const auto Expression = QRegularExpression(
		u"^(\\d{1,10})(?:[.,](\\d{1,9}))?$"_q);
	const auto match = Expression.match(WithoutSpaces(text));
	if (!match.hasMatch()) {
		return std::nullopt;
	}
	const auto whole = int64(match.captured(1).toLongLong());
	const auto nano = int64(match.captured(2).leftJustified(
		kNanoDigits,
		'0').toLongLong());
	const auto value = whole * kNanoInOne + nano;
	return (whole <= kMaxTon && value <= kMaxTon * kNanoInOne)
		? std::make_optional(value)
		: std::nullopt;
}

QString FormatTon(int64 nano) {
	const auto whole = QString::number(nano / kNanoInOne);
	auto fraction = QString::number(nano % kNanoInOne).rightJustified(
		kNanoDigits,
		'0');
	while (fraction.endsWith('0')) {
		fraction.chop(1);
	}
	return fraction.isEmpty() ? whole : (whole + '.' + fraction);
}

std::optional<std::vector<QString>> ParseUsernames(const QString &text) {
	static const auto Separator = QRegularExpression(u"[\\s,;]+"_q);
	static const auto Valid = QRegularExpression(u"^[A-Za-z0-9_]{1,32}$"_q);
	auto result = std::vector<QString>();
	for (auto part : text.split(Separator, Qt::SkipEmptyParts)) {
		if (part.startsWith('@')) {
			part = part.mid(1);
		}
		if (!Valid.match(part).hasMatch()) {
			return std::nullopt;
		} else if (std::ranges::find(result, part) == end(result)) {
			result.push_back(part);
		}
	}
	return (result.size() <= kMaxUsernames)
		? std::make_optional(std::move(result))
		: std::nullopt;
}

std::optional<QString> ParsePhone(const QString &text) {
	static const auto Allowed = QRegularExpression(u"^\\+?[0-9\\s()\\-]*$"_q);
	static const auto Other = QRegularExpression(u"[^0-9]"_q);
	if (!Allowed.match(text.trimmed()).hasMatch()) {
		return std::nullopt;
	}
	auto digits = text;
	digits.remove(Other);
	const auto size = digits.size();
	return (!size || (size >= kMinPhoneDigits && size <= kMaxPhoneDigits))
		? std::make_optional(digits)
		: std::nullopt;
}

} // namespace VisualMod
