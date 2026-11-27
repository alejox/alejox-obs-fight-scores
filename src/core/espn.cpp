#include "core/espn.hpp"

#include "core/league_catalog.hpp"
#include "core/time_util.hpp"

#include <json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace mscore::espn {
namespace {

using nlohmann::json;

std::string str(const json &object, const char *key)
{
	if (!object.is_object())
		return {};
	const auto it = object.find(key);
	if (it == object.end() || !it->is_string())
		return {};
	return it->get<std::string>();
}

const json &child(const json &object, const char *key)
{
	static const json empty;
	if (!object.is_object())
		return empty;
	const auto it = object.find(key);
	return it == object.end() ? empty : *it;
}




// The board is dark, so prefer the logo variant ESPN makes for dark backgrounds.
std::string league_logo(const json &logos)
{
	if (!logos.is_array() || logos.empty())
		return {};
	for (const json &logo : logos) {
		const json &rel = child(logo, "rel");
		if (rel.is_array() && std::find(rel.begin(), rel.end(), json("dark")) != rel.end())
			return https_url(str(logo, "href"));
	}
	return https_url(str(logos.front(), "href"));
}

// The last name for tight spots: "Israel Adesanya" -> "Adesanya", "Dom Mar Fan" -> "Mar Fan".
// The UI upper-cases it (Qt handles accents: "PROCHÁZKA").
std::string last_name(const std::string &full, const std::string &short_name)
{
	// "I. Adesanya": what follows the initial is the family name ESPN uses.
	const size_t dot = short_name.find(". ");
	std::string last = dot != std::string::npos ? short_name.substr(dot + 2) : full;
	if (dot == std::string::npos) {
		const size_t space = full.rfind(' ');
		if (space != std::string::npos)
			last = full.substr(space + 1);
	}
	return last;
}

Team parse_fighter(const json &competitor, bool red)
{
	const json &athlete = child(competitor, "athlete");
	Team out;
	out.id = str(competitor, "id");
	out.name = str(athlete, "displayName");
	if (out.name.empty())
		out.name = str(athlete, "fullName");
	out.short_name = str(athlete, "shortName");
	if (out.short_name.empty())
		out.short_name = out.name;
	out.abbreviation = last_name(out.name, out.short_name);
	// ESPN keeps fighter photos at a fixed address; some fighters have none.
	if (!out.id.empty())
		out.logo_url = "https://a.espncdn.com/i/headshots/mma/players/full/" + out.id + ".png";
	const json &flag = child(athlete, "flag");
	out.flag_url = https_url(str(flag, "href"));
	out.country = str(flag, "alt");
	out.color = red ? 0xD7263Du : 0x1E5AA8u;
	const json &records = child(competitor, "records");
	if (records.is_array()) {
		for (const json &record : records) {
			if (str(record, "type") == "total" || str(record, "name") == "overall") {
				out.record = str(record, "summary");
				break;
			}
		}
	}
	const json &winner = child(competitor, "winner");
	out.winner = winner.is_boolean() && winner.get<bool>();
	return out;
}

MatchState parse_state(const json &status_type)
{
	const std::string state = str(status_type, "state");
	const std::string name = str(status_type, "name");
	const bool break_status = name == "STATUS_HALFTIME" || name == "STATUS_END_PERIOD" ||
				  name == "STATUS_END_OF_REGULATION";
	const bool stopped_status = name == "STATUS_SUSPENDED" || name == "STATUS_DELAYED" ||
				    name == "STATUS_ABANDONED" || name == "STATUS_RAIN_DELAY";
	// "in" is ESPN's own word for a match on air: whatever the status name says, it
	// counts as live (a break, a stoppage, extra time, penalties...).
	if (state == "in") {
		if (break_status)
			return MatchState::HalfTime;
		if (stopped_status)
			return MatchState::Interrupted;
		return MatchState::Live;
	}
	// A break status without a state (older answers) is still a break.
	if (break_status && state.empty())
		return MatchState::HalfTime;
	if (state == "pre") {
		if (name == "STATUS_POSTPONED" || name == "STATUS_CANCELED" || name == "STATUS_FORFEIT")
			return MatchState::Postponed;
		return MatchState::Scheduled; // a delayed kick-off is still upcoming
	}
	if (name == "STATUS_POSTPONED" || name == "STATUS_CANCELED" || name == "STATUS_SUSPENDED" ||
	    name == "STATUS_ABANDONED" || name == "STATUS_DELAYED" || name == "STATUS_FORFEIT")
		return MatchState::Postponed;
	if (state == "post")
		return MatchState::Finished;
	return MatchState::Scheduled;
}


// "s:600~l:740~e:401882814" -> "740"
std::string league_id_from_uid(const std::string &uid)
{
	const size_t start = uid.find("~l:");
	if (start == std::string::npos)
		return {};
	const size_t end = uid.find('~', start + 3);
	return uid.substr(start + 3, end == std::string::npos ? std::string::npos : end - start - 3);
}

// "Unofficial Winner Kotko" / "... Submission" / "... Decision" in the fight log.
Method method_of(const std::vector<std::string> &moments)
{
	for (const std::string &moment : moments) {
		if (moment.find("Winner") == std::string::npos)
			continue;
		if (moment.find("Kotko") != std::string::npos || moment.find("KO") != std::string::npos)
			return Method::KoTko;
		if (moment.find("Submission") != std::string::npos)
			return Method::Submission;
		if (moment.find("Decision") != std::string::npos)
			return Method::Decision;
		return Method::Unknown;
	}
	return Method::None;
}

// Every fight of an event, in card order (ESPN lists the main event last).
void parse_fights(const json &event, std::vector<Match> &out)
{
	const json &competitions = child(event, "competitions");
	if (!competitions.is_array())
		return;
	const std::string event_id = str(event, "id");
	const std::string event_name = str(event, "name");
	int order = 0;
	for (const json &competition : competitions) {
		const json &competitors = child(competition, "competitors");
		if (!competitors.is_array() || competitors.size() < 2)
			continue;
		Match fight;
		fight.id = str(competition, "id");
		// A card with a single bout may leave the bout without its own id.
		if (fight.id.empty() && competitions.size() == 1)
			fight.id = event_id;
		if (fight.id.empty())
			continue;
		fight.event_id = event_id;
		fight.competition = event_name;
		fight.card_order = order++;
		std::string uid = str(competition, "uid");
		if (uid.empty())
			uid = str(event, "uid");
		fight.league_id = league_id_from_uid(uid);
		std::string date = str(competition, "date");
		if (date.empty())
			date = str(event, "date");
		fight.start_utc = parse_iso_utc(date).value_or(0);
		// Red corner first: ESPN's "order" 1.
		const json *red = &competitors[0];
		const json *blue = &competitors[1];
		const json &first_order = child(competitors[0], "order");
		if (first_order.is_number() && first_order.get<double>() == 2) {
			red = &competitors[1];
			blue = &competitors[0];
		}
		fight.home = parse_fighter(*red, true);
		fight.away = parse_fighter(*blue, false);
		fight.weight_class = str(child(competition, "type"), "abbreviation");
		const json &periods = child(child(child(competition, "format"), "regulation"), "periods");
		if (periods.is_number() && periods.get<double>() > 0)
			fight.scheduled_rounds = static_cast<int>(periods.get<double>());
		const json &status = child(competition, "status").is_object() ? child(competition, "status") : child(event, "status");
		const json &type = child(status, "type");
		fight.state = parse_state(type);
		fight.detail = str(type, "shortDetail");
		fight.clock = str(status, "displayClock");
		if (fight.clock == "-")
			fight.clock.clear();
		if (const json &period = child(status, "period"); period.is_number())
			fight.period = static_cast<int>(period.get<double>());
		// The fight log comes newest first.
		const json &details = child(competition, "details");
		if (details.is_array()) {
			for (auto it = details.rbegin(); it != details.rend(); ++it) {
				const std::string what = str(child(*it, "type"), "text");
				if (!what.empty())
					fight.moments.push_back(what);
			}
		}
		if (fight.state == MatchState::Finished) {
			fight.method = method_of(fight.moments);
			if (fight.method == Method::None)
				fight.method = Method::Unknown;
		}
		out.push_back(std::move(fight));
	}
}

} // namespace

namespace {
std::string league_query(const std::string &league)
{
	const League *entry = find_league(league);
	return entry ? entry->query : "";
}
} // namespace

std::string month_url(const std::string &league, int year, int month)
{
	return std::string(kApiBase) + league + "/scoreboard?dates=" + yyyymm(year, month) + "&limit=1000" +
	       league_query(league);
}

std::string upcoming_url(const std::string &league)
{
	return std::string(kApiBase) + league + "/scoreboard";
}

std::string day_url(const std::string &league, const std::string &day)
{
	return std::string(kApiBase) + league + "/scoreboard?dates=" + day + "&limit=1000" + league_query(league);
}

std::vector<std::string> candidate_days(int64_t start_utc)
{
	std::vector<std::string> days;
	for (const int64_t offset : {-5 * 3600, -4 * 3600, 0}) {
		const std::string day = yyyymmdd(utc_date(start_utc + offset));
		if (std::find(days.begin(), days.end(), day) == days.end())
			days.push_back(day);
	}
	return days;
}

std::optional<Scoreboard> parse_scoreboard(const std::string &body)
{
	const json root = json::parse(body, nullptr, false);
	if (root.is_discarded() || !root.is_object())
		return std::nullopt;
	const json &events = child(root, "events");
	if (!events.is_array())
		return std::nullopt;

	Scoreboard board;
	const json &leagues = child(root, "leagues");
	if (leagues.is_array() && !leagues.empty()) {
		const json &league = leagues.front();
		board.league_name = str(league, "name");
		board.league_logo_url = league_logo(child(league, "logos"));
	}
	for (const json &event : events)
		parse_fights(event, board.matches);
	return board;
}

std::string https_url(const std::string &url)
{
	if (url.rfind("http://", 0) == 0)
		return "https://" + url.substr(7);
	return url;
}

} // namespace mscore::espn
