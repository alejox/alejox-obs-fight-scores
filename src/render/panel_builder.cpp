#include "render/panel_builder.hpp"

#include <algorithm>
#include <map>
#include <utility>

namespace mscore::render {
namespace {

QColor corner(const Team &fighter, QColor fallback)
{
	if (!fighter.color)
		return fallback;
	const uint32_t rgb = *fighter.color;
	return QColor((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

Fighter fighter_of(const Team &team, const ImageLookup &images, QColor fallback)
{
	Fighter f;
	f.name = QString::fromStdString(team.name);
	f.last = QString::fromStdString(team.abbreviation.empty() ? team.name : team.abbreviation).toUpper();
	f.photo = images(team.logo_url);
	f.flag = images(team.flag_url);
	f.country = QString::fromStdString(team.country);
	f.record = QString::fromStdString(team.record);
	f.color = corner(team, fallback);
	f.winner = team.winner;
	return f;
}

} // namespace

std::pair<QString, MomentKind> moment_label(const std::string &what, bool spanish)
{
	struct Entry {
		const char *en;
		const char *es;
		MomentKind kind;
	};
	static const Entry entries[] = {
		{"Round Start", "Comienza el round", MomentKind::RoundStart},
		{"Round End", "Termina el round", MomentKind::RoundEnd},
		{"Knockdown", "¡Derribo!", MomentKind::Knockdown},
		{"Takedown Attempt", "Intento de derribo", MomentKind::TakedownAttempt},
		{"Takedown", "Derribo al suelo (takedown)", MomentKind::Takedown},
		{"Submission Attempt", "Intento de sumisión", MomentKind::Submission},
		{"Reversal", "Reversión en el suelo", MomentKind::Other},
		{"Round Pause", "Pausa", MomentKind::Pause},
		{"Round Unpause", "Se reanuda la pelea", MomentKind::RoundStart},
		{"Pause Reason Low Blow", "Pausa: golpe bajo", MomentKind::Pause},
		{"Pause Reason Eye Poke", "Pausa: piquete en el ojo", MomentKind::Pause},
		{"Pause Reason Doctor", "Pausa: revisión médica", MomentKind::Pause},
		{"Pause Reason Generic", "Pausa", MomentKind::Pause},
		{"Fight Over", "Se acaba la pelea", MomentKind::Result},
		{"Results", "Resultado oficial", MomentKind::Result},
		{"Unofficial Winner Kotko", "Ganador por KO/TKO", MomentKind::Result},
		{"Unofficial Winner Submission", "Ganador por sumisión", MomentKind::Result},
		{"Unofficial Winner Decision", "Ganador por decisión", MomentKind::Result},
		{"Walkout", "Caminata al octágono", MomentKind::Other},
		{"Staredown", "Cara a cara", MomentKind::Other},
		{"Tale of the tape", "Presentación de los peleadores", MomentKind::Other},
		{"Fight Open", "Se abre la pelea", MomentKind::Other},
	};
	for (const Entry &e : entries) {
		if (what == e.en)
			return {spanish ? QString::fromUtf8(e.es) : QString::fromUtf8(e.en), e.kind};
	}
	return {QString::fromStdString(what), MomentKind::Other};
}

QString weight_name(const std::string &weight_class, bool spanish)
{
	if (!spanish)
		return QString::fromStdString(weight_class);
	std::string w = weight_class;
	bool women = false;
	if (w.rfind("W ", 0) == 0) {
		women = true;
		w.erase(0, 2);
	}
	static const std::pair<const char *, const char *> names[] = {
		{"Heavyweight", "Peso pesado"},     {"Light Heavyweight", "Peso semipesado"}, {"Middleweight", "Peso medio"},
		{"Welterweight", "Peso wélter"},    {"Lightweight", "Peso ligero"},          {"Featherweight", "Peso pluma"},
		{"Bantamweight", "Peso gallo"},     {"Flyweight", "Peso mosca"},             {"Strawweight", "Peso paja"},
		{"Catch Weight", "Peso pactado"},   {"Catchweight", "Peso pactado"},
	};
	QString out = QString::fromStdString(weight_class);
	for (const auto &[en, es] : names) {
		if (w == en) {
			out = QString::fromUtf8(es);
			break;
		}
	}
	return women ? out + QStringLiteral(" femenino") : out;
}

QString method_name(Method method, const PanelLabels &labels)
{
	switch (method) {
	case Method::KoTko:
		return labels.ko;
	case Method::Submission:
		return labels.submission;
	case Method::Decision:
		return labels.decision;
	default:
		return labels.finished;
	}
}

void fill_fighters(PanelView &view, const Match &fight, const ImageLookup &images)
{
	view.red = fighter_of(fight.home, images, QColor(215, 38, 61));
	view.blue = fighter_of(fight.away, images, QColor(30, 90, 168));
	if (fight.state == MatchState::Finished && (view.red.winner || view.blue.winner)) {
		view.red.loser = !view.red.winner;
		view.blue.loser = !view.blue.winner;
	}
}

void fill_face_off(PanelView &view, const Match &fight, const PanelLabels &labels)
{
	view.event_name = QString::fromStdString(fight.competition);
	view.weight_class = weight_name(fight.weight_class, labels.spanish);
	view.rounds = labels.rounds.arg(fight.scheduled_rounds);
	view.vs = labels.vs;
	view.winner_label = labels.winner;
	view.result_title.clear();
	view.result_detail.clear();
	if (fight.state == MatchState::Finished) {
		view.result_title = method_name(fight.method, labels);
		if (fight.period > 0)
			view.result_detail = labels.round_time.arg(fight.period).arg(QString::fromStdString(fight.clock));
	}
}

void fill_card(PanelView &view, const Scoreboard &board, const Match &fight, size_t rows, const PanelLabels &labels,
	       const ImageLookup &images, const std::function<QString(const Match &)> &center)
{
	std::vector<const Match *> card;
	for (const Match &m : board.matches) {
		if (m.event_id == fight.event_id)
			card.push_back(&m);
	}
	// Main event first.
	std::sort(card.begin(), card.end(), [](const Match *a, const Match *b) { return a->card_order > b->card_order; });
	view.card.clear();
	view.card_title = QString::fromStdString(fight.competition);
	for (size_t i = 0; i < card.size() && view.card.size() < rows; ++i) {
		const Match &m = *card[i];
		CardRow row;
		row.weight = weight_name(m.weight_class, labels.spanish);
		row.red = QString::fromStdString(m.home.name);
		row.blue = QString::fromStdString(m.away.name);
		row.red_flag = images(m.home.flag_url);
		row.blue_flag = images(m.away.flag_url);
		row.center = center(m);
		row.live = m.in_progress();
		row.red_won = m.state == MatchState::Finished && m.home.winner;
		row.blue_won = m.state == MatchState::Finished && m.away.winner;
		row.highlighted = m.id == fight.id;
		row.tag = i == 0 ? labels.main_event : i == 1 ? labels.co_main : QString();
		view.card.push_back(row);
	}
	view.rows = rows;
}

void fill_moments(PanelView &view, const Match &fight, size_t rows, const PanelLabels &labels)
{
	view.moments.clear();
	view.knockdowns = view.takedowns = view.submissions = 0;
	int round = 0;
	std::vector<MomentLine> all;
	for (const std::string &what : fight.moments) {
		if (what == "Knockdown")
			++view.knockdowns;
		else if (what == "Takedown")
			++view.takedowns;
		else if (what == "Submission Attempt")
			++view.submissions;
		auto [text, kind] = moment_label(what, labels.spanish);
		if (what == "Round Start") {
			++round;
			text += QStringLiteral(" ") + QString::number(round);
		} else if (what == "Round End" && round > 0) {
			text += QStringLiteral(" ") + QString::number(round);
		}
		all.push_back({text, kind});
	}
	for (auto it = all.rbegin(); it != all.rend() && view.moments.size() < rows; ++it)
		view.moments.push_back(*it);
	if (view.moments.empty())
		view.moments.push_back({labels.no_moments, MomentKind::Other});
	view.knockdowns_label = labels.knockdowns;
	view.takedowns_label = labels.takedowns;
	view.submissions_label = labels.submissions;
	view.rows = rows;
}

bool fill_next_event(PanelView &view, const Scoreboard &board, int64_t now, const PanelLabels &labels,
		     const ImageLookup &images, const std::function<QString(int64_t)> &date)
{
	// Events by id: their first start, whether one is on, and the main event.
	struct EventInfo {
		int64_t start = 0;
		bool live = false, open = false;
		const Match *main = nullptr;
	};
	std::map<std::string, EventInfo> events;
	for (const Match &m : board.matches) {
		EventInfo &e = events[m.event_id];
		if (!e.main || m.start_utc < e.start)
			e.start = m.start_utc;
		e.live = e.live || m.in_progress();
		e.open = e.open || m.state == MatchState::Scheduled || m.in_progress();
		if (!e.main || m.card_order > e.main->card_order)
			e.main = &m;
	}
	const EventInfo *chosen = nullptr;
	for (const auto &[id, e] : events) {
		if (!e.open)
			continue;
		if (!chosen || (e.live && !chosen->live) || (e.live == chosen->live && e.start < chosen->start))
			chosen = &e;
	}
	if (!chosen || !chosen->main)
		return false;
	fill_fighters(view, *chosen->main, images);
	view.event_name = QString::fromStdString(chosen->main->competition);
	view.next_title = labels.next_title;
	view.main_event_label = labels.main_event_label;
	view.countdown_label = labels.countdown;
	view.next_date = date(chosen->start);
	view.live = chosen->live || chosen->start <= now;
	if (view.live) {
		view.countdown = labels.live_now;
	} else {
		const int64_t left = chosen->start - now;
		const int64_t days = left / 86400, hours = (left % 86400) / 3600, minutes = (left % 3600) / 60, seconds = left % 60;
		const QString clock = QStringLiteral("%1:%2:%3")
					      .arg(hours, 2, 10, QLatin1Char('0'))
					      .arg(minutes, 2, 10, QLatin1Char('0'))
					      .arg(seconds, 2, 10, QLatin1Char('0'));
		view.countdown = days > 0 ? QString::number(days) + QStringLiteral(" d  ") + clock : clock;
	}
	return true;
}

} // namespace mscore::render
