#pragma once

#include <QColor>

namespace Theme {

inline const QColor Bg(QStringLiteral("#090c11"));
inline const QColor Panel(QStringLiteral("#11161d"));
inline const QColor PanelRaised(QStringLiteral("#171d26"));
inline const QColor Border(255, 255, 255, 17);
inline const QColor BorderStrong(255, 255, 255, 30);
inline const QColor Text(QStringLiteral("#e8eef6"));
inline const QColor Muted(QStringLiteral("#8b97a6"));
inline const QColor Faint(QStringLiteral("#5d6878"));
inline const QColor Accent(QStringLiteral("#8ab4f8"));
inline const QColor Blue(QStringLiteral("#8ab4f8"));
inline const QColor BlueSoft(QStringLiteral("#a9ceff"));
inline const QColor Warning(QStringLiteral("#e5b96a"));
inline const QColor Danger(QStringLiteral("#e06a6a"));

namespace Radius {
inline constexpr int Small = 6;
inline constexpr int Medium = 8;
inline constexpr int Large = 10;
inline constexpr int ExtraLarge = 13;
} // namespace Radius

namespace Spacing {
inline constexpr int XSmall = 4;
inline constexpr int Small = 8;
inline constexpr int Medium = 12;
inline constexpr int Large = 16;
inline constexpr int XLarge = 22;
} // namespace Spacing

namespace Font {
inline constexpr int Caption = 10;
inline constexpr int Small = 11;
inline constexpr int Body = 13;
inline constexpr int Title = 15;
inline constexpr int Heading = 22;
} // namespace Font

namespace Motion {
inline constexpr int Micro = 90;
inline constexpr int Fast = 150;
inline constexpr int Normal = 190;
inline constexpr int Slow = 240;
} // namespace Motion

} // namespace Theme
