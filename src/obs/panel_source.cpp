#include "obs/panel_source.hpp"

#include "core/espn.hpp"
#include "core/league_catalog.hpp"
#include "core/replay.hpp"
#include "feed/details_feed.hpp"
#include "feed/match_feed.hpp"
#include "obs/match_picker.hpp"
#include "obs/services.hpp"
#include "render/panel_builder.hpp"
#include "render/panel_painter.hpp"
#include "ui/support_dialog.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include <QDateTime>
#include <QImage>
#include <QWidget>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace mscore::obs {
namespace {

using render::PanelContent;

constexpr const char *kRowsKey = "rows";
constexpr const char *kWidthKey = "width";
constexpr const char *kDefaultLeague = "ufc";
constexpr double kAnimationStep = 1.0 / 15.0;

// One OBS source type per panel.
struct PanelType {
	PanelContent content;
	const char *source_id;
	const char *name_key;
	long long default_width;
	long long default_rows; // 0: no rows setting
};

const PanelType kTypes[] = {
	{PanelContent::FaceOff, "fight_faceoff_source", "Panel.Source.FaceOff", 960, 0},
	{PanelContent::Card, "fight_card_source", "Panel.Source.Card", 640, 12},
	{PanelContent::Moments, "fight_moments_source", "Panel.Source.Moments", 520, 7},
	{PanelContent::NextEvent, "fight_next_source", "Panel.Source.Next", 960, 0},
};

QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

struct PanelSource {
	obs_source_t *source = nullptr;
	const PanelType *type = nullptr;

	std::mutex update_mutex; // update (UI), tick (video)
	std::string league;
	std::string match_id;
	LinkState link;
	size_t rows = 10;
	std::unique_ptr<MatchFeed> feed;
	std::unique_ptr<DetailsFeed> details;

	FeedSnapshot snapshot;
	uint64_t seen_revision = std::numeric_limits<uint64_t>::max();
	DetailsFeed::Snapshot data;
	uint64_t seen_data = std::numeric_limits<uint64_t>::max();
	uint64_t seen_images = std::numeric_limits<uint64_t>::max();
	uint64_t seen_replay = std::numeric_limits<uint64_t>::max();
	bool seen_badge = true;
	std::unordered_map<std::string, QImage> images;
	double time = 0, since_paint = 0;
	int64_t painted_second = 0;
	bool dirty = true;

	std::atomic<uint32_t> width{960};
	std::atomic<uint32_t> height{560};

	std::mutex image_mutex;
	QImage frame;
	bool frame_dirty = false;

	gs_texture_t *texture = nullptr;
	uint32_t texture_width = 0, texture_height = 0;

	PanelContent content() const { return type->content; }
};

uint32_t height_for(PanelContent content, uint32_t width, size_t rows)
{
	const QSize natural = render::panel_natural_size(content, rows);
	return static_cast<uint32_t>(std::clamp<long long>(
		std::llround(static_cast<double>(width) * natural.height() / natural.width()), 16, 4096));
}

// Caller holds update_mutex.
QImage image_for(PanelSource &self, const std::string &url)
{
	if (url.empty())
		return {};
	if (const auto it = self.images.find(url); it != self.images.end())
		return it->second;
	ImageStore *store = image_store();
	if (!store)
		return {};
	const auto bytes = store->get(url);
	if (!bytes)
		return {};
	QImage image = QImage::fromData(reinterpret_cast<const uchar *>(bytes->data()), static_cast<int>(bytes->size()));
	if (!image.isNull())
		image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	self.images[url] = image;
	return image;
}

render::PanelLabels labels()
{
	render::PanelLabels l;
	l.vs = text("Fight.Vs");
	l.winner = text("Fight.Winner");
	l.rounds = text("Fight.Rounds");
	l.ko = text("Fight.Method.Ko");
	l.submission = text("Fight.Method.Submission");
	l.decision = text("Fight.Method.Decision");
	l.finished = text("Football.Status.FullTime");
	l.round_time = text("Fight.RoundTime");
	l.main_event = text("Fight.MainEvent");
	l.co_main = text("Fight.CoMain");
	l.knockdowns = text("Fight.Knockdowns");
	l.takedowns = text("Fight.Takedowns");
	l.submissions = text("Fight.Submissions");
	l.next_title = text("Fight.Next.Title");
	l.countdown = text("Fight.Next.Countdown");
	l.main_event_label = text("Fight.Next.MainEvent");
	l.live_now = text("Fight.Next.LiveNow");
	l.no_moments = text("Panel.NoMoments");
	l.spanish = QString::fromUtf8(obs_get_locale()).startsWith(QStringLiteral("es"));
	return l;
}

QString status_text(const Match &fight)
{
	const QLocale locale = obs_locale();
	switch (fight.state) {
	case MatchState::Live:
	case MatchState::HalfTime:
		return game_status(fight);
	case MatchState::Interrupted:
		return text("Football.Status.Interrupted");
	case MatchState::Finished:
		return text("Football.Status.FullTime");
	case MatchState::Postponed:
		return text("Football.Status.Postponed");
	case MatchState::Scheduled:
		return day_label(fight.start_utc, locale) + QStringLiteral(" · ") + kickoff_time(fight.start_utc, locale);
	}
	return {};
}

// The organization a fight belongs to: the chosen one, or its own with "every organization".
std::string league_of(const PanelSource &self, const std::optional<Match> &match)
{
	if (self.league != kAllLeagues)
		return self.league;
	if (!match)
		return {};
	const League *own = find_league_by_espn_id(match->league_id);
	return own ? own->slug : std::string();
}

QString waiting_message(const PanelSource &self)
{
	switch (self.snapshot.status) {
	case FeedStatus::NoMatches:
		return text("Football.Message.NoMatches");
	case FeedStatus::NotFound:
		return text("Football.Message.NotFound");
	case FeedStatus::Error:
		return text("Football.Message.Error");
	default:
		return text("Football.Message.Loading");
	}
}

// Caller holds update_mutex.
render::PanelView build_view(PanelSource &self)
{
	render::PanelView view;
	view.content = self.content();
	if (self.league.empty()) {
		view.message = text("Football.Message.ChooseLeague");
		return view;
	}
	const std::optional<Match> &match = self.snapshot.match;
	auto lookup = [&self](const std::string &url) { return image_for(self, url); };
	const render::PanelLabels l = labels();
	view.blink = std::fmod(self.time, 1.0) < 0.6 ? 1.0 : 0.25;

	if (self.content() == PanelContent::NextEvent) {
		if (!self.data.upcoming) {
			view.message = text("Football.Message.Loading");
			return view;
		}
		const QLocale locale = obs_locale();
		view.has_data = render::fill_next_event(view, *self.data.upcoming, now_seconds(), l, lookup, [&locale](int64_t start) {
			const QDateTime at = QDateTime::fromSecsSinceEpoch(start).toLocalTime();
			QString day = locale.toString(at, QStringLiteral("dddd d MMMM · HH:mm"));
			if (!day.isEmpty())
				day[0] = day[0].toUpper();
			return day;
		});
		if (!view.has_data)
			view.message = text("Football.Message.NoMatches");
		view.status = view.live ? text("Fight.Next.LiveNow") : QString();
		return view;
	}

	if (!match) {
		view.message = waiting_message(self);
		return view;
	}
	view.has_data = true;
	// The moments go back to the one the replay dock shows, as the fight stood then.
	const ReplayCursor cursor = replay_channel().get();
	const bool replaying = self.content() == PanelContent::Moments && cursor.replaying(match->id);
	const Match shown = replaying ? fight_until(*match, cursor.moment) : *match;
	render::fill_fighters(view, shown, lookup);
	view.status = status_text(shown);
	view.live = shown.in_progress();
	if (replaying && cursor.badge) {
		view.status = replay_status(shown);
		view.replay = true;
	}
	switch (self.content()) {
	case PanelContent::FaceOff:
		render::fill_face_off(view, *match, l);
		break;
	case PanelContent::Card:
		if (!self.data.card) {
			view.has_data = false;
			view.message = text("Football.Message.Loading");
			break;
		}
		render::fill_card(view, *self.data.card, *match, self.rows, l, lookup,
				  [](const Match &m) { return fight_center(m); });
		{
			const QLocale locale = obs_locale();
			view.card_subtitle = day_label(match->start_utc, locale) + QStringLiteral(" · ") +
					     QString::fromStdString(league_of(self, match) == "pfl" ? "PFL" : "UFC");
		}
		break;
	case PanelContent::Moments:
		render::fill_moments(view, shown, self.rows, l);
		break;
	default:
		break;
	}
	return view;
}

// Caller holds update_mutex.
void repaint_locked(PanelSource &self)
{
	const render::PanelView view = build_view(self);
	QImage image = render::paint_panel(view, QSize(int(self.width), int(self.height)));
	std::lock_guard lock(self.image_mutex);
	self.frame = std::move(image);
	self.frame_dirty = true;
}

// ---------------------------------------------------------------------------
// Source callbacks

void panel_update(void *data, obs_data_t *settings)
{
	auto *self = static_cast<PanelSource *>(data);
	std::unique_ptr<MatchFeed> old_feed;
	{
		std::lock_guard lock(self->update_mutex);
		const PanelType &type = *self->type;
		const Selection chosen = sync_on_update(settings, self->link, {self->league, self->match_id}, true);
		const std::string &league = chosen.league;
		const std::string &match_id = chosen.match;
		const long long rows = obs_data_get_int(settings, kRowsKey);
		self->rows = static_cast<size_t>(std::clamp<long long>(rows > 0 ? rows : std::max(type.default_rows, 1LL), 1, 40));
		const long long width = obs_data_get_int(settings, kWidthKey);
		self->width = static_cast<uint32_t>(std::clamp(width > 0 ? width : type.default_width, 160LL, 4096LL));
		self->height = height_for(type.content, self->width, type.default_rows ? self->rows : 0);
		if (!self->feed || league != self->league || match_id != self->match_id) {
			self->league = league;
			self->match_id = match_id;
			old_feed = std::move(self->feed);
			if (!league.empty())
				self->feed = std::make_unique<MatchFeed>(FeedConfig{league, match_id}, http_get(), now_seconds);
			self->snapshot = FeedSnapshot{};
			self->seen_revision = std::numeric_limits<uint64_t>::max();
		}
		self->dirty = true;
	}
	old_feed.reset();
}

void panel_tick(void *data, float seconds)
{
	auto *self = static_cast<PanelSource *>(data);
	std::lock_guard lock(self->update_mutex);
	self->time += seconds;
	self->since_paint += seconds;
	sync_on_tick(self->source, self->link, {self->league, self->match_id}, true);

	if (self->feed) {
		FeedSnapshot snapshot = self->feed->snapshot();
		if (snapshot.revision != self->seen_revision) {
			self->seen_revision = snapshot.revision;
			self->snapshot = std::move(snapshot);
			self->dirty = true;
		}
	}

	DetailsTarget target;
	const std::string own = league_of(*self, self->snapshot.match);
	if (self->content() == PanelContent::Card && self->snapshot.match) {
		const Match &fight = *self->snapshot.match;
		target.card_league = own.empty() ? self->league : own;
		target.card_day = espn::candidate_days(fight.start_utc).front();
		target.live = fight.in_progress() || fight.state == MatchState::Scheduled;
	}
	if (self->content() == PanelContent::NextEvent)
		target.upcoming_league = self->league == kAllLeagues ? std::string("ufc") : self->league;
	self->details->set_target(target);
	DetailsFeed::Snapshot fresh = self->details->snapshot();
	if (fresh.revision != self->seen_data) {
		self->seen_data = fresh.revision;
		self->data = std::move(fresh);
		self->dirty = true;
	}

	if (ImageStore *store = image_store()) {
		const uint64_t generation = store->generation();
		if (generation != self->seen_images) {
			self->seen_images = generation;
			self->dirty = true;
		}
	}

	if (self->content() == PanelContent::Moments) {
		const ReplayCursor cursor = replay_channel().get();
		if (cursor.revision != self->seen_replay || cursor.badge != self->seen_badge) {
			self->seen_replay = cursor.revision;
			self->seen_badge = cursor.badge;
			self->dirty = true;
		}
	}

	// The countdown ticks every second; live fights blink.
	if (self->content() == PanelContent::NextEvent) {
		const int64_t second = now_seconds();
		if (second != self->painted_second) {
			self->painted_second = second;
			self->dirty = true;
		}
	} else if (self->snapshot.match && self->snapshot.match->in_progress() && self->since_paint >= kAnimationStep) {
		self->dirty = true;
	}

	if (self->dirty) {
		self->dirty = false;
		self->since_paint = 0;
		repaint_locked(*self);
	}
}

void upload_if_dirty(PanelSource &self)
{
	std::lock_guard lock(self.image_mutex);
	if (!self.frame_dirty || self.frame.isNull())
		return;
	self.frame_dirty = false;
	const auto width = static_cast<uint32_t>(self.frame.width());
	const auto height = static_cast<uint32_t>(self.frame.height());
	const uint8_t *bits = self.frame.constBits();
	const auto line_size = static_cast<uint32_t>(self.frame.bytesPerLine());
	if (self.texture && self.texture_width == width && self.texture_height == height) {
		gs_texture_set_image(self.texture, bits, line_size, false);
		return;
	}
	gs_texture_destroy(self.texture);
	self.texture = gs_texture_create(width, height, GS_BGRA, 1, &bits, GS_DYNAMIC);
	self.texture_width = self.texture ? width : 0;
	self.texture_height = self.texture ? height : 0;
}

void panel_render(void *data, gs_effect_t *effect)
{
	auto *self = static_cast<PanelSource *>(data);
	upload_if_dirty(*self);
	if (!self->texture)
		return;
	const bool previous_srgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(true);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_effect_set_texture_srgb(gs_effect_get_param_by_name(effect, "image"), self->texture);
	gs_draw_sprite(self->texture, 0, self->texture_width, self->texture_height);
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(previous_srgb);
}

uint32_t panel_width(void *data)
{
	return static_cast<PanelSource *>(data)->width;
}

uint32_t panel_height(void *data)
{
	return static_cast<PanelSource *>(data)->height;
}

void *panel_create(obs_data_t *settings, obs_source_t *source)
{
	auto *self = new PanelSource();
	self->source = source;
	self->type = static_cast<const PanelType *>(obs_source_get_type_data(source));
	self->details = std::make_unique<DetailsFeed>(http_get(), now_seconds);
	panel_update(self, settings);
	return self;
}

void panel_destroy(void *data)
{
	auto *self = static_cast<PanelSource *>(data);
	std::unique_ptr<MatchFeed> feed;
	std::unique_ptr<DetailsFeed> details;
	{
		std::lock_guard lock(self->update_mutex);
		feed = std::move(self->feed);
		details = std::move(self->details);
	}
	feed.reset();
	details.reset(); // joins the workers
	obs_enter_graphics();
	gs_texture_destroy(self->texture);
	obs_leave_graphics();
	delete self;
}

void panel_defaults(void *type_data, obs_data_t *settings)
{
	const PanelType &t = *static_cast<const PanelType *>(type_data);
	obs_data_set_default_string(settings, kLeagueKey, kDefaultLeague);
	obs_data_set_default_bool(settings, kLinkedKey, true);
	obs_data_set_default_string(settings, kMatchKey, "");
	obs_data_set_default_int(settings, kRowsKey, t.default_rows);
	obs_data_set_default_int(settings, kWidthKey, t.default_width);
}

bool support_clicked(obs_properties_t *, obs_property_t *, void *)
{
	ui::run_support_dialog(static_cast<QWidget *>(obs_frontend_get_main_window()));
	return false;
}

obs_properties_t *panel_properties(void *data, void *type_data)
{
	auto *self = static_cast<PanelSource *>(data);
	const PanelType &type = *static_cast<const PanelType *>(type_data);
	std::string league = kDefaultLeague;
	std::string selected;
	if (self) {
		obs_data_t *settings = obs_source_get_settings(self->source);
		league = obs_data_get_string(settings, kLeagueKey);
		selected = obs_data_get_string(settings, kMatchKey);
		obs_data_release(settings);
	}
	obs_properties_t *props = obs_properties_create();
	add_league_and_match(props, league, selected);
	if (type.content == PanelContent::NextEvent)
		obs_property_set_visible(obs_properties_get(props, kMatchKey), false);
	if (type.default_rows > 0)
		obs_properties_add_int(props, kRowsKey, obs_module_text("Panel.Rows"), 3, 30, 1);
	obs_properties_add_int(props, kWidthKey, obs_module_text("Football.Width"), 160, 4096, 10);
	const std::string support = std::string("☕ ") + obs_module_text("Support.Link");
	obs_properties_add_button2(props, "support", support.c_str(), support_clicked, nullptr);
	return props;
}

const char *panel_name(void *type_data)
{
	const PanelType *type = static_cast<const PanelType *>(type_data);
	return obs_module_text(type ? type->name_key : "Panel.Source");
}

void register_one(const char *id, const PanelType *type, uint32_t caps)
{
	obs_source_info info = {};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB | caps;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	info.type_data = const_cast<PanelType *>(type);
	info.get_name = panel_name;
	info.create = panel_create;
	info.destroy = panel_destroy;
	info.update = panel_update;
	info.get_defaults2 = panel_defaults;
	info.get_properties2 = panel_properties;
	info.get_width = panel_width;
	info.get_height = panel_height;
	info.video_tick = panel_tick;
	info.video_render = panel_render;
	obs_register_source(&info);
}

} // namespace

void register_panel_source()
{
	for (const PanelType &type : kTypes)
		register_one(type.source_id, &type, 0);
}

} // namespace mscore::obs
