if (which == int(Exercise::RainDrive)) {
    require(g.rain.preset == Rain::Shower && g.rain.film == 1. && r.wetFrame, "rain rendering");
    press(GLFW_KEY_BACKSLASH);
    require(g.rain.preset == Rain::Clearing, "road shortcut");
    advance(225);
    require(g.rain.rate < .001 && g.rain.film > .78, "showers clearing");
    press(GLFW_KEY_F1);
    require(app.ui.paused, "wet menu");
    clickAction(GLFW_KEY_BACKSLASH);
    require(g.rain.preset == Rain::Local && app.ui.paused, "menu weather selection");
    press(GLFW_KEY_ESCAPE);
    advance(1210);
    require(!r.wetFrame && !g.rain.active(), "dry post variant");
} else if (which == int(Exercise::RainCab)) {
    require(!g.thirdPerson && r.wetFrame, "wet cab");
    require(g.rain.blades.setting == Wipers::Auto, "automatic by default");
    for (auto mode : {Wipers::Intermittent, Wipers::Fast, Wipers::Off, Wipers::Auto}) {
        press(GLFW_KEY_SEMICOLON);
        require(g.rain.blades.setting == mode, "wiper controls");
        advance(4);
    }
    press(GLFW_KEY_TAB);
    require(g.thirdPerson && r.wetFrame, "wet exterior");
} else if (which == int(Exercise::RainBus)) {
    require(g.roadSkin().bus() && g.rain.preset == Rain::Drizzle, "pass bus");
} else if (which == int(Exercise::RainSky)) {
    require(g.paired() && g.rain.preset == Rain::Clearing, "aerial start");
    advance(310);
    require(g.airborneCamera() && r.wetFrame, "aerial after the rain");
    press(GLFW_KEY_Y);
    require(!g.paired(), "aerial recall");
    log << "Rain presets, retention, wet and dry screen passes, flight OK\n";
}
