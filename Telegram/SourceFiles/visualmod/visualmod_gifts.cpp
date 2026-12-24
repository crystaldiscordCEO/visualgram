#include "visualmod/visualmod_gifts.h"

#include "api/api_common.h"
#include "apiwrap.h"
#include "boxes/star_gift_box.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_session.h"
#include "data/data_thread.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item_helpers.h"
#include "history/history_item_components.h"
#include "info/peer_gifts/info_peer_gifts_common.h"
#include "inline_bots/bot_attach_web_view.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/layers/generic_box.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "visualmod/visualmod_state.h"
#include "window/window_peer_menu.h"
#include "window/window_session_controller.h"

#include "styles/style_boxes.h"
#include "styles/style_layers.h"

#include <QtCore/QRegularExpression>

namespace VisualMod {
namespace {

using Info::PeerGifts::GiftDescriptor;
using Info::PeerGifts::GiftTypeStars;

constexpr auto kCommentLimit = 200;

struct Catalog {
	rpl::variable<std::vector<GiftTypeStars>> list;
	rpl::lifetime loading;
	bool requested = false;
};

[[nodiscard]] QString Header() {
	return u"🎁 Визуальный подарок из мода VisualGram"_q;
}

[[nodiscard]] not_null<Catalog*> CatalogFor(
		not_null<Main::Session*> session) {
	static auto Map = base::flat_map<
		not_null<Main::Session*>,
		std::unique_ptr<Catalog>>();
	auto i = Map.find(session);
	if (i == end(Map)) {
		i = Map.emplace(session, std::make_unique<Catalog>()).first;
		session->lifetime().add([=] { Map.remove(session); });
	}
	const auto result = i->second.get();
	if (!result->requested) {
		result->requested = true;
		result->loading = Info::PeerGifts::GiftsStars(
			session,
			session->user()
		) | rpl::on_next([=](std::vector<GiftTypeStars> &&list) {
			if (list.empty()) {
				result->requested = false;
			} else {
				result->list = std::move(list);
			}
		});
	}
	return result;
}

[[nodiscard]] bool SpendStars(
		not_null<Main::Session*> session,
		int64 price) {
	auto profile = Current(session);
	if (!profile.enabled || !profile.stars) {
		return true;
	} else if (*profile.stars < price) {
		return false;
	}
	*profile.stars -= price;
	Save(session, std::move(profile));
	return true;
}

bool SendGift(
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user,
		const Data::StarGift &gift,
		const QString &comment) {
	const auto session = &controller->session();
	if (user->starsPerMessageChecked() > 0) {
		controller->showToast(
			u"Сообщения этому человеку стоят настоящих звёзд, подарок не отправлен."_q);
		return false;
	} else if (!SpendStars(session, gift.stars)) {
		controller->showToast(
			u"Не хватает визуальных звёзд. Добавь их в меню мода."_q);
		return false;
	}
	auto action = Api::SendAction(session->data().history(user));
	action.clearDraft = false;
	auto message = Api::MessageToSend(action);
	message.textWithTags = { EncodeGift({
		.giftId = gift.id,
		.comment = comment,
	}) };
	message.webPage.removed = true;
	session->api().sendMessage(std::move(message));
	return true;
}

void ConfirmGiftBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user,
		Data::StarGift gift,
		Fn<void()> sent) {
	box->setTitle(rpl::single(u"Визуальный подарок"_q));
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		rpl::single(u"Получатель: %1. Цена: %2 визуальных звёзд. "
			u"Настоящие звёзды не тратятся."_q.arg(
				user->name(),
				QString::number(gift.stars))),
		st::boxLabel));
	const auto field = box->addRow(object_ptr<Ui::InputField>(
		box,
		st::defaultInputField,
		rpl::single(u"Комментарий"_q)));
	field->setMaxLength(kCommentLimit);
	box->setFocusCallback([=] { field->setFocusFast(); });
	const auto submit = [=] {
		const auto comment = field->getLastText().trimmed();
		if (SendGift(controller, user, gift, comment)) {
			box->closeBox();
			sent();
		}
	};
	field->submits() | rpl::on_next(submit, field->lifetime());
	box->addButton(rpl::single(u"Подарить"_q), submit);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}

void ChooseGiftBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user) {
	box->setWidth(st::boxWideWidth);
	box->setTitle(rpl::single(u"Подарок для %1"_q.arg(user->shortName())));
	auto gifts = CatalogFor(&controller->session())->list.value(
	) | rpl::map([](const std::vector<GiftTypeStars> &list) {
		auto result = Ui::GiftsDescriptor();
		for (const auto &gift : list) {
			if (!gift.resale && !gift.info.unique) {
				result.list.push_back(gift);
			}
		}
		return result;
	});
	const auto close = crl::guard(box, [=] { box->closeBox(); });
	const auto open = [=](const GiftDescriptor &descriptor) {
		if (const auto gift = std::get_if<GiftTypeStars>(&descriptor)) {
			const auto peer = user->session().data().history(user);
			controller->show(Box(
				ConfirmGiftBox,
				controller,
				user,
				gift->info,
				[=] {
					close();
					controller->showPeerHistory(peer);
				}));
		}
	};
	box->verticalLayout()->add(Ui::MakeGiftsList({
		.window = controller,
		.peer = user,
		.gifts = std::move(gifts),
		.handler = open,
	}));
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });
}

} // namespace

QString EncodeGift(const GiftMessage &gift) {
	auto result = Header()
		+ u"\nvg-gift:"_q
		+ QString::number(gift.giftId);
	if (!gift.comment.isEmpty()) {
		result += '\n' + gift.comment;
	}
	return result;
}

std::optional<GiftMessage> DecodeGift(const QString &text) {
	static const auto Expression = QRegularExpression(
		u"^\\nvg-gift:(\\d{1,20})(?:\\n(.*))?$"_q,
		QRegularExpression::DotMatchesEverythingOption);
	const auto header = Header();
	if (!text.startsWith(header)) {
		return std::nullopt;
	}
	const auto match = Expression.match(text.mid(header.size()));
	const auto giftId = match.captured(1).toULongLong();
	if (!match.hasMatch() || !giftId) {
		return std::nullopt;
	}
	return GiftMessage{
		.giftId = giftId,
		.comment = match.captured(2).trimmed().left(kCommentLimit),
	};
}

Data::GiftCode PrepareGiftCode(const GiftMessage &gift) {
	return Data::GiftCode{
		.stargiftId = gift.giftId,
		.message = { gift.comment.isEmpty()
			? u"Его видят только пользователи VisualGram."_q
			: gift.comment },
		.type = Data::GiftType::StarGift,
		.visual = true,
	};
}

PreparedServiceText PrepareGiftText(not_null<PeerData*> from) {
	auto result = PreparedServiceText();
	if (from->isSelf()) {
		result.text = { u"Вы отправили визуальный подарок"_q };
	} else {
		result.links.push_back(from->createOpenLink());
		result.text = tr::link(from->shortName(), 1).append(
			u" дарит вам визуальный подарок"_q);
	}
	return result;
}

rpl::producer<Data::StarGift> GiftValue(
		not_null<Main::Session*> session,
		uint64 giftId) {
	return CatalogFor(session)->list.value(
	) | rpl::map([=](const std::vector<GiftTypeStars> &list) {
		const auto i = ranges::find_if(list, [&](const GiftTypeStars &gift) {
			return !gift.resale && (gift.info.id == giftId);
		});
		return (i != end(list))
			? std::make_optional(i->info)
			: std::nullopt;
	}) | rpl::filter([](const std::optional<Data::StarGift> &gift) {
		return gift.has_value();
	}) | rpl::map([](const std::optional<Data::StarGift> &gift) {
		return *gift;
	}) | rpl::take(1);
}

void ShowGiftRecipient(not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	const auto chosen = [=](not_null<Data::Thread*> thread) {
		const auto strong = weak.get();
		const auto user = thread->peer()->asUser();
		if (!strong) {
			return true;
		} else if (!user || user->isBot() || user->isSelf()) {
			strong->showToast(u"Выбери человека, а не бота или группу."_q);
			return false;
		}
		strong->show(Box(ChooseGiftBox, strong, user));
		return true;
	};
	Window::ShowChooseRecipientBox(
		controller,
		chosen,
		rpl::single(u"Кому подарить"_q),
		nullptr,
		InlineBots::PeerType::User);
}

} // namespace VisualMod
