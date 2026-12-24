#pragma once

#include "data/data_star_gift.h"

struct PreparedServiceText;

namespace Data {
struct GiftCode;
} // namespace Data

namespace Main {
class Session;
} // namespace Main

namespace Window {
class SessionController;
} // namespace Window

namespace VisualMod {

struct GiftMessage {
	uint64 giftId = 0;
	QString comment;
};

[[nodiscard]] QString EncodeGift(const GiftMessage &gift);
[[nodiscard]] std::optional<GiftMessage> DecodeGift(const QString &text);

[[nodiscard]] Data::GiftCode PrepareGiftCode(const GiftMessage &gift);
[[nodiscard]] PreparedServiceText PrepareGiftText(not_null<PeerData*> from);

[[nodiscard]] rpl::producer<Data::StarGift> GiftValue(
	not_null<Main::Session*> session,
	uint64 giftId);

void ShowGiftRecipient(not_null<Window::SessionController*> controller);

} // namespace VisualMod
