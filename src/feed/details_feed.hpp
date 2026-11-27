// Feed adapter: plain C++ and one worker thread. Keeps a fight card and the
// organization's next event fresh for the panel sources.
#pragma once

#include "core/cancel_token.hpp"
#include "core/http_types.hpp"
#include "core/match.hpp"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace mscore {

struct DetailsTarget {
	std::string card_league;   // empty: no card
	std::string card_day;      // YYYYMMDD (US Eastern) of the event
	bool live = false;         // a fight of the card is on: refresh often
	std::string upcoming_league; // empty: no next event

	bool operator==(const DetailsTarget &o) const
	{
		return card_league == o.card_league && card_day == o.card_day && live == o.live &&
		       upcoming_league == o.upcoming_league;
	}
};

class DetailsFeed {
public:
	using Clock = std::function<int64_t()>; // seconds

	DetailsFeed(HttpGet http, Clock clock, bool start_thread = true);
	~DetailsFeed();

	DetailsFeed(const DetailsFeed &) = delete;
	DetailsFeed &operator=(const DetailsFeed &) = delete;

	void set_target(const DetailsTarget &target);

	struct Snapshot {
		std::shared_ptr<const Scoreboard> card;     // every fight of the event's day
		std::shared_ptr<const Scoreboard> upcoming; // the next event's board
		uint64_t revision = 0;
	};
	Snapshot snapshot() const;

	// One cycle (tests): reads what is due, returns the seconds until the next.
	int poll_once();

	static constexpr int kLiveSeconds = 20;
	static constexpr int kIdleSeconds = 300;
	static constexpr int kRetrySeconds = 30;
	static constexpr int kUpcomingSeconds = 900;

private:
	void run();

	const HttpGet http_;
	const Clock clock_;

	mutable std::mutex mutex_;
	DetailsTarget target_;
	Snapshot snapshot_;
	int64_t card_due_ = 0, upcoming_due_ = 0;
	std::string card_for_, upcoming_for_;

	std::condition_variable wake_;
	bool stop_ = false;
	bool wake_requested_ = false;
	CancelToken cancel_;
	std::thread worker_;
};

} // namespace mscore
