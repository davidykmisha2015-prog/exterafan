/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class HistoryItem;
class PeerData;

namespace Core {

[[nodiscard]] bool IsKdeNotifyEnabled(not_null<PeerData*> peer);
bool ToggleKdeNotify(not_null<PeerData*> peer);
void SendKdeNotification(not_null<HistoryItem*> item);

} // namespace Core
