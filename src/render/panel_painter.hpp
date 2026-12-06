// Render adapter: Qt only, no OBS. The fight panels: the face-off (tale of the tape),
// the full card with results, the fight's moments and the next event's countdown.
#pragma once

#include <QColor>
#include <QImage>
#include <QSize>
#include <QString>

#include <vector>

namespace mscore::render {

enum class PanelContent { FaceOff, Card, Moments, NextEvent };

struct Fighter {
	QString name;   // "Israel Adesanya"
	QString last;   // "ADESANYA"
	QImage photo;   // may be null
	QImage flag;    // may be null
	QString country;
	QString record; // "24-6-0"
	QColor color;   // the corner
	bool winner = false;
	bool loser = false;
};

struct CardRow {
	QString weight;   // "Peso pesado"
	QString red, blue;
	QImage red_flag, blue_flag;
	QString center;   // "KO/TKO · R2", "EN VIVO · R2", "13:00"
	bool live = false;
	bool red_won = false, blue_won = false;
	bool highlighted = false;
	QString tag;      // "ESTELAR", "COESTELAR"
};

enum class MomentKind { RoundStart, RoundEnd, Knockdown, Takedown, TakedownAttempt, Submission, Pause, Result, Other };

struct MomentLine {
	QString text;
	MomentKind kind = MomentKind::Other;
};

// Everything one frame shows, texts already localized.
struct PanelView {
	PanelContent content = PanelContent::FaceOff;
	bool has_data = false;
	QString message;

	Fighter red, blue;
	QString event_name, weight_class, rounds; // "5 rounds"
	QString status;          // "ROUND 2 · 3:14", "SÁB 5 DIC · 13:00", "FINAL"
	bool live = false;
	// A moment on replay from the dock: `status` reads "REPETICIÓN · R2" and the pill
	// is drawn in amber, without the live dot.
	bool replay = false;
	double blink = 1.0;
	QString vs;              // "VS"
	QString result_title;    // "KO/TKO"
	QString result_detail;   // "Round 2 · 4:58"
	QString winner_label;    // "GANADOR"

	size_t rows = 0;

	// Card.
	QString card_title, card_subtitle;
	std::vector<CardRow> card;

	// Moments.
	std::vector<MomentLine> moments;
	QString knockdowns_label, takedowns_label, submissions_label;
	int knockdowns = 0, takedowns = 0, submissions = 0;

	// Next event.
	QString next_title;      // "PRÓXIMO EVENTO"
	QString next_date;       // "Sábado 5 de diciembre · 13:00"
	QString countdown;       // "7 d 21:34:05"
	QString countdown_label; // "FALTAN"
	QString main_event_label; // "PELEA ESTELAR"
};

QSize panel_natural_size(PanelContent content, size_t rows = 10);

// Paints one frame at `size` (the design is drawn at its natural size and scaled).
QImage paint_panel(const PanelView &view, QSize size);

} // namespace mscore::render
