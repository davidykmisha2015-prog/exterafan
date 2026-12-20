/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Window::Theme {

[[nodiscard]] QString KdeThemePath();
[[nodiscard]] QString KdeGlobalsPath();

bool ApplyKdeTheme(bool force = false);
void DisableKdeTheme();

} // namespace Window::Theme
