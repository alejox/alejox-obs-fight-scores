#include "feed/league_listing.hpp"

#include "core/espn.hpp"
#include "core/league_catalog.hpp"
#include "core/time_util.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace mscore {

namespace {

// Reads the day boards of `league` for `days` and appends their games to `merged`.
void read_days(const std::string &league, const std::vector<std::string> &days, const HttpGet &http,
	       CancelToken *cancel, std::optional<Scoreboard> &merged)
{
	for (const std::string &day : days) {
		if (cancel && cancel->cancelled())
			return;
		const HttpResult result = http(espn::day_url(league, day), cancel);
		if (!result.ok())
			continue;
		auto board = espn::parse_scoreboard(result.body);
		if (!board)
			continue;
		if (!merged) {
			merged = Scoreboard{};
			merged->league_name = board->league_name;
			merged->league_logo_url = board->league_logo_url;
		}
		for (Match &match : board->matches)
			merged->matches.push_back(std::move(match));
	}
}

// There is no board for every league at once: today's boards of each catalog league.
std::optional<Scoreboard> fetch_all_leagues_today(int64_t now, const HttpGet &http, CancelToken *cancel)
{
	std::optional<Scoreboard> merged;
	const std::vector<std::string> days = espn::candidate_days(now);
	for (const League &league : league_catalog()) {
		std::optional<Scoreboard> board;
		read_days(league.slug, days, http, cancel, board);
		if (!board)
			continue;
		if (!merged) {
			merged = Scoreboard{};
			merged->league_name = "All";
		}
		for (Match &match : board->matches) {
			if (match.league_id.empty())
				match.league_id = league.espn_id;
			merged->matches.push_back(std::move(match));
		}
	}
	return merged;
}

// College leagues play thousands of games a month: two days back to a week ahead.
std::optional<Scoreboard> fetch_days_around(const std::string &league, int64_t now, const HttpGet &http,
					    CancelToken *cancel)
{
	std::vector<std::string> days;
	for (int offset = -2; offset <= 7; ++offset)
		days.push_back(yyyymmdd(utc_date(now - 5 * 3600 + int64_t(offset) * 86400)));
	std::optional<Scoreboard> merged;
	read_days(league, days, http, cancel, merged);
	return merged;
}

} // namespace

std::optional<Scoreboard> fetch_league_matches(const std::string &league, int64_t now, const HttpGet &http,
					       CancelToken *cancel)
{
	if (league == kAllLeagues)
		return fetch_all_leagues_today(now, http, cancel);
	if (const League *entry = find_league(league); entry && entry->daily)
		return fetch_days_around(league, now, http, cancel);

	const CivilDate today = utc_date(now);
	std::vector<std::pair<int, int>> months;
	auto add_month = [&months](int year, int month) {
		if (month < 1) {
			month += 12;
			--year;
		} else if (month > 12) {
			month -= 12;
			++year;
		}
		months.emplace_back(year, month);
	};
	if (today.day <= 3)
		add_month(today.year, today.month - 1);
	add_month(today.year, today.month);
	if (today.day >= 20)
		add_month(today.year, today.month + 1);

	std::optional<Scoreboard> merged;
	for (const auto &[year, month] : months) {
		if (cancel && cancel->cancelled())
			return std::nullopt;
		const HttpResult result = http(espn::month_url(league, year, month), cancel);
		if (!result.ok())
			continue;
		auto board = espn::parse_scoreboard(result.body);
		if (!board)
			continue;
		if (!merged) {
			merged = std::move(board);
			continue;
		}
		if (merged->league_name.empty())
			merged->league_name = board->league_name;
		if (merged->league_logo_url.empty())
			merged->league_logo_url = board->league_logo_url;
		for (Match &match : board->matches)
			merged->matches.push_back(std::move(match));
	}
	// The next event can be weeks away: its own board (no date) always has it.
	if (cancel && cancel->cancelled())
		return merged;
	const HttpResult next = http(espn::upcoming_url(league), cancel);
	if (next.ok()) {
		if (auto board = espn::parse_scoreboard(next.body)) {
			if (!merged)
				merged = std::move(board);
			else {
				for (Match &match : board->matches) {
					const bool known = std::any_of(merged->matches.begin(), merged->matches.end(),
								       [&match](const Match &m) { return m.id == match.id; });
					if (!known)
						merged->matches.push_back(std::move(match));
				}
			}
		}
	}
	return merged;
}

} // namespace mscore
