#pragma once
// The writing desk's manuscript editor, as the preview's (#text.ed): WYSIWYG, no visible tags. Paragraphs are body,
// heading or page break, any of them centred; text inside can be bold or italic. It reads and writes the same Skyrim
// book markup as the preview's load() / serialize():
//   heading  <font size='32'>...</font>     centred  <p align='center'>...</p>     page break  [pagebreak]
//   bold / italic  <b>..</b> <i>..</i>     one line per paragraph
// Toolbar: Heading, Centre, Bold, Italic, Page break, Show tags. Keys: typing, Enter, Backspace, Delete, arrows,
// Home/End, Page Up/Down, Shift to select, Ctrl+A/C/X/V/Z/Y/B/I.
#include <string>
#include <vector>

struct ImFont;

namespace hq::editor
{
	struct Ch { char32_t c; bool b, i; };
	struct Para { bool pb = false, h = false, c = false; std::vector<Ch> ch; };
	using Doc = std::vector<Para>;

	Doc         Parse(const std::string& markup);     // load()
	std::string Serialize(const Doc& d);              // serialize()
	std::size_t Visible(const Doc& d);                // visible(serialize()).length, counted directly

	struct Fonts { ImFont* regular = nullptr; ImFont* italic = nullptr; ImFont* ui = nullptr; };

	struct Editor
	{
		// the markup this editor is showing; when the desk loads other text, Load() it
		void Load(const std::string& markup);
		// draws toolbar + page; returns true when the text changed (Text() is the new markup)
		bool Draw(const char* id, float height, const Fonts& f, std::size_t limit);
		const std::string& Text() const { return text; }
		bool  Focused() const { return focused; }
		bool  saveRequested = false;   // Ctrl+S
		// what went into it since the desk last took them (Menu.cpp adds them to the book's effort): characters typed,
		// characters pasted, and when a key was last pressed (ImGui time)
		double typed = 0, pasted = 0, lastKey = -1;

	private:
		struct Pos { int p = 0, k = 0; bool operator==(const Pos& o) const { return p == o.p && k == o.k; } };
		struct Snap { Doc d; Pos cur, anc; };
		Doc               doc{ Para{} };
		std::string       text;
		Pos               cur, anc;
		bool              typeB = false, typeI = false, typeSet = false;
		bool              focused = false, src = false, dragging = false;
		std::string       srcText;
		std::vector<Snap> undo, redo;
		float             wantX = -1;        // column kept while moving up and down
		double            blink = 0;
		bool              scrollToCaret = false;

		bool HasSel() const { return !(cur == anc); }
		std::pair<Pos, Pos> Sel() const;
		void Push();
		void Changed();
		void DeleteSel();
		void Insert(const std::u32string& s);
		void ToggleInline(bool bold);
		void ToggleBlock(bool heading);
		void PageBreak();
		std::string Copy() const;
	};
}
