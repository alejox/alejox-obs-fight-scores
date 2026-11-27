#include "core/espn.hpp"

#include "fixtures.hpp"
#include "test_harness.hpp"

#include <string>

using namespace mscore;

namespace {

// One live fight in the scoreboard shape, with the fields the parser reads.
std::string live_board(const std::string &status_name, const std::string &state)
{
	return R"({"leagues":[{"name":"Ultimate Fighting Championship","logos":[{"href":"http://a.espncdn.com/u.png"}]}],
	"events":[{"id":"7","uid":"s:3301~l:3321~e:7","name":"UFC 999: A vs. B","date":"2026-12-05T15:00Z","status":{"type":{"state":")" +
	       state + R"("}},
	"competitions":[
	  {"id":"71","uid":"s:3301~l:3321~e:7~c:71","date":"2026-12-05T15:00Z","type":{"abbreviation":"Flyweight"},"format":{"regulation":{"periods":3}},
	   "status":{"displayClock":"-","period":0,"type":{"name":"STATUS_FINAL","state":"post","shortDetail":"Final"}},
	   "competitors":[{"id":"1","order":1,"winner":true,"athlete":{"displayName":"Ann Early"}},{"id":"2","order":2,"athlete":{"displayName":"Bea Prelim"}}]},
	  {"id":"72","uid":"s:3301~l:3321~e:7~c:72","date":"2026-12-05T18:00Z","type":{"abbreviation":"Middleweight"},"format":{"regulation":{"periods":5}},
	   "status":{"displayClock":"3:14","period":2,"type":{"name":")" +
	       status_name + R"(","state":")" + state + R"(","shortDetail":"R2"}},
	   "details":[{"type":{"text":"Knockdown"}},{"type":{"text":"Round Start"}},{"type":{"text":"Round End"}},{"type":{"text":"Round Start"}}],
	   "competitors":[
	     {"id":"4421784","order":2,"athlete":{"displayName":"Shara Magomedov","shortName":"S. Magomedov","flag":{"href":"http://a.espncdn.com/rus.png","alt":"Russia"}},"records":[{"type":"total","summary":"17-1-0"}]},
	     {"id":"4285679","order":1,"athlete":{"displayName":"Israel Adesanya","shortName":"I. Adesanya","flag":{"href":"https://a.espncdn.com/ngr.png","alt":"Nigeria"}},"records":[{"type":"total","summary":"24-6-0"}]}]}]}]})";
}

} // namespace

TEST_CASE(parses_a_real_month_of_cards)
{
	const auto board = espn::parse_scoreboard(test_harness::read_fixture("ufc_month.json"));
	REQUIRE(board.has_value());
	CHECK_EQ(board->league_name, std::string("Ultimate Fighting Championship"));
	// Three events, every fight one match: 14 + 13 + 12.
	REQUIRE(board->matches.size() == 39u);
	const Match &main_event = board->matches.back();
	CHECK_EQ(main_event.id, std::string("401922277"));
	CHECK_EQ(main_event.event_id, std::string("600061665"));
	CHECK_EQ(main_event.competition, std::string("UFC Fight Night: Procházka vs. Stirling"));
	CHECK_EQ(main_event.card_order, 11);
	CHECK_EQ(main_event.weight_class, std::string("Light Heavyweight"));
	CHECK_EQ(main_event.scheduled_rounds, 5);
	CHECK(main_event.state == MatchState::Finished);
	CHECK_EQ(main_event.home.name, std::string("Jiří Procházka"));
	CHECK_EQ(main_event.away.name, std::string("Navajo Stirling"));
	CHECK(!main_event.home.winner);
	CHECK(main_event.away.winner);
	CHECK(main_event.method == Method::KoTko);
	CHECK_EQ(main_event.period, 2);
	CHECK_EQ(main_event.clock, std::string("4:58"));
	CHECK_EQ(main_event.home.record, std::string("32-7-1"));
	CHECK_EQ(main_event.home.country, std::string("Czechia"));
	CHECK_EQ(main_event.home.flag_url, std::string("https://a.espncdn.com/i/teamlogos/countries/500/cze.png"));
	CHECK_EQ(main_event.home.logo_url, std::string("https://a.espncdn.com/i/headshots/mma/players/full/3156612.png"));
	CHECK_EQ(main_event.league_id, std::string("3321"));
	CHECK_EQ(main_event.start_utc, 1795284000); // the main card, 18:00Z
	// The first fight of that card started the prelims.
	const Match &opener = board->matches[27];
	CHECK_EQ(opener.event_id, std::string("600061665"));
	CHECK_EQ(opener.card_order, 0);
	CHECK(opener.method == Method::KoTko);
	int decisions = 0, submissions = 0;
	for (const Match &fight : board->matches) {
		decisions += fight.method == Method::Decision;
		submissions += fight.method == Method::Submission;
		CHECK(!fight.moments.empty());
	}
	CHECK(decisions > 10);
	CHECK(submissions > 0);
}

TEST_CASE(reads_a_live_fight)
{
	const auto board = espn::parse_scoreboard(live_board("STATUS_IN_PROGRESS", "in"));
	REQUIRE(board && board->matches.size() == 2u);
	const Match &fight = board->matches[1];
	// Red corner first, whatever the order in the list.
	CHECK_EQ(fight.home.name, std::string("Israel Adesanya"));
	CHECK_EQ(fight.away.name, std::string("Shara Magomedov"));
	CHECK_EQ(fight.home.abbreviation, std::string("Adesanya"));
	CHECK_EQ(fight.away.flag_url, std::string("https://a.espncdn.com/rus.png")); // https
	CHECK_EQ(fight.away.record, std::string("17-1-0"));
	CHECK(fight.state == MatchState::Live);
	CHECK_EQ(fight.period, 2);
	CHECK_EQ(fight.clock, std::string("3:14"));
	CHECK(fight.method == Method::None);
	REQUIRE(fight.moments.size() == 4u);
	CHECK_EQ(fight.moments.front(), std::string("Round Start")); // oldest first
	CHECK_EQ(fight.moments.back(), std::string("Knockdown"));
	CHECK(fight.home.color.has_value() && fight.away.color.has_value());
	// The finished opener has no "--" clock.
	CHECK(board->matches[0].clock.empty());
	CHECK(board->matches[0].home.winner);
	CHECK(board->matches[0].method == Method::Unknown); // over, but no method in its log
	const auto between = espn::parse_scoreboard(live_board("STATUS_END_PERIOD", "in"));
	CHECK(between->matches[1].state == MatchState::HalfTime);
	CHECK(between->matches[1].in_progress());
}

TEST_CASE(maps_the_status_names)
{
	auto state_of = [](const char *name, const char *state) {
		return espn::parse_scoreboard(live_board(name, state))->matches.at(1).state;
	};
	CHECK(state_of("STATUS_SCHEDULED", "pre") == MatchState::Scheduled);
	CHECK(state_of("STATUS_IN_PROGRESS", "in") == MatchState::Live);
	CHECK(state_of("STATUS_FINAL", "post") == MatchState::Finished);
	CHECK(state_of("STATUS_POSTPONED", "post") == MatchState::Postponed);
	CHECK(state_of("STATUS_CANCELED", "pre") == MatchState::Postponed);
}


TEST_CASE(rejects_what_is_not_a_scoreboard)
{
	CHECK(!espn::parse_scoreboard(""));
	CHECK(!espn::parse_scoreboard("not json"));
	CHECK(!espn::parse_scoreboard(R"({"code":400,"message":"Failed to get events endpoint."})"));
	const auto empty = espn::parse_scoreboard(R"({"events":[]})");
	REQUIRE(empty.has_value());
	CHECK(empty->matches.empty());
	// Broken events are skipped, not fatal.
	const auto partial = espn::parse_scoreboard(R"({"events":[{"id":"1"},{"competitions":[]}]})");
	REQUIRE(partial.has_value());
	CHECK(partial->matches.empty());
}

TEST_CASE(builds_the_urls)
{
	CHECK_EQ(espn::month_url("ufc", 2026, 11),
		 std::string("https://site.api.espn.com/apis/site/v2/sports/mma/ufc/scoreboard?dates=202611&limit=1000"));
	CHECK_EQ(espn::upcoming_url("pfl"), std::string("https://site.api.espn.com/apis/site/v2/sports/mma/pfl/scoreboard"));
}

TEST_CASE(candidate_days_start_with_the_us_eastern_date)
{
	// 01:00 UTC on the 7th is the evening of the 6th in New York.
	const auto late = espn::candidate_days(1794142800 - 36 * 3600); // 2026-11-07T01:00Z
	REQUIRE(late.size() == 2u);
	CHECK_EQ(late[0], std::string("20261106"));
	CHECK_EQ(late[1], std::string("20261107"));
	// An afternoon kick-off has a single candidate.
	const auto afternoon = espn::candidate_days(1794142800);
	REQUIRE(afternoon.size() == 1u);
	CHECK_EQ(afternoon[0], std::string("20261108"));
}
