#pragma once
// The in-game menu is the preview page itself (preview/index.html), run in the HTML UI layer. Where the
// preview reads or changes `state`, the in-game page calls these instead, so every action does exactly what
// the preview does but on the real save, gold and inventory. Calls and replies are JSON.
//
//   state()                                  -> drafts, library, stock, sales, xp/level, gold, inv, press
//   saveDraft{id?,title,author,text,cover,dye} -> {id}
//   deleteDraft{id}
//   bind{draftId?,title,author,text,cover,dye,pages}    -> {ok, slot | error}   (preview: #bindBtn)
//   buyMaterial{key,count}                   -> {ok | error}   (preview: "Buy n (xg)" in the run table)
//   buyPress{}                               -> {ok | error}   (preview: #buyPress)
//   finishRun{book,n,scores[4]}              -> {grade, avg, value}   (preview: finish())
//   sell{stack,n}                            -> {gold, xp, levelUp}   (preview: sell())
#include <nlohmann/json.hpp>

namespace hq::bridge
{
	using json = nlohmann::json;
	json Call(std::string_view fn, const json& args);
}
