#include "core/match_selection.hpp"

#include "match_builders.hpp"
#include "test_harness.hpp"

using namespace mscore;
using test_harness::make_match;

namespace {

constexpr int64_t kNow = 1794142800; // 2026-11-08T13:00Z
constexpr int64_t kHour = 3600;
constexpr int64_t kDay = 86400;

} // namespace

TEST_CASE(lists_live_then_upcoming_and_drops_finished)
{
	const std::vector<Match> all = {
		make_match("old", kNow - 5 * kDay, MatchState::Finished, 1, 0),
		make_match("next2", kNow + 2 * kDay, MatchState::Scheduled),
		make_match("done", kNow - 20 * kHour, MatchState::Finished, 2, 2),
		make_match("live", kNow - kHour, MatchState::Live, 1, 0),
		make_match("next1", kNow + 3 * kHour, MatchState::Scheduled),
		make_match("far", kNow + 30 * kDay, MatchState::Scheduled),
		make_match("live", kNow - kHour, MatchState::Live, 1, 0), // duplicate from a second month
		make_match("ht", kNow - 2 * kHour, MatchState::HalfTime, 0, 0),
		make_match("postponed", kNow - 3 * kHour, MatchState::Postponed),
		make_match("stale", kNow - 10 * kHour, MatchState::Scheduled), // never started: dropped
	};
	const auto listed = listable_matches(all, kNow);
	REQUIRE(listed.size() == 5u);
	CHECK_EQ(listed[0].id, std::string("ht"));
	CHECK_EQ(listed[1].id, std::string("live"));
	CHECK_EQ(listed[2].id, std::string("next1"));
	CHECK_EQ(listed[3].id, std::string("next2"));
	CHECK_EQ(listed[4].id, std::string("far")); // fewer than ten upcoming: kept past the window
}

TEST_CASE(live_only_keeps_just_the_matches_in_play)
{
	const std::vector<Match> all = {
		make_match("next", kNow + kHour, MatchState::Scheduled),
		make_match("live", kNow - kHour, MatchState::Live, 1, 0),
		make_match("done", kNow - 2 * kHour, MatchState::Finished, 1, 1),
		make_match("ht", kNow - kHour, MatchState::HalfTime, 0, 0),
		make_match("stopped", kNow - 30 * 60, MatchState::Interrupted, 2, 2),
	};
	const auto listed = listable_matches(all, kNow, true);
	REQUIRE(listed.size() == 3u);
	CHECK_EQ(listed[0].id, std::string("live"));
	CHECK_EQ(listed[1].id, std::string("ht"));
	CHECK_EQ(listed[2].id, std::string("stopped"));
	// A stopped match is the live one for Automatic too.
	CHECK_EQ(automatic_match({make_match("next", kNow + kHour, MatchState::Scheduled),
				  make_match("stopped", kNow - kHour, MatchState::Interrupted, 0, 0)},
				 kNow)
			 ->id,
		 std::string("stopped"));
	CHECK_EQ(poll_interval_seconds(make_match("s", kNow, MatchState::Interrupted), kNow), 15);
	CHECK(listable_matches({make_match("done", kNow, MatchState::Finished)}, kNow, true).empty());
}

TEST_CASE(the_window_applies_once_there_are_enough_upcoming_matches)
{
	std::vector<Match> all;
	for (int i = 0; i < 12; ++i)
		all.push_back(make_match("far" + std::to_string(i), kNow + (20 + i) * kDay, MatchState::Scheduled));
	all.push_back(make_match("soon", kNow + kDay, MatchState::Scheduled));
	const auto listed = listable_matches(all, kNow);
	REQUIRE(listed.size() == 10u);
	CHECK_EQ(listed[0].id, std::string("soon"));
	CHECK_EQ(listed[9].id, std::string("far8"));
}

TEST_CASE(automatic_prefers_a_live_match)
{
	const std::vector<Match> all = {
		make_match("next", kNow + kHour, MatchState::Scheduled),
		make_match("live", kNow - kHour, MatchState::Live, 0, 0),
		make_match("just", kNow - 2 * kHour, MatchState::Finished, 1, 1),
	};
	CHECK_EQ(automatic_match(all, kNow)->id, std::string("live"));
}

TEST_CASE(automatic_keeps_a_fresh_result_before_the_next_match)
{
	const std::vector<Match> all = {
		make_match("next", kNow + kHour, MatchState::Scheduled),
		make_match("just", kNow - 2 * kHour, MatchState::Finished, 1, 1),
	};
	CHECK_EQ(automatic_match(all, kNow)->id, std::string("just"));
	// Hours later the next match takes over.
	CHECK_EQ(automatic_match(all, kNow + 3 * kHour - 1)->id, std::string("next"));
}

TEST_CASE(automatic_falls_back_to_the_last_result)
{
	const std::vector<Match> all = {
		make_match("a", kNow - 3 * kDay, MatchState::Finished, 1, 0),
		make_match("b", kNow - 2 * kDay, MatchState::Finished, 0, 3),
	};
	CHECK_EQ(automatic_match(all, kNow)->id, std::string("b"));
	CHECK(!automatic_match({}, kNow).has_value());
}

TEST_CASE(polls_faster_around_and_during_the_match)
{
	CHECK_EQ(poll_interval_seconds(make_match("l", kNow, MatchState::Live), kNow), 15);
	CHECK_EQ(poll_interval_seconds(make_match("h", kNow, MatchState::HalfTime), kNow), 15);
	CHECK_EQ(poll_interval_seconds(make_match("s", kNow + 10 * 60, MatchState::Scheduled), kNow), 20);
	CHECK_EQ(poll_interval_seconds(make_match("s", kNow - 10 * 60, MatchState::Scheduled), kNow), 20);
	CHECK_EQ(poll_interval_seconds(make_match("s", kNow + kHour, MatchState::Scheduled), kNow), 120);
	CHECK_EQ(poll_interval_seconds(make_match("s", kNow + kDay, MatchState::Scheduled), kNow), 600);
	// A bout that just ended: the next one is minutes away. An old result: rarely.
	CHECK_EQ(poll_interval_seconds(make_match("f", kNow, MatchState::Finished), kNow), 60);
	CHECK_EQ(poll_interval_seconds(make_match("f", kNow - kDay, MatchState::Finished), kNow), 600);
	CHECK(idle_poll_interval_seconds(true) < idle_poll_interval_seconds(false));
}

namespace {
Match bout(const std::string &id, int order, MatchState state, int64_t start = kNow - kHour)
{
	Match match = make_match(id, start, state);
	match.event_id = "card";
	match.card_order = order;
	return match;
}
} // namespace

TEST_CASE(on_fight_night_the_next_bout_follows_the_last)
{
	// Same start time for the whole card: the card order decides.
	const std::vector<Match> card = {
		bout("opener", 0, MatchState::Finished), bout("second", 1, MatchState::Finished),
		bout("third", 2, MatchState::Scheduled), bout("main", 3, MatchState::Scheduled),
	};
	CHECK_EQ(automatic_match(card, kNow)->id, std::string("third"));
	std::vector<Match> live = card;
	live[2].state = MatchState::Live;
	CHECK_EQ(automatic_match(live, kNow)->id, std::string("third"));
	// Main event over: its result stays up.
	std::vector<Match> done = card;
	for (Match &m : done)
		m.state = MatchState::Finished;
	CHECK_EQ(automatic_match(done, kNow)->id, std::string("main"));
	// Listed in card order.
	const auto listed = listable_matches(card, kNow);
	REQUIRE(listed.size() == 2u);
	CHECK_EQ(listed[0].id, std::string("third"));
	CHECK_EQ(listed[1].id, std::string("main"));
}

TEST_CASE(automatic_shows_the_main_event_before_the_card_starts)
{
	Match prelim = make_match("prelim", kNow + kHour, MatchState::Scheduled);
	prelim.event_id = "ufc-1";
	prelim.card_order = 1;
	Match main_event = make_match("main", kNow + kHour, MatchState::Scheduled);
	main_event.event_id = "ufc-1";
	main_event.card_order = 12;
	Match co_main = make_match("co-main", kNow + kHour, MatchState::Scheduled);
	co_main.event_id = "ufc-1";
	co_main.card_order = 11;
	CHECK_EQ(automatic_match({prelim, main_event, co_main}, kNow)->id, std::string("main"));
	// Once a fight is on, the card order rules again.
	Match live = prelim;
	live.state = MatchState::Live;
	CHECK_EQ(automatic_match({live, main_event, co_main}, kNow)->id, std::string("prelim"));
}
