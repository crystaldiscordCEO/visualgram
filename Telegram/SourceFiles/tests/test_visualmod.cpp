#include "visualmod/visualmod_account.h"
#include "visualmod/visualmod_format.h"
#include "visualmod/visualmod_message.h"

#include "tests/test_named_checks.hpp"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>

#include <limits>

namespace {

using namespace VisualMod;
using Test::NamedChecks::Check;
using Test::NamedChecks::FirstFailure;

[[nodiscard]] QString Expect(bool condition, const char *what) {
	return condition ? QString() : QString::fromUtf8(what);
}

[[nodiscard]] QString RoundTrip(const Message &message) {
	const auto text = EncodeMessage(message);
	const auto decoded = DecodeMessage(text);
	return (decoded && *decoded == message)
		? QString()
		: (u"not restored from: "_q + text);
}

[[nodiscard]] QString RestoresEveryKind() {
	return FirstFailure({
		RoundTrip({ MessageKind::Gift, 5170145012310081615ULL, u"С праздником"_q }),
		RoundTrip({ MessageKind::Stars, 500, QString() }),
		RoundTrip({ MessageKind::Ton, 12'500'000'000ULL, u"Держи"_q }),
		RoundTrip({ MessageKind::Premium, 6, u"две\nстроки"_q }),
	});
}

[[nodiscard]] QString ReadsGiftsOfEarlierBuilds() {
	const auto plain = DecodeMessage(
		u"🎁 Визуальный подарок из мода VisualGram\nvg-gift:42"_q);
	const auto commented = DecodeMessage(
		u"🎁 Визуальный подарок из мода VisualGram\nvg-gift:42\nпривет"_q);
	return FirstFailure({
		Expect(
			plain == Message{ MessageKind::Gift, 42, QString() },
			"plain gift"),
		Expect(
			commented == Message{ MessageKind::Gift, 42, u"привет"_q },
			"gift with a comment"),
	});
}

[[nodiscard]] QString TellsReadersWithoutModWhatItIs() {
	const auto stars = EncodeMessage({ MessageKind::Stars, 500, QString() });
	const auto ton = EncodeMessage(
		{ MessageKind::Ton, 12'500'000'000ULL, QString() });
	const auto premium = EncodeMessage(
		{ MessageKind::Premium, 6, QString() });
	return FirstFailure({
		Expect(stars.contains(u"Визуальные звёзды"_q), "stars name"),
		Expect(stars.contains(u"500"_q), "stars amount"),
		Expect(ton.contains(u"Визуальные TON"_q), "ton name"),
		Expect(ton.contains(u"12.5"_q), "ton amount"),
		Expect(premium.contains(u"Визуальный Telegram Premium"_q), "premium"),
		Expect(premium.contains(u"6"_q), "premium months"),
	});
}

[[nodiscard]] QString IgnoresOrdinaryMessages() {
	const auto ignored = [](const QString &text) {
		return DecodeMessage(text)
			? (u"accepted: "_q + text)
			: QString();
	};
	auto changed = EncodeMessage({ MessageKind::Stars, 500, QString() });
	changed.replace(u"vg-stars:500"_q, u"vg-stars:900"_q);
	return FirstFailure({
		ignored(QString()),
		ignored(u"привет"_q),
		ignored(u"vg-gift:42"_q),
		ignored(u"Подарок\nvg-gift:42"_q),
		ignored(u"🎁 Визуальный подарок из мода VisualGram\nvg-gift:0"_q),
		ignored(u"🎁 Визуальный подарок из мода VisualGram\nvg-gift:abc"_q),
		ignored(u"🎁 Визуальный подарок из мода VisualGram"
			"\nvg-gift:99999999999999999999"_q),
		ignored(changed),
	});
}

[[nodiscard]] QString RefusesAmountsOutOfRange() {
	const auto refused = [](MessageKind kind, uint64 value) {
		return !DecodeMessage(EncodeMessage({ kind, value, QString() }));
	};
	return FirstFailure({
		Expect(
			refused(MessageKind::Stars, uint64(kMaxStarsInMessage) + 1),
			"too many stars"),
		Expect(
			refused(MessageKind::Ton, uint64(kMaxTon * kNanoInOne) + 1),
			"too many ton"),
		Expect(refused(MessageKind::Premium, 37), "too many months"),
		Expect(
			!refused(MessageKind::Stars, uint64(kMaxStarsInMessage)),
			"the largest amount of stars"),
		Expect(
			kMaxStarsInMessage <= std::numeric_limits<int>::max(),
			"the card counts stars as int"),
	});
}

[[nodiscard]] QString CutsLongComments() {
	const auto decoded = DecodeMessage(EncodeMessage({
		MessageKind::Gift,
		42,
		QString(kCommentLimit + 50, 'a'),
	}));
	return Expect(
		decoded && decoded->comment.size() == kCommentLimit,
		"comment length");
}

[[nodiscard]] QString ParsesBalances() {
	return FirstFailure({
		Expect(ParseStars(u"1 000"_q) == 1000, "stars with a space"),
		Expect(!ParseStars(u"-5"_q), "negative stars"),
		Expect(!ParseStars(u"много"_q), "stars as a word"),
		Expect(ParseTon(u"12,5"_q) == 12'500'000'000, "ton with a comma"),
		Expect(ParseTon(u"0.000000001"_q) == 1, "one nano ton"),
		Expect(!ParseTon(u"1.0000000001"_q), "ton too precise"),
		Expect(FormatTon(12'500'000'000) == u"12.5"_q, "ton to text"),
		Expect(FormatTon(3'000'000'000) == u"3"_q, "whole ton to text"),
	});
}

[[nodiscard]] QString ParsesNamesAndPhone() {
	const auto names = std::vector<QString>{ u"first"_q, u"second_1"_q };
	return FirstFailure({
		Expect(
			ParseUsernames(u"@first, second_1 @first"_q) == names,
			"usernames without repeats"),
		Expect(!ParseUsernames(u"плохое"_q), "bad username"),
		Expect(
			ParsePhone(u"+380 (12) 345-67-89"_q) == u"380123456789"_q,
			"phone digits"),
		Expect(!ParsePhone(u"12"_q), "short phone"),
	});
}

[[nodiscard]] Account Sample() {
	auto result = Account();
	result.profile = {
		.enabled = false,
		.premium = true,
		.stars = 1000,
		.nanoTon = 2'500'000'000,
		.usernames = { u"first"_q, u"second"_q },
		.phone = u"380123456789"_q,
	};
	result.gifts = {
		{
			.key = { .peer = 777, .message = 12 },
			.gift = 5170145012310081615ULL,
			.date = 1798143583,
			.comment = u"привет"_q,
			.out = true,
		},
		{
			.key = { .peer = 888, .message = -3 },
			.gift = 42,
			.date = 1798143584,
			.removed = true,
		},
	};
	result.claims = { { .peer = 777, .message = 15 } };
	return result;
}

[[nodiscard]] QString RestoresAccountFromJson() {
	const auto bytes = QJsonDocument(
		AccountToJson(Sample())).toJson(QJsonDocument::Compact);
	const auto restored = AccountFromJson(
		QJsonDocument::fromJson(bytes).object());
	return FirstFailure({
		Expect(restored.profile == Sample().profile, "profile"),
		Expect(restored.gifts == Sample().gifts, "gifts"),
		Expect(restored.claims == Sample().claims, "claims"),
	});
}

[[nodiscard]] QString ReadsJsonOfEarlierBuilds() {
	const auto account = AccountFromJson(QJsonDocument::fromJson(
		R"({"enabled":true,"stars":"500","usernames":["first"]})"
	).object());
	return FirstFailure({
		Expect(account.profile.enabled, "enabled"),
		Expect(!account.profile.premium, "premium is off"),
		Expect(account.profile.stars == 500, "stars"),
		Expect(!account.profile.nanoTon, "ton is not set"),
		Expect(account.gifts.empty(), "no gifts"),
	});
}

[[nodiscard]] QString SkipsBrokenRecords() {
	const auto account = AccountFromJson(QJsonDocument::fromJson(
		R"({"gifts":[{"peer":"777"},{"gift":"1"},5,
			{"peer":"777","message":"1","gift":"2","date":3}],
			"claims":["777","x_1","777_4"]})"
	).object());
	return FirstFailure({
		Expect(account.gifts.size() == 1, "one good gift"),
		Expect(account.claims.size() == 1, "one good claim"),
	});
}

[[nodiscard]] QString KeepsOneRecordPerMessage() {
	auto account = Account();
	const auto record = GiftRecord{
		.key = { .peer = 777, .message = 12 },
		.gift = 42,
	};
	return FirstFailure({
		Expect(AddGift(account, record), "first time"),
		Expect(!AddGift(account, record), "second time"),
		Expect(account.gifts.size() == 1, "one record"),
	});
}

[[nodiscard]] QString RemovedGiftStaysRemoved() {
	auto account = Account();
	const auto record = GiftRecord{
		.key = { .peer = 777, .message = 12 },
		.gift = 42,
		.out = true,
	};
	AddGift(account, record);
	return FirstFailure({
		Expect(ProfileGifts(account, 1, 777).size() == 1, "shown before"),
		Expect(RemoveGift(account, record.key), "removed"),
		Expect(!RemoveGift(account, record.key), "nothing more to remove"),
		Expect(!AddGift(account, record), "not added from the chat again"),
		Expect(ProfileGifts(account, 1, 777).empty(), "hidden after"),
	});
}

[[nodiscard]] QString SplitsGiftsBetweenProfiles() {
	auto account = Account();
	const auto add = [&](uint64 peer, int64 message, int32 date, bool out) {
		AddGift(account, {
			.key = { .peer = peer, .message = message },
			.gift = 42,
			.date = date,
			.out = out,
		});
	};
	add(777, 1, 100, true);
	add(777, 2, 200, false);
	add(888, 3, 300, true);
	add(777, 4, 400, true);
	add(1, 5, 500, true);
	const auto messages = [&](uint64 peer) {
		auto result = std::vector<int64>();
		for (const auto &record : ProfileGifts(account, 1, peer)) {
			result.push_back(record.key.message);
		}
		return result;
	};
	return FirstFailure({
		Expect(
			messages(777) == std::vector<int64>{ 4, 1 },
			"sent to this person, newest first"),
		Expect(messages(888) == std::vector<int64>{ 3 }, "another person"),
		Expect(
			messages(1) == std::vector<int64>{ 5, 2 },
			"received ones and the ones to myself"),
		Expect(messages(999).empty(), "a stranger"),
	});
}

[[nodiscard]] QString SpendsOnlyWhatIsThere() {
	auto balance = std::make_optional(int64(100));
	auto unset = std::optional<int64>();
	return FirstFailure({
		Expect(Spend(balance, 40) && balance == 60, "taken"),
		Expect(!Spend(balance, 61) && balance == 60, "not enough"),
		Expect(Spend(balance, 60) && balance == 0, "everything"),
		Expect(Spend(unset, 60) && !unset, "no visual balance"),
	});
}

[[nodiscard]] QString ClaimsOnce() {
	auto account = Account();
	const auto key = MessageKey{ .peer = 777, .message = 12 };
	return FirstFailure({
		Expect(AddClaim(account, key), "first time"),
		Expect(!AddClaim(account, key), "second time"),
		Expect(AddClaim(account, { 777, 13 }), "another message"),
	});
}

} // namespace

int main() {
	return Test::NamedChecks::Run({
		{ "restores every kind", RestoresEveryKind },
		{ "reads gifts of earlier builds", ReadsGiftsOfEarlierBuilds },
		{ "tells readers without mod what it is", TellsReadersWithoutModWhatItIs },
		{ "ignores ordinary messages", IgnoresOrdinaryMessages },
		{ "refuses amounts out of range", RefusesAmountsOutOfRange },
		{ "cuts long comments", CutsLongComments },
		{ "parses balances", ParsesBalances },
		{ "parses names and phone", ParsesNamesAndPhone },
		{ "restores account from json", RestoresAccountFromJson },
		{ "reads json of earlier builds", ReadsJsonOfEarlierBuilds },
		{ "skips broken records", SkipsBrokenRecords },
		{ "keeps one record per message", KeepsOneRecordPerMessage },
		{ "removed gift stays removed", RemovedGiftStaysRemoved },
		{ "splits gifts between profiles", SplitsGiftsBetweenProfiles },
		{ "spends only what is there", SpendsOnlyWhatIsThere },
		{ "claims once", ClaimsOnce },
	});
}
