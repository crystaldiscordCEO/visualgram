#pragma once

#include "base/basic_types.h"

#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <optional>
#include <vector>

namespace VisualMod {

struct Profile {
	bool enabled = true;
	bool premium = false;
	std::optional<int64> stars;
	std::optional<int64> nanoTon;
	std::vector<QString> usernames;
	QString phone;

	friend inline bool operator==(
		const Profile &,
		const Profile &) = default;
};

struct MessageKey {
	uint64 peer = 0;
	int64 message = 0;

	friend inline bool operator==(
		const MessageKey &,
		const MessageKey &) = default;
};

struct GiftRecord {
	MessageKey key;
	uint64 gift = 0;
	int32 date = 0;
	QString comment;
	bool out = false;
	bool removed = false;

	friend inline bool operator==(
		const GiftRecord &,
		const GiftRecord &) = default;
};

struct Account {
	Profile profile;
	std::vector<GiftRecord> gifts;
	std::vector<MessageKey> claims;

	friend inline bool operator==(
		const Account &,
		const Account &) = default;
};

[[nodiscard]] Account AccountFromJson(const QJsonObject &object);
[[nodiscard]] QJsonObject AccountToJson(const Account &account);

bool AddGift(Account &account, GiftRecord record);
bool RemoveGift(Account &account, const MessageKey &key);
bool AddClaim(Account &account, const MessageKey &key);
bool Spend(std::optional<int64> &balance, int64 amount);

[[nodiscard]] std::vector<GiftRecord> ProfileGifts(
	const Account &account,
	uint64 self,
	uint64 peer);

} // namespace VisualMod
