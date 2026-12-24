#include "visualmod/visualmod_account.h"

#include "visualmod/visualmod_format.h"

#include <QtCore/QJsonArray>
#include <QtCore/QStringList>

#include <algorithm>

namespace VisualMod {
namespace {

[[nodiscard]] std::optional<int64> ReadNumber(
		const QJsonObject &object,
		const QString &key) {
	auto ok = false;
	const auto value = int64(object.value(key).toString().toLongLong(&ok));
	return ok ? std::make_optional(value) : std::nullopt;
}

[[nodiscard]] std::optional<int64> ReadBalance(
		const QJsonObject &object,
		const QString &key) {
	const auto value = ReadNumber(object, key);
	return (value && *value >= 0) ? value : std::nullopt;
}

[[nodiscard]] uint64 ReadId(const QJsonObject &object, const QString &key) {
	return uint64(object.value(key).toString().toULongLong());
}

[[nodiscard]] Profile ProfileFromJson(const QJsonObject &object) {
	auto usernames = QStringList();
	for (const auto &value : object.value(u"usernames"_q).toArray()) {
		usernames.push_back(value.toString());
	}
	return {
		.enabled = object.value(u"enabled"_q).toBool(true),
		.premium = object.value(u"premium"_q).toBool(false),
		.stars = ReadBalance(object, u"stars"_q),
		.nanoTon = ReadBalance(object, u"nano_ton"_q),
		.usernames = ParseUsernames(
			usernames.join(' ')).value_or(std::vector<QString>()),
		.phone = ParsePhone(
			object.value(u"phone"_q).toString()).value_or(QString()),
	};
}

[[nodiscard]] std::optional<GiftRecord> GiftFromJson(
		const QJsonObject &object) {
	const auto peer = ReadId(object, u"peer"_q);
	const auto message = ReadNumber(object, u"message"_q);
	const auto gift = ReadId(object, u"gift"_q);
	if (!peer || !message || !gift) {
		return std::nullopt;
	}
	return GiftRecord{
		.key = { .peer = peer, .message = *message },
		.gift = gift,
		.date = int32(object.value(u"date"_q).toInt()),
		.comment = object.value(u"comment"_q).toString(),
		.out = object.value(u"out"_q).toBool(),
		.removed = object.value(u"removed"_q).toBool(),
	};
}

[[nodiscard]] QJsonObject GiftToJson(const GiftRecord &record) {
	auto result = QJsonObject();
	result.insert(u"peer"_q, QString::number(record.key.peer));
	result.insert(u"message"_q, QString::number(record.key.message));
	result.insert(u"gift"_q, QString::number(record.gift));
	result.insert(u"date"_q, record.date);
	if (!record.comment.isEmpty()) {
		result.insert(u"comment"_q, record.comment);
	}
	result.insert(u"out"_q, record.out);
	if (record.removed) {
		result.insert(u"removed"_q, true);
	}
	return result;
}

[[nodiscard]] std::optional<MessageKey> ClaimFromText(const QString &text) {
	const auto parts = text.split('_');
	if (parts.size() != 2) {
		return std::nullopt;
	}
	auto ok = false;
	const auto peer = uint64(parts.front().toULongLong());
	const auto message = int64(parts.back().toLongLong(&ok));
	return (peer && ok)
		? std::make_optional(MessageKey{ .peer = peer, .message = message })
		: std::nullopt;
}

[[nodiscard]] auto FindGift(Account &account, const MessageKey &key) {
	return std::ranges::find(account.gifts, key, &GiftRecord::key);
}

} // namespace

Account AccountFromJson(const QJsonObject &object) {
	auto result = Account{ .profile = ProfileFromJson(object) };
	for (const auto &value : object.value(u"gifts"_q).toArray()) {
		if (auto record = GiftFromJson(value.toObject())) {
			result.gifts.push_back(std::move(*record));
		}
	}
	for (const auto &value : object.value(u"claims"_q).toArray()) {
		if (const auto claim = ClaimFromText(value.toString())) {
			result.claims.push_back(*claim);
		}
	}
	return result;
}

QJsonObject AccountToJson(const Account &account) {
	const auto &profile = account.profile;
	auto result = QJsonObject();
	result.insert(u"enabled"_q, profile.enabled);
	result.insert(u"premium"_q, profile.premium);
	if (profile.stars) {
		result.insert(u"stars"_q, QString::number(*profile.stars));
	}
	if (profile.nanoTon) {
		result.insert(u"nano_ton"_q, QString::number(*profile.nanoTon));
	}
	if (!profile.phone.isEmpty()) {
		result.insert(u"phone"_q, profile.phone);
	}
	auto usernames = QJsonArray();
	for (const auto &username : profile.usernames) {
		usernames.push_back(username);
	}
	result.insert(u"usernames"_q, usernames);
	auto gifts = QJsonArray();
	for (const auto &record : account.gifts) {
		gifts.push_back(GiftToJson(record));
	}
	result.insert(u"gifts"_q, gifts);
	auto claims = QJsonArray();
	for (const auto &claim : account.claims) {
		claims.push_back(QString::number(claim.peer)
			+ '_'
			+ QString::number(claim.message));
	}
	result.insert(u"claims"_q, claims);
	return result;
}

bool AddGift(Account &account, GiftRecord record) {
	if (FindGift(account, record.key) != end(account.gifts)) {
		return false;
	}
	account.gifts.push_back(std::move(record));
	return true;
}

bool RemoveGift(Account &account, const MessageKey &key) {
	const auto i = FindGift(account, key);
	if (i == end(account.gifts) || i->removed) {
		return false;
	}
	i->removed = true;
	return true;
}

bool AddClaim(Account &account, const MessageKey &key) {
	auto &claims = account.claims;
	if (std::ranges::find(claims, key) != end(claims)) {
		return false;
	}
	claims.push_back(key);
	return true;
}

bool Spend(std::optional<int64> &balance, int64 amount) {
	if (!balance) {
		return true;
	} else if (*balance < amount) {
		return false;
	}
	*balance -= amount;
	return true;
}

std::vector<GiftRecord> ProfileGifts(
		const Account &account,
		uint64 self,
		uint64 peer) {
	auto result = std::vector<GiftRecord>();
	for (const auto &record : account.gifts) {
		const auto owner = record.out ? record.key.peer : self;
		if (!record.removed && owner == peer) {
			result.push_back(record);
		}
	}
	std::ranges::stable_sort(result, std::greater<>(), &GiftRecord::date);
	return result;
}

} // namespace VisualMod
