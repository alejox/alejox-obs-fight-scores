#include "core/league_catalog.hpp"

namespace mscore {

const std::vector<League> &league_catalog()
{
	// Every slug was checked against the live API; the country codes are the
	// ones ESPN uses for its flag images.
	static const std::vector<League> leagues = {
		{"ufc", "UFC", "", "3321", "https://a.espncdn.com/i/teamlogos/leagues/500/ufc.png"},
		{"pfl", "PFL", "", "3347", "https://a.espncdn.com/i/teamlogos/leagues/500/pfl.png"},
	};
	return leagues;
}

const League *find_league(const std::string &slug)
{
	for (const League &league : league_catalog()) {
		if (slug == league.slug)
			return &league;
	}
	return nullptr;
}

const League *find_league_by_espn_id(const std::string &espn_id)
{
	if (espn_id.empty())
		return nullptr;
	for (const League &league : league_catalog()) {
		if (espn_id == league.espn_id)
			return &league;
	}
	return nullptr;
}

std::string country_flag_url(const std::string &country)
{
	if (country.empty())
		return {};
	return "https://a.espncdn.com/i/teamlogos/countries/500/" + country + ".png";
}

} // namespace mscore
