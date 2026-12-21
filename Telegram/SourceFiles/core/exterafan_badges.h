/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class PeerData;
class QPainter;
class QRect;

namespace Core {

[[nodiscard]] bool ExterafanBadgesEnabled();
void SetExterafanBadgesEnabled(bool enabled);
[[nodiscard]] rpl::producer<> ExterafanBadgesChanged();

[[nodiscard]] bool HasExterafanBadge(not_null<PeerData*> peer);
void PaintExterafanBadge(QPainter &p, QRect rect);

} // namespace Core
