#include "obs/replay_dock.hpp"

#include "core/replay.hpp"
#include "feed/match_feed.hpp"
#include "obs/match_picker.hpp"
#include "obs/services.hpp"
#include "render/panel_builder.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs-hotkey.h>
#include <plugin-support.h>
#include <util/platform.h>

#include <QButtonGroup>
#include <QCheckBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace mscore::obs {
namespace {

constexpr const char *kDockId = "fight_replay_dock";
constexpr const char *kKofiUrl = "https://ko-fi.com/alejoxcode";
constexpr const char *kOptionsFile = "replay-dock.json";
constexpr int kPollMs = 500;
// An automatic replay goes back to the live fight after this long.
constexpr int kAutoReturnMs = 12000;

const QColor kAmber(245, 165, 36);
const QColor kRed(225, 29, 46);

QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

bool spanish()
{
	return QString::fromUtf8(obs_get_locale()).startsWith(QStringLiteral("es"));
}

struct HotkeyDef {
	const char *name;
	const char *text_key;
	ReplayStep step;
};

const HotkeyDef kHotkeys[] = {
	{"fight_replay_first", "Replay.Hotkey.First", ReplayStep::First},
	{"fight_replay_previous", "Replay.Hotkey.Previous", ReplayStep::Previous},
	{"fight_replay_repeat", "Replay.Hotkey.Repeat", ReplayStep::Repeat},
	{"fight_replay_next", "Replay.Hotkey.Next", ReplayStep::Next},
	{"fight_replay_live", "Replay.Hotkey.Live", ReplayStep::Live},
};

QString family_symbol(MomentFamily family)
{
	switch (family) {
	case MomentFamily::Knockdown:
		return QStringLiteral("💥");
	case MomentFamily::Takedown:
		return QStringLiteral("🤼");
	case MomentFamily::Submission:
		return QStringLiteral("🔒");
	case MomentFamily::Round:
		return QStringLiteral("🔔");
	case MomentFamily::Pause:
		return QStringLiteral("⏸");
	case MomentFamily::Result:
		return QStringLiteral("🏆");
	case MomentFamily::Other:
		break;
	}
	return QStringLiteral("•");
}

QString pill_style(const QColor &background, const QColor &ink)
{
	return QStringLiteral("QLabel { background-color: %1; color: %2; border-radius: 9px; padding: 2px 9px; "
			      "font-weight: bold; }")
		.arg(background.name(), ink.name());
}

// The fight's rounds side by side with its key moments; a click picks the nearest one.
// The data provider gives no clock per moment, so each one sits inside its round in log
// order.
class RoundBar : public QWidget {
public:
	struct Mark {
		int index = 0;  // in the fight log
		double at = 0;  // 0..1 along the bar
		MomentFamily family = MomentFamily::Other;
	};

	std::function<void(double)> clicked;

	explicit RoundBar(QWidget *parent) : QWidget(parent)
	{
		setMinimumHeight(38);
		setCursor(Qt::PointingHandCursor);
		setToolTip(text("Replay.Timeline.Help"));
	}

	void set(std::vector<Mark> marks, int rounds, double cursor, bool replay)
	{
		marks_ = std::move(marks);
		rounds_ = std::max(rounds, 1);
		cursor_ = cursor;
		replay_ = replay;
		update();
	}

protected:
	QSize sizeHint() const override { return {260, 38}; }

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QRectF line = track();
		const qreal y = line.top() + 12;
		p.setPen(Qt::NoPen);
		p.setBrush(palette().color(QPalette::Mid));
		p.drawRoundedRect(QRectF(line.left(), y - 2, line.width(), 4), 2, 2);
		// Rounds: separators and their numbers underneath.
		QFont small = font();
		small.setPointSizeF(small.pointSizeF() * 0.8);
		p.setFont(small);
		const qreal round_w = line.width() / rounds_;
		for (int r = 0; r < rounds_; ++r) {
			const qreal left = line.left() + round_w * r;
			if (r > 0) {
				p.setPen(Qt::NoPen);
				p.setBrush(palette().color(QPalette::WindowText));
				p.setOpacity(0.35);
				p.drawRect(QRectF(left - 0.5, y - 8, 1, 16));
				p.setOpacity(1);
			}
			p.setPen(palette().color(QPalette::WindowText));
			p.setOpacity(0.6);
			p.drawText(QRectF(left, y + 8, round_w, line.bottom() - y - 8), Qt::AlignCenter,
				   QStringLiteral("R%1").arg(r + 1));
			p.setOpacity(1);
		}
		if (cursor_ >= 0) {
			p.setPen(Qt::NoPen);
			p.setBrush(replay_ ? kAmber : kRed);
			p.setOpacity(0.5);
			p.drawRoundedRect(QRectF(line.left(), y - 2, x_of(cursor_) - line.left(), 4), 2, 2);
			p.setOpacity(1);
		}
		for (const Mark &m : marks_) {
			const qreal x = x_of(m.at);
			switch (m.family) {
			case MomentFamily::Knockdown:
				p.setPen(QPen(Qt::white, 1.5));
				p.setBrush(QColor(239, 68, 68));
				p.drawEllipse(QPointF(x, y), 6, 6);
				break;
			case MomentFamily::Submission:
				p.setPen(QPen(QColor(168, 85, 247), 2.5));
				p.setBrush(Qt::NoBrush);
				p.drawEllipse(QPointF(x, y), 5, 5);
				break;
			case MomentFamily::Takedown:
				p.setPen(Qt::NoPen);
				p.setBrush(QColor(59, 130, 246));
				p.drawRoundedRect(QRectF(x - 2, y - 10, 4, 7), 1, 1);
				break;
			case MomentFamily::Result:
				p.setPen(Qt::NoPen);
				p.setBrush(QColor(250, 204, 21));
				p.drawEllipse(QPointF(x, y), 5, 5);
				break;
			default:
				break;
			}
		}
		if (cursor_ >= 0) {
			p.setPen(QPen(palette().color(QPalette::Window), 2));
			p.setBrush(replay_ ? kAmber : kRed);
			p.drawEllipse(QPointF(x_of(cursor_), y), 5, 5);
		}
	}

	void mousePressEvent(QMouseEvent *event) override
	{
		if (!clicked || event->button() != Qt::LeftButton)
			return;
		const QRectF line = track();
		clicked(std::clamp((event->position().x() - line.left()) / std::max<qreal>(1.0, line.width()), 0.0, 1.0));
	}

private:
	QRectF track() const { return QRectF(8, 0, std::max(10, width() - 16), height()); }
	qreal x_of(double at) const
	{
		const QRectF line = track();
		return line.left() + line.width() * std::clamp(at, 0.0, 1.0);
	}

	std::vector<Mark> marks_;
	int rounds_ = 3;
	double cursor_ = -1;
	bool replay_ = false;
};

// Where each moment of the log sits along the round bar (0..1), in rounds of `rounds`.
std::vector<double> bar_positions(const std::vector<std::string> &moments, int rounds)
{
	std::vector<double> at(moments.size(), 0.0);
	rounds = std::max(rounds, 1);
	// The moments of each round, then evenly spread inside it.
	std::vector<std::vector<size_t>> by_round(static_cast<size_t>(rounds));
	for (size_t i = 0; i < moments.size(); ++i) {
		const int round = std::min(round_of(moments, static_cast<int>(i)), rounds);
		by_round[static_cast<size_t>(round - 1)].push_back(i);
	}
	for (size_t r = 0; r < by_round.size(); ++r) {
		const auto &in = by_round[r];
		for (size_t k = 0; k < in.size(); ++k)
			at[in[k]] = (static_cast<double>(r) + (static_cast<double>(k) + 1) / (in.size() + 1)) / rounds;
	}
	return at;
}

class ReplayDock : public QWidget {
public:
	explicit ReplayDock(QWidget *parent);

	void go(ReplayStep step);
	void shutdown();

private:
	QToolButton *transport(QStyle::StandardPixmap icon, const char *tip_key, ReplayStep step);
	void poll();
	void follow(const Selection &selection);
	void show_moment(int index, bool automatic);
	void rebuild_list();
	void refresh_status();
	void refresh_bar();
	QPixmap photo(const std::string &url);
	const std::vector<std::string> *moments() const { return snapshot_.match ? &snapshot_.match->moments : nullptr; }
	std::string fight_id() const { return snapshot_.match ? snapshot_.match->id : std::string(); }
	int rounds() const;
	void load_options();
	void save_options() const;

	QWidget *body_ = nullptr;
	QLabel *message_ = nullptr;
	QLabel *red_photo_ = nullptr, *blue_photo_ = nullptr, *names_ = nullptr, *status_ = nullptr;
	RoundBar *bar_ = nullptr;
	QListWidget *list_ = nullptr;
	QButtonGroup *filters_ = nullptr;
	QCheckBox *auto_key_ = nullptr, *badge_ = nullptr;
	QTimer *timer_ = nullptr, *auto_return_ = nullptr;

	Selection following_;
	uint64_t seen_selection_ = std::numeric_limits<uint64_t>::max();
	std::unique_ptr<MatchFeed> feed_;
	FeedSnapshot snapshot_;
	uint64_t seen_feed_ = std::numeric_limits<uint64_t>::max();
	uint64_t seen_images_ = std::numeric_limits<uint64_t>::max();
	std::string shown_fight_;
	ReplayFilter filter_ = ReplayFilter::All;
	int current_ = -1; // the moment on replay, -1 live
	KeyMomentWatch key_moments_;
	uint64_t auto_revision_ = 0; // the cursor revision of the automatic replay running
	std::unordered_map<std::string, QPixmap> photos_;
	bool stopped_ = false;
};

ReplayDock::ReplayDock(QWidget *parent) : QWidget(parent)
{
	setMinimumWidth(260);
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(8, 8, 8, 8);
	outer->setSpacing(8);

	message_ = new QLabel(text("Replay.NoMatch"), this);
	message_->setWordWrap(true);
	message_->setAlignment(Qt::AlignCenter);
	message_->setMargin(12);
	outer->addWidget(message_);

	body_ = new QWidget(this);
	auto *layout = new QVBoxLayout(body_);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(8);
	outer->addWidget(body_, 1);

	// Fighters and status.
	auto *head = new QHBoxLayout();
	head->setSpacing(6);
	red_photo_ = new QLabel(body_);
	blue_photo_ = new QLabel(body_);
	for (QLabel *face : {red_photo_, blue_photo_})
		face->setFixedSize(28, 28);
	names_ = new QLabel(body_);
	QFont names_font = names_->font();
	names_font.setBold(true);
	names_font.setPointSizeF(names_font.pointSizeF() * 1.1);
	names_->setFont(names_font);
	status_ = new QLabel(body_);
	head->addWidget(red_photo_);
	head->addWidget(names_);
	head->addWidget(blue_photo_);
	head->addStretch(1);
	head->addWidget(status_);
	layout->addLayout(head);

	// Transport.
	auto *buttons = new QHBoxLayout();
	buttons->setSpacing(4);
	buttons->addWidget(transport(QStyle::SP_MediaSkipBackward, "Replay.First", ReplayStep::First));
	buttons->addWidget(transport(QStyle::SP_MediaSeekBackward, "Replay.Previous", ReplayStep::Previous));
	QToolButton *repeat = transport(QStyle::SP_BrowserReload, "Replay.Repeat", ReplayStep::Repeat);
	repeat->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	repeat->setText(text("Replay.RepeatShort"));
	repeat->setStyleSheet(QStringLiteral("QToolButton { background-color: %1; color: #1B1D24; font-weight: bold; "
					     "border-radius: 6px; padding: 4px 10px; }")
				      .arg(kAmber.name()));
	buttons->addWidget(repeat, 1);
	buttons->addWidget(transport(QStyle::SP_MediaSeekForward, "Replay.Next", ReplayStep::Next));
	auto *live = new QToolButton(body_);
	live->setText(QStringLiteral("● ") + text("Replay.LiveShort"));
	live->setToolTip(text("Replay.Live"));
	live->setMinimumHeight(30);
	live->setStyleSheet(QStringLiteral("QToolButton { background-color: %1; color: white; font-weight: bold; "
					   "border-radius: 6px; padding: 4px 10px; }")
				    .arg(kRed.name()));
	connect(live, &QToolButton::clicked, this, [this] { go(ReplayStep::Live); });
	buttons->addWidget(live);
	layout->addLayout(buttons);

	bar_ = new RoundBar(body_);
	bar_->clicked = [this](double at) {
		const std::vector<std::string> *log = moments();
		if (!log)
			return;
		const std::vector<double> positions = bar_positions(*log, rounds());
		int best = -1;
		double distance = 1e9;
		for (const int index : replay_list(*log, filter_)) {
			const double off = std::abs(positions[static_cast<size_t>(index)] - at);
			if (off < distance) {
				distance = off;
				best = index;
			}
		}
		if (best >= 0)
			show_moment(best, false);
	};
	layout->addWidget(bar_);

	// Filters.
	auto *filter_row = new QHBoxLayout();
	filter_row->setSpacing(4);
	filters_ = new QButtonGroup(this);
	filters_->setExclusive(true);
	const char *filter_keys[] = {"Replay.Filter.All", "Fight.Knockdowns", "Fight.Takedowns", "Replay.Filter.Submissions"};
	for (int i = 0; i < 4; ++i) {
		auto *button = new QPushButton(text(filter_keys[i]), body_);
		button->setCheckable(true);
		button->setCursor(Qt::PointingHandCursor);
		filters_->addButton(button, i);
		filter_row->addWidget(button);
	}
	connect(filters_, &QButtonGroup::idClicked, this, [this](int id) {
		filter_ = static_cast<ReplayFilter>(id);
		rebuild_list();
		refresh_bar();
		save_options();
	});
	layout->addLayout(filter_row);

	list_ = new QListWidget(body_);
	list_->setWordWrap(true);
	list_->setUniformItemSizes(false);
	list_->setTextElideMode(Qt::ElideNone);
	list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	list_->setSpacing(1);
	connect(list_, &QListWidget::itemClicked, this,
		[this](QListWidgetItem *item) { show_moment(item->data(Qt::UserRole).toInt(), false); });
	layout->addWidget(list_, 1);

	// Options.
	auto_key_ = new QCheckBox(text("Replay.AutoKey"), body_);
	auto_key_->setToolTip(text("Replay.AutoKey.Help"));
	badge_ = new QCheckBox(text("Replay.ShowBadge"), body_);
	layout->addWidget(auto_key_);
	layout->addWidget(badge_);
	auto *hint = new QLabel(text("Replay.Hint"), body_);
	hint->setWordWrap(true);
	QFont small = hint->font();
	small.setPointSizeF(small.pointSizeF() * 0.9);
	hint->setFont(small);
	hint->setEnabled(false);
	layout->addWidget(hint);

	auto *kofi = new QPushButton(QStringLiteral("☕  ") + text("Replay.Kofi"), this);
	kofi->setCursor(Qt::PointingHandCursor);
	kofi->setMinimumHeight(30);
	kofi->setToolTip(text("Support.Title"));
	kofi->setStyleSheet("QPushButton { background-color: #FF5E5B; color: white; font-weight: bold; border: none; "
			    "border-radius: 6px; padding: 5px 12px; } QPushButton:hover { background-color: #FF7472; }");
	connect(kofi, &QPushButton::clicked, this,
		[] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kKofiUrl))); });
	outer->addWidget(kofi);

	load_options();
	connect(badge_, &QCheckBox::toggled, this, [this](bool on) {
		replay_channel().set_badge(on);
		save_options();
	});
	connect(auto_key_, &QCheckBox::toggled, this, [this](bool) { save_options(); });
	replay_channel().set_badge(badge_->isChecked());

	auto_return_ = new QTimer(this);
	auto_return_->setSingleShot(true);
	connect(auto_return_, &QTimer::timeout, this, [this] {
		// Back to live unless someone pressed a button meanwhile.
		if (replay_channel().get().revision == auto_revision_)
			show_moment(-1, true);
	});
	timer_ = new QTimer(this);
	connect(timer_, &QTimer::timeout, this, [this] { poll(); });
	timer_->start(kPollMs);
	body_->setVisible(false);
	poll();
}

QToolButton *ReplayDock::transport(QStyle::StandardPixmap icon, const char *tip_key, ReplayStep step)
{
	auto *button = new QToolButton(body_);
	button->setIcon(style()->standardIcon(icon));
	button->setToolTip(text(tip_key));
	button->setMinimumSize(30, 30);
	button->setCursor(Qt::PointingHandCursor);
	connect(button, &QToolButton::clicked, this, [this, step] { go(step); });
	return button;
}

int ReplayDock::rounds() const
{
	if (!snapshot_.match)
		return 3;
	const Match &fight = *snapshot_.match;
	const int seen = fight.moments.empty() ? 1 : round_of(fight.moments, static_cast<int>(fight.moments.size()) - 1);
	return std::max({fight.scheduled_rounds, seen, fight.period, 1});
}

void ReplayDock::go(ReplayStep step)
{
	if (stopped_)
		return;
	const std::vector<std::string> *log = moments();
	show_moment(log ? replay_step(*log, filter_, current_, step) : -1, false);
}

void ReplayDock::show_moment(int index, bool automatic)
{
	const std::string fight = fight_id();
	if (fight.empty())
		return;
	if (!automatic)
		auto_return_->stop();
	current_ = index;
	replay_channel().show(fight, index);
	if (automatic && index >= 0) {
		auto_revision_ = replay_channel().get().revision;
		auto_return_->start(kAutoReturnMs);
	}
	refresh_status();
	refresh_bar();
	for (int row = 0; row < list_->count(); ++row) {
		QListWidgetItem *item = list_->item(row);
		if (index >= 0 && item->data(Qt::UserRole).toInt() == index) {
			list_->setCurrentItem(item);
			list_->scrollToItem(item);
			return;
		}
	}
	list_->clearSelection();
	list_->setCurrentItem(nullptr);
}

void ReplayDock::follow(const Selection &selection)
{
	// Leave the old fight live before following another one.
	if (current_ >= 0 && !shown_fight_.empty())
		replay_channel().show(shown_fight_, -1);
	current_ = -1;
	auto_return_->stop();
	following_ = selection;
	feed_.reset();
	snapshot_ = FeedSnapshot{};
	seen_feed_ = std::numeric_limits<uint64_t>::max();
	if (!selection.league.empty())
		feed_ = std::make_unique<MatchFeed>(FeedConfig{selection.league, selection.match}, http_get(), now_seconds);
}

void ReplayDock::poll()
{
	if (stopped_)
		return;
	const SharedSelection::Value shared = shared_selection().get();
	if (shared.revision != seen_selection_) {
		seen_selection_ = shared.revision;
		if (shared.revision != 0 && shared.selection != following_)
			follow(shared.selection);
	}
	bool changed = false;
	if (feed_) {
		FeedSnapshot snapshot = feed_->snapshot();
		if (snapshot.revision != seen_feed_) {
			seen_feed_ = snapshot.revision;
			snapshot_ = std::move(snapshot);
			changed = true;
		}
	}
	const std::string fight = fight_id();
	if (fight != shown_fight_) {
		// Automatic moved on to the next fight of the card.
		if (current_ >= 0 && !shown_fight_.empty())
			replay_channel().show(shown_fight_, -1);
		current_ = -1;
		auto_return_->stop();
		shown_fight_ = fight;
		changed = true;
	}
	if (changed && snapshot_.match) {
		const Match &match = *snapshot_.match;
		// The dock's own moment is gone from a corrected log: back to live.
		if (current_ >= static_cast<int>(match.moments.size()))
			show_moment(-1, true);
		const std::optional<int> key = key_moments_.update(fight, match.moments);
		if (key && match.in_progress() && auto_key_->isChecked() && current_ < 0)
			show_moment(*key, true);
	}
	if (ImageStore *store = image_store()) {
		if (store->generation() != seen_images_) {
			seen_images_ = store->generation();
			changed = true;
		}
	}
	if (!changed)
		return;

	const bool has_match = snapshot_.match.has_value();
	message_->setVisible(!has_match);
	body_->setVisible(has_match);
	if (!has_match) {
		message_->setText(following_.league.empty() ? text("Replay.NoMatch")
				  : snapshot_.status == FeedStatus::Loading ? text("Football.Message.Loading")
									  : text("Football.Message.NoMatches"));
		return;
	}
	const Match &match = *snapshot_.match;
	red_photo_->setPixmap(photo(match.home.logo_url.empty() ? match.home.flag_url : match.home.logo_url));
	blue_photo_->setPixmap(photo(match.away.logo_url.empty() ? match.away.flag_url : match.away.logo_url));
	names_->setText(QStringLiteral("%1  vs  %2")
				.arg(QString::fromStdString(match.home.abbreviation.empty() ? match.home.name : match.home.abbreviation),
				     QString::fromStdString(match.away.abbreviation.empty() ? match.away.name : match.away.abbreviation)));
	names_->setToolTip(QString::fromStdString(match.home.name + " vs " + match.away.name + " · " + match.competition));
	rebuild_list();
	refresh_status();
	refresh_bar();
}

QPixmap ReplayDock::photo(const std::string &url)
{
	if (url.empty())
		return {};
	if (const auto it = photos_.find(url); it != photos_.end())
		return it->second;
	ImageStore *store = image_store();
	if (!store)
		return {};
	const auto bytes = store->get(url);
	if (!bytes)
		return {};
	QPixmap pixmap;
	pixmap.loadFromData(reinterpret_cast<const uchar *>(bytes->data()), static_cast<uint>(bytes->size()));
	const qreal ratio = devicePixelRatioF();
	if (!pixmap.isNull()) {
		pixmap = pixmap.scaled(QSize(28, 28) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		pixmap.setDevicePixelRatio(ratio);
	}
	photos_[url] = pixmap;
	return pixmap;
}

void ReplayDock::refresh_status()
{
	if (!snapshot_.match)
		return;
	const Match &match = *snapshot_.match;
	if (current_ >= 0 && current_ < static_cast<int>(match.moments.size())) {
		status_->setText(replay_status(fight_until(match, current_)));
		status_->setStyleSheet(pill_style(kAmber, QColor(27, 29, 36)));
		return;
	}
	QString label;
	switch (match.state) {
	case MatchState::Live:
	case MatchState::HalfTime:
		label = QStringLiteral("● ") + game_status(match);
		break;
	case MatchState::Interrupted:
		label = text("Football.Status.Interrupted");
		break;
	case MatchState::Finished:
		label = fight_center(match);
		break;
	case MatchState::Postponed:
		label = text("Football.Status.Postponed");
		break;
	case MatchState::Scheduled:
		label = day_label(match.start_utc, obs_locale()) + QStringLiteral(" ") +
			kickoff_time(match.start_utc, obs_locale());
		break;
	}
	status_->setText(label);
	status_->setStyleSheet(match.in_progress() ? pill_style(kRed, Qt::white) : pill_style(QColor(72, 78, 94), Qt::white));
}

void ReplayDock::refresh_bar()
{
	if (!snapshot_.match)
		return;
	const Match &match = *snapshot_.match;
	const int total = rounds();
	const std::vector<double> positions = bar_positions(match.moments, total);
	std::vector<RoundBar::Mark> marks;
	for (size_t i = 0; i < match.moments.size(); ++i) {
		const MomentFamily family = moment_family(match.moments[i]);
		const bool shown = family == MomentFamily::Knockdown || family == MomentFamily::Submission ||
				   family == MomentFamily::Takedown || family == MomentFamily::Result;
		if (shown && (filter_ == ReplayFilter::All || replayable(match.moments[i], filter_)))
			marks.push_back({static_cast<int>(i), positions[i], family});
	}
	double cursor = -1;
	if (current_ >= 0 && current_ < static_cast<int>(match.moments.size()))
		cursor = positions[static_cast<size_t>(current_)];
	else if (match.state == MatchState::Finished)
		cursor = 1.0;
	else if (match.in_progress())
		cursor = match.moments.empty() ? 0.0 : positions.back();
	bar_->set(std::move(marks), total, cursor, current_ >= 0);
}

void ReplayDock::rebuild_list()
{
	if (filters_->checkedId() != static_cast<int>(filter_)) {
		if (QAbstractButton *button = filters_->button(static_cast<int>(filter_)))
			button->setChecked(true);
	}
	const int scroll = list_->verticalScrollBar()->value();
	list_->clear();
	if (!snapshot_.match) {
		auto *item = new QListWidgetItem(text("Football.Message.Loading"), list_);
		item->setFlags(Qt::NoItemFlags);
		return;
	}
	const Match &match = *snapshot_.match;
	const std::vector<int> indices = replay_list(match.moments, filter_);
	if (indices.empty()) {
		auto *item = new QListWidgetItem(text(match.started() ? "Replay.NoMoments" : "Panel.NoMoments"), list_);
		item->setFlags(Qt::NoItemFlags);
		return;
	}
	const bool es = spanish();
	QListWidgetItem *selected = nullptr;
	// Newest first: the latest moment is the one people want back.
	for (auto it = indices.rbegin(); it != indices.rend(); ++it) {
		const std::string &what = match.moments[static_cast<size_t>(*it)];
		const MomentFamily family = moment_family(what);
		QString label = render::moment_label(what, es).first;
		const int round = round_of(match.moments, *it);
		if (what == "Round Start" || what == "Round End")
			label += QStringLiteral(" ") + QString::number(round);
		const QString line = QStringLiteral("R%1   ").arg(round) + family_symbol(family) + QStringLiteral("  ") + label;
		auto *item = new QListWidgetItem(line, list_);
		item->setData(Qt::UserRole, *it);
		if (family == MomentFamily::Knockdown || family == MomentFamily::Submission || family == MomentFamily::Result) {
			QFont bold = item->font();
			bold.setBold(true);
			item->setFont(bold);
		}
		if (*it == current_)
			selected = item;
	}
	if (selected)
		list_->setCurrentItem(selected);
	list_->verticalScrollBar()->setValue(scroll);
}

void ReplayDock::load_options()
{
	char *path = obs_module_config_path(kOptionsFile);
	obs_data_t *stored = path ? obs_data_create_from_json_file_safe(path, "bak") : nullptr;
	bfree(path);
	bool auto_key = true, badge = true;
	int filter = 0;
	if (stored) {
		obs_data_set_default_bool(stored, "auto_key", true);
		obs_data_set_default_bool(stored, "badge", true);
		auto_key = obs_data_get_bool(stored, "auto_key");
		badge = obs_data_get_bool(stored, "badge");
		filter = static_cast<int>(std::clamp<long long>(obs_data_get_int(stored, "filter"), 0, 3));
		obs_data_release(stored);
	}
	auto_key_->setChecked(auto_key);
	badge_->setChecked(badge);
	filter_ = static_cast<ReplayFilter>(filter);
	if (QAbstractButton *button = filters_->button(filter))
		button->setChecked(true);
}

void ReplayDock::save_options() const
{
	char *dir = obs_module_config_path("");
	if (dir)
		os_mkdirs(dir);
	bfree(dir);
	char *path = obs_module_config_path(kOptionsFile);
	if (!path)
		return;
	obs_data_t *stored = obs_data_create();
	obs_data_set_bool(stored, "auto_key", auto_key_->isChecked());
	obs_data_set_bool(stored, "badge", badge_->isChecked());
	obs_data_set_int(stored, "filter", static_cast<int>(filter_));
	obs_data_save_json_safe(stored, path, "tmp", "bak");
	obs_data_release(stored);
	bfree(path);
}

void ReplayDock::shutdown()
{
	stopped_ = true;
	timer_->stop();
	auto_return_->stop();
	if (current_ >= 0 && !shown_fight_.empty())
		replay_channel().show(shown_fight_, -1);
	feed_.reset(); // joins the worker
}

// ---------------------------------------------------------------------------
// Dock and hotkeys

std::mutex dock_mutex; // the hotkey thread reads `dock`
ReplayDock *dock = nullptr;
obs_hotkey_id hotkey_ids[std::size(kHotkeys)] = {OBS_INVALID_HOTKEY_ID, OBS_INVALID_HOTKEY_ID, OBS_INVALID_HOTKEY_ID,
						 OBS_INVALID_HOTKEY_ID, OBS_INVALID_HOTKEY_ID};

void hotkey_pressed(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed)
		return;
	const ReplayStep step = static_cast<const HotkeyDef *>(data)->step;
	std::lock_guard lock(dock_mutex);
	if (!dock)
		return;
	QPointer<ReplayDock> target(dock);
	QMetaObject::invokeMethod(
		dock,
		[target, step] {
			if (target)
				target->go(step);
		},
		Qt::QueuedConnection);
}

// The hotkeys' keys live in the scene collection, like OBS's own.
void save_hotkeys(obs_data_t *save_data, bool saving, void *)
{
	for (size_t i = 0; i < std::size(kHotkeys); ++i) {
		if (hotkey_ids[i] == OBS_INVALID_HOTKEY_ID)
			continue;
		if (saving) {
			obs_data_array_t *keys = obs_hotkey_save(hotkey_ids[i]);
			obs_data_set_array(save_data, kHotkeys[i].name, keys);
			obs_data_array_release(keys);
		} else {
			obs_data_array_t *keys = obs_data_get_array(save_data, kHotkeys[i].name);
			if (keys) {
				obs_hotkey_load(hotkey_ids[i], keys);
				obs_data_array_release(keys);
			}
		}
	}
}

bool hotkeys_registered = false;

} // namespace

void create_replay_dock()
{
	auto *main_window = static_cast<QWidget *>(obs_frontend_get_main_window());
	if (!main_window)
		return; // OBS without its window (headless): no dock
	auto *widget = new ReplayDock(main_window);
	if (!obs_frontend_add_dock_by_id(kDockId, obs_module_text("Replay.DockTitle"), widget)) {
		obs_log(LOG_WARNING, "could not add the replay dock");
		widget->shutdown();
		delete widget;
		return;
	}
	{
		std::lock_guard lock(dock_mutex);
		dock = widget;
	}
	for (size_t i = 0; i < std::size(kHotkeys); ++i) {
		hotkey_ids[i] = obs_hotkey_register_frontend(kHotkeys[i].name, obs_module_text(kHotkeys[i].text_key),
							     hotkey_pressed, const_cast<HotkeyDef *>(&kHotkeys[i]));
	}
	obs_frontend_add_save_callback(save_hotkeys, nullptr);
	hotkeys_registered = true;
}

void shutdown_replay_dock()
{
	if (hotkeys_registered) {
		obs_frontend_remove_save_callback(save_hotkeys, nullptr);
		for (obs_hotkey_id &id : hotkey_ids) {
			if (id != OBS_INVALID_HOTKEY_ID)
				obs_hotkey_unregister(id);
			id = OBS_INVALID_HOTKEY_ID;
		}
		hotkeys_registered = false;
	}
	ReplayDock *widget = nullptr;
	{
		std::lock_guard lock(dock_mutex);
		widget = dock;
		dock = nullptr;
	}
	if (widget)
		widget->shutdown(); // OBS deletes the widget with its dock
}

} // namespace mscore::obs
