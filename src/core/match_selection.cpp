#include "core/match_selection.hpp"

#include <algorithm>
#include <unordered_set>

namespace mscore {
namespace {

// A match that kicked off less than this long ago and is over stays on screen.
constexpr int64_t kKeepFinishedSeconds = 4 * 3600;
// The match list always offers at least this many upcoming matches.
constexpr size_t kMinUpcoming = 10;

} // namespace

std::vector<Match> listable_matches(const std::vector<Match> &all, int64_t now, bool live_only, int ahead_days)
{
	std::vector<Match> live, upcoming;
	std::unordered_set<std::string> seen;
	const int64_t ahead_limit = now + static_cast<int64_t>(ahead_days) * 86400;
	// A fight whose listed start passed is still waiting its turn on the card.
	const int64_t late_limit = now - 8 * 3600;

	for (const Match &match : all) {
		if (!seen.insert(match.id).second)
			continue;
		if (match.in_progress())
			live.push_back(match);
		else if (live_only || match.state == MatchState::Finished)
			continue;
		else if (match.state == MatchState::Postponed ? match.start_utc >= now : match.start_utc >= late_limit)
			upcoming.push_back(match);
	}

	// Fights of one card share a start time: the card order breaks the tie.
	const auto by_kickoff = [](const Match &a, const Match &b) {
		return a.start_utc != b.start_utc ? a.start_utc < b.start_utc : a.card_order < b.card_order;
	};
	std::stable_sort(live.begin(), live.end(), by_kickoff);
	std::stable_sort(upcoming.begin(), upcoming.end(), by_kickoff);
	// Keep the window, but never less than the next few matches: after an
	// international break the next round can be weeks away.
	size_t keep = 0;
	while (keep < upcoming.size() && (upcoming[keep].start_utc <= ahead_limit || keep < kMinUpcoming))
		++keep;
	upcoming.resize(keep);

	std::vector<Match> result = std::move(live);
	result.insert(result.end(), upcoming.begin(), upcoming.end());
	return result;
}

std::optional<Match> automatic_match(const std::vector<Match> &all, int64_t now)
{
	const auto later = [](const Match &a, const Match &b) {
		return a.start_utc != b.start_utc ? a.start_utc > b.start_utc : a.card_order > b.card_order;
	};
	const Match *live = nullptr;
	const Match *next = nullptr;
	const Match *last = nullptr;
	const Match *just_finished = nullptr;
	for (const Match &match : all) {
		if (match.in_progress()) {
			if (!live || later(*live, match))
				live = &match;
		} else if (match.state == MatchState::Finished) {
			if (!last || later(match, *last))
				last = &match;
			if (match.start_utc >= now - kKeepFinishedSeconds && (!just_finished || later(match, *just_finished)))
				just_finished = &match;
		} else if (match.state == MatchState::Scheduled) {
			// A fight whose listed start passed is waiting its turn on the card.
			if (match.start_utc >= now - 8 * 3600 && (!next || later(*next, match)))
				next = &match;
		}
	}
	if (live)
		return *live;
	// Mid-card: the next fight of the same event comes right after the last one.
	if (just_finished && next && !next->event_id.empty() && next->event_id == just_finished->event_id)
		return *next;
	if (just_finished)
		return *just_finished;
	// Before the card starts: its main event, the fight people tune in for.
	if (next && !next->event_id.empty()) {
		const Match *main_event = next;
		for (const Match &match : all) {
			if (match.event_id == next->event_id && match.state == MatchState::Scheduled &&
			    match.card_order > main_event->card_order)
				main_event = &match;
		}
		return *main_event;
	}
	if (next)
		return *next;
	if (last)
		return *last;
	return std::nullopt;
}

int poll_interval_seconds(const Match &match, int64_t now)
{
	switch (match.state) {
	case MatchState::Live:
	case MatchState::HalfTime:
	case MatchState::Interrupted:
		return 15;
	case MatchState::Scheduled: {
		const int64_t until = match.start_utc - now;
		if (until <= 15 * 60)
			return 20; // about to start, or late
		if (until <= 2 * 3600)
			return 120;
		return 600;
	}
	case MatchState::Finished:
		// On fight night the next bout follows within minutes.
		return match.start_utc >= now - 8 * 3600 ? 60 : 600;
	case MatchState::Postponed:
		return 600;
	}
	return 60;
}

int idle_poll_interval_seconds(bool last_failed)
{
	return last_failed ? 30 : 300;
}

} // namespace mscore
