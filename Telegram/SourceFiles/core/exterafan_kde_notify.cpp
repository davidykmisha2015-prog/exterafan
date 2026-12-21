/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "core/exterafan_kde_notify.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"
#include "window/notifications_manager.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#if !defined Q_OS_WIN && !defined Q_OS_MAC
#include "core/sandbox.h"
#include "core/version.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "window/notifications_utilities.h"

#include <QtGui/QGuiApplication>
#include <xdgnotifications/xdgnotifications.hpp>
#endif // !Q_OS_WIN && !Q_OS_MAC

namespace Core {
namespace {

constexpr auto kDesktopNotifyPeersPref = std::string_view("exterafan_kde_notify_peers");
constexpr auto kMaxRecentSent = 64;

#if !defined Q_OS_WIN && !defined Q_OS_MAC

using namespace gi::repository;
namespace GObject = gi::repository::GObject;

constexpr auto kService = "org.freedesktop.Notifications";
constexpr auto kObjectPath = "/org/freedesktop/Notifications";
constexpr auto kMaxTrackedActions = 64;

struct ActionTarget {
	uint64 sessionId = 0;
	PeerId peerId;
	MsgId msgId = 0;
};

struct PendingNotify {
	QString title;
	QString body;
	QImage avatar;
	ActionTarget target;
};

#endif // !Q_OS_WIN && !Q_OS_MAC

struct DesktopNotifyState {
	bool loaded = false;
	base::flat_set<uint64> peerIds;
	std::vector<FullMsgId> recentSent;

#if !defined Q_OS_WIN && !defined Q_OS_MAC
	bool proxyRequested = false;
	bool proxyReady = false;
	XdgNotifications::NotificationsProxy proxy;
	XdgNotifications::Notifications interface;
	std::vector<PendingNotify> pending;
	base::flat_map<uint, ActionTarget> activeActions;
#endif // !Q_OS_WIN && !Q_OS_MAC
};

[[nodiscard]] DesktopNotifyState &State() {
	static auto instance = DesktopNotifyState();
	return instance;
}

void EnsureLoaded() {
	auto &state = State();
	if (state.loaded || !Core::IsAppLaunched()) {
		return;
	}
	state.loaded = true;
	const auto raw = Core::App().settings().readPref<QByteArray>(
		kDesktopNotifyPeersPref);
	for (const auto &part : raw.split(',')) {
		const auto trimmed = part.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		auto ok = false;
		const auto id = trimmed.toULongLong(&ok);
		if (ok && id > 0) {
			state.peerIds.emplace(id);
		}
	}
}

void SavePeers() {
	if (!Core::IsAppLaunched()) {
		return;
	}
	auto out = QByteArray();
	for (const auto id : State().peerIds) {
		if (!out.isEmpty()) {
			out.append(',');
		}
		out.append(QByteArray::number(qulonglong(id)));
	}
	Core::App().settings().writePref<QByteArray>(kDesktopNotifyPeersPref, out);
	Core::App().saveSettingsDelayed();
}

[[nodiscard]] bool IsViewingPeerInActiveWindow(not_null<PeerData*> peer) {
	const auto window = Core::App().activeWindow();
	if (!window || !window->widget()->isActiveWindow()) {
		return false;
	}
	const auto controller = window->sessionController();
	if (!controller || (&controller->session() != &peer->session())) {
		return false;
	}
	const auto active = controller->activeChatCurrent();
	return (active.peer() == peer);
}

#if !defined Q_OS_WIN && !defined Q_OS_MAC

void OpenTargetChat(const ActionTarget &target) {
	if (!Core::IsAppLaunched()) {
		return;
	}
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		const auto session = account->maybeSession();
		if (!session || session->uniqueId() != target.sessionId) {
			continue;
		}
		const auto peer = session->data().peerLoaded(target.peerId);
		if (!peer) {
			return;
		}
		if (const auto window = Core::App().windowFor(not_null(peer))) {
			window->activate();
			if (const auto controller = window->sessionController()) {
				controller->showPeerHistory(
					target.peerId,
					Window::SectionShow::Way::Forward,
					target.msgId);
			}
		}
		return;
	}
}

void DispatchLinuxNotification(PendingNotify &&entry) {
	auto &state = State();
	if (!state.interface) {
		return;
	}
	auto hints = GLib::VariantDict::new_();
	hints.insert_value(
		"category",
		GLib::Variant::new_string("im.received"));
	const auto desktop = QGuiApplication::desktopFileName().toStdString();
	hints.insert_value(
		"desktop-entry",
		GLib::Variant::new_string(
			desktop.empty() ? "io.github.exterafan.tdesktop" : desktop));

	auto hasAvatar = false;
	if (!entry.avatar.isNull()) {
		const auto image = entry.avatar.convertToFormat(
			QImage::Format_RGBA8888);
		hints.insert_value("image-data", GLib::Variant::new_tuple({
			GLib::Variant::new_int32(image.width()),
			GLib::Variant::new_int32(image.height()),
			GLib::Variant::new_int32(image.bytesPerLine()),
			GLib::Variant::new_boolean(true),
			GLib::Variant::new_int32(8),
			GLib::Variant::new_int32(4),
			GLib::Variant::new_from_data(
				GLib::VariantType::new_("ay"),
				reinterpret_cast<const uchar*>(image.constBits()),
				image.sizeInBytes(),
				true,
				[image] {}),
		}));
		hasAvatar = true;
	}

	const char *actions[] = { "default", "Open", nullptr };
	const auto target = entry.target;
	const auto callbackWrap = gi::unwrap(
		Gio::AsyncReadyCallback([target](
				GObject::Object,
				Gio::AsyncResult res) {
			Core::Sandbox::Instance().customEnterFromEventLoop([&] {
				auto &state = State();
				if (!state.interface) {
					return;
				}
				const auto result = state.interface.call_notify_finish(res);
				if (!result) {
					Gio::DBusErrorNS_::strip_remote_error(result.error());
					return;
				}
				const auto nid = std::get<1>(*result);
				if (nid > 0) {
					if (state.activeActions.size() >= kMaxTrackedActions) {
						state.activeActions.erase(state.activeActions.begin());
					}
					state.activeActions[nid] = target;
				}
			});
		}),
		gi::scope_async);

	xdg_notifications_notifications_call_notify(
		state.interface.gobj_(),
		AppNameF.data(),
		0,
		hasAvatar ? "" : "io.github.exterafan.tdesktop",
		entry.title.toStdString().c_str(),
		entry.body.toStdString().c_str(),
		actions,
		hints.end().gobj_(),
		-1,
		nullptr,
		&callbackWrap->wrapper,
		callbackWrap);
}

void EnsureProxyReady() {
	auto &state = State();
	if (state.proxyRequested) {
		return;
	}
	state.proxyRequested = true;
	XdgNotifications::NotificationsProxy::new_for_bus(
		Gio::BusType::SESSION_,
		Gio::DBusProxyFlags::NONE_,
		kService,
		kObjectPath,
		[](GObject::Object, Gio::AsyncResult res) {
			Core::Sandbox::Instance().customEnterFromEventLoop([&] {
				auto &state = State();
				auto result
					= XdgNotifications::NotificationsProxy::new_for_bus_finish(
						res);
				if (!result || !result->get_name_owner()) {
					state.pending.clear();
					return;
				}
				state.proxy = *result;
				state.interface = state.proxy;
				state.proxyReady = true;

				state.interface.signal_action_invoked().connect([](
						XdgNotifications::Notifications,
						uint id,
						std::string actionName) {
					if (actionName != "default") {
						return;
					}
					Core::Sandbox::Instance().customEnterFromEventLoop([&] {
						auto &state = State();
						const auto it = state.activeActions.find(id);
						if (it != state.activeActions.end()) {
							const auto target = it->second;
							state.activeActions.erase(it);
							OpenTargetChat(target);
						}
					});
				});

				state.interface.signal_notification_closed().connect([](
						XdgNotifications::Notifications,
						uint id,
						uint) {
					Core::Sandbox::Instance().customEnterFromEventLoop([&] {
						State().activeActions.remove(id);
					});
				});

				auto queued = std::move(state.pending);
				state.pending.clear();
				for (auto &entry : queued) {
					DispatchLinuxNotification(std::move(entry));
				}
			});
		});
}

#endif // !Q_OS_WIN && !Q_OS_MAC

} // namespace

bool IsKdeNotifyEnabled(not_null<PeerData*> peer) {
	EnsureLoaded();
	const auto &ids = State().peerIds;
	return !ids.empty() && ids.contains(peer->id.value);
}

bool ToggleKdeNotify(not_null<PeerData*> peer) {
	EnsureLoaded();
	auto &ids = State().peerIds;
	const auto key = peer->id.value;
	auto enabled = false;
	if (ids.contains(key)) {
		ids.remove(key);
		enabled = false;
	} else {
		ids.emplace(key);
		enabled = true;
	}
	SavePeers();
	return enabled;
}

void SendKdeNotification(not_null<HistoryItem*> item) {
	const auto peer = item->history()->peer;
	if (!IsKdeNotifyEnabled(peer) || IsViewingPeerInActiveWindow(peer)) {
		return;
	}
	auto &state = State();
	const auto fullId = item->fullId();
	if (ranges::contains(state.recentSent, fullId)) {
		return;
	}
	if (state.recentSent.size() >= kMaxRecentSent) {
		state.recentSent.erase(state.recentSent.begin());
	}
	state.recentSent.push_back(fullId);

#if !defined Q_OS_WIN && !defined Q_OS_MAC
	auto title = peer->name();
	auto bodyText = item->notificationText({
		.spoilerLoginCode = false,
	}).text.trimmed();
	if (bodyText.isEmpty()) {
		bodyText = u"New message"_q;
	}
	auto body = bodyText.toHtmlEscaped();
	if (const auto author = item->author(); author && author != peer) {
		body = u"<b>%1</b>\n%2"_q.arg(
			author->name().toHtmlEscaped(),
			body);
	}

	auto userpicView = peer->createUserpicView();
	auto entry = PendingNotify{
		.title = std::move(title),
		.body = std::move(body),
		.avatar = Window::Notifications::GenerateUserpic(peer, userpicView),
		.target = ActionTarget{
			.sessionId = peer->session().uniqueId(),
			.peerId = peer->id,
			.msgId = item->id,
		},
	};
	if (state.proxyReady && state.interface) {
		DispatchLinuxNotification(std::move(entry));
	} else {
		state.pending.push_back(std::move(entry));
		EnsureProxyReady();
	}
#else // !Q_OS_WIN && !Q_OS_MAC
	Core::App().notifications().manager().showNotification({
		.item = item,
	});
#endif // !Q_OS_WIN && !Q_OS_MAC
}

} // namespace Core
