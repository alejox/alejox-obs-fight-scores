#include "feed/details_feed.hpp"

#include "core/espn.hpp"

#include "fake_http.hpp"
#include "fixtures.hpp"
#include "test_harness.hpp"

#include <chrono>
#include <thread>

using namespace mscore;
using test_harness::FakeHttp;

namespace {

const std::string kCard = espn::day_url("ufc", "20261121");
const std::string kNext = espn::upcoming_url("ufc");

} // namespace

TEST_CASE(reads_the_card_and_the_next_event)
{
	FakeHttp http;
	http.set(kCard, test_harness::read_fixture("ufc_month.json"));
	http.set(kNext, test_harness::read_fixture("ufc_upcoming.json"));
	int64_t now = 1000;
	DetailsFeed feed(http.get(), [&now] { return now; }, false);
	CHECK(!feed.snapshot().card);

	DetailsTarget target;
	target.card_league = "ufc";
	target.card_day = "20261121";
	target.live = true;
	target.upcoming_league = "ufc";
	feed.set_target(target);
	CHECK_EQ(feed.poll_once(), DetailsFeed::kLiveSeconds);
	const auto snap = feed.snapshot();
	REQUIRE(snap.card != nullptr);
	CHECK_EQ(snap.card->matches.size(), 39u);
	REQUIRE(snap.upcoming != nullptr);
	CHECK_EQ(snap.upcoming->matches.back().competition, std::string("UFC Fight Night: Adesanya vs Magomedov"));

	// Nothing due yet: no request; then the card again, the next event much later.
	http.clear_requests();
	now += 5;
	feed.poll_once();
	CHECK(http.requests().empty());
	now += 20;
	feed.poll_once();
	REQUIRE(http.requests().size() == 1u);
	CHECK_EQ(http.requests()[0], kCard);
}

TEST_CASE(an_idle_card_is_read_rarely_and_failures_retry)
{
	FakeHttp http;
	http.set(kCard, test_harness::read_fixture("ufc_month.json"));
	int64_t now = 0;
	DetailsFeed feed(http.get(), [&now] { return now; }, false);
	DetailsTarget target;
	target.card_league = "ufc";
	target.card_day = "20261121";
	feed.set_target(target);
	CHECK_EQ(feed.poll_once(), DetailsFeed::kIdleSeconds);

	FakeHttp broken;
	broken.fail(kCard);
	DetailsFeed failing(broken.get(), [&now] { return now; }, false);
	failing.set_target(target);
	CHECK_EQ(failing.poll_once(), DetailsFeed::kRetrySeconds);
	CHECK(failing.snapshot().card == nullptr);
}

TEST_CASE(another_card_drops_the_old_one)
{
	FakeHttp http;
	http.set(kCard, test_harness::read_fixture("ufc_month.json"));
	int64_t now = 0;
	DetailsFeed feed(http.get(), [&now] { return now; }, false);
	DetailsTarget target;
	target.card_league = "ufc";
	target.card_day = "20261121";
	feed.set_target(target);
	feed.poll_once();
	REQUIRE(feed.snapshot().card != nullptr);
	target.card_day = "20261205";
	feed.set_target(target);
	CHECK(feed.snapshot().card == nullptr);
}

TEST_CASE(the_worker_thread_starts_and_stops)
{
	FakeHttp http;
	http.set(kNext, test_harness::read_fixture("ufc_upcoming.json"));
	DetailsFeed feed(http.get(), [] { return int64_t(0); });
	DetailsTarget target;
	target.upcoming_league = "ufc";
	feed.set_target(target);
	for (int i = 0; i < 300 && !feed.snapshot().upcoming; ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	CHECK(feed.snapshot().upcoming != nullptr);
}
