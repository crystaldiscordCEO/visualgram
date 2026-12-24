#pragma once

#include "core/credits_amount.h"
#include "visualmod/visualmod_account.h"

class PeerData;

namespace Main {
class Session;
} // namespace Main

namespace VisualMod {

[[nodiscard]] Profile Current(not_null<Main::Session*> session);
[[nodiscard]] rpl::producer<Profile> Value(not_null<Main::Session*> session);
bool Save(not_null<Main::Session*> session, Profile profile);

[[nodiscard]] rpl::producer<CreditsAmount> StarsValue(
	not_null<Main::Session*> session,
	rpl::producer<CreditsAmount> real);
[[nodiscard]] rpl::producer<CreditsAmount> TonValue(
	not_null<Main::Session*> session,
	rpl::producer<CreditsAmount> real);
[[nodiscard]] rpl::producer<int64> NanoTonValue(
	not_null<Main::Session*> session,
	rpl::producer<int64> real);

[[nodiscard]] bool HasBalance(not_null<Main::Session*> session);
[[nodiscard]] bool ShowsPremium(not_null<const PeerData*> peer);
[[nodiscard]] rpl::producer<bool> ShowsPremiumValue(
	not_null<Main::Session*> session);

[[nodiscard]] rpl::producer<std::vector<GiftRecord>> ProfileGiftsValue(
	not_null<PeerData*> peer);
void RecordGift(not_null<Main::Session*> session, GiftRecord record);
void ForgetGift(not_null<Main::Session*> session, const MessageKey &key);
[[nodiscard]] bool ClaimMessage(
	not_null<Main::Session*> session,
	const MessageKey &key);

} // namespace VisualMod
