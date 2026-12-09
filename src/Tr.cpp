#include "Tr.h"

#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <unordered_map>

namespace hq::tr
{
	namespace
	{
		std::unordered_map<std::string, std::string> g_map;
		std::string                                  g_lang = "english";

		// a .po string literal's contents ("..." with \n \t \" \\ escapes), appended to out
		void Unquote(std::string_view s, std::string& out)
		{
			const auto a = s.find('"'), b = s.rfind('"');
			if (a == std::string_view::npos || b <= a) return;
			for (std::size_t i = a + 1; i < b; ++i) {
				char c = s[i];
				if (c == '\\' && i + 1 < b) {
					c = s[++i];
					c = c == 'n' ? '\n' : c == 't' ? '\t' : c;
				}
				out += c;
			}
		}
	}

	void Load()
	{
		if (auto* s = RE::GetINISetting("sLanguage:General"); s && s->GetString() && *s->GetString()) {
			g_lang = s->GetString();
			for (auto& c : g_lang) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		const auto path = std::filesystem::current_path() / "Data\\SKSE\\Plugins\\Hearthquill\\Translations" / ("Hearthquill_" + g_lang + ".po");
		std::ifstream f(path, std::ios::binary);
		if (!f) { logger::info("translation: none for {} (English)", g_lang); return; }
		std::string line, id, str;
		enum { None, Id, Str } at = None;
		auto flush = [&] { if (!id.empty() && !str.empty() && str != id) g_map[id] = str; id.clear(); str.clear(); };
		while (std::getline(f, line)) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
			std::string_view v = line;
			while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1);
			if (v.starts_with("msgid")) { flush(); at = Id; Unquote(v.substr(5), id); }
			else if (v.starts_with("msgstr")) { at = Str; Unquote(v.substr(6), str); }
			else if (v.starts_with("\"")) { if (at == Id) Unquote(v, id); else if (at == Str) Unquote(v, str); }
			else if (v.empty() || v.starts_with("#")) { if (at == Str) { flush(); at = None; } }
		}
		flush();
		logger::info("translation: {} texts for {}", g_map.size(), g_lang);
	}

	const char* T(const char* en)
	{
		if (!en || g_map.empty()) return en;
		const auto it = g_map.find(en);
		return it == g_map.end() ? en : it->second.c_str();
	}

	std::string F(const char* enFmt, ...)
	{
		const char* fmt = T(enFmt);
		va_list a, b;
		va_start(a, enFmt);
		va_copy(b, a);
		const int n = std::vsnprintf(nullptr, 0, fmt, a);
		va_end(a);
		std::string out(n > 0 ? static_cast<std::size_t>(n) : 0, '\0');
		if (n > 0) std::vsnprintf(out.data(), out.size() + 1, fmt, b);
		va_end(b);
		return out;
	}

	const std::string& Language() { return g_lang; }
}
