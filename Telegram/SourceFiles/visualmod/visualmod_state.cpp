#include "visualmod/visualmod_state.h"

#include "data/data_peer.h"
#include "data/data_peer_values.h"
#include "main/main_session.h"
#include "settings.h"
#include "visualmod/visualmod_format.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>

namespace VisualMod {
namespace {

struct Storage {
	base::flat_map<uint64, Account> accounts;
	base::flat_set<uint64> changedGifts;
	rpl::event_stream<uint64> profileChanges;
	rpl::event_stream<uint64> giftChanges;
	bool loaded = false;
	bool writing = false;
};

[[nodiscard]] QString FilePath() {
	return cWorkingDir() + u"tdata/visualgram.json"_q;
}

[[nodiscard]] uint64 AccountId(not_null<Main::Session*> session) {
	return session->userPeerId().value;
}

[[nodiscard]] Storage &Instance() {
	static auto Result = Storage();
	if (!Result.loaded) {
		Result.loaded = true;
		auto file = QFile(FilePath());
		if (file.open(QIODevice::ReadOnly)) {
			const auto root = QJsonDocument::fromJson(file.readAll()).object();
			for (auto i = root.begin(); i != root.end(); ++i) {
				if (const auto id = uint64(i.key().toULongLong())) {
					Result.accounts[id] = AccountFromJson(
						i.value().toObject());
				}
			}
		}
	}
	return Result;
}

[[nodiscard]] const Account &AccountFor(uint64 id) {
	static const auto Empty = Account();
	const auto &accounts = Instance().accounts;
	const auto i = accounts.find(id);
	return (i != end(accounts)) ? i->second : Empty;
}

bool Write(const Storage &storage) {
	auto root = QJsonObject();
	for (const auto &[id, account] : storage.accounts) {
		root.insert(QString::number(id), AccountToJson(account));
	}
	QDir().mkpath(cWorkingDir() + u"tdata"_q);
	auto file = QSaveFile(FilePath());
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	return file.commit();
}

void ScheduleWrite() {
	if (Instance().writing) {
		return;
	}
	Instance().writing = true;
	crl::on_main([] {
		auto &storage = Instance();
		storage.writing = false;
		if (!Write(storage)) {
			LOG(("VisualGram Error: could not write the data file."));
		}
		for (const auto id : base::take(storage.changedGifts)) {
			storage.giftChanges.fire_copy(id);
		}
	});
}

[[nodiscard]] rpl::producer<> ChangesFor(
		rpl::producer<uint64> changes,
		uint64 id) {
	return std::move(changes) | rpl::filter([=](uint64 changed) {
		return changed == id;
	}) | rpl::to_empty;
}

} // namespace

Profile Current(not_null<Main::Session*> session) {
	return AccountFor(AccountId(session)).profile;
}

rpl::producer<Profile> Value(not_null<Main::Session*> session) {
	return rpl::single(rpl::empty) | rpl::then(ChangesFor(
		Instance().profileChanges.events(),
		AccountId(session)
	)) | rpl::map([=] {
		return Current(session);
	});
}

bool Save(not_null<Main::Session*> session, Profile profile) {
	auto &storage = Instance();
	const auto id = AccountId(session);
	storage.accounts[id].profile = std::move(profile);
	const auto result = Write(storage);
	storage.profileChanges.fire_copy(id);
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

rpl::producer<int64> NanoTonValue(
		not_null<Main::Session*> session,
		rpl::producer<int64> real) {
	return rpl::combine(
		std::move(real),
		Value(session)
	) | rpl::map([](int64 amount, const Profile &profile) {
		return profile.enabled ? profile.nanoTon.value_or(amount) : amount;
	});
}

bool HasBalance(not_null<Main::Session*> session) {
	const auto profile = Current(session);
	return profile.enabled
		&& (profile.premium || profile.stars || profile.nanoTon);
}

bool ShowsPremium(not_null<const PeerData*> peer) {
	if (peer->isPremium()) {
		return true;
	} else if (!peer->isSelf()) {
		return false;
	}
	const auto &profile = AccountFor(peer->id.value).profile;
	return profile.enabled && profile.premium;
}

rpl::producer<bool> ShowsPremiumValue(not_null<Main::Session*> session) {
	return rpl::combine(
		Data::AmPremiumValue(session),
		Value(session)
	) | rpl::map([](bool real, const Profile &profile) {
		return real || (profile.enabled && profile.premium);
	}) | rpl::distinct_until_changed();
}

rpl::producer<std::vector<GiftRecord>> ProfileGiftsValue(
		not_null<PeerData*> peer) {
	const auto self = AccountId(&peer->session());
	const auto id = peer->id.value;
	return rpl::single(rpl::empty) | rpl::then(rpl::merge(
		ChangesFor(Instance().giftChanges.events(), self),
		ChangesFor(Instance().profileChanges.events(), self)
	)) | rpl::map([=] {
		const auto &account = AccountFor(self);
		return account.profile.enabled
			? ProfileGifts(account, self, id)
			: std::vector<GiftRecord>();
	}) | rpl::distinct_until_changed();
}

void RecordGift(not_null<Main::Session*> session, GiftRecord record) {
	auto &storage = Instance();
	const auto id = AccountId(session);
	if (AddGift(storage.accounts[id], std::move(record))) {
		storage.changedGifts.emplace(id);
		ScheduleWrite();
	}
}

void ForgetGift(not_null<Main::Session*> session, const MessageKey &key) {
	auto &storage = Instance();
	const auto id = AccountId(session);
	if (RemoveGift(storage.accounts[id], key)) {
		storage.changedGifts.emplace(id);
		ScheduleWrite();
	}
}

bool ClaimMessage(not_null<Main::Session*> session, const MessageKey &key) {
	if (!AddClaim(Instance().accounts[AccountId(session)], key)) {
		return false;
	}
	ScheduleWrite();
	return true;
}

} // namespace VisualMod
