// Feature + setting registry. Titles, descriptions and labels are the exact strings of Infinity 1.1.
#include "app.h"

namespace {

SettingDef Tog(const char* key, const char* label, const char* desc, bool def, const char* group = "", const char* gdesc = "") {
    SettingDef s; s.key = key; s.label = label; s.desc = desc; s.kind = SKind::Toggle; s.def = def ? 1.0f : 0.0f;
    s.group = group; s.groupDesc = gdesc; return s;
}
SettingDef Sld(const char* key, const char* label, const char* desc, float def, float mn, float mx, float step, const char* unit,
               bool whole = false, const char* group = "", const char* gdesc = "") {
    SettingDef s; s.key = key; s.label = label; s.desc = desc; s.kind = SKind::Slider; s.def = def; s.mn = mn; s.mx = mx;
    s.step = step; s.unit = unit; s.stepless = whole; s.group = group; s.groupDesc = gdesc; return s;
}
SettingDef Drp(const char* key, const char* label, const char* desc, int def, std::vector<std::string> opts,
               const char* group = "", const char* gdesc = "") {
    SettingDef s; s.key = key; s.label = label; s.desc = desc; s.kind = SKind::Drop; s.def = (float)def; s.opts = std::move(opts);
    s.group = group; s.groupDesc = gdesc; return s;
}
SettingDef Col(const char* key, const char* label, const char* desc, float r, float g, float b, const char* group = "") {
    SettingDef s; s.key = key; s.label = label; s.desc = desc; s.kind = SKind::Colour;
    int ri = (int)(r * 255 + 0.5f), gi = (int)(g * 255 + 0.5f), bi = (int)(b * 255 + 0.5f);
    s.def = (float)((ri << 16) | (gi << 8) | bi); s.group = group; return s;
}
SettingDef Key(const char* label, const char* desc, int bind, const char* group = "") {
    SettingDef s; s.key = "key"; s.label = label; s.desc = desc; s.kind = SKind::Key; s.bind = bind; s.group = group; return s;
}
SettingDef Btn(const char* key, const char* label, const char* desc, const char* text, const char* group = "") {
    SettingDef s; s.key = key; s.label = label; s.desc = desc; s.kind = SKind::Button; s.btnText = text; s.group = group; return s;
}

FeatureDef& add(std::vector<FeatureDef>& f, const char* id, const char* title, const char* shortDesc, const char* longDesc,
                int tab, int trigger, bool noTrigger = false) {
    FeatureDef d; d.id = id; d.title = title; d.shortDesc = shortDesc; d.longDesc = longDesc;
    d.tab = tab; d.trigger = trigger; d.noTrigger = noTrigger;
    f.push_back(std::move(d));
    return f.back();
}

} // namespace

void features_init(std::vector<FeatureDef>& f) {
    f.clear();
    const char* EXTRAS_DESC = "What else happens around this edit. Only for this edit mode; the others have their own.";

    // ------------------------------------------------------------ Editing
    {
        auto& d = add(f, "drag", "Drag edit", "Hold to select tiles, release to finish.",
            "Hold your edit key, sweep over the tiles, let go. While you hold it, the look key lets go of the tiles so you can turn and move freely.",
            0, B_Edit);
        d.settings.push_back(Key("Edit key in game", "The key that opens and confirms an edit in your game. All edit modes use it.", B_Edit));
        d.settings.push_back(Key("Select tiles", "The key your game uses to select edit tiles.", B_Select));
        d.settings.push_back(Key("Look key", "Hold to look: no selecting while it is down. Press on/off: one press to look, one to go on. Hold to select: every edit opens without selecting, until you hold the key.", B_LookKey));
        d.settings.push_back(Drp("lookMode", "Look key use", "Stops selecting while the edit stays open, so you can look around. Tiles you already selected may confirm, if your game confirms edits on release.",
            0, { "Hold to look", "Press on/off", "Hold to select" }));
        d.settings.push_back(Sld("delay", "Wait before click", "Time for the edit to open before tiles are selected. Raise it if the first tile is missed.", 10, 0, 50, 1, " ms"));
        d.settings.push_back(Sld("minHold", "Shortest click", "Keeps a very quick edit held long enough for the game to notice.", 15, 0, 50, 1, " ms"));
        d.settings.push_back(Sld("release", "Extra hold at end", "Keeps selecting a little longer after you let go.", 8, 0, 50, 1, " ms"));
        d.settings.push_back(Tog("resetFirst", "Reset tiles first", EXTRAS_DESC, false, "Extras", EXTRAS_DESC));
        d.settings.push_back(Tog("equipPickaxe", "Equip pickaxe", "Switch to your pickaxe after the edit.", false, "Extras"));
        d.settings.push_back(Tog("shootAfter", "Shoot after", "Fire once after the edit.", false, "Extras"));
        d.settings.push_back(Tog("sprintAfter", "Sprint after", "Tap Sprint after the edit.", false, "Extras"));
    }
    {
        auto& d = add(f, "single", "Single edit", "One edit, tile and confirm per press.",
            "One press opens the edit, takes the tile you aim at and confirms. Give it its own key to use it next to another edit mode.",
            0, B_SingleKey);
        (void)d;
    }
    {
        auto& d = add(f, "double", "Double edit", "Repeats the whole edit while held.",
            "Opens and closes the same tile over and over. Give it its own key to use it next to another edit mode.",
            0, B_DoubleKey);
        d.settings.push_back(Sld("interval", "Time between edits", "Pause between one edit and the next. The game may refuse edits that come too fast.", 70, 20, 200, 1, " ms"));
    }
    {
        auto& d = add(f, "simple", "Simple edit", "Repeats only the edit key while held.",
            "Only presses the edit key again and again; you select the tiles yourself. Give it its own key to use it next to another edit mode.",
            0, B_SimpleKey);
        d.settings.push_back(Sld("interval", "Time between presses", "Pause between two presses of the edit key.", 50, 20, 200, 1, " ms"));
    }
    {
        auto& d = add(f, "quickreset", "Quick reset", "Closes an edited piece in one press.",
            "Aim at a piece you edited and press once: it opens the edit, puts every tile back and confirms. Works next to any edit mode, but not while you hold a drag edit.",
            0, B_QuickResetKey);
        d.settings.push_back(Sld("wait", "Wait between presses", "Raise it if the piece stays edited. Lower is faster.", 20, 0, 80, 1, " ms"));
    }
    {
        auto& d = add(f, "assist", "Edit assist", "Less mouse movement from tile to tile. For practice.",
            "While you hold a drag edit it looks for the tiles on your screen and speeds your mouse up towards the nearest one in your way. It only scales your own movement. For Creative and practice: games may not allow it.",
            0, -1, true);
        d.settings.push_back(Sld("boost", "Less hand movement", "How much faster you move on the way to a tile. 0 % changes nothing.", 35, 0, 80, 5, " %", false, "During drag edit"));
        d.settings.push_back(Sld("brake", "Slow down on tiles", "How much slower you get at the middle of a tile, once your hand is slowing down. Sweeping on is not held back.", 40, 0, 70, 5, " %"));
        d.settings.push_back(Sld("reach", "Reach", "Tiles further from your crosshair than this are left alone.", 600, 150, 900, 50, " px", true));
        d.settings.push_back(Sld("trust", "Trust last build", "How long the last tile build stays trusted when no tiles are seen. After that it lets go.", 1500, 0, 5000, 50, " ms", true));
        d.settings.push_back(Sld("lag", "Screen delay", "Time from moving your mouse to seeing it on the screen. Change it if the outlines trail behind or run ahead while you turn.", 12, 0, 40, 1, " ms"));
        d.settings.push_back(Col("colour", "Tile colour", "The colour of the tiles to look for. Only the tint counts, not how bright it is.", 0.08f, 0.60f, 0.95f));
        d.settings.push_back(Tog("show", "Show what it sees", "Outlines the tiles it found.", true, "Options"));
        d.settings.push_back(Tog("skipMe", "Skip my character", "Ignores the spot where your character stands, which helps with blue skins.", true, "Options"));
    }

    // ------------------------------------------------------------ Building
    {
        auto& d = add(f, "instabuild", "Instant build", "Places a piece as soon as you select it.",
            "Pressing a piece key also places it, so you never have to click.", 1, -1, true);
        d.settings.push_back(Drp("placement", "Placement", "While held: holds place as long as the piece key is down. Just once: one placement per press. Keep placing: presses place again and again.",
            0, { "While held", "Just once", "Keep placing" }, "Placement"));
        d.settings.push_back(Sld("turbo", "Time between builds", "Only for Keep placing: the pause between two placements.", 35, 10, 120, 1, " ms"));
        d.settings.push_back(Tog("pieceWall", "Wall", "The wall piece places itself.", true, "Pieces", "Which pieces place themselves. The others work as usual."));
        d.settings.push_back(Tog("pieceStairs", "Stairs", "The stairs piece places itself.", true, "Pieces"));
        d.settings.push_back(Tog("pieceFloor", "Floor", "The floor piece places itself.", true, "Pieces"));
        d.settings.push_back(Tog("pieceCone", "Cone", "The cone piece places itself.", true, "Pieces"));
        d.settings.push_back(Sld("wallWait", "Wait before wall", "Time to switch to the wall before placing. Raise it if the wrong piece is placed.", 12, 0, 60, 1, " ms", false, "Waits"));
        d.settings.push_back(Sld("stairsWait", "Wait before stairs", "Time to switch to the stairs before placing. Raise it if the wrong piece is placed.", 12, 0, 60, 1, " ms"));
        d.settings.push_back(Sld("floorWait", "Wait before floor", "Time to switch to the floor before placing. Raise it if the wrong piece is placed.", 12, 0, 60, 1, " ms"));
        d.settings.push_back(Sld("coneWait", "Wait before cone", "Time to switch to the cone before placing. Raise it if the wrong piece is placed.", 12, 0, 60, 1, " ms"));
    }
    {
        auto& d = add(f, "prefire", "Prefire", "Shoots, then places a wall.",
            "For peeking: one press fires and covers you with a wall right after.", 1, B_PrefireKey);
        d.settings.push_back(Sld("shots", "Number of shots", "How often it fires before the wall.", 1, 1, 3, 1, "", true));
        d.settings.push_back(Sld("delay", "Wait after shot", "Time between the last shot and the wall. Raise it if the wall comes before the shot.", 80, 0, 150, 1, " ms"));
    }
    {
        auto& d = add(f, "retake", "Wall Retake", "Shoots, switches to wall, then places it.",
            "For taking a wall that is almost broken: the shot breaks it, and yours goes up in its place.", 1, B_RetakeKey);
        d.settings.push_back(Sld("shots", "Number of shots", "How often it fires before placing.", 1, 1, 3, 1, "", true));
        d.settings.push_back(Sld("delay", "Wait before placing", "Time for the old wall to disappear. Raise it if yours does not get placed.", 110, 0, 200, 1, " ms"));
    }

    // ------------------------------------------------------------ Movement
    {
        auto& d = add(f, "clicksprint", "Click sprint", "Taps sprint after each left click.",
            "Gets you running again after every shot.", 2, -1, true);
        d.settings.push_back(Sld("delay", "Wait before sprint", "Time between your click and the sprint.", 25, 0, 150, 1, " ms"));
    }
    {
        auto& d = add(f, "mantle", "Zenn Mantle", "Repeats jump while held.",
            "Keeps pressing jump, so you climb a ledge the moment you reach it.", 2, B_MantleKey);
        d.settings.push_back(Sld("delay", "Time between jumps", "Pause between two jumps.", 40, 10, 200, 1, " ms"));
    }
    {
        auto& d = add(f, "crouchpeek", "Crouch Peek", "Taps crouch when you release left click.",
            "On left-click release, tap Crouch twice.", 2, -1, true);
        d.settings.push_back(Sld("count", "Number of crouches", "Two brings you back up where you started.", 2, 1, 4, 1, "", true));
        d.settings.push_back(Sld("delay", "Time between crouches", "Pause between two crouches.", 35, 10, 150, 1, " ms"));
    }
    {
        auto& d = add(f, "antiaim", "Anti Aim", "Repeats crouch while your crouch key is held.",
            "Moves your head up and down, which makes you harder to hit.", 2, -1, true);
        d.settings.push_back(Sld("delay", "Time between crouches", "Pause between two crouches.", 45, 10, 150, 1, " ms"));
    }

    // ------------------------------------------------------------ Utility
    {
        auto& d = add(f, "pullout", "Weapon Pullout", "Equips a weapon when an edit finishes.",
            "Works after drag, single and double edit and quick reset, and replaces their Equip pickaxe extra.", 3, -1, true);
        d.settings.push_back(Drp("weapon", "Weapon", "What to equip. Set the slot keys on the Keys page.", 0, { "Pickaxe", "Shotgun" }));
        d.settings.push_back(Sld("delay", "Wait before switching", "Time between the edit and the switch. Raise it if edits do not confirm.", 90, 0, 200, 1, " ms"));
    }
    {
        auto& d = add(f, "quickfire", "Quick Fire", "Pickaxe, hold Fire, then switch to the shotgun.",
            "While held or on, it repeats. It always finishes the round it is on.", 3, B_QuickFireKey);
        d.settings.push_back(Drp("hold", "After switch", "Stays held through the switch: Fire stays down while the shotgun comes out, then lets go.", 0,
            { "Stays held through the switch", "Clicks again" }));
        d.settings.push_back(Sld("equip", "Pickaxe click time", "How long the pickaxe slot key is pressed.", 25, 5, 80, 1, " ms"));
        d.settings.push_back(Sld("shoot", "Wait after switch", "Time between the shotgun slot key and the shot.", 55, 10, 150, 1, " ms"));
        d.settings.push_back(Sld("pause", "Time between rounds", "Pause between two rounds of the Quick Fire.", 550, 300, 1600, 10, " ms", true));
    }
    {
        auto& d = add(f, "fastheal", "Fast Heal", "Select your heal slot, wait, then use it once.",
            "Selects the heal slot, waits, then uses it once.", 3, B_HealKey);
        d.settings.push_back(Sld("delay", "Wait before healing", "Wait between the heal slot and the use. Raise it if the heal does not start.", 70, 0, 150, 1, " ms"));
    }
    {
        auto& d = add(f, "pickup", "Pickup", "Hold the trigger to repeat your Interact key.",
            "Repeats your Interact key while the trigger is held.", 3, B_PickupKey);
        d.settings.push_back(Sld("delay", "Time between pickups", "Pause between two pickups.", 60, 10, 150, 1, " ms"));
    }
    {
        auto& d = add(f, "combo", "Own Combo", "Play back the keys you recorded.",
            "For anything the other macros do not cover. Record it once, then play it with one key.", 3, B_ComboKey);
        d.settings.push_back(Btn("record", "Record keys", "Press once to start, press again to stop. Every key you press is saved with its timing.", "Record keys"));
        d.settings.push_back(Sld("speed", "Playback speed", "100 % plays at the speed you recorded.", 100, 50, 200, 5, " %"));
        d.settings.push_back(Drp("repeat", "Playback", "While held: plays again and again while the trigger is down. Press once: one press starts, one press stops.", 0, { "While held", "Press once" }));
        d.settings.push_back(Sld("pause", "Time between repeats", "Pause between two playbacks.", 500, 100, 1600, 10, " ms", true));
    }

    // ------------------------------------------------------------ Aim
    {
        auto& d = add(f, "dynamic", "Dynamic sensitivity", "Calibrates how far your mouse turns.",
            "Measures your mouse in Fortnite and scales your sensitivity so turns feel the same at any DPI.", 4, B_AimKey);
        d.settings.push_back(Key("Aim key", "Hold this key to use the changed sensitivity.", B_AimKey));
        d.settings.push_back(Sld("strength", "Strength", "How much of the change is applied. 100 % uses the measured curve.", 70, 0, 150, 1, " %"));
        d.settings.push_back(Drp("where", "Where", "Everywhere: also outside the game. In games only: only while Fortnite is the front window.", 0, { "Everywhere", "In games only" }));
        d.settings.push_back(Sld("vertical", "Vertical", "Extra change for up and down movement.", 100, 50, 150, 1, " %"));
        d.settings.push_back(Sld("multiplier", "Multiplier", "Multiplies all mouse movement while the aim key is held.", 100, 50, 150, 1, " %"));
        d.settings.push_back(Sld("dpi", "Your mouse DPI", "The DPI set in your mouse software.", 800, 200, 6400, 50, "", true));
        d.settings.push_back(Sld("fullturn", "Full turn", "How far your mouse must move for one full turn in Fortnite, in centimetres.", 30, 5, 120, 1, " cm"));
        d.settings.push_back(Key("Finder key", "Hold to mark where your turn starts.", B_TurnKey));
        d.settings.push_back(Tog("learn", "Learn while I play", "Keeps improving the curve from the turns you make.", false));
        d.settings.push_back(Btn("measure", "Calibrate", "Aim at a mark first, then follow the circle once. Takes about two minutes.", "Calibrate"));
    }

    for (auto& feat : f) {
        feat.on = false;
        feat.sv.clear();
        for (auto& s : feat.settings) {
            if (s.kind == SKind::Key || s.kind == SKind::Button) continue;
            feat.sv[s.key] = s.def;
        }
    }
}

int feature_index(const App& app, const std::string& id) {
    for (size_t i = 0; i < app.feats.size(); ++i) if (app.feats[i].id == id) return (int)i;
    return -1;
}
