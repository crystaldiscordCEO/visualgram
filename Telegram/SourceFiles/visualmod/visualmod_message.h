#pragma once

#include "base/basic_types.h"

#include <QtCore/QString>

#include <optional>

namespace VisualMod {

enum class MessageKind {
	Gift,
	Stars,
	Ton,
	Premium,
};

struct Message {
	MessageKind kind = MessageKind::Gift;
	uint64 value = 0;
	QString comment;

	friend inline bool operator==(
		const Message &,
		const Message &) = default;
};

inline constexpr auto kCommentLimit = 255;
inline constexpr auto kMaxStarsInMessage = int64(1'000'000'000);

[[nodiscard]] QString EncodeMessage(const Message &message);
[[nodiscard]] std::optional<Message> DecodeMessage(const QString &text);

} // namespace VisualMod
