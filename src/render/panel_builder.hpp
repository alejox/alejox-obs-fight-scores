// Render adapter: Qt only, no OBS. Turns fights into a PanelView. The texts come in
// through PanelLabels so the OBS adapter can localize them.
#pragma once

#include "core/match.hpp"
#include "render/panel_painter.hpp"

#include <QString>

#include <functional>
#include <string>
#include <utility>

namespace mscore::render {

struct PanelLabels {
	QString vs, winner, rounds;        // "VS", "GANADOR", "%1 rounds"
	QString ko, submission, decision, finished; // methods
	QString round_time;                // "Round %1 · %2"
	QString main_event, co_main;       // "ESTELAR", "COESTELAR"
	QString knockdowns, takedowns, submissions;
	QString next_title, countdown, main_event_label, live_now;
	QString no_moments;
	bool spanish = true;
};

// Decoded images by URL (null while they download).
using ImageLookup = std::function<QImage(const std::string &url)>;

// "Light Heavyweight" -> "Peso semipesado" (Spanish), or as it comes.
QString weight_name(const std::string &weight_class, bool spanish);
// A fight log entry in words ("Knockdown" -> "¡Derribo!" in Spanish) and its icon.
std::pair<QString, MomentKind> moment_label(const std::string &what, bool spanish);
// "KO/TKO", "Sumisión", "Decisión", or "Final" when ESPN does not say.
QString method_name(Method method, const PanelLabels &labels);

void fill_fighters(PanelView &view, const Match &fight, const ImageLookup &images);
void fill_face_off(PanelView &view, const Match &fight, const PanelLabels &labels);
// Every fight of `fight`'s event in `board`, main event first.
void fill_card(PanelView &view, const Scoreboard &board, const Match &fight, size_t rows, const PanelLabels &labels,
	       const ImageLookup &images, const std::function<QString(const Match &)> &center);
void fill_moments(PanelView &view, const Match &fight, size_t rows, const PanelLabels &labels);
// The organization's next event in `board` (or the one on now). False when none.
bool fill_next_event(PanelView &view, const Scoreboard &board, int64_t now, const PanelLabels &labels,
		     const ImageLookup &images, const std::function<QString(int64_t)> &date);

} // namespace mscore::render
