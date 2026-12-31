if (which == int(Exercise::CourierYard)) {
    auto& r1 = g.relay;
    require(r1.connected && app.pointer() && !app.menu() && r1.mode() == Relay::Manual,
            "open courier without training");
    auto body = g.body.pos;
    clickAction(yardCell + 21);
    require(r1.tx == 1 && r1.tz == 5, "set customer");
    clickAction(GLFW_KEY_J);
    advance(196);
    require(r1.automatic && r1.delivered > 0 && r1.episodes == 0 && flat(g.body.pos, body) < .01,
            "independent deliveries");
    press(GLFW_KEY_W);
    advance(32);
    require(!r1.automatic && !r1.enabled && r1.z > 0, "take the wheel");
    clickAction(GLFW_KEY_TAB);
    require(r1.chase, "courier view");
    clickAction(GLFW_KEY_L);
    for (int i = 0; i < 984; ++i)
        app.advance({});
    paint();
    require(r1.enabled && r1.episodes > 0, "courier policy update");
    auto train = r1;
    clickAction(GLFW_KEY_I);
    for (int i = 0; i < 984; ++i)
        app.advance({});
    paint();
    require(r1.trials > 0 && train.weights == r1.weights && train.gradient == r1.gradient &&
                train.seed == r1.seed,
            "inference contaminates policy");
    press(GLFW_KEY_F7);
    require(g.message.find("已导出") != std::string::npos, "gradient export");
    auto local = app.path;
    local += ".relay";
    {
        std::ofstream output(local);
        output << "harbour-relay-v1 1.25 -1.125 .25 -.08\n";
    }
    app.loadDesign(local);
    fs::remove(local);
    require(!r1.enabled && r1.weights[0] == 1.25 && r1.mode() == Relay::Manual && !r1.episodes &&
                r1.delivered > 0,
            "offline policy import");
    paint();
    clickAction(GLFW_KEY_Q);
    require(!app.pointer() && !r1.connected && r1.mode() == Relay::Manual, "courier exit");
    press(GLFW_KEY_Q);
    clickAction(GLFW_KEY_L);
    press(GLFW_KEY_ESCAPE);
    int prior = r1.episodes;
    g.body.pos = {14, 0, 112};
    for (int i = 0; i < 928; i++)
        app.advance({});
    require(!r1.connected && r1.enabled && r1.episodes > prior, "away from harbor");
    press(GLFW_KEY_L);
    log << "Courier transfer, path, test and background update OK, " << r1.episodes << " episodes\n";
} else if (which == int(Exercise::StreetScan) || which == int(Exercise::ValleySurvey)) {
    require(g.kit.path && g.sensing() && g.freeDrive, "instrument recording");
    press(GLFW_KEY_9);
    require(g.kit.hold, "instrument inspect");
    press(GLFW_KEY_ESCAPE);
} else if (which == int(Exercise::NightWatch)) {
    require(g.kit.mode == FieldKit::LowLight && g.roadSeat(), "night vision");
    press(GLFW_KEY_6);
    require(g.kit.mode == FieldKit::Depth, "camera switch");
} else if (which == int(Exercise::Woodland)) {
    press(GLFW_KEY_M);
    require(app.ui.map && app.ui.roadMode(g), "forest map");
    press(GLFW_KEY_M);
}
