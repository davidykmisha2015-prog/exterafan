/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "core/exterafan_badges.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_peer.h"
#include "data/data_user.h"
#include "ui/painter.h"

#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtSvg/QSvgRenderer>

namespace Core {
namespace {

constexpr auto kBadgesEnabledPref = std::string_view("exterafan_badges_enabled");
constexpr auto kLocalReloadIntervalMs = crl::time(5000);

struct BadgeRegistry {
	rpl::event_stream<> changed;
	base::flat_set<uint64> localIds;
	base::flat_set<uint64> remoteIds;
	QDateTime localModified;
	crl::time lastLocalCheck = 0;
	bool remoteStarted = false;
	std::unique_ptr<QNetworkAccessManager> network;
};

[[nodiscard]] BadgeRegistry &Registry() {
	static auto instance = BadgeRegistry();
	return instance;
}

void ParseBadgeIds(const QByteArray &data, base::flat_set<uint64> &out) {
	out.clear();
	const auto trimmed = data.trimmed();
	if (trimmed.isEmpty()) {
		return;
	}
	if (trimmed.startsWith('[') || trimmed.startsWith('{')) {
		const auto doc = QJsonDocument::fromJson(trimmed);
		auto addArray = [&](const QJsonArray &arr) {
			for (const auto &v : arr) {
				if (v.isDouble()) {
					const auto id = static_cast<uint64>(v.toDouble());
					if (id > 0) {
						out.emplace(id);
					}
				} else if (v.isString()) {
					auto ok = false;
					const auto id = v.toString().trimmed().toULongLong(&ok);
					if (ok && id > 0) {
						out.emplace(id);
					}
				}
			}
		};
		if (doc.isArray()) {
			addArray(doc.array());
			return;
		}
		if (doc.isObject()) {
			const auto obj = doc.object();
			if (obj.contains(u"users"_q) && obj[u"users"_q].isArray()) {
				addArray(obj[u"users"_q].toArray());
				return;
			}
			if (obj.contains(u"ids"_q) && obj[u"ids"_q].isArray()) {
				addArray(obj[u"ids"_q].toArray());
				return;
			}
		}
	}
	for (const auto &rawLine : trimmed.split('\n')) {
		auto line = rawLine.trimmed();
		if (const auto hash = line.indexOf('#'); hash >= 0) {
			line = line.left(hash).trimmed();
		}
		if (line.isEmpty()) {
			continue;
		}
		auto ok = false;
		const auto id = line.toULongLong(&ok);
		if (ok && id > 0) {
			out.emplace(id);
		}
	}
}

void RefreshLocalIds() {
	auto &reg = Registry();
	const auto now = crl::now();
	if (reg.lastLocalCheck && (now - reg.lastLocalCheck) < kLocalReloadIntervalMs) {
		return;
	}
	reg.lastLocalCheck = now;

	const auto path = cWorkingDir() + u"tdata/exterafan_badges.txt"_q;
	const auto info = QFileInfo(path);
	if (!info.exists()) {
		if (!reg.localIds.empty()) {
			reg.localIds.clear();
			reg.localModified = QDateTime();
			reg.changed.fire({});
		}
		return;
	}
	const auto modified = info.lastModified();
	if (modified == reg.localModified) {
		return;
	}
	reg.localModified = modified;
	auto file = QFile(path);
	if (file.open(QIODevice::ReadOnly)) {
		ParseBadgeIds(file.readAll(), reg.localIds);
		reg.changed.fire({});
	}
}

void EnsureRemoteFetchStarted() {
	auto &reg = Registry();
	if (reg.remoteStarted) {
		return;
	}
	reg.remoteStarted = true;

	auto urlText = QString();
	auto urlFile = QFile(cWorkingDir() + u"tdata/exterafan_badges_url.txt"_q);
	if (urlFile.open(QIODevice::ReadOnly)) {
		urlText = QString::fromUtf8(urlFile.readAll()).trimmed();
	}
	if (urlText.isEmpty()) {
		return;
	}
	const auto url = QUrl(urlText);
	if (!url.isValid() || (url.scheme() != u"https"_q && url.scheme() != u"http"_q)) {
		return;
	}
	reg.network = std::make_unique<QNetworkAccessManager>();
	auto request = QNetworkRequest(url);
	request.setTransferTimeout(10000);
	const auto reply = reg.network->get(request);
	QObject::connect(reply, &QNetworkReply::finished, [reply] {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			return;
		}
		auto &reg = Registry();
		ParseBadgeIds(reply->readAll(), reg.remoteIds);
		if (!reg.remoteIds.empty()) {
			reg.changed.fire({});
		}
	});
}

[[nodiscard]] const QImage &RenderedBadge(QSize logicalSize, int ratio) {
	static auto renderer = QSvgRenderer(u":/gui/art/exterafan/badge.svg"_q);
	static auto cache = base::flat_map<uint64, QImage>();
	const auto key = (uint64(logicalSize.width()) << 32)
		| (uint64(logicalSize.height()) << 8)
		| uint64(ratio);
	if (const auto it = cache.find(key); it != cache.end()) {
		return it->second;
	}
	const auto pixelSize = logicalSize * ratio;
	auto image = QImage(pixelSize, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	if (renderer.isValid()) {
		auto p = QPainter(&image);
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
		renderer.render(&p, QRectF(0, 0, pixelSize.width(), pixelSize.height()));
	}
	image.setDevicePixelRatio(ratio);
	return cache.emplace(key, std::move(image)).first->second;
}

} // namespace

bool ExterafanBadgesEnabled() {
	if (!Core::IsAppLaunched()) {
		return true;
	}
	return Core::App().settings().readPref<bool>(kBadgesEnabledPref, true);
}

void SetExterafanBadgesEnabled(bool enabled) {
	if (!Core::IsAppLaunched()) {
		return;
	}
	Core::App().settings().writePref<bool>(kBadgesEnabledPref, enabled);
	Core::App().saveSettingsDelayed();
	Registry().changed.fire({});
}

rpl::producer<> ExterafanBadgesChanged() {
	return Registry().changed.events();
}

bool HasExterafanBadge(not_null<PeerData*> peer) {
	if (!ExterafanBadgesEnabled() || !peer->isUser()) {
		return false;
	}
	if (peer->isSelf()) {
		return true;
	}
	if (peer->about().contains(u"exterafan"_q, Qt::CaseInsensitive)) {
		return true;
	}
	RefreshLocalIds();
	EnsureRemoteFetchStarted();
	const auto bareId = peerToUser(peer->id).bare;
	const auto &reg = Registry();
	return reg.localIds.contains(bareId) || reg.remoteIds.contains(bareId);
}

void PaintExterafanBadge(QPainter &p, QRect rect) {
	if (rect.isEmpty()) {
		return;
	}
	const auto ratio = std::max(1, style::DevicePixelRatio());
	p.drawImage(rect.topLeft(), RenderedBadge(rect.size(), ratio));
}

} // namespace Core
