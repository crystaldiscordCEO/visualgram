#include "visualmod/visualmod_demo.h"

#include "core/application.h"
#include "main/main_account.h"
#include "main/main_app_config.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "main/main_session_settings.h"
#include "mtproto/mtp_instance.h"
#include "storage/storage_account.h"
#include "ui/rp_widget.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtNetwork/QTcpSocket>
#include <QtWidgets/QApplication>

namespace VisualMod {
namespace {

using MTP::details::SerializedRequest;

constexpr auto kPort = 17171;
constexpr auto kUpdate = -1;
constexpr auto kLogin = -2;
constexpr auto kWidgets = -3;

class Demo final {
public:
	Demo();

	void send(not_null<MTP::Instance*> instance, int id, const mtpBuffer &data);
	void write(int id, const mtpPrime *from, int count);

private:
	void read();
	void handle(int id, mtpBuffer &&data);
	void login(const mtpBuffer &data);
	void listWidgets();

	QTcpSocket _socket;
	QByteArray _input;
	base::flat_map<int, QPointer<MTP::Instance>> _instances;

};

Demo::Demo() {
	_socket.connectToHost(u"127.0.0.1"_q, kPort);
	_socket.waitForConnected(10000);
	QObject::connect(&_socket, &QTcpSocket::readyRead, [=] { read(); });
}

void Demo::write(int id, const mtpPrime *from, int count) {
	const int32 header[] = { id, count };
	_socket.write(reinterpret_cast<const char*>(header), sizeof(header));
	_socket.write(
		reinterpret_cast<const char*>(from),
		count * sizeof(mtpPrime));
	_socket.flush();
}

void Demo::send(
		not_null<MTP::Instance*> instance,
		int id,
		const mtpBuffer &data) {
	constexpr auto kSkip = SerializedRequest::kMessageBodyPosition;
	_instances[id] = instance.get();
	write(id, data.constData() + kSkip, data.size() - kSkip);
}

void Demo::read() {
	_input.append(_socket.readAll());
	while (_input.size() >= 8) {
		const auto header = reinterpret_cast<const int32*>(_input.constData());
		const auto id = header[0];
		const auto count = header[1];
		const auto size = 8 + count * int(sizeof(mtpPrime));
		if (_input.size() < size) {
			return;
		}
		auto data = mtpBuffer(count);
		memcpy(data.data(), _input.constData() + 8, size - 8);
		_input.remove(0, size);
		handle(id, std::move(data));
	}
}

void Demo::handle(int id, mtpBuffer &&data) {
	if (id == kLogin) {
		login(data);
		return;
	} else if (id == kWidgets) {
		listWidgets();
		return;
	}
	auto response = MTP::Response();
	response.reply = std::move(data);
	if (id == kUpdate) {
		Core::App().domain().active().mtp().processUpdate(response);
	} else if (const auto instance = _instances.take(id)) {
		if (const auto strong = instance->data()) {
			response.requestId = id;
			strong->processCallback(response);
		}
	}
}

void Demo::login(const mtpBuffer &data) {
	auto user = MTPUser();
	auto from = data.constData();
	if (!user.read(from, from + data.size())) {
		LOG(("Demo: bad user."));
		return;
	}
	auto &account = Core::App().domain().active();
	account.createSession(user, std::make_unique<Main::SessionSettings>());
	account.local().enforceModernStorageIdBots();
	account.local().writeMtpData();
	account.appConfig().refresh();
}

void Demo::listWidgets() {
	auto list = QJsonArray();
	for (const auto widget : QApplication::allWidgets()) {
		if (!widget->isVisible() || widget->visibleRegion().isEmpty()) {
			continue;
		}
		const auto rp = dynamic_cast<Ui::RpWidget*>(widget);
		const auto name = rp ? rp->accessibilityName() : QString();
		const auto position = widget->mapToGlobal(QPoint());
		list.push_back(QJsonArray{
			QString::fromUtf8(typeid(*widget).name()),
			name,
			position.x(),
			position.y(),
			widget->width(),
			widget->height(),
		});
	}
	auto bytes = QJsonDocument(list).toJson(QJsonDocument::Compact);
	bytes.append((4 - bytes.size() % 4) % 4, ' ');
	write(
		kWidgets,
		reinterpret_cast<const mtpPrime*>(bytes.constData()),
		bytes.size() / sizeof(mtpPrime));
}

[[nodiscard]] Demo &Instance() {
	static auto result = Demo();
	return result;
}

} // namespace

void DemoSend(
		not_null<MTP::Instance*> instance,
		mtpRequestId id,
		const SerializedRequest &request) {
	Instance().send(instance, id, *request);
}

void DemoStart() {
	Instance().write(kLogin, nullptr, 0);
}

} // namespace VisualMod
