idf_component_register(
    SRCS "app/app.cpp" "decoder/mopeka.cpp" "model/model.cpp" "settings/settings.cpp"
         "settings/clock.cpp" "settings/zone.cpp" "ui/canvas.cpp" "ui/font.cpp" "ui/fonts_data.cpp"
         "ui/logo.cpp" "ui/pages.cpp" "ui/redraw.cpp" "ui/version_label.cpp" "ui/sensor_name.cpp" "power/state.cpp" "power/session.cpp"
         "history/history.cpp" "history/chart.cpp" "history/recorder.cpp"
         "decoder/advert.cpp" "decoder/ruuvi.cpp" "decoder/sensorblue.cpp" "decoder/victron.cpp" "portal/portal.cpp"
         "selftest/selftest.cpp" "sim/sim.cpp" "sim/link_sim.cpp"
         "decoder/supersense.cpp" "decoder/jbd.cpp" "tank/calibration.cpp"
         "link/query.cpp" "link/linker.cpp" "third_party/qrcodegen/qrcodegen.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES mbedtls
)
