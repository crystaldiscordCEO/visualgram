#pragma once

#include "base/basic_types.h"

#include <QtCore/QString>

#include <optional>
#include <vector>

namespace VisualMod {

inline constexpr auto kNanoInOne = int64(1'000'000'000);
inline constexpr auto kMaxStars = int64(1'000'000'000'000);
inline constexpr auto kMaxTon = int64(1'000'000'000);

[[nodiscard]] std::optional<int64> ParseStars(const QString &text);
[[nodiscard]] std::optional<int64> ParseTon(const QString &text);
[[nodiscard]] QString FormatTon(int64 nano);
[[nodiscard]] std::optional<std::vector<QString>> ParseUsernames(
	const QString &text);
[[nodiscard]] std::optional<QString> ParsePhone(const QString &text);

} // namespace VisualMod
