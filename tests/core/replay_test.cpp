#include "core/replay.hpp"

#include "test_harness.hpp"

#include <string>
#include <vector>

using namespace mscore;

namespace {

// A three-round decision as the data provider logs it, oldest first.
const std::vector<std::string> kLog = {
	"Walkout",            // 0
	"Staredown",          // 1
	"Round Start",        // 2  R1
	"Takedown Attempt",   // 3
	"Takedown",           // 4
	"Round End",          // 5
	"Round Start",        // 6  R2
	"Knockdown",          // 7
	"Submission Attempt", // 8
	"Round End",          // 9
	"Round Start",        // 10 R3
	"Fight Over",         // 11
	"Results",            // 12
	"Unofficial Winner Decision", // 13
};

Match finished_fight()
{
	Match fight;
	fight.id = "f1";
	fight.state = MatchState::Finished;
	fight.period = 3;
	fight.clock = "5:00";
	fight.method = Method::Decision;
	fight.home.winner = true;
	fight.moments = kLog;
	return fight;
}

} // namespace

TEST_CASE(families_and_filters)
{
	CHECK(moment_family("Knockdown") == MomentFamily::Knockdown);
	CHECK(moment_family("Reversal") == MomentFamily::Takedown);
	CHECK(moment_family("Pause Reason Eye Poke") == MomentFamily::Pause);
	CHECK(moment_family("Unofficial Winner Kotko") == MomentFamily::Result);
	CHECK(moment_family("Walkout") == MomentFamily::Other);
	CHECK(!replayable("Results", ReplayFilter::All));
	CHECK(replayable("Round Start", ReplayFilter::All));
	CHECK(!replayable("Round Start", ReplayFilter::Knockdowns));
	CHECK(replayable("Takedown Attempt", ReplayFilter::Takedowns));
}

TEST_CASE(lists_skip_the_walkout_and_the_results)
{
	const std::vector<int> all = replay_list(kLog, ReplayFilter::All);
	CHECK_EQ(all.size(), size_t(11));
	CHECK_EQ(all.front(), 2);
	CHECK_EQ(all.back(), 13);
	CHECK(replay_list(kLog, ReplayFilter::Knockdowns) == std::vector<int>{7});
	CHECK(replay_list(kLog, ReplayFilter::Takedowns) == (std::vector<int>{3, 4}));
	CHECK(replay_list(kLog, ReplayFilter::Submissions) == std::vector<int>{8});
}

TEST_CASE(buttons_move_through_the_log)
{
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, -1, ReplayStep::First), 2);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, -1, ReplayStep::Previous), 13);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, -1, ReplayStep::Repeat), 13);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, -1, ReplayStep::Next), -1);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, 7, ReplayStep::Previous), 6);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, 7, ReplayStep::Next), 8);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, 7, ReplayStep::Repeat), 7);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, 2, ReplayStep::Previous), 2);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, 13, ReplayStep::Next), -1);
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, 7, ReplayStep::Live), -1);
}

TEST_CASE(a_filter_still_orders_a_hidden_moment)
{
	// On the knockdown (7) with the takedowns filter: back to 4, nothing after.
	CHECK_EQ(replay_step(kLog, ReplayFilter::Takedowns, 7, ReplayStep::Previous), 4);
	CHECK_EQ(replay_step(kLog, ReplayFilter::Takedowns, 7, ReplayStep::Next), -1);
	CHECK_EQ(replay_step(kLog, ReplayFilter::Takedowns, 3, ReplayStep::Next), 4);
}

TEST_CASE(nothing_to_replay_stays_live)
{
	const std::vector<std::string> pre = {"Walkout", "Staredown"};
	CHECK_EQ(replay_step(pre, ReplayFilter::All, -1, ReplayStep::Previous), -1);
	CHECK_EQ(replay_step({}, ReplayFilter::All, -1, ReplayStep::First), -1);
	// A moment the log lost counts as live.
	CHECK_EQ(replay_step(kLog, ReplayFilter::All, 40, ReplayStep::Previous), 13);
}

TEST_CASE(rounds_by_their_starts)
{
	CHECK_EQ(round_of(kLog, 0), 1);
	CHECK_EQ(round_of(kLog, 4), 1);
	CHECK_EQ(round_of(kLog, 5), 1);
	CHECK_EQ(round_of(kLog, 7), 2);
	CHECK_EQ(round_of(kLog, 11), 3);
}

TEST_CASE(the_fight_as_it_stood)
{
	const Match fight = finished_fight();
	const Match knockdown = fight_until(fight, 7);
	CHECK_EQ(knockdown.moments.size(), size_t(8));
	CHECK(knockdown.state == MatchState::Live);
	CHECK_EQ(knockdown.period, 2);
	CHECK(knockdown.clock.empty());
	CHECK(!knockdown.home.winner);
	CHECK(knockdown.method == Method::None);

	const Match rest = fight_until(fight, 9);
	CHECK(rest.state == MatchState::HalfTime);
	CHECK_EQ(rest.period, 2);

	const Match over = fight_until(fight, 11);
	CHECK(over.state == MatchState::Finished);
	CHECK(!over.home.winner);

	const Match result = fight_until(fight, 13);
	CHECK(result.state == MatchState::Finished);
	CHECK(result.home.winner);
	CHECK(result.method == Method::Decision);
	CHECK_EQ(result.clock, std::string("5:00"));

	CHECK_EQ(fight_until(fight, -1).moments.size(), kLog.size());
	CHECK_EQ(fight_until(fight, 99).moments.size(), kLog.size());
}

TEST_CASE(the_watch_spots_new_knockdowns_and_submissions)
{
	KeyMomentWatch watch;
	std::vector<std::string> log(kLog.begin(), kLog.begin() + 8); // up to the knockdown
	CHECK(!watch.update("f1", log).has_value());                   // baseline
	CHECK(!watch.update("f1", log).has_value());
	log.push_back("Submission Attempt");
	const auto spotted = watch.update("f1", log);
	REQUIRE(spotted.has_value());
	CHECK_EQ(*spotted, 8);
	log.push_back("Round End");
	CHECK(!watch.update("f1", log).has_value());
	// A correction that shortens the log, then the same moments again: nothing new.
	log.resize(7);
	CHECK(!watch.update("f1", log).has_value());
	log.push_back("Takedown");
	CHECK(!watch.update("f1", log).has_value());
	log.push_back("Knockdown");
	CHECK_EQ(watch.update("f1", log).value_or(-1), 8);
	// Another fight starts from its own baseline.
	CHECK(!watch.update("f2", kLog).has_value());
}

TEST_CASE(the_channel_bumps_its_revision)
{
	ReplayChannel channel;
	CHECK(!channel.get().replaying("f1"));
	channel.show("f1", 7);
	const ReplayCursor first = channel.get();
	CHECK(first.replaying("f1"));
	CHECK(!first.replaying("f2"));
	channel.show("f1", 7);
	CHECK(channel.get().revision == first.revision + 1);
	channel.set_badge(false);
	CHECK(channel.get().revision == first.revision + 1);
	CHECK(!channel.get().badge);
	channel.show("f1", -1);
	CHECK(!channel.get().replaying("f1"));
}
