/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "window/themes/window_theme_kde.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "ui/style/style_palette_colorizer.h"
#include "window/themes/window_theme.h"
#include "window/themes/window_themes_embedded.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QStringConverter>
#include <QtCore/QTextStream>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>
#include <cmath>

namespace Window::Theme {
namespace {

#if !defined Q_OS_WIN && !defined Q_OS_MAC

constexpr auto kDayBaseFile = ":/gui/day-custom-base.tdesktop-theme"_cs;
constexpr auto kNightBaseFile = ":/gui/night-custom-base.tdesktop-theme"_cs;

using IniMap = base::flat_map<QString, base::flat_map<QString, QString>>;

[[nodiscard]] IniMap ParseIniFile(const QString &path) {
	auto result = IniMap();
	auto file = QFile(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return result;
	}
	auto stream = QTextStream(&file);
	stream.setEncoding(QStringConverter::Utf8);
	auto section = QString();
	while (!stream.atEnd()) {
		const auto line = stream.readLine().trimmed();
		if (line.isEmpty() || line.startsWith('#') || line.startsWith(';')) {
			continue;
		}
		if (line.startsWith('[') && line.endsWith(']')) {
			section = line.mid(1, line.size() - 2).trimmed();
			continue;
		}
		const auto eq = line.indexOf('=');
		if (eq <= 0) {
			continue;
		}
		const auto key = line.left(eq).trimmed();
		const auto value = line.mid(eq + 1).trimmed();
		result[section][key] = value;
	}
	return result;
}

[[nodiscard]] std::optional<QColor> ParseKdeColor(const QString &value) {
	if (value.isEmpty()) {
		return std::nullopt;
	}
	if (value.startsWith('#')) {
		const auto c = QColor(value);
		return c.isValid() ? std::make_optional(c) : std::nullopt;
	}
	const auto parts = value.split(',');
	if (parts.size() < 3) {
		return std::nullopt;
	}
	auto okR = false;
	auto okG = false;
	auto okB = false;
	const auto r = parts[0].trimmed().toInt(&okR);
	const auto g = parts[1].trimmed().toInt(&okG);
	const auto b = parts[2].trimmed().toInt(&okB);
	if (!okR || !okG || !okB) {
		return std::nullopt;
	}
	auto a = 255;
	if (parts.size() >= 4) {
		auto okA = false;
		const auto parsedA = parts[3].trimmed().toInt(&okA);
		if (okA) {
			a = std::clamp(parsedA, 0, 255);
		}
	}
	return QColor(
		std::clamp(r, 0, 255),
		std::clamp(g, 0, 255),
		std::clamp(b, 0, 255),
		a);
}

[[nodiscard]] QString LookupIni(
		const IniMap &ini,
		const QString &section,
		const QString &key) {
	const auto it = ini.find(section);
	if (it == ini.end()) {
		return QString();
	}
	const auto vit = it->second.find(key);
	return (vit != it->second.end()) ? vit->second : QString();
}

[[nodiscard]] QString FindColorSchemeFile(const QString &schemeName) {
	if (schemeName.isEmpty()) {
		return QString();
	}
	auto compact = schemeName;
	compact.remove(' ');
	const auto candidates = QStringList{
		schemeName + u".colors"_q,
		compact + u".colors"_q,
	};
	const auto dirs = QStringList{
		QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
			+ u"/color-schemes"_q,
		u"/usr/share/color-schemes"_q,
		u"/usr/local/share/color-schemes"_q,
	};
	for (const auto &dirPath : dirs) {
		for (const auto &fileName : candidates) {
			const auto full = dirPath + '/' + fileName;
			if (QFileInfo::exists(full)) {
				return full;
			}
		}
	}
	for (const auto &dirPath : dirs) {
		const auto dir = QDir(dirPath);
		if (!dir.exists()) {
			continue;
		}
		for (const auto &entry : dir.entryList({ u"*.colors"_q }, QDir::Files)) {
			const auto full = dir.filePath(entry);
			const auto ini = ParseIniFile(full);
			const auto name = LookupIni(ini, u"General"_q, u"Name"_q);
			const auto colorScheme = LookupIni(ini, u"General"_q, u"ColorScheme"_q);
			if (name.compare(schemeName, Qt::CaseInsensitive) == 0
				|| colorScheme.compare(schemeName, Qt::CaseInsensitive) == 0) {
				return full;
			}
		}
	}
	return QString();
}

struct KdeColors {
	QColor windowBg;
	QColor windowAltBg;
	QColor windowFg;
	QColor inactiveFg;
	QColor viewBg;
	QColor viewAltBg;
	QColor buttonBg;
	QColor headerBg;
	QColor headerFg;
	QColor accent;
	QColor selectionFg;
	QColor linkFg;
	QColor negativeFg;
	QColor positiveFg;
	QColor tooltipBg;
	QColor tooltipFg;
};

[[nodiscard]] QColor PickColor(
		const IniMap &primary,
		const IniMap &fallback,
		const QString &section,
		const QString &key,
		const QColor &defaultColor) {
	if (const auto c = ParseKdeColor(LookupIni(primary, section, key))) {
		return *c;
	}
	if (const auto c = ParseKdeColor(LookupIni(fallback, section, key))) {
		return *c;
	}
	return defaultColor;
}

[[nodiscard]] KdeColors ReadKdeColors() {
	const auto globals = ParseIniFile(KdeGlobalsPath());
	auto schemeName = LookupIni(globals, u"General"_q, u"ColorScheme"_q);
	if (schemeName.isEmpty()) {
		const auto dark = Core::App().settings().systemDarkMode().value_or(
			QGuiApplication::palette().window().color().lightness() < 128);
		schemeName = dark ? u"BreezeDark"_q : u"BreezeLight"_q;
	}
	const auto schemePath = FindColorSchemeFile(schemeName);
	const auto scheme = schemePath.isEmpty()
		? IniMap()
		: ParseIniFile(schemePath);

	const auto pal = QGuiApplication::palette();
	auto result = KdeColors();
	result.windowBg = PickColor(
		globals,
		scheme,
		u"Colors:Window"_q,
		u"BackgroundNormal"_q,
		pal.window().color());
	result.windowAltBg = PickColor(
		globals,
		scheme,
		u"Colors:Window"_q,
		u"BackgroundAlternate"_q,
		pal.alternateBase().color());
	result.windowFg = PickColor(
		globals,
		scheme,
		u"Colors:Window"_q,
		u"ForegroundNormal"_q,
		pal.windowText().color());
	result.inactiveFg = PickColor(
		globals,
		scheme,
		u"Colors:Window"_q,
		u"ForegroundInactive"_q,
		pal.placeholderText().color());
	result.viewBg = PickColor(
		globals,
		scheme,
		u"Colors:View"_q,
		u"BackgroundNormal"_q,
		pal.base().color());
	result.viewAltBg = PickColor(
		globals,
		scheme,
		u"Colors:View"_q,
		u"BackgroundAlternate"_q,
		pal.alternateBase().color());
	result.buttonBg = PickColor(
		globals,
		scheme,
		u"Colors:Button"_q,
		u"BackgroundNormal"_q,
		pal.button().color());
	result.headerBg = PickColor(
		globals,
		scheme,
		u"Colors:Header"_q,
		u"BackgroundNormal"_q,
		result.windowBg);
	result.headerFg = PickColor(
		globals,
		scheme,
		u"Colors:Header"_q,
		u"ForegroundNormal"_q,
		result.windowFg);
	result.accent = PickColor(
		globals,
		scheme,
		u"Colors:Selection"_q,
		u"BackgroundNormal"_q,
		pal.highlight().color());
	if (const auto customAccent = ParseKdeColor(
			LookupIni(globals, u"General"_q, u"AccentColor"_q))) {
		result.accent = *customAccent;
	}
	result.selectionFg = PickColor(
		globals,
		scheme,
		u"Colors:Selection"_q,
		u"ForegroundNormal"_q,
		pal.highlightedText().color());
	result.linkFg = PickColor(
		globals,
		scheme,
		u"Colors:View"_q,
		u"ForegroundLink"_q,
		result.accent);
	result.negativeFg = PickColor(
		globals,
		scheme,
		u"Colors:Window"_q,
		u"ForegroundNegative"_q,
		QColor(218, 68, 83));
	result.positiveFg = PickColor(
		globals,
		scheme,
		u"Colors:Window"_q,
		u"ForegroundPositive"_q,
		QColor(39, 174, 96));
	result.tooltipBg = PickColor(
		globals,
		scheme,
		u"Colors:Tooltip"_q,
		u"BackgroundNormal"_q,
		result.buttonBg);
	result.tooltipFg = PickColor(
		globals,
		scheme,
		u"Colors:Tooltip"_q,
		u"ForegroundNormal"_q,
		result.windowFg);
	return result;
}

[[nodiscard]] QColor Mix(const QColor &a, const QColor &b, float ratio) {
	const auto t = std::clamp(ratio, 0.f, 1.f);
	const auto inv = 1.f - t;
	return QColor(
		std::clamp(int(std::lround(a.red() * inv + b.red() * t)), 0, 255),
		std::clamp(int(std::lround(a.green() * inv + b.green() * t)), 0, 255),
		std::clamp(int(std::lround(a.blue() * inv + b.blue() * t)), 0, 255),
		std::clamp(int(std::lround(a.alpha() * inv + b.alpha() * t)), 0, 255));
}

[[nodiscard]] QByteArray FormatHex(const QColor &c) {
	if (c.alpha() == 255) {
		return QString::asprintf(
			"#%02x%02x%02x",
			c.red(),
			c.green(),
			c.blue()).toLatin1();
	}
	return QString::asprintf(
		"#%02x%02x%02x%02x",
		c.red(),
		c.green(),
		c.blue(),
		c.alpha()).toLatin1();
}

[[nodiscard]] int HexDigit(char ch) {
	return (ch >= '0' && ch <= '9')
		? (ch - '0')
		: (ch >= 'a' && ch <= 'f')
		? (ch - 'a' + 10)
		: (ch >= 'A' && ch <= 'F')
		? (ch - 'A' + 10)
		: -1;
}

[[nodiscard]] std::optional<QColor> ParseHex(QLatin1String value) {
	if ((value.size() != 7 && value.size() != 9) || value.data()[0] != '#') {
		return std::nullopt;
	}
	auto byteAt = [&](int offset) -> int {
		const auto hi = HexDigit(value.data()[offset]);
		const auto lo = HexDigit(value.data()[offset + 1]);
		return (hi >= 0 && lo >= 0) ? ((hi << 4) | lo) : -1;
	};
	const auto r = byteAt(1);
	const auto g = byteAt(3);
	const auto b = byteAt(5);
	const auto a = (value.size() == 9) ? byteAt(7) : 255;
	if (r < 0 || g < 0 || b < 0 || a < 0) {
		return std::nullopt;
	}
	return QColor(r, g, b, a);
}

[[nodiscard]] QByteArray BuildKdePalette(const KdeColors &kde, bool &outDark) {
	outDark = (kde.windowBg.lightness() < 128);
	const auto basePath = (outDark ? kNightBaseFile : kDayBaseFile).utf16();
	const auto baseContent = ReadPaletteContent(basePath);
	if (!baseContent) {
		return QByteArray();
	}

	const auto embedded = EmbeddedThemes();
	const auto schemeIt = ranges::find(
		embedded,
		outDark ? EmbeddedType::Night : EmbeddedType::Default,
		&EmbeddedScheme::type);
	const auto colorizer = (schemeIt != end(embedded))
		? ColorizerFrom(*schemeIt, kde.accent)
		: style::colorizer();

	const auto bg = kde.windowBg;
	const auto fg = kde.windowFg;
	const auto over = Mix(bg, fg, outDark ? 0.08f : 0.06f);
	const auto ripple = Mix(bg, fg, outDark ? 0.14f : 0.11f);
	const auto border = Mix(bg, fg, outDark ? 0.16f : 0.14f);
	const auto accentOver = Mix(kde.accent, fg, outDark ? 0.12f : 0.10f);
	const auto accentRipple = Mix(kde.accent, bg, 0.16f);
	const auto activeText = outDark
		? Mix(kde.accent, QColor(255, 255, 255), 0.18f)
		: kde.linkFg;
	const auto msgIn = outDark ? kde.buttonBg : kde.viewBg;
	const auto msgOut = outDark
		? Mix(bg, kde.accent, 0.28f)
		: Mix(kde.viewBg, kde.accent, 0.20f);
	const auto msgInSel = Mix(msgIn, kde.accent, outDark ? 0.30f : 0.24f);
	const auto msgOutSel = Mix(msgOut, kde.accent, outDark ? 0.32f : 0.26f);
	const auto sideBg = kde.viewBg;
	const auto dividerBg = kde.viewAltBg;
	const auto lightOver = Mix(bg, kde.accent, outDark ? 0.14f : 0.12f);
	const auto lightRipple = Mix(bg, kde.accent, outDark ? 0.22f : 0.20f);

	auto overrides = base::flat_map<QByteArray, QColor>{
		{ "windowBg", bg },
		{ "windowFg", fg },
		{ "windowBgOver", over },
		{ "windowBgRipple", ripple },
		{ "windowFgOver", fg },
		{ "windowSubTextFg", kde.inactiveFg },
		{ "windowSubTextFgOver", Mix(kde.inactiveFg, fg, 0.2f) },
		{ "windowBoldFg", fg },
		{ "windowBoldFgOver", fg },
		{ "windowBgActive", kde.accent },
		{ "windowFgActive", kde.selectionFg },
		{ "windowActiveTextFg", activeText },
		{ "activeButtonBg", kde.accent },
		{ "activeButtonBgOver", accentOver },
		{ "activeButtonBgRipple", accentRipple },
		{ "activeButtonFg", kde.selectionFg },
		{ "activeButtonFgOver", kde.selectionFg },
		{ "activeLineFg", kde.accent },
		{ "activeLineFgError", kde.negativeFg },
		{ "lightButtonBg", bg },
		{ "lightButtonBgOver", lightOver },
		{ "lightButtonBgRipple", lightRipple },
		{ "lightButtonFg", activeText },
		{ "lightButtonFgOver", activeText },
		{ "attentionButtonFg", kde.negativeFg },
		{ "attentionButtonFgOver", kde.negativeFg },
		{ "menuBg", bg },
		{ "menuBgOver", over },
		{ "menuBgRipple", ripple },
		{ "menuIconFg", kde.inactiveFg },
		{ "menuIconFgOver", fg },
		{ "menuSeparatorFg", border },
		{ "placeholderFg", kde.inactiveFg },
		{ "placeholderFgActive", Mix(kde.inactiveFg, bg, 0.2f) },
		{ "inputBorderFg", border },
		{ "filterInputBorderFg", kde.accent },
		{ "filterInputActiveBg", kde.viewBg },
		{ "filterInputInactiveBg", kde.viewAltBg },
		{ "boxBg", bg },
		{ "boxTextFg", fg },
		{ "boxTextFgGood", kde.positiveFg },
		{ "boxTextFgError", kde.negativeFg },
		{ "boxTitleFg", fg },
		{ "boxDividerBg", dividerBg },
		{ "boxDividerFg", border },
		{ "titleBg", kde.headerBg },
		{ "titleBgActive", kde.headerBg },
		{ "titleFg", kde.inactiveFg },
		{ "titleFgActive", kde.headerFg },
		{ "tooltipBg", kde.tooltipBg },
		{ "tooltipFg", kde.tooltipFg },
		{ "tooltipBorderFg", border },
		{ "dialogsBg", bg },
		{ "dialogsNameFg", fg },
		{ "dialogsTextFg", kde.inactiveFg },
		{ "dialogsDateFg", kde.inactiveFg },
		{ "dialogsBgOver", over },
		{ "dialogsRippleBg", ripple },
		{ "dialogsBgActive", kde.accent },
		{ "dialogsRippleBgActive", accentRipple },
		{ "dialogsNameFgActive", kde.selectionFg },
		{ "dialogsTextFgActive", Mix(kde.selectionFg, kde.accent, 0.15f) },
		{ "dialogsDateFgActive", Mix(kde.selectionFg, kde.accent, 0.20f) },
		{ "dialogsUnreadBg", kde.accent },
		{ "dialogsUnreadFg", kde.selectionFg },
		{ "dialogsMenuIconFg", kde.inactiveFg },
		{ "dialogsMenuIconFgOver", fg },
		{ "topBarBg", kde.headerBg },
		{ "searchedBarBg", kde.windowAltBg },
		{ "searchedBarFg", kde.inactiveFg },
		{ "sideBarBg", sideBg },
		{ "sideBarBgActive", over },
		{ "sideBarBgRipple", ripple },
		{ "sideBarTextFg", kde.inactiveFg },
		{ "sideBarTextFgActive", activeText },
		{ "sideBarIconFg", kde.inactiveFg },
		{ "sideBarIconFgActive", activeText },
		{ "historyComposeAreaBg", bg },
		{ "historyComposeAreaFg", fg },
		{ "historyComposeIconFg", kde.inactiveFg },
		{ "historyComposeIconFgOver", fg },
		{ "historyComposeButtonBg", bg },
		{ "historyComposeButtonBgOver", over },
		{ "historyComposeButtonBgRipple", ripple },
		{ "historySendIconFg", kde.accent },
		{ "historySendIconFgOver", accentOver },
		{ "historyLinkInFg", activeText },
		{ "historyLinkOutFg", activeText },
		{ "historyTextInFg", fg },
		{ "historyTextOutFg", fg },
		{ "msgInBg", msgIn },
		{ "msgInBgSelected", msgInSel },
		{ "msgOutBg", msgOut },
		{ "msgOutBgSelected", msgOutSel },
		{ "msgInReplyBarColor", kde.accent },
		{ "msgOutReplyBarColor", kde.accent },
		{ "msgFileInBg", kde.accent },
		{ "msgFileInBgOver", accentOver },
		{ "msgFileOutBg", kde.accent },
		{ "emojiPanBg", bg },
		{ "emojiPanCategories", kde.windowAltBg },
		{ "profileStatusFgOver", activeText },
		{ "profileVerifiedCheckBg", kde.accent },
		{ "profileVerifiedCheckFg", kde.selectionFg },
		{ "mainMenuBg", bg },
		{ "mainMenuCoverBg", kde.accent },
		{ "historyToDownBg", kde.buttonBg },
		{ "historyToDownBgOver", over },
		{ "historyToDownBgRipple", ripple },
	};

	auto out = QByteArray();
	out.reserve(baseContent->size() + 2048);
	auto seen = base::flat_set<QByteArray>();

	ReadPaletteValues(*baseContent, [&](QLatin1String name, QLatin1String value) {
		const auto key = QByteArray(name.data(), name.size());
		if (!seen.emplace(key).second) {
			return true;
		}
		if (const auto it = overrides.find(key); it != overrides.end()) {
			out.append(key).append(": ").append(FormatHex(it->second)).append(";\n");
			return true;
		}
		if (const auto hex = ParseHex(value)) {
			auto r = uchar(hex->red());
			auto g = uchar(hex->green());
			auto b = uchar(hex->blue());
			const auto a = uchar(hex->alpha());
			if (colorizer) {
				style::colorize(name, r, g, b, colorizer);
			}
			out.append(key).append(": ").append(FormatHex(QColor(r, g, b, a))).append(";\n");
		} else {
			out.append(key).append(": ").append(value.data(), value.size()).append(";\n");
		}
		return true;
	});

	for (const auto &[key, color] : overrides) {
		if (seen.emplace(key).second) {
			out.append(key).append(": ").append(FormatHex(color)).append(";\n");
		}
	}
	return out;
}

#endif // !Q_OS_WIN && !Q_OS_MAC

} // namespace

QString KdeThemePath() {
	return cWorkingDir() + u"tdata/kde-theme.tdesktop-palette"_q;
}

QString KdeGlobalsPath() {
	return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
		+ u"/kdeglobals"_q;
}

bool ApplyKdeTheme(bool force) {
#if !defined Q_OS_WIN && !defined Q_OS_MAC
	if (Background()->editingTheme()) {
		return false;
	}
	auto dark = false;
	const auto content = BuildKdePalette(ReadKdeColors(), dark);
	if (content.isEmpty()) {
		return false;
	}
	const auto path = KdeThemePath();
	auto changed = true;
	{
		auto existing = QFile(path);
		if (existing.open(QIODevice::ReadOnly) && existing.readAll() == content) {
			changed = false;
		}
	}
	if (!changed && !force && Background()->themeObject().pathAbsolute == path) {
		return true;
	}
	if (changed) {
		QDir().mkpath(QFileInfo(path).absolutePath());
		auto file = QFile(path);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			return false;
		}
		if (file.write(content) != content.size()) {
			return false;
		}
	}
	if (IsNightMode() != dark && Background()->nightModeChangeAllowed()) {
		ToggleNightMode(path);
		KeepApplied();
		return true;
	}
	if (Apply(path)) {
		KeepApplied();
		return true;
	}
	return false;
#else // !Q_OS_WIN && !Q_OS_MAC
	return false;
#endif // !Q_OS_WIN && !Q_OS_MAC
}

void DisableKdeTheme() {
#if !defined Q_OS_WIN && !defined Q_OS_MAC
	if (Background()->editingTheme()) {
		return;
	}
	if (Background()->themeObject().pathAbsolute == KdeThemePath()) {
		ApplyDefaultWithPath(IsNightMode() ? NightThemePath() : QString());
		KeepApplied();
	}
#endif // !Q_OS_WIN && !Q_OS_MAC
}

} // namespace Window::Theme
