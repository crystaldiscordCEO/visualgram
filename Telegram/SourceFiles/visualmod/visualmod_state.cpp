#include "visualmod/visualmod_state.h"

#include "data/data_user.h"
#include "main/main_session.h"
#include "settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>

namespace VisualMod {
namespace {

constexpr auto kNanoDigits = 9;
constexpr auto kNanoInOne = int64(1'000'000'000);
constexpr auto kMaxStars = int64(1'000'000'000'000);
constexpr auto kMaxTon = int64(1'000'000'000);
constexpr auto kMaxUsernames = 10;

struct Storage {
	base::flat_map<uint64, Profile> profiles;
	rpl::event_stream<uint64> changes;
	bool loaded = false;
};

[[nodiscard]] QString FilePath() {
	return cWorkingDir() + u"tdata/visualgram.json"_q;
}

[[nodiscard]] std::optional<int64> ReadNumber(
		const QJsonObject &object,
		const QString &key) {
	auto ok = false;
	const auto value = object.value(key).toString().toLongLong(&ok);
	return (ok && value >= 0) ? std::make_optional(int64(value)) : std::nullopt;
}

[[nodiscard]] Profile FromJson(const QJsonObject &object) {
	auto result = Profile();
	result.enabled = object.value(u"enabled"_q).toBool(true);
	result.stars = ReadNumber(object, u"stars"_q);
	result.nanoTon = ReadNumber(object, u"nano_ton"_q);
	result.phone = ParsePhone(
		object.value(u"phone"_q).toString()).value_or(QString());
	auto usernames = QStringList();
	for (const auto &value : object.value(u"usernames"_q).toArray()) {
		usernames.push_back(value.toString());
	}
	result.usernames = ParseUsernames(
		usernames.join(' ')).value_or(std::vector<QString>());
	return result;
}

[[nodiscard]] QJsonObject ToJson(const Profile &profile) {
	auto result = QJsonObject();
	result.insert(u"enabled"_q, profile.enabled);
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
	return result;
}

[[nodiscard]] Storage &Instance() {
	static auto Result = Storage();
	if (!Result.loaded) {
		Result.loaded = true;
		auto file = QFile(FilePath());
		if (file.open(QIODevice::ReadOnly)) {
			const auto root = QJsonDocument::fromJson(file.readAll()).object();
			for (auto i = root.begin(); i != root.end(); ++i) {
				if (const auto id = i.key().toULongLong()) {
					Result.profiles[id] = FromJson(i.value().toObject());
				}
			}
		}
	}
	return Result;
}

[[nodiscard]] bool Write(const Storage &storage) {
	auto root = QJsonObject();
	for (const auto &[id, profile] : storage.profiles) {
		root.insert(QString::number(id), ToJson(profile));
	}
	QDir().mkpath(cWorkingDir() + u"tdata"_q);
	auto file = QSaveFile(FilePath());
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	return file.commit();
}

} // namespace

Profile Current(not_null<Main::Session*> session) {
	const auto &profiles = Instance().profiles;
	const auto i = profiles.find(session->userPeerId().value);
	return (i != end(profiles)) ? i->second : Profile();
}

rpl::producer<Profile> Value(not_null<Main::Session*> session) {
	const auto id = session->userPeerId().value;
	return rpl::single(
		Current(session)
	) | rpl::then(Instance().changes.events(
	) | rpl::filter([=](uint64 changed) {
		return changed == id;
	}) | rpl::map([=] {
		return Current(session);
	}));
}

bool Save(not_null<Main::Session*> session, Profile profile) {
	auto &storage = Instance();
	const auto id = session->userPeerId().value;
	storage.profiles[id] = std::move(profile);
	const auto result = Write(storage);
	storage.changes.fire_copy(id);
	return result;
}

rpl::producer<CreditsAmount> StarsValue(
		not_null<Main::Session*> session,
		rpl::producer<CreditsAmount> real) {
	return rpl::combine(
		std::move(real),
		Value(session)
	) | rpl::map([](CreditsAmount amount, const Profile &profile) {
		return (profile.enabled && profile.stars)
			? CreditsAmount(*profile.stars)
			: amount;
	});
}

rpl::producer<CreditsAmount> TonValue(
		not_null<Main::Session*> session,
		rpl::producer<CreditsAmount> real) {
	return rpl::combine(
		std::move(real),
		Value(session)
	) | rpl::map([](CreditsAmount amount, const Profile &profile) {
		return (profile.enabled && profile.nanoTon)
			? CreditsAmount(
				*profile.nanoTon / kNanoInOne,
				*profile.nanoTon % kNanoInOne,
				CreditsType::Ton)
			: amount;
	});
}

std::optional<int64> ParseStars(const QString &text) {
	auto cleaned = text;
	cleaned.remove(QRegularExpression(u"\\s"_q));
	auto ok = false;
	const auto value = cleaned.toLongLong(&ok);
	return (ok && value >= 0 && value <= kMaxStars)
		? std::make_optional(int64(value))
		: std::nullopt;
}

std::optional<int64> ParseTon(const QString &text) {
	static const auto Expression = QRegularExpression(
		u"^(\\d{1,10})(?:[.,](\\d{1,9}))?$"_q);
	auto cleaned = text;
	cleaned.remove(QRegularExpression(u"\\s"_q));
	const auto match = Expression.match(cleaned);
	if (!match.hasMatch()) {
		return std::nullopt;
	}
	const auto whole = int64(match.captured(1).toLongLong());
	const auto nano = int64(match.captured(2).leftJustified(
		kNanoDigits,
		'0').toLongLong());
	return (whole <= kMaxTon)
		? std::make_optional(whole * kNanoInOne + nano)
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
		} else if (!ranges::contains(result, part)) {
			result.push_back(part);
		}
	}
	return (result.size() <= kMaxUsernames)
		? std::make_optional(std::move(result))
		: std::nullopt;
}

std::optional<QString> ParsePhone(const QString &text) {
	static const auto Allowed = QRegularExpression(u"^\\+?[0-9\\s()\\-]*$"_q);
	if (!Allowed.match(text.trimmed()).hasMatch()) {
		return std::nullopt;
	}
	auto digits = text;
	digits.remove(QRegularExpression(u"[^0-9]"_q));
	const auto size = digits.size();
	return (!size || (size >= 5 && size <= 15))
		? std::make_optional(digits)
		: std::nullopt;
}

} // namespace VisualMod
