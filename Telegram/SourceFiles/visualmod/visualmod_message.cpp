#include "visualmod/visualmod_message.h"

#include "visualmod/visualmod_format.h"

#include <QtCore/QRegularExpression>

#include <array>
#include <limits>

namespace VisualMod {
namespace {

constexpr auto kMaxPremiumMonths = uint64(36);

struct Tag {
	MessageKind kind = MessageKind::Gift;
	QString name;
	uint64 limit = 0;
};

[[nodiscard]] const std::array<Tag, 4> &Tags() {
	static const auto Result = std::array<Tag, 4>{ {
		{
			MessageKind::Gift,
			u"gift"_q,
			std::numeric_limits<uint64>::max(),
		},
		{ MessageKind::Stars, u"stars"_q, uint64(kMaxStarsInMessage) },
		{ MessageKind::Ton, u"ton"_q, uint64(kMaxTon * kNanoInOne) },
		{ MessageKind::Premium, u"premium"_q, kMaxPremiumMonths },
	} };
	return Result;
}

[[nodiscard]] QString Header(MessageKind kind, uint64 value) {
	switch (kind) {
	case MessageKind::Gift:
		return u"🎁 Визуальный подарок из мода VisualGram"_q;
	case MessageKind::Stars:
		return u"🌟 Визуальные звёзды из мода VisualGram: %1"_q.arg(value);
	case MessageKind::Ton:
		return u"💎 Визуальные TON из мода VisualGram: %1"_q.arg(
			FormatTon(int64(value)));
	case MessageKind::Premium:
		return u"🎁 Визуальный Telegram Premium из мода VisualGram, "
			"месяцев: %1"_q.arg(value);
	}
	return QString();
}

} // namespace

QString EncodeMessage(const Message &message) {
	for (const auto &tag : Tags()) {
		if (tag.kind != message.kind) {
			continue;
		}
		auto result = Header(message.kind, message.value)
			+ u"\nvg-"_q
			+ tag.name
			+ ':'
			+ QString::number(message.value);
		const auto comment = message.comment.trimmed().left(kCommentLimit);
		return comment.isEmpty() ? result : (result + '\n' + comment);
	}
	return QString();
}

std::optional<Message> DecodeMessage(const QString &text) {
	static const auto Expression = QRegularExpression(
		u"^([^\\n]+)\\nvg-([a-z]+):(\\d{1,20})(?:\\n(.*))?$"_q,
		QRegularExpression::DotMatchesEverythingOption);
	const auto match = Expression.match(text);
	if (!match.hasMatch()) {
		return std::nullopt;
	}
	const auto name = match.captured(2);
	const auto value = uint64(match.captured(3).toULongLong());
	for (const auto &tag : Tags()) {
		if (tag.name != name) {
			continue;
		} else if (!value
			|| value > tag.limit
			|| match.captured(1) != Header(tag.kind, value)) {
			return std::nullopt;
		}
		return Message{
			.kind = tag.kind,
			.value = value,
			.comment = match.captured(4).trimmed().left(kCommentLimit),
		};
	}
	return std::nullopt;
}

} // namespace VisualMod
