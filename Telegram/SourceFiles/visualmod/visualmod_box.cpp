#include "visualmod/visualmod_box.h"

#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "settings/settings_common.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/wrap/vertical_layout.h"
#include "visualmod/visualmod_gifts.h"
#include "visualmod/visualmod_state.h"
#include "window/window_session_controller.h"

#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

namespace VisualMod {
namespace {

[[nodiscard]] QString JoinUsernames(const std::vector<QString> &usernames) {
	auto result = QStringList();
	for (const auto &username : usernames) {
		result.push_back('@' + username);
	}
	return result.join(' ');
}

void MenuBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller) {
	const auto session = &controller->session();
	const auto was = Current(session);
	const auto container = box->verticalLayout();

	box->setTitle(rpl::single(u"VisualGram"_q));

	const auto enabled = container->add(object_ptr<Ui::SettingsButton>(
		container,
		rpl::single(u"Показывать визуальные данные"_q),
		st::settingsButtonNoIcon));
	enabled->toggleOn(rpl::single(was.enabled));

	const auto addField = [&](const QString &title, const QString &value) {
		return box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(title),
			value));
	};
	const auto stars = addField(
		u"Звёзды"_q,
		was.stars ? QString::number(*was.stars) : QString());
	const auto ton = addField(
		u"TON"_q,
		was.nanoTon ? FormatTon(*was.nanoTon) : QString());
	const auto usernames = addField(
		u"Юзернеймы через пробел"_q,
		JoinUsernames(was.usernames));
	const auto phone = addField(
		u"Номер телефона"_q,
		was.phone.isEmpty() ? QString() : ('+' + was.phone));

	const auto save = [=] {
		const auto starsText = stars->getLastText().trimmed();
		const auto tonText = ton->getLastText().trimmed();
		const auto parsedStars = ParseStars(starsText);
		const auto parsedTon = ParseTon(tonText);
		const auto parsedUsernames = ParseUsernames(usernames->getLastText());
		const auto parsedPhone = ParsePhone(phone->getLastText());
		if (!starsText.isEmpty() && !parsedStars) {
			stars->showError();
			return false;
		} else if (!tonText.isEmpty() && !parsedTon) {
			ton->showError();
			return false;
		} else if (!parsedUsernames) {
			usernames->showError();
			return false;
		} else if (!parsedPhone) {
			phone->showError();
			return false;
		}
		const auto saved = Save(session, {
			.enabled = enabled->toggled(),
			.stars = parsedStars,
			.nanoTon = parsedTon,
			.usernames = *parsedUsernames,
			.phone = *parsedPhone,
		});
		if (!saved) {
			controller->showToast(u"Не удалось записать настройки на диск."_q);
		}
		return true;
	};
	const auto submit = [=] {
		if (save()) {
			box->closeBox();
		}
	};
	for (const auto field : { stars, ton, usernames, phone }) {
		field->submits() | rpl::on_next(submit, field->lifetime());
	}

	Ui::AddSkip(container);
	Settings::AddButtonWithIcon(
		container,
		rpl::single(u"Подарить визуальный подарок"_q),
		st::settingsButton,
		{ &st::menuIconGiftPremium }
	)->setClickedCallback([=] {
		if (save()) {
			box->closeBox();
			ShowGiftRecipient(controller);
		}
	});
	Ui::AddSkip(container);
	Ui::AddDividerText(container, rpl::single(
		u"Баланс, юзернеймы и телефон меняются только на твоём экране. "
		u"Пустое поле показывает настоящее значение."_q));

	box->setFocusCallback([=] { stars->setFocusFast(); });
	box->addButton(tr::lng_settings_save(), submit);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	box->addLeftButton(rpl::single(u"Сбросить"_q), [=] {
		for (const auto field : { stars, ton, usernames, phone }) {
			field->clear();
		}
	});
}

} // namespace

void ShowMenu(not_null<Window::SessionController*> controller) {
	controller->show(Box(MenuBox, controller));
}

} // namespace VisualMod
