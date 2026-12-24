#pragma once

#include "core/credits_amount.h"

namespace Main {
class Session;
} // namespace Main

namespace VisualMod {

struct Profile {
	bool enabled = true;
	std::optional<int64> stars;
	std::optional<int64> nanoTon;
	std::vector<QString> usernames;
	QString phone;

	friend inline bool operator==(
		const Profile &,
		const Profile &) = default;
};

[[nodiscard]] Profile Current(not_null<Main::Session*> session);
[[nodiscard]] rpl::producer<Profile> Value(not_null<Main::Session*> session);
bool Save(not_null<Main::Session*> session, Profile profile);

[[nodiscard]] rpl::producer<CreditsAmount> StarsValue(
	not_null<Main::Session*> session,
	rpl::producer<CreditsAmount> real);
[[nodiscard]] rpl::producer<CreditsAmount> TonValue(
	not_null<Main::Session*> session,
	rpl::producer<CreditsAmount> real);

[[nodiscard]] std::optional<int64> ParseStars(const QString &text);
[[nodiscard]] std::optional<int64> ParseTon(const QString &text);
[[nodiscard]] QString FormatTon(int64 nano);
[[nodiscard]] std::optional<std::vector<QString>> ParseUsernames(
	const QString &text);
[[nodiscard]] std::optional<QString> ParsePhone(const QString &text);

} // namespace VisualMod
