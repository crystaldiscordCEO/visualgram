#include "visualmod/visualmod_gifts.h"

#include "api/api_common.h"
#include "apiwrap.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "boxes/peer_list_controllers.h"
#include "core/click_handler_types.h"
#include "data/data_chat_participant_status.h"
#include "data/data_credits.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_session.h"
#include "data/data_star_gift.h"
#include "data/data_thread.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/history_item_helpers.h"
#include "info/peer_gifts/info_peer_gifts_common.h"
#include "info/peer_gifts/info_peer_gifts_widget.h"
#include "info/info_memento.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "settings/settings_credits_graphics.h"
#include "ui/layers/generic_box.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "visualmod/visualmod_format.h"
#include "visualmod/visualmod_state.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_credits.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_widgets.h"

namespace VisualMod {
namespace {

using Info::PeerGifts::GiftDescriptor;
using Info::PeerGifts::GiftTypePremium;
using Info::PeerGifts::GiftTypeStars;

constexpr auto kDaysInMonth = 30;

struct Catalog {
	rpl::variable<std::vector<GiftTypeStars>> list;
	rpl::lifetime loading;
	bool requested = false;
};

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

[[nodiscard]] std::optional<Data::StarGift> FindGift(
		const std::vector<GiftTypeStars> &list,
		uint64 giftId) {
	const auto i = ranges::find_if(list, [&](const GiftTypeStars &gift) {
		return !gift.resale && (gift.info.id == giftId);
	});
	return (i != end(list)) ? std::make_optional(i->info) : std::nullopt;
}

[[nodiscard]] QString DefaultNote(MessageKind kind) {
	switch (kind) {
	case MessageKind::Gift:
		return u"Его видят только пользователи VisualGram."_q;
	case MessageKind::Stars:
		return u"Визуальные звёзды из VisualGram, купить на них ничего нельзя."_q;
	case MessageKind::Ton:
		return u"Визуальные TON из VisualGram, вывести их нельзя."_q;
	case MessageKind::Premium:
		return u"Визуальная подписка из VisualGram, функции она не открывает."_q;
	}
	Unexpected("Kind in VisualMod::DefaultNote.");
}

[[nodiscard]] Data::SavedStarGift PrepareSavedGift(
		not_null<PeerData*> owner,
		const GiftRecord &record,
		const Data::StarGift &info) {
	const auto self = owner->session().userPeerId();
	return {
		.info = info,
		.manageId = Data::SavedStarGiftId::User(MsgId(record.key.message)),
		.message = { record.comment },
		.fromId = record.out ? self : PeerId(record.key.peer),
		.date = record.date,
	};
}

[[nodiscard]] MessageKey SavedGiftKey(
		not_null<PeerData*> owner,
		const Data::SavedStarGift &gift) {
	return {
		.peer = (owner->isSelf() ? gift.fromId : owner->id).value,
		.message = gift.manageId.userMessageId().bare,
	};
}

[[nodiscard]] std::optional<GiftRecord> RecordFromItem(
		not_null<HistoryItem*> item) {
	const auto media = item->media();
	const auto gift = media ? media->gift() : nullptr;
	if (!gift || !gift->visual || gift->type != Data::GiftType::StarGift) {
		return std::nullopt;
	}
	const auto &text = gift->message.text;
	return GiftRecord{
		.key = {
			.peer = item->history()->peer->id.value,
			.message = item->id.bare,
		},
		.gift = gift->stargiftId,
		.date = item->date(),
		.comment = (text == DefaultNote(MessageKind::Gift))
			? QString()
			: text,
		.out = item->out(),
	};
}

[[nodiscard]] bool CanReceive(not_null<UserData*> user) {
	return !user->isSelf()
		&& !user->isBot()
		&& !user->isServiceUser()
		&& !user->isInaccessible();
}

[[nodiscard]] QString SendProblem(not_null<UserData*> user) {
	return (user->starsPerMessageChecked() > 0)
		? u"Сообщения этому человеку стоят настоящих звёзд, "
			"поэтому мод ничего не отправил."_q
		: !Data::CanSendTexts(user)
		? u"Этому человеку сейчас нельзя написать."_q
		: QString();
}

void SendMessage(not_null<UserData*> user, const Message &message) {
	const auto session = &user->session();
	auto action = Api::SendAction(session->data().history(user));
	action.clearDraft = false;
	auto data = Api::MessageToSend(action);
	data.textWithTags = { EncodeMessage(message) };
	data.webPage.removed = true;
	session->api().sendMessage(std::move(data));
}

[[nodiscard]] QString FormatBalance(MessageKind kind, int64 value) {
	return (kind == MessageKind::Stars)
		? Lang::FormatCountDecimal(value)
		: FormatTon(value);
}

[[nodiscard]] std::optional<int64> &BalanceOf(
		Profile &profile,
		MessageKind kind) {
	return (kind == MessageKind::Stars) ? profile.stars : profile.nanoTon;
}

[[nodiscard]] bool SpendBalance(
		not_null<Main::Session*> session,
		MessageKind kind,
		int64 amount) {
	auto profile = Current(session);
	if (!Spend(BalanceOf(profile, kind), amount)) {
		return false;
	}
	Save(session, std::move(profile));
	return true;
}

void ClaimBalance(
		not_null<Window::SessionController*> controller,
		const MessageKey &key,
		MessageKind kind,
		int64 amount) {
	const auto session = &controller->session();
	auto profile = Current(session);
	if (!profile.enabled) {
		controller->showToast(
			u"Сначала включи визуальные данные в меню Ctrl+Alt+K."_q);
		return;
	} else if (!ClaimMessage(session, key)) {
		controller->showToast(u"Это уже на твоём визуальном балансе."_q);
		return;
	}
	const auto limit = (kind == MessageKind::Stars)
		? kMaxStars
		: (kMaxTon * kNanoInOne);
	auto &balance = BalanceOf(profile, kind);
	balance = std::min(balance.value_or(0) + amount, limit);
	const auto text = FormatBalance(kind, *balance);
	Save(session, std::move(profile));
	controller->showToast(u"Добавлено. На визуальном балансе: %1."_q.arg(text));
}

void ClaimPremium(not_null<Window::SessionController*> controller) {
	const auto session = &controller->session();
	auto profile = Current(session);
	if (!profile.enabled) {
		controller->showToast(
			u"Сначала включи визуальные данные в меню Ctrl+Alt+K."_q);
		return;
	} else if (profile.premium) {
		controller->showToast(u"Визуальный Premium уже включён."_q);
		return;
	}
	profile.premium = true;
	Save(session, std::move(profile));
	controller->showToast(u"Визуальный Premium включён, звезда появилась у "
		"твоего имени. Выключить его можно в меню Ctrl+Alt+K."_q);
}

void ViewGift(
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item) {
	const auto media = item->media();
	const auto gift = media ? media->gift() : nullptr;
	if (!gift || !gift->visual) {
		return;
	}
	const auto key = MessageKey{
		.peer = item->history()->peer->id.value,
		.message = item->id.bare,
	};
	switch (gift->type) {
	case Data::GiftType::StarGift: {
		const auto record = RecordFromItem(item);
		const auto info = FindGift(
			CatalogFor(&controller->session())->list.current(),
			gift->stargiftId);
		if (!record || !info) {
			controller->showToast(u"Подарок ещё загружается."_q);
			return;
		}
		const auto owner = record->out
			? item->history()->peer
			: controller->session().user();
		ShowSavedGift(controller, owner, PrepareSavedGift(owner, *record, *info));
	} break;
	case Data::GiftType::Credits:
	case Data::GiftType::Ton: {
		const auto kind = (gift->type == Data::GiftType::Credits)
			? MessageKind::Stars
			: MessageKind::Ton;
		if (item->out()) {
			controller->showToast(DefaultNote(kind));
		} else {
			ClaimBalance(controller, key, kind, gift->count);
		}
	} break;
	default:
		if (item->out()) {
			controller->showToast(DefaultNote(MessageKind::Premium));
		} else {
			ClaimPremium(controller);
		}
		break;
	}
}

void OpenAfterSending(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer,
		bool messageSent) {
	controller->window().hideSettingsAndLayer();
	if (messageSent) {
		controller->showPeerHistory(peer);
	} else {
		controller->showSection(Info::PeerGifts::Make(peer));
	}
}

void SendBalanceBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user,
		MessageKind kind) {
	const auto session = &controller->session();
	const auto stars = (kind == MessageKind::Stars);

	box->setTitle(rpl::single(stars
		? u"Отправить звёзды"_q
		: u"Отправить TON"_q));
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		Value(session) | rpl::map([=](Profile profile) {
			const auto balance = BalanceOf(profile, kind);
			return u"Получатель: %1\nНа визуальном балансе: %2"_q.arg(
				user->name(),
				balance ? FormatBalance(kind, *balance) : u"не задан"_q);
		}),
		st::boxLabel));
	const auto amount = box->addRow(object_ptr<Ui::InputField>(
		box,
		st::defaultInputField,
		rpl::single(stars ? u"Сколько звёзд"_q : u"Сколько TON"_q)));
	const auto comment = box->addRow(object_ptr<Ui::InputField>(
		box,
		st::defaultInputField,
		rpl::single(u"Комментарий"_q)));
	comment->setMaxLength(kCommentLimit);
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		rpl::single(u"Настоящие деньги не тратятся. Карточку увидят в "
			"VisualGram, в обычном Telegram придёт текст."_q),
		st::boxDividerLabel));

	const auto submit = [=] {
		const auto text = amount->getLastText();
		const auto parsed = stars ? ParseStars(text) : ParseTon(text);
		if (!parsed || !*parsed || (stars && *parsed > kMaxStarsInMessage)) {
			amount->showError();
			return;
		}
		const auto problem = SendProblem(user);
		if (!problem.isEmpty()) {
			controller->showToast(problem);
			return;
		} else if (!SpendBalance(session, kind, *parsed)) {
			amount->showError();
			controller->showToast(u"На визуальном балансе столько нет."_q);
			return;
		}
		SendMessage(user, {
			.kind = kind,
			.value = uint64(*parsed),
			.comment = comment->getLastText(),
		});
		OpenAfterSending(controller, user, true);
	};
	amount->submits() | rpl::on_next([=] {
		comment->setFocus();
	}, amount->lifetime());
	comment->submits() | rpl::on_next(submit, comment->lifetime());
	box->setFocusCallback([=] { amount->setFocusFast(); });
	box->addButton(tr::lng_send_button(), submit);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}

} // namespace

bool SendsVisually(not_null<Main::Session*> session) {
	const auto profile = Current(session);
	return profile.enabled && profile.stars;
}

bool SendsTonVisually(not_null<Main::Session*> session) {
	const auto profile = Current(session);
	return profile.enabled && profile.nanoTon;
}

bool CanSendTonVisually(not_null<UserData*> user) {
	return SendsTonVisually(&user->session()) && CanReceive(user);
}

Data::GiftCode PrepareGiftCode(const Message &message) {
	auto result = Data::GiftCode{
		.message = { message.comment.isEmpty()
			? DefaultNote(message.kind)
			: message.comment },
		.visual = true,
	};
	switch (message.kind) {
	case MessageKind::Gift:
		result.type = Data::GiftType::StarGift;
		result.stargiftId = message.value;
		break;
	case MessageKind::Stars:
		result.type = Data::GiftType::Credits;
		result.count = int64(message.value);
		break;
	case MessageKind::Ton:
		result.type = Data::GiftType::Ton;
		result.count = int64(message.value);
		break;
	case MessageKind::Premium:
		result.type = Data::GiftType::Premium;
		result.count = int64(message.value) * kDaysInMonth;
		break;
	}
	return result;
}

PreparedServiceText PrepareGiftText(
		not_null<PeerData*> from,
		const Message &message) {
	const auto what = [&] {
		switch (message.kind) {
		case MessageKind::Gift:
			return u"визуальный подарок"_q;
		case MessageKind::Stars:
		case MessageKind::Ton:
			return (message.kind == MessageKind::Stars
				? u"визуальные звёзды: %1"_q
				: u"визуальные TON: %1"_q).arg(
					FormatBalance(message.kind, int64(message.value)));
		case MessageKind::Premium:
			return u"визуальный Telegram Premium"_q;
		}
		Unexpected("Kind in VisualMod::PrepareGiftText.");
	}();
	auto result = PreparedServiceText();
	if (from->isSelf()) {
		result.text = { u"Вы отправили "_q + what };
	} else {
		result.links.push_back(from->createOpenLink());
		result.text = tr::link(from->shortName(), 1).append(
			u" отправляет вам "_q + what);
	}
	return result;
}

ClickHandlerPtr ViewGiftLink(not_null<HistoryItem*> item) {
	const auto itemId = item->fullId();
	return std::make_shared<LambdaClickHandler>([=](ClickContext context) {
		const auto my = context.other.value<ClickHandlerContext>();
		if (const auto controller = my.sessionWindow.get()) {
			auto &owner = controller->session().data();
			if (const auto item = owner.message(itemId)) {
				ViewGift(controller, item);
			}
		}
	});
}

void RecordGift(not_null<HistoryItem*> item) {
	if (!item->isRegular()) {
		return;
	} else if (auto record = RecordFromItem(item)) {
		RecordGift(&item->history()->session(), std::move(*record));
	}
}

rpl::producer<Data::StarGift> GiftValue(
		not_null<Main::Session*> session,
		uint64 giftId) {
	return CatalogFor(session)->list.value(
	) | rpl::map([=](const std::vector<GiftTypeStars> &list) {
		return FindGift(list, giftId);
	}) | rpl::filter([](const std::optional<Data::StarGift> &gift) {
		return gift.has_value();
	}) | rpl::map([](const std::optional<Data::StarGift> &gift) {
		return *gift;
	}) | rpl::take(1);
}

rpl::producer<std::vector<Data::SavedStarGift>> SavedGiftsValue(
		not_null<PeerData*> peer) {
	using Records = std::vector<GiftRecord>;
	using Gifts = std::vector<Data::SavedStarGift>;
	return ProfileGiftsValue(
		peer
	) | rpl::map([=](const Records &records) -> rpl::producer<Gifts> {
		if (records.empty()) {
			return rpl::single(Gifts());
		}
		return CatalogFor(&peer->session())->list.value(
		) | rpl::map([=](const std::vector<GiftTypeStars> &list) {
			auto result = Gifts();
			for (const auto &record : records) {
				if (const auto info = FindGift(list, record.gift)) {
					result.push_back(PrepareSavedGift(peer, record, *info));
				}
			}
			return result;
		});
	}) | rpl::flatten_latest();
}

rpl::producer<int> SavedGiftsCountValue(not_null<PeerData*> peer) {
	return SavedGiftsValue(
		peer
	) | rpl::map([](const std::vector<Data::SavedStarGift> &gifts) {
		return int(gifts.size());
	}) | rpl::distinct_until_changed();
}

void ShowSavedGift(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> owner,
		const Data::SavedStarGift &gift) {
	const auto key = SavedGiftKey(owner, gift);
	auto entry = Settings::SavedStarGiftEntry(owner, gift);
	entry.bareMsgId = 0;
	entry.in = false;
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		Settings::ReceiptCreditsBox(
			box,
			controller,
			entry,
			Data::SubscriptionEntry());
		auto note = tr::marked(
			u"Это визуальный подарок, он показан только в VisualGram. "_q);
		note.append(tr::link(u"Убрать из профиля"_q));
		const auto label = box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(std::move(note)),
				st::creditsBoxAboutDivider),
			style::al_top);
		label->setClickHandlerFilter([=](const auto &...) {
			ForgetGift(&owner->session(), key);
			box->closeBox();
			return false;
		});
	}));
}

void FillSavedGiftMenu(
		not_null<Ui::PopupMenu*> menu,
		not_null<PeerData*> owner,
		const Data::SavedStarGift &gift) {
	const auto key = SavedGiftKey(owner, gift);
	menu->addAction(u"Убрать из профиля"_q, [=] {
		ForgetGift(&owner->session(), key);
	}, &st::menuIconDelete);
}

TextWithEntities SendGiftButtonText(TextWithEntities cost) {
	return tr::marked(u"Подарить визуально за "_q).append(std::move(cost));
}

QString SendGiftAbout(not_null<PeerData*> peer) {
	return (peer->isUser() && !peer->isSelf())
		? (u"Настоящие звёзды не тратятся. %1 получит сообщение, которое "
			"VisualGram покажет как подарок. Если включить «Показать только "
			"у меня», сообщения не будет."_q.arg(peer->shortName()))
		: (u"Настоящие звёзды не тратятся. Подарок появится в профиле "
			"только на твоём экране."_q);
}

bool SendGift(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer,
		const GiftDescriptor &descriptor,
		const QString &comment,
		bool onlyMe) {
	const auto session = &controller->session();
	const auto stars = std::get_if<GiftTypeStars>(&descriptor);
	const auto premium = std::get_if<GiftTypePremium>(&descriptor);
	const auto price = stars ? stars->info.stars : int64(premium->stars);
	const auto user = (onlyMe || peer->isSelf())
		? nullptr
		: peer->asUser();
	const auto problem = user ? SendProblem(user) : QString();
	if (!problem.isEmpty()) {
		controller->showToast(problem);
		return false;
	} else if (!SpendBalance(session, MessageKind::Stars, price)) {
		controller->showToast(
			u"Не хватает визуальных звёзд. Добавь их в меню Ctrl+Alt+K."_q);
		return false;
	} else if (user) {
		SendMessage(user, {
			.kind = stars ? MessageKind::Gift : MessageKind::Premium,
			.value = stars ? stars->info.id : uint64(premium->months),
			.comment = comment,
		});
	} else if (stars) {
		RecordGift(session, {
			.key = {
				.peer = peer->id.value,
				.message = -int64(base::RandomValue<uint32>()) - 1,
			},
			.gift = stars->info.id,
			.date = base::unixtime::now(),
			.comment = comment.trimmed(),
			.out = true,
		});
	}
	OpenAfterSending(controller, peer, user != nullptr);
	return true;
}

void ShowSendBalance(
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user,
		MessageKind kind) {
	controller->show(Box(SendBalanceBox, controller, user, kind));
}

void ChooseBalanceRecipient(
		not_null<Window::SessionController*> controller,
		MessageKind kind) {
	const auto weak = base::make_weak(controller);
	const auto chooser = std::make_shared<base::weak_qptr<Ui::BoxContent>>();
	const auto chosen = [=](not_null<Data::Thread*> thread) {
		const auto user = thread->peer()->asUser();
		if (const auto strong = weak.get(); strong && user) {
			ShowSendBalance(strong, user, kind);
		}
		if (const auto box = chooser->get()) {
			box->closeBox();
		}
	};
	const auto filter = [](not_null<Data::Thread*> thread) {
		const auto user = thread->peer()->asUser();
		return user && CanReceive(user);
	};
	const auto prepare = [](not_null<PeerListBox*> box) {
		box->setTitle(rpl::single(u"Кому отправить"_q));
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	};
	*chooser = controller->show(Box<PeerListBox>(
		std::make_unique<ChooseRecipientBoxController>(
			&controller->session(),
			chosen,
			filter),
		prepare));
}

} // namespace VisualMod
