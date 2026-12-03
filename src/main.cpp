#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

static void applyFPS() {
    auto gm = GameManager::get();
    int fps = Mod::get()->getSettingValue<int64_t>("fps");

    gm->setGameVariable("0116", true);   // Unlock FPS
    gm->m_customFPSTarget = static_cast<float>(fps);
    CCDirector::get()->setAnimationInterval(1.0 / fps);
}

$on_mod(Loaded) {
    applyFPS();
    listenForSettingChanges<int64_t>("fps", [](int64_t) {
        applyFPS();
    });
}

class $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        applyFPS(); // re-apply in case the game reset it
        return true;
    }
};
