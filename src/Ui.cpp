#include "Ui.h"

#include "Bridge.h"

namespace hq::ui
{
	// Not wired yet: the host is the series' HTML UI layer (Magelight, as Hearthsworn and Hearthshop use).
	// Wiring = load Data/SKSE/Plugins/Hearthquill/index.html, expose window.hq.call(fn, argsJson) ->
	// hq::bridge::Call, and show/hide on Open. Until then these log so the rest can be exercised.
	bool Init()
	{
		logger::warn("UI host not wired yet: menu will not show");
		return false;
	}

	void Open(std::string_view tab) { logger::info("open menu on tab '{}'", tab); }
}
