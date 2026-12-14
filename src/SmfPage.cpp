#include "SmfPage.h"
// (the framework's header first: its own ImFont is declared as `struct ImFont`, which would name Overlay.h's global one)
#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include "SKSEMenuFramework.h"

#include "Audio.h"
#include "Overlay.h"
#include "Rules.h"
#include "Sync.h"

namespace hq::smf
{
	namespace
	{
		namespace UI = ImGuiMCP;

		// a label in the player's language, the English kept as its id
		std::string L(const char* en) { return std::string(T(en)) + "##" + en; }
		void Hint(const char* en) { UI::TextDisabled("%s", T(en)); UI::Spacing(); }

		void __stdcall Settings()
		{
			UI::SeparatorText(L("Hotkey").c_str());
			{
				const bool binding = overlay::IsBinding();
				if (binding) UI::Text("%s", T("Press a key...  (Esc cancels)"));
				else UI::Text("%s: %s", T("Menu key"), T(overlay::KeyName(overlay::GetMenuKey()).c_str()));
				if (binding) { if (UI::Button(L("Cancel").c_str())) overlay::CancelBind(); }
				else if (UI::Button(L("Change").c_str())) overlay::StartBind();
				UI::SameLine();
				if (UI::Button(L("Reset to F6").c_str())) overlay::SaveMenuKey(0x40);
				UI::SameLine();
				if (UI::Button(L("Unbind").c_str())) overlay::SaveMenuKey(0);
				if (UI::Button(L("Open Hearthquill").c_str())) overlay::Open("desk");
				Hint("The key that opens and closes Hearthquill's menu.");
				if (!overlay::MenuKeyEnabled()) Hint("Hearthhub's launcher opens the menu now (this key only closes it). Untick Hearthquill in Hearthhub's settings to have it back.");
			}

			UI::SeparatorText(L("Books").c_str());
			{
				bool on = rules::Judging();
				if (UI::Checkbox(L("Judge the writing").c_str(), &on)) SKSE::GetTaskInterface()->AddTask([on] { sync::Rejudge(on); });
				Hint("On: a book's worth and its readers' reputation count what you typed (pasted text half), the time spent and real words. Off: every book counts in full, pasted or not.");
			}

			UI::SeparatorText(L("Sound").c_str());
			Hint("How loud Hearthquill's own sounds are. The game's volume settings don't touch these.");
			static const char* kName[] = { N_("Master"), N_("Printing press"), N_("Binding bench"), N_("Shop and reader") };
			for (int g = 0; g < 4; ++g) {
				UI::PushID(g);
				int v = static_cast<int>(std::lround(Audio::GetVolume(g) * 100));
				if (UI::SliderInt(L(kName[g]).c_str(), &v, 0, 100, "%d%%")) Audio::SetVolume(g, v / 100.f, true);
				UI::SameLine();
				if (UI::Button(L("Reset").c_str())) Audio::SetVolume(g, Audio::DefaultVolume(g), true);
				UI::PopID();
			}

			UI::SeparatorText(L("Language").c_str());
			{
				const auto n = tr::Count();
				if (n) UI::TextDisabled("%s", F("%s: %d texts translated", tr::Language().c_str(), static_cast<int>(n)).c_str());
				else UI::TextDisabled("%s", F("%s: no translation file, Hearthquill is in English", tr::Language().c_str()).c_str());
				if (UI::Button(L("Reload the translation").c_str())) tr::Load();
				Hint("Translations go in Data\\SKSE\\Plugins\\Hearthquill\\Translations as Hearthquill_<language>.po (Hearthquill_english.po there is the template).");
			}
		}
	}

	void Register()
	{
		if (!SKSEMenuFramework::IsInstalled()) {
			logger::info("SKSE Menu Framework not installed: the settings are in the menu's Settings tab");
			return;
		}
		SKSEMenuFramework::SetSection("Hearthquill");
		SKSEMenuFramework::AddSectionItem("Settings", Settings);
		logger::info("settings page added to SKSE Menu Framework");
	}
}
