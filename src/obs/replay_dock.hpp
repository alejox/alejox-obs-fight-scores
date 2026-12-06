// OBS adapter: the "UFC · Replays" dock. It follows the fight the linked sources show,
// lists the moments of its log and drives the replay cursor the scoreboard and the fight
// moments read. UI thread.
#pragma once

namespace mscore::obs {

// From obs_module_load: adds the dock and its hotkeys.
void create_replay_dock();
// When OBS starts closing (OBS_FRONTEND_EVENT_EXIT): stops the dock's feed and hotkeys
// while Qt and the services still exist.
void shutdown_replay_dock();

} // namespace mscore::obs
