#include "render/panel_painter.hpp"

#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>

namespace mscore::render {
namespace {

constexpr qreal kW = 1000;
const QColor kInk(12, 14, 20);
const QColor kPanel(18, 20, 28, 235);
const QColor kLiveRed(225, 29, 46);
const QColor kReplayAmber(245, 165, 36);
const QColor kReplayInk(27, 29, 36);

QFont font(qreal px, int weight, qreal spacing = 0)
{
	QFont f;
	f.setFamilies({QStringLiteral("Inter Display"), QStringLiteral("Inter"), QStringLiteral("Segoe UI"),
		       QStringLiteral("Helvetica Neue"), QStringLiteral("Arial")});
	f.setPixelSize(std::max(1, static_cast<int>(px)));
	f.setWeight(QFont::Weight(weight));
	f.setStyleStrategy(QFont::PreferAntialias);
	if (spacing != 0)
		f.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
	return f;
}

QFont fit(const QString &text, qreal width, qreal max_px, int weight, qreal spacing = 0)
{
	QFont f = font(max_px, weight, spacing);
	const qreal advance = QFontMetricsF(f).horizontalAdvance(text);
	if (width > 0 && advance > width)
		f = font(std::max(max_px * 0.5, max_px * width / advance * 0.97), weight);
	return f;
}



void text(QPainter &p, const QRectF &r, const QString &s, int align, const QColor &c, bool shadow = true)
{
	if (r.width() <= 0)
		return;
	const QString shown = QFontMetricsF(p.font()).elidedText(s, Qt::ElideRight, r.width());
	if (shadow) {
		p.setPen(QColor(0, 0, 0, 120 * c.alpha() / 255));
		p.drawText(r.translated(0, 1.5), align, shown);
	}
	p.setPen(c);
	p.drawText(r, align, shown);
}


QPainterPath rounded(const QRectF &r, qreal radius)
{
	QPainterPath path;
	path.addRoundedRect(r, radius, radius);
	return path;
}

void live_pill(QPainter &p, QPointF center, qreal h, const PanelView &v)
{
	p.setFont(font(h * 0.55, QFont::Bold, 0.5));
	const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(v.status);
	const bool dotted = v.live && !v.replay;
	const qreal dot = dotted ? h * 0.3 : 0;
	const qreal gap = dotted ? dot * 0.8 : 0;
	const qreal w = tw + dot + gap + h * 0.9;
	const QRectF pill(center.x() - w / 2, center.y() - h / 2, w, h);
	p.fillPath(rounded(pill, h / 2), v.replay ? kReplayAmber : v.live ? kLiveRed : QColor(48, 52, 66));
	const qreal x = pill.center().x() - (tw + dot + gap) / 2;
	if (dotted) {
		p.save();
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, static_cast<int>(255 * v.blink)));
		p.drawEllipse(QRectF(x, pill.center().y() - dot / 2, dot, dot));
		p.restore();
	}
	text(p, QRectF(x + dot + gap, pill.top(), tw + 2, h), v.status, Qt::AlignVCenter | Qt::AlignLeft,
	     v.replay ? kReplayInk : QColor(Qt::white), false);
}

QImage greyed(const QImage &image)
{
	if (image.isNull())
		return image;
	QImage grey = image.convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < grey.height(); ++y) {
		auto *line = reinterpret_cast<QRgb *>(grey.scanLine(y));
		for (int x = 0; x < grey.width(); ++x) {
			const int g = qGray(line[x]);
			line[x] = qRgba(g, g, g, qAlpha(line[x]));
		}
	}
	return grey;
}

// A photo standing on the bottom edge of `r`, the flag when there is no photo.
void portrait(QPainter &p, const Fighter &f, const QRectF &r)
{
	const QImage &image = f.photo.isNull() ? f.flag : f.photo;
	if (image.isNull())
		return;
	const QImage shown = f.loser ? greyed(image) : image;
	const QSizeF s = QSizeF(shown.size()).scaled(r.size(), Qt::KeepAspectRatio);
	const qreal y = f.photo.isNull() ? r.center().y() - s.height() / 2 : r.bottom() - s.height();
	p.save();
	p.setOpacity(f.loser ? 0.55 : 1.0);
	p.drawImage(QRectF(r.center().x() - s.width() / 2, y, s.width(), s.height()), shown);
	p.restore();
}

void flag_chip(QPainter &p, const QImage &flag, const QRectF &r)
{
	if (flag.isNull())
		return;
	p.save();
	QPainterPath clip;
	clip.addRoundedRect(r, 3, 3);
	p.setClipPath(clip);
	p.drawImage(r, flag.scaled(r.size().toSize() * 2, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
	p.restore();
}

// The face-off: both fighters full height, their corners behind them, the result or
// "VS" in the middle.
void paint_face_off(QPainter &p, const PanelView &v)
{
	const QRectF body(0, 0, kW, 560);
	QPainterPath shape = rounded(body, 18);
	p.save();
	p.setClipPath(shape);
	p.fillRect(body, QColor(10, 12, 18));
	for (int side = 0; side < 2; ++side) {
		const Fighter &f = side == 0 ? v.red : v.blue;
		QPolygonF half;
		if (side == 0)
			half << QPointF(0, 0) << QPointF(body.width() * 0.56, 0) << QPointF(body.width() * 0.44, body.height())
			     << QPointF(0, body.height());
		else
			half << QPointF(body.width() * 0.56, 0) << QPointF(body.width(), 0) << QPointF(body.width(), body.height())
			     << QPointF(body.width() * 0.44, body.height());
		QLinearGradient fill(QPointF(side == 0 ? 0 : body.width(), 0), QPointF(body.width() / 2, body.height()));
		QColor c = f.loser ? QColor(70, 74, 84) : f.color;
		fill.setColorAt(0, c.darker(140));
		fill.setColorAt(1, c.darker(320));
		p.setPen(Qt::NoPen);
		p.setBrush(fill);
		p.drawPolygon(half);
	}
	// A seam of light between the corners.
	p.setPen(QPen(QColor(255, 255, 255, 50), 3));
	p.drawLine(QPointF(body.width() * 0.56, 0), QPointF(body.width() * 0.44, body.height()));
	// Photos, standing on the bottom bar.
	portrait(p, v.red, QRectF(30, 70, 400, 400));
	portrait(p, v.blue, QRectF(body.width() - 430, 70, 400, 400));
	// Bottom bars with name, flag and record.
	for (int side = 0; side < 2; ++side) {
		const Fighter &f = side == 0 ? v.red : v.blue;
		const QRectF bar(side == 0 ? 0 : body.width() * 0.52, body.height() - 110, body.width() * 0.48, 110);
		QLinearGradient shade(bar.topLeft(), bar.bottomLeft());
		shade.setColorAt(0, QColor(0, 0, 0, 0));
		shade.setColorAt(0.35, QColor(0, 0, 0, 200));
		shade.setColorAt(1, QColor(0, 0, 0, 235));
		p.fillRect(bar, shade);
		const Qt::Alignment align = side == 0 ? Qt::AlignLeft : Qt::AlignRight;
		const QRectF name(bar.left() + 30, bar.top() + 34, bar.width() - 60, 42);
		p.setFont(fit(f.last, name.width(), 40, QFont::Black, 1));
		text(p, name, f.last, align | Qt::AlignVCenter, f.loser ? QColor(255, 255, 255, 150) : QColor(Qt::white));
		const QString line = (f.country.isEmpty() ? QString() : f.country + QStringLiteral("  ·  ")) + f.record;
		p.setFont(font(17, QFont::DemiBold, 0.5));
		const qreal flag_w = f.flag.isNull() ? 0 : 34;
		const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(line);
		const qreal x = side == 0 ? name.left() : name.right() - tw - flag_w - (flag_w ? 10 : 0);
		flag_chip(p, f.flag, QRectF(x, name.bottom() + 8, flag_w, 22));
		text(p, QRectF(x + flag_w + (flag_w ? 10 : 0), name.bottom() + 4, tw + 4, 30), line, Qt::AlignLeft | Qt::AlignVCenter,
		     QColor(255, 255, 255, 200), false);
		if (f.winner) {
			p.setFont(font(15, QFont::Black, 2));
			const qreal w = QFontMetricsF(p.font()).horizontalAdvance(v.winner_label) + 28;
			const QRectF ribbon(side == 0 ? name.left() : name.right() - w, name.top() - 32, w, 26);
			p.fillPath(rounded(ribbon, 13), QColor(250, 204, 21));
			text(p, ribbon, v.winner_label, Qt::AlignCenter, kInk, false);
		}
	}
	// Top: event, weight class and rounds.
	QLinearGradient top(QPointF(0, 0), QPointF(0, 70));
	top.setColorAt(0, QColor(0, 0, 0, 200));
	top.setColorAt(1, QColor(0, 0, 0, 0));
	p.fillRect(QRectF(0, 0, body.width(), 70), top);
	p.setFont(fit(v.event_name.toUpper(), body.width() - 60, 20, QFont::Black, 1.5));
	text(p, QRectF(30, 10, body.width() - 60, 28), v.event_name.toUpper(), Qt::AlignCenter, Qt::white);
	p.setFont(font(15, QFont::Bold, 2));
	text(p, QRectF(30, 38, body.width() - 60, 22),
	     v.weight_class.toUpper() + (v.rounds.isEmpty() ? QString() : QStringLiteral("  ·  ") + v.rounds.toUpper()),
	     Qt::AlignCenter, QColor(255, 255, 255, 190), false);
	// Middle: the result, or VS.
	const QPointF mid(body.width() / 2, 250);
	if (!v.result_title.isEmpty()) {
		const QRectF box(mid.x() - 120, mid.y() - 60, 240, 120);
		p.fillPath(rounded(box, 16), QColor(10, 12, 18, 230));
		p.setPen(QPen(QColor(250, 204, 21), 2));
		p.setBrush(Qt::NoBrush);
		p.drawPath(rounded(box, 16));
		p.setFont(fit(v.result_title, box.width() - 24, 40, QFont::Black, 1));
		text(p, QRectF(box.left(), box.top() + 14, box.width(), 56), v.result_title, Qt::AlignCenter, QColor(250, 204, 21));
		p.setFont(font(17, QFont::Bold, 1));
		text(p, QRectF(box.left(), box.top() + 70, box.width(), 32), v.result_detail, Qt::AlignCenter, Qt::white, false);
	} else {
		p.setFont(font(96, QFont::Black, 2));
		text(p, QRectF(mid.x() - 150, mid.y() - 70, 300, 140), v.vs, Qt::AlignCenter, Qt::white);
	}
	p.restore();
	live_pill(p, QPointF(mid.x(), body.height() - 30), 30, v);
}

void paint_card(QPainter &p, const PanelView &v)
{
	const QSize size = panel_natural_size(PanelContent::Card, v.rows ? v.rows : v.card.size());
	const QRectF body(0, 0, size.width(), size.height());
	p.fillPath(rounded(body, 16), kPanel);
	p.setFont(fit(v.card_title.toUpper(), body.width() - 48, 22, QFont::Black, 1));
	text(p, QRectF(24, 10, body.width() - 48, 34), v.card_title.toUpper(), Qt::AlignLeft | Qt::AlignVCenter, Qt::white);
	p.setFont(font(15, QFont::DemiBold, 0.5));
	text(p, QRectF(24, 42, body.width() - 48, 26), v.card_subtitle, Qt::AlignLeft | Qt::AlignVCenter,
	     QColor(255, 255, 255, 160), false);
	const qreal top = 80, row_h = 56;
	for (size_t i = 0; i < v.card.size(); ++i) {
		const CardRow &r = v.card[i];
		const QRectF row(10, top + row_h * i, body.width() - 20, row_h - 6);
		p.fillPath(rounded(row, 10), r.highlighted ? QColor(255, 255, 255, 34) : QColor(255, 255, 255, i % 2 ? 6 : 12));
		const qreal cx = row.center().x();
		const QRectF center(cx - 78, row.top() + 6, 156, row.height() - 12);
		p.fillPath(rounded(center, 8), r.live ? QColor(225, 29, 46, 220) : QColor(40, 44, 58));
		p.setFont(fit(r.center, center.width() - 10, 15, QFont::Black, 0.5));
		text(p, center, r.center, Qt::AlignCenter, Qt::white, false);
		auto side = [&](const QString &name, const QImage &flag, bool won, bool lost, bool right) {
			const QRectF flag_r(right ? center.right() + 12 : center.left() - 44, row.center().y() - 11, 32, 22);
			flag_chip(p, flag, flag_r);
			const QRectF name_r = right ? QRectF(flag_r.right() + 10, row.top(), row.right() - flag_r.right() - 20, row.height())
						    : QRectF(row.left() + 10, row.top(), flag_r.left() - row.left() - 20, row.height());
			p.setFont(fit(name, name_r.width(), 17, won ? QFont::Black : QFont::DemiBold));
			text(p, name_r, name, (right ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter,
			     lost ? QColor(255, 255, 255, 110) : QColor(Qt::white), false);
			if (won) {
				p.setPen(Qt::NoPen);
				p.setBrush(QColor(250, 204, 21));
				p.drawEllipse(QPointF(right ? flag_r.left() - 6 : flag_r.right() + 6, row.center().y()), 3.5, 3.5);
			}
		};
		side(r.red, r.red_flag, r.red_won, r.blue_won, false);
		side(r.blue, r.blue_flag, r.blue_won, r.red_won, true);
		// Weight class or the bout's billing, tiny over the center.
		const QString small = r.tag.isEmpty() ? r.weight : r.tag;
		p.setFont(font(10, QFont::Black, 1.5));
		text(p, QRectF(center.left(), row.top() - 2, center.width(), 12), small.toUpper(), Qt::AlignCenter,
		     r.tag.isEmpty() ? QColor(255, 255, 255, 120) : QColor(250, 204, 21), false);
	}
}

void moment_icon(QPainter &p, MomentKind kind, const QPointF &c, qreal r)
{
	p.save();
	switch (kind) {
	case MomentKind::Knockdown:
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(239, 68, 68));
		p.drawEllipse(c, r, r);
		p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(c + QPointF(0, -r * 0.55), c + QPointF(0, r * 0.2));
		p.drawPoint(c + QPointF(0, r * 0.55));
		break;
	case MomentKind::Takedown:
	case MomentKind::TakedownAttempt:
		p.setPen(QPen(kind == MomentKind::Takedown ? QColor(59, 130, 246) : QColor(148, 163, 184), 2.6, Qt::SolidLine,
			      Qt::RoundCap));
		p.drawLine(c + QPointF(0, -r * 0.8), c + QPointF(0, r * 0.6));
		p.drawLine(c + QPointF(-r * 0.5, r * 0.1), c + QPointF(0, r * 0.6));
		p.drawLine(c + QPointF(r * 0.5, r * 0.1), c + QPointF(0, r * 0.6));
		break;
	case MomentKind::Submission:
		p.setPen(QPen(QColor(168, 85, 247), 2.6));
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(c, r * 0.8, r * 0.8);
		p.drawEllipse(c, r * 0.35, r * 0.35);
		break;
	case MomentKind::RoundStart:
	case MomentKind::RoundEnd:
		p.setPen(QPen(Qt::white, 2.2));
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(c, r * 0.85, r * 0.85);
		p.drawLine(c, c + QPointF(0, -r * 0.6));
		p.drawLine(c, c + QPointF(r * 0.45, 0));
		break;
	case MomentKind::Result:
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(250, 204, 21));
		p.drawEllipse(c, r, r);
		break;
	case MomentKind::Pause:
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, 200));
		p.drawRect(QRectF(c.x() - r * 0.55, c.y() - r * 0.7, r * 0.38, r * 1.4));
		p.drawRect(QRectF(c.x() + r * 0.17, c.y() - r * 0.7, r * 0.38, r * 1.4));
		break;
	default:
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, 120));
		p.drawEllipse(c, r * 0.3, r * 0.3);
		break;
	}
	p.restore();
}

void paint_moments(QPainter &p, const PanelView &v)
{
	const QSize size = panel_natural_size(PanelContent::Moments, v.rows ? v.rows : v.moments.size());
	const QRectF body(0, 0, size.width(), size.height());
	p.fillPath(rounded(body, 16), kPanel);
	// Title: both last names, corner colors.
	p.setFont(fit(v.red.last + QStringLiteral(" vs ") + v.blue.last, body.width() - 40, 20, QFont::Black, 1));
	text(p, QRectF(20, 8, body.width() - 40, 34), v.red.last + QStringLiteral("  vs  ") + v.blue.last, Qt::AlignCenter, Qt::white);
	live_pill(p, QPointF(body.center().x(), 52), 18, v);
	// Counters.
	const QString labels[3] = {v.knockdowns_label, v.takedowns_label, v.submissions_label};
	const int values[3] = {v.knockdowns, v.takedowns, v.submissions};
	const qreal cw = (body.width() - 40) / 3;
	for (int i = 0; i < 3; ++i) {
		const QRectF cell(20 + cw * i, 68, cw - 8, 34);
		p.fillPath(rounded(cell, 8), QColor(255, 255, 255, 12));
		p.setFont(font(18, QFont::Black));
		text(p, QRectF(cell.left() + 10, cell.top(), 34, cell.height()), QString::number(values[i]), Qt::AlignCenter, Qt::white,
		     false);
		p.setFont(fit(labels[i].toUpper(), cell.width() - 54, 12, QFont::Bold, 1));
		text(p, QRectF(cell.left() + 46, cell.top(), cell.width() - 52, cell.height()), labels[i].toUpper(),
		     Qt::AlignLeft | Qt::AlignVCenter, QColor(255, 255, 255, 170), false);
	}
	const qreal top = 112, row_h = 52;
	for (size_t i = 0; i < v.moments.size(); ++i) {
		const MomentLine &m = v.moments[i];
		const QRectF row(12, top + row_h * i, body.width() - 24, row_h - 6);
		p.save();
		p.setOpacity(i == 0 ? 1.0 : std::max(0.45, 0.92 - 0.08 * i));
		p.fillPath(rounded(row, 10), i == 0 ? QColor(255, 255, 255, 26) : QColor(255, 255, 255, 10));
		moment_icon(p, m.kind, QPointF(row.left() + 28, row.center().y()), 11);
		p.setFont(font(i == 0 ? 18 : 16, i == 0 ? QFont::Bold : QFont::Medium));
		text(p, QRectF(row.left() + 56, row.top(), row.width() - 66, row.height()), m.text, Qt::AlignVCenter | Qt::AlignLeft,
		     Qt::white, false);
		p.restore();
	}
}

void paint_next_event(QPainter &p, const PanelView &v)
{
	const QRectF body(0, 0, kW, 360);
	QPainterPath shape = rounded(body, 18);
	p.save();
	p.setClipPath(shape);
	QLinearGradient bg(body.topLeft(), body.topRight());
	bg.setColorAt(0, v.red.color.darker(300));
	bg.setColorAt(0.5, QColor(10, 12, 18));
	bg.setColorAt(1, v.blue.color.darker(300));
	p.fillRect(body, bg);
	portrait(p, v.red, QRectF(10, 40, 300, 320));
	portrait(p, v.blue, QRectF(body.width() - 310, 40, 300, 320));
	p.restore();
	const QRectF mid(300, 20, body.width() - 600, body.height() - 40);
	p.setFont(font(14, QFont::Black, 3));
	text(p, QRectF(mid.left(), mid.top(), mid.width(), 22), v.next_title.toUpper(), Qt::AlignCenter, QColor(250, 204, 21), false);
	p.setFont(fit(v.event_name.toUpper(), mid.width(), 28, QFont::Black, 1));
	text(p, QRectF(mid.left(), mid.top() + 26, mid.width(), 40), v.event_name.toUpper(), Qt::AlignCenter, Qt::white);
	p.setFont(font(16, QFont::DemiBold));
	text(p, QRectF(mid.left(), mid.top() + 68, mid.width(), 24), v.next_date, Qt::AlignCenter, QColor(255, 255, 255, 200), false);
	// Countdown.
	const QRectF clock(mid.left() + 20, mid.top() + 108, mid.width() - 40, 100);
	p.fillPath(rounded(clock, 14), QColor(0, 0, 0, 150));
	p.setFont(font(13, QFont::Black, 3));
	text(p, QRectF(clock.left(), clock.top() + 8, clock.width(), 18), v.countdown_label.toUpper(), Qt::AlignCenter,
	     QColor(255, 255, 255, 160), false);
	p.setFont(fit(v.countdown, clock.width() - 20, 50, QFont::Black, 1));
	text(p, QRectF(clock.left(), clock.top() + 26, clock.width(), 66), v.countdown, Qt::AlignCenter,
	     v.live ? QColor(239, 68, 68) : QColor(Qt::white));
	// Main event names.
	p.setFont(font(12, QFont::Black, 2));
	text(p, QRectF(mid.left(), clock.bottom() + 14, mid.width(), 18), v.main_event_label.toUpper(), Qt::AlignCenter,
	     QColor(255, 255, 255, 150), false);
	const QString bout = v.red.last + QStringLiteral("  vs  ") + v.blue.last;
	p.setFont(fit(bout, mid.width(), 26, QFont::Black, 1));
	text(p, QRectF(mid.left(), clock.bottom() + 32, mid.width(), 36), bout, Qt::AlignCenter, Qt::white);
}

} // namespace

QSize panel_natural_size(PanelContent content, size_t rows)
{
	rows = std::max<size_t>(rows, 1);
	switch (content) {
	case PanelContent::FaceOff:
		return {1000, 560};
	case PanelContent::Card:
		return {680, static_cast<int>(80 + 56 * rows + 10)};
	case PanelContent::Moments:
		return {560, static_cast<int>(112 + 52 * rows + 10)};
	case PanelContent::NextEvent:
		return {1000, 360};
	}
	return {1000, 560};
}

QImage paint_panel(const PanelView &view, QSize size)
{
	QImage image(size, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	if (size.isEmpty())
		return image;
	size_t rows = view.content == PanelContent::Card ? view.card.size() : view.moments.size();
	if (view.rows > 0)
		rows = view.rows;
	const QSize natural = panel_natural_size(view.content, rows);
	QPainter p(&image);
	p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	p.scale(qreal(size.width()) / natural.width(), qreal(size.height()) / natural.height());
	if (!view.has_data) {
		const QRectF r(natural.width() / 2.0 - 280, natural.height() / 2.0 - 36, 560, 72);
		p.fillPath(rounded(r, 36), kPanel);
		p.setFont(font(24, QFont::DemiBold));
		text(p, r, view.message, Qt::AlignCenter, Qt::white);
		return image;
	}
	switch (view.content) {
	case PanelContent::FaceOff:
		paint_face_off(p, view);
		break;
	case PanelContent::Card:
		paint_card(p, view);
		break;
	case PanelContent::Moments:
		paint_moments(p, view);
		break;
	case PanelContent::NextEvent:
		paint_next_event(p, view);
		break;
	}
	return image;
}

} // namespace mscore::render
