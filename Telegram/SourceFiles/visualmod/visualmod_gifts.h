#pragma once

#include "visualmod/visualmod_message.h"

class HistoryItem;
struct PreparedServiceText;

namespace Data {
struct GiftCode;
struct SavedStarGift;
struct StarGift;
} // namespace Data

namespace Info::PeerGifts {
struct GiftDescriptor;
} // namespace Info::PeerGifts

namespace Main {
class Session;
} // namespace Main

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace VisualMod {

[[nodiscard]] bool SendsVisually(not_null<Main::Session*> session);
[[nodiscard]] bool SendsTonVisually(not_null<Main::Session*> session);
[[nodiscard]] bool CanSendTonVisually(not_null<UserData*> user);

[[nodiscard]] Data::GiftCode PrepareGiftCode(const Message &message);
[[nodiscard]] PreparedServiceText PrepareGiftText(
	not_null<PeerData*> from,
	const Message &message);
[[nodiscard]] ClickHandlerPtr ViewGiftLink(not_null<HistoryItem*> item);
void RecordGift(not_null<HistoryItem*> item);

[[nodiscard]] rpl::producer<Data::StarGift> GiftValue(
	not_null<Main::Session*> session,
	uint64 giftId);
[[nodiscard]] rpl::producer<std::vector<Data::SavedStarGift>> SavedGiftsValue(
	not_null<PeerData*> peer);
[[nodiscard]] rpl::producer<int> SavedGiftsCountValue(
	not_null<PeerData*> peer);
void ShowSavedGift(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> owner,
	const Data::SavedStarGift &gift);
void FillSavedGiftMenu(
	not_null<Ui::PopupMenu*> menu,
	not_null<PeerData*> owner,
	const Data::SavedStarGift &gift);

[[nodiscard]] TextWithEntities SendGiftButtonText(TextWithEntities cost);
[[nodiscard]] QString SendGiftAbout(not_null<PeerData*> peer);
[[nodiscard]] bool SendGift(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer,
	const Info::PeerGifts::GiftDescriptor &descriptor,
	const QString &comment,
	bool onlyMe);

void ShowSendBalance(
	not_null<Window::SessionController*> controller,
	not_null<UserData*> user,
	MessageKind kind);
void ChooseBalanceRecipient(
	not_null<Window::SessionController*> controller,
	MessageKind kind);

} // namespace VisualMod
