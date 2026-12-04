#include "Serialization.h"

#include "BookPool.h"
#include "State.h"

namespace hq::save
{
	namespace
	{
		constexpr std::uint32_t kId = 'HQIL';
		constexpr std::uint32_t kRec = 'DATA';
		constexpr std::uint32_t kVersion = 1;

		struct W
		{
			SKSE::SerializationInterface* s;
			template <class T> void v(const T& x) { s->WriteRecordData(&x, sizeof(T)); }
			void str(const std::string& x)
			{
				v(static_cast<std::uint32_t>(x.size()));
				if (!x.empty()) s->WriteRecordData(x.data(), static_cast<std::uint32_t>(x.size()));
			}
		};
		struct R
		{
			SKSE::SerializationInterface* s;
			bool                          ok = true;
			template <class T> T v()
			{
				T x{};
				ok = ok && s->ReadRecordData(&x, sizeof(T)) == sizeof(T);
				return x;
			}
			std::string str()
			{
				const auto n = v<std::uint32_t>();
				if (!ok || n > 1u << 20) { ok = false; return {}; }
				std::string x(n, '\0');
				if (n) ok = ok && s->ReadRecordData(x.data(), n) == n;
				return x;
			}
		};

		void wDraft(W& w, const Draft& d) { w.v(d.id); w.str(d.title); w.str(d.author); w.str(d.text); w.v(d.cover); w.v(d.dye); }
		void rDraft(R& r, Draft& d) { d.id = r.v<std::uint32_t>(); d.title = r.str(); d.author = r.str(); d.text = r.str(); d.cover = r.v<std::uint8_t>(); d.dye = r.v<std::uint8_t>(); }

		void OnSave(SKSE::SerializationInterface* s)
		{
			if (!s->OpenRecord(kRec, kVersion)) return;
			auto& st = GetState();
			W w{ s };
			w.v(st.nextId); w.v(st.xp); w.v(st.pressOwned); w.v(st.pressRef); w.v(st.weekStart);
			w.v(static_cast<std::uint32_t>(st.drafts.size()));
			for (auto& d : st.drafts) wDraft(w, d);
			w.v(static_cast<std::uint32_t>(st.library.size()));
			for (auto& b : st.library) { wDraft(w, b); w.v(b.pages); w.v(b.slot); }
			w.v(static_cast<std::uint32_t>(st.stock.size()));
			for (auto& k : st.stock) { w.v(k.book); w.v(k.grade); w.v(k.n); }
			w.v(static_cast<std::uint32_t>(st.sales.size()));
			for (auto& [t, n] : st.sales) { w.str(t); w.v(n.week); w.v(n.ever); }
		}

		void OnLoad(SKSE::SerializationInterface* s)
		{
			auto& st = GetState();
			st.Clear();
			std::uint32_t type, version, length;
			while (s->GetNextRecordInfo(type, version, length)) {
				if (type != kRec || version != kVersion) continue;
				R r{ s };
				st.nextId = r.v<std::uint32_t>(); st.xp = r.v<std::int32_t>(); st.pressOwned = r.v<bool>();
				st.pressRef = r.v<RE::FormID>(); st.weekStart = r.v<float>();
				if (RE::FormID nf; st.pressRef && s->ResolveFormID(st.pressRef, nf)) st.pressRef = nf; else st.pressRef = 0;
				for (auto n = r.v<std::uint32_t>(); r.ok && n--;) rDraft(r, st.drafts.emplace_back());
				for (auto n = r.v<std::uint32_t>(); r.ok && n--;) { auto& b = st.library.emplace_back(); rDraft(r, b); b.pages = r.v<std::uint16_t>(); b.slot = r.v<std::int16_t>(); }
				for (auto n = r.v<std::uint32_t>(); r.ok && n--;) { auto& k = st.stock.emplace_back(); k.book = r.v<std::uint32_t>(); k.grade = r.v<rules::Grade>(); k.n = r.v<std::int32_t>(); }
				for (auto n = r.v<std::uint32_t>(); r.ok && n--;) { auto t = r.str(); auto& x = st.sales[t]; x.week = r.v<int>(); x.ever = r.v<int>(); }
				if (!r.ok) { logger::error("co-save record damaged; starting clean"); st.Clear(); }
			}
			pool::ApplyAll();
			logger::info("loaded {} books, {} drafts, {} stacks", st.library.size(), st.drafts.size(), st.stock.size());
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
