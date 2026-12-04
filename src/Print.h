#pragma once
// The print run, as the preview plays it (preview/p3new.js P3.ink / P3.paper / P3.pull / P3.bind and index.html's
// startStep / finish): ink the type, lay the paper, two pulls, bind the book. Drawn in a scene of its own over the paused
// game (src/lab: the Hearth series' renderer, from Hearthedging), with the press, tools and pieces as the preview has
// them, and the same camera views, mouse handling and scoring. Coordinates inside are the preview's (three.js, y up);
// the scene's are z up (x, -z, y).
namespace hq::print
{
	void Start(int book, int copies, int pages);   // main thread (the menu's Start printing; pages as the menu measured them)
	bool Running();
	// render thread, every frame the run is up: the mouse, and the run's labels, gauge and buttons over the scene
	void Input(float x, float y, bool down);
	void DrawHud();
}
