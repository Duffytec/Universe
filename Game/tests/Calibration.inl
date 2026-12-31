{
    auto prev = std::make_unique<Game>(g);
    auto& ui = app.ui;
    auto& a = ui.garage;
    auto old = ui.comfort;
    app.clearDrive();
    g = Game{};
    g.setFreeDrive(true);
    require(g.takeWheel({g.traffic.vehicle(2)}), "borrow service car");
    const auto before = g.roadSkin();
    auto id = before.body();
    auto pos = g.car.pos;
    auto v = g.velocity;
    double now = g.earth;
    ui.comfort = true;
    press(GLFW_KEY_2);
    clickAction(GLFW_KEY_T);
    require(a.adjusting && a.controls() == 4 && a.selected == id, "enter setup");
    clickAction(tunePosition + 6);
    press(GLFW_KEY_S);
    press(GLFW_KEY_D);
    press(GLFW_KEY_D);
    clickAction(tunePosition + 2 * 7);
    clickAction(tunePosition + 3 * 7 + 1);
    require(!g.setups[id].changed() && g.earth == now && a.edited &&
                a.draft[id].step == std::array<int8_t, 4>{3, 2, -3, -2},
            "live setup changed during preview");
    clickAction(GLFW_KEY_ESCAPE);
    require(!app.menu() && !g.setups[id].changed() && ui.comfort, "cancel tuning");
    press(GLFW_KEY_2);
    press(GLFW_KEY_T);
    clickAction(tunePosition + 6);
    clickAction(tunePosition + 7 + 5);
    clickAction(GLFW_KEY_R);
    require(!a.draft[id].changed(), "stock tune");
    clickAction(tunePosition + 7 + 4);
    clickAction(GLFW_KEY_T);
    require(!a.adjusting && a.edited, "browse after tuning");
    clickAction(GLFW_KEY_ENTER);
    require(g.setups[id].step[1] == 1 && !ui.comfort && g.car.pos == pos && g.velocity == v &&
                g.roadSkin().key == before.key && g.roadSkin().paint() == before.paint() &&
                g.roadSkin().replacement == before.replacement,
            "calibration replaced traffic vehicle");
    press(GLFW_KEY_2);
    clickAction(vehicleGroup + 1);
    clickAction(vehicleChoice + MotorSkin::Plant);
    clickAction(GLFW_KEY_T);
    require(a.controls() == 3, "no torque split for track vehicle");
    press(GLFW_KEY_W);
    press(GLFW_KEY_D);
    require(a.control == 2 && a.draft[a.selected].step[2] == 1, "track turning");
    press(GLFW_KEY_T);
    press(GLFW_KEY_3);
    clickAction(vehicleChoice + MotorSkin::Count + Quad::Micro);
    press(GLFW_KEY_T);
    clickAction(tunePosition + 5);
    clickAction(tunePosition + 7 + 6);
    clickAction(GLFW_KEY_J);
    require(g.mode == Mode::Drone && g.quad.type == Quad::Micro && ui.scout.current(g) &&
                g.setups[MotorSkin::Count + Quad::Micro].step[1] == 3 && g.setups[id].step[1] == 1 &&
                g.setups[MotorSkin::Plant].step[2] == 1,
            "airframe profile and automatic start");
    app.clearDrive();
    ui.comfort = old;
    g = std::move(*prev);
    paint();
    checkGL("garage setup");
    log << "Garage response, rollback, factory reset, moving paint and ID, rotor and track changes OK\n";
}
