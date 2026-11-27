// Pure core: no OBS, no Qt.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mscore {

// One fighter of a bout. "home" is the red corner (listed first), "away" the blue one.
struct Team {
	std::string id;
	std::string name;         // "Israel Adesanya"
	std::string short_name;   // "I. Adesanya"
	std::string abbreviation; // "Adesanya": the last name, for tight spots
	std::string logo_url;     // the fighter's photo (ESPN has one for most)
	std::string flag_url;     // their country's flag
	std::string country;      // "Nigeria"
	std::optional<uint32_t> color; // the corner: red or blue
	std::optional<uint32_t> alternate_color;
	std::optional<int> score;      // unused in fights
	std::vector<int> linescores;   // unused in fights
	std::string record;            // "24-6-0"
	bool winner = false;
};

// How a fight ended, as ESPN states it.
enum class Method { None, KoTko, Submission, Decision, Unknown };

enum class MatchState {
	Scheduled, // not started yet
	Live,      // in play
	HalfTime,  // between rounds
	Interrupted, // in play but stopped: suspended, delayed or abandoned while ESPN still has it on
	Finished,
	Postponed, // postponed, suspended, cancelled or abandoned
};

struct GoalInfo {
	std::string team_id;
	std::string minute; // "67'", "90'+3'"
	std::string scorer;
	std::string scorer_photo_url; // ESPN has a headshot for some players only
	bool own_goal = false;
	bool penalty = false;
};

struct Match {
	std::string id;
	std::string league_id; // ESPN's numeric league id, from the event uid; empty when unknown
	std::string competition; // the event's name: "UFC 334: Gane vs. Hokit"
	int64_t start_utc = 0; // seconds since the Unix epoch
	Team home;
	Team away;
	MatchState state = MatchState::Scheduled;
	std::string clock;  // the time in the round: "3:14"; when over, when it ended
	int period = 0;     // the round, 0 before the fight
	// Fight data.
	std::string event_id;
	std::string weight_class;  // "Light Heavyweight", "W Strawweight"
	int scheduled_rounds = 3;
	int card_order = 0;        // the fight's place on the card: the main event has the highest
	Method method = Method::None;
	std::vector<std::string> moments; // ESPN's fight log, oldest first: "Round Start", "Knockdown"...
	std::string detail; // the feed's short status: "FT", "HT", "Postponed", ...
	std::vector<GoalInfo> goals;

	bool started() const { return in_progress() || state == MatchState::Finished; }
	// On air: playing, at a break, or stopped for a while. Every list of live matches
	// uses this, so none of these drops out while the broadcast goes on.
	bool in_progress() const
	{
		return state == MatchState::Live || state == MatchState::HalfTime || state == MatchState::Interrupted;
	}
};

// One league scoreboard as the feed returns it.
struct Scoreboard {
	std::string league_name;
	std::string league_logo_url;
	std::vector<Match> matches;
};

} // namespace mscore
