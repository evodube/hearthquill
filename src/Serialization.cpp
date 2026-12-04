#include "Serialization.h"

#include "BookPool.h"
#include "State.h"

namespace hq::save
{
	namespace
	{
		constexpr std::uint32_t kId = 'HQIL';
		constexpr std::uint32_t kRec = 'PAGE';
		constexpr std::uint32_t kVersion = 1;

		void OnSave(SKSE::SerializationInterface* s)
		{
			if (!s->OpenRecord(kRec, kVersion)) return;
			const auto& st = GetState();
			auto w = [&](const auto& x) { s->WriteRecordData(&x, sizeof(x)); };
			w(static_cast<std::uint32_t>(st.page.size()));
			if (!st.page.empty()) s->WriteRecordData(st.page.data(), static_cast<std::uint32_t>(st.page.size()));
			w(static_cast<std::uint32_t>(st.slots.size()));
			for (auto v : st.slots) w(v);
			w(st.pressOwned); w(st.pressRef); w(st.weekStart);
		}

		void OnLoad(SKSE::SerializationInterface* s)
		{
			auto& st = GetState();
			st.Clear();
			std::uint32_t type, version, length;
			while (s->GetNextRecordInfo(type, version, length)) {
				if (type != kRec || version != kVersion) continue;
				bool ok = true;
				auto r = [&](auto& x) { ok = ok && s->ReadRecordData(&x, sizeof(x)) == sizeof(x); };
				std::uint32_t n = 0;
				r(n);
				if (ok && n < (1u << 26)) {
					st.page.resize(n);
					if (n) ok = s->ReadRecordData(st.page.data(), n) == n;
				} else ok = false;
				std::uint32_t ns = 0;
				r(ns);
				for (std::uint32_t i = 0; ok && i < ns && i < 4096; ++i) { std::int16_t v = -1; r(v); st.slots.push_back(v); }
				r(st.pressOwned); r(st.pressRef); r(st.weekStart);
				if (RE::FormID nf; st.pressRef && s->ResolveFormID(st.pressRef, nf)) st.pressRef = nf; else st.pressRef = 0;
				if (!ok) { logger::error("co-save record damaged; starting clean"); st.Clear(); }
			}
			st.Parse();
			pool::ApplyAll();
			logger::info("loaded {} bound books ({} bytes of page state)", st.lib.size(), st.page.size());
		}

		void OnRevert(SKSE::SerializationInterface*)
		{
			GetState().Clear();
			pool::ApplyAll();
		}
	}

	void Install()
	{
		auto* s = SKSE::GetSerializationInterface();
		s->SetUniqueID(kId);
		s->SetSaveCallback(OnSave);
		s->SetLoadCallback(OnLoad);
		s->SetRevertCallback(OnRevert);
	}
}
