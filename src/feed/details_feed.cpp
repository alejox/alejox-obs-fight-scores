#include "feed/details_feed.hpp"

#include "core/espn.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace mscore {

DetailsFeed::DetailsFeed(HttpGet http, Clock clock, bool start_thread) : http_(std::move(http)), clock_(std::move(clock))
{
	if (start_thread)
		worker_ = std::thread([this] { run(); });
}

DetailsFeed::~DetailsFeed()
{
	{
		std::lock_guard lock(mutex_);
		stop_ = true;
	}
	cancel_.cancel();
	wake_.notify_all();
	if (worker_.joinable())
		worker_.join();
}

void DetailsFeed::set_target(const DetailsTarget &target)
{
	std::lock_guard lock(mutex_);
	if (target == target_)
		return;
	const std::string card_key = target.card_league + "/" + target.card_day;
	if (card_key != card_for_) {
		card_due_ = 0;
		if (snapshot_.card) {
			snapshot_.card.reset();
			++snapshot_.revision;
		}
	}
	if (target.upcoming_league != upcoming_for_) {
		upcoming_due_ = 0;
		if (snapshot_.upcoming) {
			snapshot_.upcoming.reset();
			++snapshot_.revision;
		}
	}
	if (target.live && card_due_ > clock_() + kLiveSeconds)
		card_due_ = 0;
	target_ = target;
	wake_requested_ = true;
	wake_.notify_all();
}

DetailsFeed::Snapshot DetailsFeed::snapshot() const
{
	std::lock_guard lock(mutex_);
	return snapshot_;
}

int DetailsFeed::poll_once()
{
	DetailsTarget target;
	int64_t card_due, upcoming_due;
	{
		std::lock_guard lock(mutex_);
		target = target_;
		card_due = card_due_;
		upcoming_due = upcoming_due_;
	}
	const int64_t now = clock_();

	if (!target.card_league.empty() && !target.card_day.empty() && now >= card_due) {
		const HttpResult result = http_(espn::day_url(target.card_league, target.card_day), &cancel_);
		auto board = result.ok() ? espn::parse_scoreboard(result.body) : std::nullopt;
		std::lock_guard lock(mutex_);
		if (target_.card_league == target.card_league && target_.card_day == target.card_day) {
			if (board) {
				snapshot_.card = std::make_shared<const Scoreboard>(std::move(*board));
				card_for_ = target.card_league + "/" + target.card_day;
				++snapshot_.revision;
			}
			card_due_ = now + (!board ? kRetrySeconds : target_.live ? kLiveSeconds : kIdleSeconds);
		}
	}
	if (!target.upcoming_league.empty() && now >= upcoming_due) {
		const HttpResult result = http_(espn::upcoming_url(target.upcoming_league), &cancel_);
		auto board = result.ok() ? espn::parse_scoreboard(result.body) : std::nullopt;
		std::lock_guard lock(mutex_);
		if (target_.upcoming_league == target.upcoming_league) {
			if (board) {
				snapshot_.upcoming = std::make_shared<const Scoreboard>(std::move(*board));
				upcoming_for_ = target.upcoming_league;
				++snapshot_.revision;
			}
			upcoming_due_ = now + (board ? kUpcomingSeconds : kRetrySeconds);
		}
	}

	std::lock_guard lock(mutex_);
	int64_t next = now + kUpcomingSeconds;
	if (!target_.card_league.empty())
		next = std::min(next, card_due_);
	if (!target_.upcoming_league.empty())
		next = std::min(next, upcoming_due_);
	return static_cast<int>(std::clamp<int64_t>(next - now, 1, kUpcomingSeconds));
}

void DetailsFeed::run()
{
	for (;;) {
		const int wait = poll_once();
		std::unique_lock lock(mutex_);
		wake_.wait_for(lock, std::chrono::seconds(wait), [this] { return stop_ || wake_requested_; });
		if (stop_)
			return;
		wake_requested_ = false;
	}
}

} // namespace mscore
