// Pure core: no OBS, no Qt. Replays of a fight: which moments of its log the dock lists,
// how its buttons move between them, the fight as it stood at one moment, and the cursor
// every source reads.
//
// The data provider's fight log carries only the kind of each moment ("Knockdown",
// "Takedown"...), oldest first, with no clock: a moment is known by its place in the log
// (its index in Match::moments) and by the round it fell in.
#pragma once

#include "core/match.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace mscore {

enum class ReplayFilter { All, Knockdowns, Takedowns, Submissions };

// The families the dock tells apart.
enum class MomentFamily {
	Knockdown,  // "Knockdown"
	Takedown,   // "Takedown", "Takedown Attempt", "Reversal"
	Submission, // "Submission Attempt"
	Round,      // "Round Start", "Round End", "Round Unpause"
	Pause,      // "Round Pause", "Pause Reason ..."
	Result,     // "Fight Over", "Unofficial Winner ..."
	Other,      // the walkout, the staredown, "Results" and anything new: never replayed
};

MomentFamily moment_family(const std::string &moment);

// Moments worth replaying: every knockdown, takedown, submission attempt, round start
// and end, pause and the finish ("All"), or one family of them.
bool replayable(const std::string &moment, ReplayFilter filter);

// The indices of the moments that pass `filter`, oldest first.
std::vector<int> replay_list(const std::vector<std::string> &moments, ReplayFilter filter);

enum class ReplayStep { First, Previous, Repeat, Next, Live };

// Where a button takes the cursor. `current` is the moment on replay, or -1 while live.
// Returns the moment to replay, or -1 for live: "Previous" from live goes to the latest
// moment, "Next" after the last one returns to live, and "Previous" on the first one
// stays there. With nothing to replay every step stays live.
int replay_step(const std::vector<std::string> &moments, ReplayFilter filter, int current, ReplayStep step);

// The round the moment `index` fell in: the round starts before it (at least 1).
int round_of(const std::vector<std::string> &moments, int index);

// The fight as it stood right after the moment `index`: its log up to that moment, the
// round it fell in, between rounds after a "Round End", and no winner until the finish.
// With an index outside the log: the fight as it is.
Match fight_until(const Match &fight, int index);

// Spots a new knockdown or submission attempt while the fight is on, so the dock can
// replay it. The first call for a fight only learns the moments it already has.
class KeyMomentWatch {
public:
	// The index of the newest knockdown or submission attempt that was not there on the
	// previous call, if any.
	std::optional<int> update(const std::string &fight_id, const std::vector<std::string> &moments);

private:
	std::string fight_;
	size_t seen_ = 0;
	bool primed_ = false;
};

// What the dock is replaying, read by every source. Thread-safe.
struct ReplayCursor {
	std::string fight_id;  // the fight being replayed
	int moment = -1;       // the moment on replay, -1: live
	uint64_t revision = 0; // changes with every button press, even on the same moment
	bool badge = true;     // sources mark the replay ("REPETICIÓN · R2")

	bool replaying(const std::string &fight) const { return moment >= 0 && !fight.empty() && fight == fight_id; }
};

class ReplayChannel {
public:
	ReplayCursor get() const;
	// Replays `moment` of `fight_id` (-1: back to live). Bumps the revision.
	void show(const std::string &fight_id, int moment);
	// Leaves the revision alone: a replay in progress carries on.
	void set_badge(bool badge);

private:
	mutable std::mutex mutex_;
	ReplayCursor cursor_;
};

// The one the dock drives and the sources read.
ReplayChannel &replay_channel();

} // namespace mscore
