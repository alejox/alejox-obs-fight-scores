#include "core/replay.hpp"

#include <algorithm>

namespace mscore {

namespace {

bool starts_with(const std::string &text, const char *prefix)
{
	return text.rfind(prefix, 0) == 0;
}

bool is_round_marker(const std::string &moment)
{
	return moment == "Round Start" || moment == "Round End" || moment == "Round Unpause";
}

} // namespace

MomentFamily moment_family(const std::string &moment)
{
	if (moment == "Knockdown")
		return MomentFamily::Knockdown;
	if (moment == "Takedown" || moment == "Takedown Attempt" || moment == "Reversal")
		return MomentFamily::Takedown;
	if (moment == "Submission Attempt")
		return MomentFamily::Submission;
	if (is_round_marker(moment))
		return MomentFamily::Round;
	if (moment == "Round Pause" || starts_with(moment, "Pause Reason"))
		return MomentFamily::Pause;
	if (moment == "Fight Over" || starts_with(moment, "Unofficial Winner"))
		return MomentFamily::Result;
	return MomentFamily::Other;
}

bool replayable(const std::string &moment, ReplayFilter filter)
{
	const MomentFamily family = moment_family(moment);
	switch (filter) {
	case ReplayFilter::All:
		return family != MomentFamily::Other;
	case ReplayFilter::Knockdowns:
		return family == MomentFamily::Knockdown;
	case ReplayFilter::Takedowns:
		return family == MomentFamily::Takedown;
	case ReplayFilter::Submissions:
		return family == MomentFamily::Submission;
	}
	return false;
}

std::vector<int> replay_list(const std::vector<std::string> &moments, ReplayFilter filter)
{
	std::vector<int> list;
	for (size_t i = 0; i < moments.size(); ++i) {
		if (replayable(moments[i], filter))
			list.push_back(static_cast<int>(i));
	}
	return list;
}

int replay_step(const std::vector<std::string> &moments, ReplayFilter filter, int current, ReplayStep step)
{
	const std::vector<int> list = replay_list(moments, filter);
	if (step == ReplayStep::Live || list.empty())
		return -1;
	// A moment the log no longer has (a correction) counts as live.
	const bool on = current >= 0 && current < static_cast<int>(moments.size());
	switch (step) {
	case ReplayStep::First:
		return list.front();
	case ReplayStep::Repeat:
		return on ? current : list.back();
	case ReplayStep::Previous: {
		if (!on)
			return list.back();
		// The log is in fight order, so indices order the moments, also one the filter hides.
		int previous = -1;
		for (const int index : list) {
			if (index < current)
				previous = index;
		}
		return previous >= 0 ? previous : current;
	}
	case ReplayStep::Next:
		if (!on)
			return -1;
		for (const int index : list) {
			if (index > current)
				return index;
		}
		return -1;
	case ReplayStep::Live:
		break;
	}
	return -1;
}

int round_of(const std::vector<std::string> &moments, int index)
{
	int round = 0;
	const int end = std::min(index, static_cast<int>(moments.size()) - 1);
	for (int i = 0; i <= end; ++i) {
		if (moments[static_cast<size_t>(i)] == "Round Start")
			++round;
	}
	return std::max(round, 1);
}

Match fight_until(const Match &fight, int index)
{
	if (index < 0 || index >= static_cast<int>(fight.moments.size()))
		return fight;
	Match cut = fight;
	cut.moments.resize(static_cast<size_t>(index) + 1);
	bool winner_known = false, over = false;
	for (const std::string &moment : cut.moments) {
		winner_known = winner_known || starts_with(moment, "Unofficial Winner");
		over = over || moment == "Fight Over";
	}
	// Once the winner is announced the fight stands as it ended.
	if (winner_known)
		return cut;
	cut.period = round_of(cut.moments, index);
	cut.clock.clear();
	cut.detail.clear();
	cut.method = Method::None;
	cut.home.winner = cut.away.winner = false;
	if (over) {
		cut.state = MatchState::Finished;
		cut.method = Method::Unknown;
		return cut;
	}
	// Between rounds when the last round marker so far is the end of one.
	cut.state = MatchState::Live;
	for (auto it = cut.moments.rbegin(); it != cut.moments.rend(); ++it) {
		if (is_round_marker(*it)) {
			if (*it == "Round End")
				cut.state = MatchState::HalfTime;
			break;
		}
	}
	return cut;
}

std::optional<int> KeyMomentWatch::update(const std::string &fight_id, const std::vector<std::string> &moments)
{
	if (fight_id != fight_ || !primed_) {
		fight_ = fight_id;
		primed_ = !fight_id.empty();
		seen_ = moments.size();
		return std::nullopt;
	}
	// A log that got shorter is a correction, not a new moment.
	if (moments.size() <= seen_) {
		seen_ = moments.size();
		return std::nullopt;
	}
	std::optional<int> newest;
	for (size_t i = seen_; i < moments.size(); ++i) {
		const MomentFamily family = moment_family(moments[i]);
		if (family == MomentFamily::Knockdown || family == MomentFamily::Submission)
			newest = static_cast<int>(i);
	}
	seen_ = moments.size();
	return newest;
}

ReplayCursor ReplayChannel::get() const
{
	std::lock_guard lock(mutex_);
	return cursor_;
}

void ReplayChannel::show(const std::string &fight_id, int moment)
{
	std::lock_guard lock(mutex_);
	cursor_.fight_id = fight_id;
	cursor_.moment = moment;
	++cursor_.revision;
}

void ReplayChannel::set_badge(bool badge)
{
	std::lock_guard lock(mutex_);
	cursor_.badge = badge;
}

ReplayChannel &replay_channel()
{
	static ReplayChannel channel;
	return channel;
}

} // namespace mscore
